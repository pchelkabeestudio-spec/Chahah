#include "renderer.h"

#include <GLES3/gl3.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "dlog.h"

namespace bd {
namespace {

Mat4 identityMat() {
    Mat4 m{};
    for (int i = 0; i < 16; ++i) m.m[i] = 0.f;
    m.m[0] = m.m[5] = m.m[10] = m.m[15] = 1.f;
    return m;
}

GLuint compileShader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        logf("shader compile error: %s", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

GLuint linkProgram(const char* vs, const char* fs) {
    GLuint v = compileShader(GL_VERTEX_SHADER, vs);
    GLuint f = compileShader(GL_FRAGMENT_SHADER, fs);
    if (!v || !f) { if (v) glDeleteShader(v); if (f) glDeleteShader(f); return 0; }
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    glDeleteShader(v);
    glDeleteShader(f);
    if (!ok) {
        char log[1024];
        glGetProgramInfoLog(p, sizeof(log), nullptr, log);
        logf("program link error: %s", log);
        glDeleteProgram(p);
        return 0;
    }
    return p;
}

// Скайбокс: теперь принимает vUV в [-1..1] и yaw/pitch камеры
const char* kSkyVS = R"GLSL(#version 300 es
precision highp float;
out vec2 vUV;
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    vUV = p * 2.0 - 1.0;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";

const char* kSkyFS = R"GLSL(#version 300 es
precision highp float;
in vec2 vUV;
uniform vec3 uSkyZen;
uniform vec3 uSkyHor;
uniform vec3 uSunDir;
uniform float uTime;
uniform float uYaw;
uniform float uPitch;
out vec4 fragColor;

float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float noise(vec2 p) {
    vec2 i = floor(p); vec2 f = fract(p);
    float a = hash(i); float b = hash(i + vec2(1.0, 0.0));
    float c = hash(i + vec2(0.0, 1.0)); float d = hash(i + vec2(1.0, 1.0));
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}
float fbm(vec2 p) {
    float v = 0.0; float amp = 0.5;
    for (int i = 0; i < 5; i++) { v += amp * noise(p); p *= 2.03; amp *= 0.5; }
    return v;
}
void main() {
    // Направление луча из экрана
    vec3 d = normalize(vec3(vUV, 1.0));
    float cy = cos(uYaw), sy = sin(uYaw);
    float cp = cos(uPitch), sp = sin(uPitch);
    vec3 d1 = vec3(cy * d.x + sy * d.z, d.y, -sy * d.x + cy * d.z);
    vec3 dir = vec3(d1.x, cp * d1.y + sp * d1.z, -sp * d1.y + cp * d1.z);

    float h = clamp(dir.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 sky = mix(uSkyHor, uSkyZen, pow(h, 0.7));
    if (dir.y > 0.02) {
        vec2 uv = dir.xz / (dir.y + 0.15);
        float cl = fbm(uv * 1.3 + vec2(uTime * 0.01, 0.0));
        cl = smoothstep(0.45, 0.78, cl);
        float fade = smoothstep(0.02, 0.25, dir.y);
        sky = mix(sky, vec3(1.0), cl * fade * 0.85);
    }
    float s = max(dot(dir, normalize(uSunDir)), 0.0);
    sky += vec3(1.0, 0.95, 0.85) * (pow(s, 400.0) * 2.0 + pow(s, 8.0) * 0.15);
    fragColor = vec4(sky, 1.0);
}
)GLSL";

const char* kCubeVS = R"GLSL(#version 300 es
precision highp float;
uniform mat4 uVP;
uniform mat4 uModel;
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
out vec3 vNormal;
out vec3 vWorld;
void main() {
    vec4 wp = uModel * vec4(aPos, 1.0);
    vWorld = wp.xyz;
    vNormal = mat3(uModel) * aNormal;
    gl_Position = uVP * wp;
}
)GLSL";

const char* kCubeFS = R"GLSL(#version 300 es
precision highp float;
in vec3 vNormal;
in vec3 vWorld;
uniform vec3 uCamPos;
uniform vec3 uSunDir;
out vec4 fragColor;
void main() {
    vec3 N = normalize(vNormal);
    float ndl = max(dot(N, normalize(uSunDir)), 0.0);
    vec3 col = vec3(0.8, 0.82, 0.85) * (0.25 + 0.75 * ndl);
    float camLight = max(dot(N, normalize(uCamPos - vWorld)), 0.0) * 0.35;
    col += vec3(1.0) * camLight;
    fragColor = vec4(pow(col, vec3(1.0 / 2.2)), 1.0);
}
)GLSL";

const char* kGizmoVS = R"GLSL(#version 300 es
precision highp float;
uniform mat4 uVP;
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aColor;
out vec4 vColor;
void main() {
    vColor = aColor;
    gl_Position = uVP * vec4(aPos, 1.0);
}
)GLSL";

const char* kGizmoFS = R"GLSL(#version 300 es
precision highp float;
in vec4 vColor;
out vec4 fragColor;
void main() {
    fragColor = vColor;
}
)GLSL";

void addBar(std::vector<float>& v,
            float x0, float y0, float z0,
            float x1, float y1, float z1,
            float r, float g, float b, float thick) {
    float dx = x1 - x0, dy = y1 - y0, dz = z1 - z0;
    float len = std::sqrt(dx*dx + dy*dy + dz*dz);
    if (len < 1e-5f) return;
    float ux = dx / len, uy = dy / len, uz = dz / len;

    float rx, ry, rz;
    if (std::fabs(ux) > 0.9f) { rx = 0.f; ry = 1.f; rz = 0.f; }
    else { rx = 1.f; ry = 0.f; rz = 0.f; }
    float vx = uy*rz - uz*ry;
    float vy = uz*rx - ux*rz;
    float vz = ux*ry - uy*rx;
    float vl = std::sqrt(vx*vx + vy*vy + vz*vz);
    if (vl < 1e-5f) return;
    vx /= vl; vy /= vl; vz /= vl;
    float wx = uy*vz - uz*vy;
    float wy = uz*vx - ux*vz;
    float wz = ux*vy - uy*vx;

    float h = thick * 0.5f;
    float ox[4] = { vx*h + wx*h,  vx*h - wx*h, -vx*h - wx*h, -vx*h + wx*h };
    float oy[4] = { vy*h + wy*h,  vy*h - wy*h, -vy*h - wy*h, -vy*h + wy*h };
    float oz[4] = { vz*h + wz*h,  vz*h - wz*h, -vz*h - wz*h, -vz*h + wz*h };

    auto push = [&](float x, float y, float z) {
        v.push_back(x); v.push_back(y); v.push_back(z);
        v.push_back(r); v.push_back(g); v.push_back(b); v.push_back(1.f);
    };

    for (int i = 0; i < 4; ++i) {
        int j = (i + 1) % 4;
        push(x0+ox[i], y0+oy[i], z0+oz[i]);
        push(x0+ox[j], y0+oy[j], z0+oz[j]);
        push(x1+ox[i], y1+oy[i], z1+oz[i]);
        push(x0+ox[j], y0+oy[j], z0+oz[j]);
        push(x1+ox[j], y1+oy[j], z1+oz[j]);
        push(x1+ox[i], y1+oy[i], z1+oz[i]);
    }
    push(x0+ox[0], y0+oy[0], z0+oz[0]); push(x0+ox[1], y0+oy[1], z0+oz[1]); push(x0+ox[2], y0+oy[2], z0+oz[2]);
    push(x0+ox[0], y0+oy[0], z0+oz[0]); push(x0+ox[2], y0+oy[2], z0+oz[2]); push(x0+ox[3], y0+oy[3], z0+oz[3]);
    push(x1+ox[0], y1+oy[0], z1+oz[0]); push(x1+ox[1], y1+oy[1], z1+oz[1]); push(x1+ox[2], y1+oy[2], z1+oz[2]);
    push(x1+ox[0], y1+oy[0], z1+oz[0]); push(x1+ox[2], y1+oy[2], z1+oz[2]); push(x1+ox[3], y1+oy[3], z1+oz[3]);
}

void addCone(std::vector<float>& v,
             float bx, float by, float bz,
             float tx, float ty, float tz,
             float baseR, float r, float g, float b) {
    float dx = tx - bx, dy = ty - by, dz = tz - bz;
    float len = std::sqrt(dx*dx + dy*dy + dz*dz);
    if (len < 1e-5f) return;
    float ux = dx/len, uy = dy/len, uz = dz/len;

    float rx, ry, rz;
    if (std::fabs(ux) > 0.9f) { rx = 0; ry = 1; rz = 0; }
    else { rx = 1; ry = 0; rz = 0; }
    float vx = uy*rz - uz*ry;
    float vy = uz*rx - ux*rz;
    float vz = ux*ry - uy*rx;
    float vl = std::sqrt(vx*vx + vy*vy + vz*vz);
    if (vl < 1e-5f) return;
    vx /= vl; vy /= vl; vz /= vl;
    float wx = uy*vz - uz*vy;
    float wy = uz*vx - ux*vz;
    float wz = ux*vy - uy*vx;

    const int segs = 16;
    auto push = [&](float x, float y, float z) {
        v.push_back(x); v.push_back(y); v.push_back(z);
        v.push_back(r); v.push_back(g); v.push_back(b); v.push_back(1.f);
    };
    for (int i = 0; i < segs; ++i) {
        float a0 = 6.28318530718f * i / segs;
        float a1 = 6.28318530718f * (i + 1) / segs;
        float c0 = std::cos(a0), s0 = std::sin(a0);
        float c1 = std::cos(a1), s1 = std::sin(a1);
        float p0x = bx + (vx*c0 + wx*s0) * baseR;
        float p0y = by + (vy*c0 + wy*s0) * baseR;
        float p0z = bz + (vz*c0 + wz*s0) * baseR;
        float p1x = bx + (vx*c1 + wx*s1) * baseR;
        float p1y = by + (vy*c1 + wy*s1) * baseR;
        float p1z = bz + (vz*c1 + wz*s1) * baseR;
        push(p0x, p0y, p0z);
        push(p1x, p1y, p1z);
        push(tx, ty, tz);
    }
    for (int i = 0; i < segs; ++i) {
        float a0 = 6.28318530718f * i / segs;
        float a1 = 6.28318530718f * (i + 1) / segs;
        float c0 = std::cos(a0), s0 = std::sin(a0);
        float c1 = std::cos(a1), s1 = std::sin(a1);
        float p0x = bx + (vx*c0 + wx*s0) * baseR;
        float p0y = by + (vy*c0 + wy*s0) * baseR;
        float p0z = bz + (vz*c0 + wz*s0) * baseR;
        float p1x = bx + (vx*c1 + wx*s1) * baseR;
        float p1y = by + (vy*c1 + wy*s1) * baseR;
        float p1z = bz + (vz*c1 + wz*s1) * baseR;
        push(bx, by, bz);
        push(p0x, p0y, p0z);
        push(p1x, p1y, p1z);
    }
}

void addCube(std::vector<float>& v, float cx, float cy, float cz, float s, float r, float g, float b) {
    float h = s * 0.5f;
    auto tri = [&](float x1,float y1,float z1, float x2,float y2,float z2, float x3,float y3,float z3) {
        v.push_back(x1); v.push_back(y1); v.push_back(z1); v.push_back(r); v.push_back(g); v.push_back(b); v.push_back(1.f);
        v.push_back(x2); v.push_back(y2); v.push_back(z2); v.push_back(r); v.push_back(g); v.push_back(b); v.push_back(1.f);
        v.push_back(x3); v.push_back(y3); v.push_back(z3); v.push_back(r); v.push_back(g); v.push_back(b); v.push_back(1.f);
    };
    tri(cx+h,cy-h,cz-h, cx+h,cy+h,cz-h, cx+h,cy+h,cz+h);
    tri(cx+h,cy-h,cz-h, cx+h,cy+h,cz+h, cx+h,cy-h,cz+h);
    tri(cx-h,cy-h,cz+h, cx-h,cy+h,cz+h, cx-h,cy+h,cz-h);
    tri(cx-h,cy-h,cz+h, cx-h,cy+h,cz-h, cx-h,cy-h,cz-h);
    tri(cx-h,cy+h,cz-h, cx-h,cy+h,cz+h, cx+h,cy+h,cz+h);
    tri(cx-h,cy+h,cz-h, cx+h,cy+h,cz+h, cx+h,cy+h,cz-h);
    tri(cx-h,cy-h,cz+h, cx-h,cy-h,cz-h, cx+h,cy-h,cz-h);
    tri(cx-h,cy-h,cz+h, cx+h,cy-h,cz-h, cx+h,cy-h,cz+h);
    tri(cx-h,cy-h,cz+h, cx+h,cy-h,cz+h, cx+h,cy+h,cz+h);
    tri(cx-h,cy-h,cz+h, cx+h,cy+h,cz+h, cx-h,cy+h,cz+h);
    tri(cx+h,cy-h,cz-h, cx-h,cy-h,cz-h, cx-h,cy+h,cz-h);
    tri(cx+h,cy-h,cz-h, cx-h,cy+h,cz-h, cx+h,cy+h,cz-h);
}

void addRing(std::vector<float>& v, float radius, int segs, int axis, float r, float g, float b, float thick) {
    const float twoPi = 6.28318530718f;
    float prevX = 0, prevY = 0, prevZ = 0;
    for (int i = 0; i <= segs; ++i) {
        float a = twoPi * i / segs;
        float c = std::cos(a) * radius;
        float s = std::sin(a) * radius;
        float x = 0, y = 0, z = 0;
        if (axis == 0) { x = 0; y = c; z = s; }
        else if (axis == 1) { x = c; y = 0; z = s; }
        else { x = c; y = s; z = 0; }
        if (i > 0) addBar(v, prevX, prevY, prevZ, x, y, z, r, g, b, thick);
        prevX = x; prevY = y; prevZ = z;
    }
}

}  // namespace

bool Renderer::init(int outW, int outH) {
    ready_ = false;
    skyProg_ = linkProgram(kSkyVS, kSkyFS);
    cubeProg_ = linkProgram(kCubeVS, kCubeFS);
    gizmoProg_ = linkProgram(kGizmoVS, kGizmoFS);
    if (!skyProg_ || !cubeProg_ || !gizmoProg_) return false;
    if (!createCubeMesh()) return false;
    if (!createGizmoMesh()) return false;
    if (!createTargets(outW, outH)) return false;
    glGenVertexArrays(1, &emptyVao_);
    ready_ = true;
    logf("Renderer ready: sky (rot) + cube + gizmo");
    return true;
}

bool Renderer::createCubeMesh() {
    const float v[] = {
         0.5f,-0.5f,-0.5f,  1,0,0,   0.5f, 0.5f,-0.5f,  1,0,0,   0.5f, 0.5f, 0.5f,  1,0,0,   0.5f,-0.5f, 0.5f,  1,0,0,
        -0.5f,-0.5f, 0.5f, -1,0,0,  -0.5f, 0.5f, 0.5f, -1,0,0,  -0.5f, 0.5f,-0.5f, -1,0,0,  -0.5f,-0.5f,-0.5f, -1,0,0,
        -0.5f, 0.5f,-0.5f,  0,1,0,  -0.5f, 0.5f, 0.5f,  0,1,0,   0.5f, 0.5f, 0.5f,  0,1,0,   0.5f, 0.5f,-0.5f,  0,1,0,
        -0.5f,-0.5f, 0.5f,  0,-1,0, -0.5f,-0.5f,-0.5f,  0,-1,0,  0.5f,-0.5f,-0.5f,  0,-1,0,  0.5f,-0.5f, 0.5f,  0,-1,0,
        -0.5f,-0.5f, 0.5f,  0,0,1,   0.5f,-0.5f, 0.5f,  0,0,1,   0.5f, 0.5f, 0.5f,  0,0,1,  -0.5f, 0.5f, 0.5f,  0,0,1,
         0.5f,-0.5f,-0.5f,  0,0,-1, -0.5f,-0.5f,-0.5f,  0,0,-1, -0.5f, 0.5f,-0.5f,  0,0,-1,  0.5f, 0.5f,-0.5f,  0,0,-1
    };
    const uint16_t idx[] = {
        0,1,2, 0,2,3,  4,5,6, 4,6,7,  8,9,10, 8,10,11,
        12,13,14, 12,14,15,  16,17,18, 16,18,19,  20,21,22, 20,22,23
    };
    cubeIndexCount_ = sizeof(idx) / sizeof(idx[0]);
    glGenVertexArrays(1, &cubeVao_);
    glBindVertexArray(cubeVao_);
    glGenBuffers(1, &cubeVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, cubeVbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(v), v, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), reinterpret_cast<const void*>(3 * sizeof(float)));
    glGenBuffers(1, &cubeIbo_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, cubeIbo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(idx), idx, GL_STATIC_DRAW);
    glBindVertexArray(0);
    return true;
}

bool Renderer::createGizmoMesh() {
    std::vector<float> v;
    const float thick = 0.06f;

    gizmoMoveStart_ = 0;
    addBar(v, 0,0,0, 1.0f,0,0, 1.0f,0.1f,0.1f, thick);
    addBar(v, 0,0,0, 0,1.0f,0, 0.1f,1.0f,0.1f, thick);
    addBar(v, 0,0,0, 0,0,1.0f, 0.1f,0.2f,1.0f, thick);
    addCone(v, 1.0f,0,0, 1.3f,0,0, 0.12f, 1.0f,0.1f,0.1f);
    addCone(v, 0,1.0f,0, 0,1.3f,0, 0.12f, 0.1f,1.0f,0.1f);
    addCone(v, 0,0,1.0f, 0,0,1.3f, 0.12f, 0.1f,0.2f,1.0f);
    gizmoMoveCount_ = static_cast<int>(v.size() / 7);

    gizmoRotateStart_ = gizmoMoveCount_;
    addRing(v, 1.0f, 48, 0, 1.0f,0.1f,0.1f, thick*0.7f);
    addRing(v, 1.0f, 48, 1, 0.1f,1.0f,0.1f, thick*0.7f);
    addRing(v, 1.0f, 48, 2, 0.1f,0.2f,1.0f, thick*0.7f);
    gizmoRotateCount_ = static_cast<int>(v.size() / 7) - gizmoRotateStart_;

    gizmoScaleStart_ = gizmoRotateStart_ + gizmoRotateCount_;
    addBar(v, 0,0,0, 1.0f,0,0, 1.0f,0.1f,0.1f, thick);
    addBar(v, 0,0,0, 0,1.0f,0, 0.1f,1.0f,0.1f, thick);
    addBar(v, 0,0,0, 0,0,1.0f, 0.1f,0.2f,1.0f, thick);
    addCube(v, 1.1f,0,0, 0.22f, 1.0f,0.1f,0.1f);
    addCube(v, 0,1.1f,0, 0.22f, 0.1f,1.0f,0.1f);
    addCube(v, 0,0,1.1f, 0.22f, 0.1f,0.2f,1.0f);
    gizmoScaleCount_ = static_cast<int>(v.size() / 7) - gizmoScaleStart_;

    gizmoTotalCount_ = static_cast<int>(v.size() / 7);

    glGenVertexArrays(1, &gizmoVao_);
    glBindVertexArray(gizmoVao_);
    glGenBuffers(1, &gizmoVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, gizmoVbo_);
    glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(float), v.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 7 * sizeof(float), reinterpret_cast<const void*>(3 * sizeof(float)));
    glBindVertexArray(0);
    return true;
}

bool Renderer::createTargets(int w, int h) {
    outW_ = std::max(w, 64);
    outH_ = std::max(h, 64);
    bloomW_ = std::max(16, outW_ / 4);
    bloomH_ = std::max(16, outH_ / 4);

    glGenTextures(1, &sceneTex_);
    glGenRenderbuffers(1, &sceneDepth_);
    glGenFramebuffers(1, &sceneFbo_);
    glBindTexture(GL_TEXTURE_2D, sceneTex_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, outW_, outH_, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glBindRenderbuffer(GL_RENDERBUFFER, sceneDepth_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, outW_, outH_);
    glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sceneTex_, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, sceneDepth_);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return false;

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
    return true;
}

void Renderer::destroyTargets() {
    if (sceneFbo_) glDeleteFramebuffers(1, &sceneFbo_);
    if (sceneTex_) glDeleteTextures(1, &sceneTex_);
    if (sceneDepth_) glDeleteRenderbuffers(1, &sceneDepth_);
    sceneFbo_ = sceneTex_ = sceneDepth_ = 0;
}

bool Renderer::resize(int outW, int outH) {
    if (!ready_) return false;
    if (outW == outW_ && outH == outH_) return true;
    destroyTargets();
    bool ok = createTargets(outW, outH);
    if (!ok) ready_ = false;
    return ok;
}

void Renderer::shutdown() {
    destroyTargets();
    if (skyProg_) glDeleteProgram(skyProg_);
    if (cubeProg_) glDeleteProgram(cubeProg_);
    if (gizmoProg_) glDeleteProgram(gizmoProg_);
    if (cubeVbo_) glDeleteBuffers(1, &cubeVbo_);
    if (cubeIbo_) glDeleteBuffers(1, &cubeIbo_);
    if (cubeVao_) glDeleteVertexArrays(1, &cubeVao_);
    if (gizmoVbo_) glDeleteBuffers(1, &gizmoVbo_);
    if (gizmoVao_) glDeleteVertexArrays(1, &gizmoVao_);
    if (emptyVao_) glDeleteVertexArrays(1, &emptyVao_);
    skyProg_ = cubeProg_ = gizmoProg_ = 0;
    cubeVbo_ = cubeIbo_ = cubeVao_ = gizmoVbo_ = gizmoVao_ = emptyVao_ = 0;
    ready_ = false;
}

void Renderer::drawGizmo(const GizmoState& gz, const SceneParams& sp) {
    if (gz.mode == GizmoMode::NONE) return;
    if (!gizmoVbo_ || !gizmoVao_ || !gizmoProg_) return;
    if (gizmoTotalCount_ <= 0) return;

    float dist = length(gz.camPos - gz.origin);
    float s = std::max(0.3f, dist * 0.25f);

    Mat4 model = identityMat();
    model.m[0] = s; model.m[5] = s; model.m[10] = s;
    model.m[12] = gz.origin.x;
    model.m[13] = gz.origin.y;
    model.m[14] = gz.origin.z;

    Mat4 vp = mul(sp.vp, model);

    glUseProgram(gizmoProg_);
    GLint loc = glGetUniformLocation(gizmoProg_, "uVP");
    if (loc >= 0) glUniformMatrix4fv(loc, 1, GL_FALSE, vp.m);

    glDisable(GL_DEPTH_TEST);
    glBindVertexArray(gizmoVao_);
    if (gz.mode == GizmoMode::MOVE) {
        glDrawArrays(GL_TRIANGLES, gizmoMoveStart_, gizmoMoveCount_);
    } else if (gz.mode == GizmoMode::ROTATE) {
        glDrawArrays(GL_TRIANGLES, gizmoRotateStart_, gizmoRotateCount_);
    } else if (gz.mode == GizmoMode::SCALE) {
        glDrawArrays(GL_TRIANGLES, gizmoScaleStart_, gizmoScaleCount_);
    }
    glEnable(GL_DEPTH_TEST);
}

void Renderer::render(const SceneParams& sp, const std::vector<CubeDraw>& cubes, const GizmoState& gz, float resScale) {
    if (!ready_) return;
    drawCalls_ = 0;
    triangles_ = 0;

    glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo_);
    glViewport(0, 0, outW_, outH_);
    glClearColor(sp.skyHor.x, sp.skyHor.y, sp.skyHor.z, 1.f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glDisable(GL_DEPTH_TEST);
    glUseProgram(skyProg_);
    glUniform3f(glGetUniformLocation(skyProg_, "uSkyZen"), sp.skyZen.x, sp.skyZen.y, sp.skyZen.z);
    glUniform3f(glGetUniformLocation(skyProg_, "uSkyHor"), sp.skyHor.x, sp.skyHor.y, sp.skyHor.z);
    glUniform3f(glGetUniformLocation(skyProg_, "uSunDir"), sp.sunAir.x, sp.sunAir.y, sp.sunAir.z);
    glUniform1f(glGetUniformLocation(skyProg_, "uTime"), sp.time);
    glUniform1f(glGetUniformLocation(skyProg_, "uYaw"), sp.camYaw);
    glUniform1f(glGetUniformLocation(skyProg_, "uPitch"), sp.camPitch);
    glBindVertexArray(emptyVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    ++drawCalls_;

    glEnable(GL_DEPTH_TEST);
    glUseProgram(cubeProg_);
    glUniformMatrix4fv(glGetUniformLocation(cubeProg_, "uVP"), 1, GL_FALSE, sp.vp.m);
    glUniform3f(glGetUniformLocation(cubeProg_, "uCamPos"), sp.cam.x, sp.cam.y, sp.cam.z);
    glUniform3f(glGetUniformLocation(cubeProg_, "uSunDir"), sp.sunAir.x, sp.sunAir.y, sp.sunAir.z);
    glBindVertexArray(cubeVao_);
    GLint modelLoc = glGetUniformLocation(cubeProg_, "uModel");
    for (const auto& c : cubes) {
        glUniformMatrix4fv(modelLoc, 1, GL_FALSE, c.model.m);
        glDrawElements(GL_TRIANGLES, cubeIndexCount_, GL_UNSIGNED_SHORT, nullptr);
        ++drawCalls_;
        triangles_ += cubeIndexCount_ / 3;
    }

    drawGizmo(gz, sp);

    glDisable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, sceneFbo_);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBlitFramebuffer(0, 0, outW_, outH_, 0, 0, outW_, outH_, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

}  // namespace bd
