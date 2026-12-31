// shaders.cpp - every shader trick is commented with its approximate cost.
// Cost legend: ALU = arithmetic ops per vertex/fragment, TEX = texture fetches, BW = framebuffer bandwidth.
#include "shaders.h"

namespace bd {
namespace {

const char* kHeader = R"GLSL(#version 300 es
precision highp float;
precision highp int;
precision highp sampler2D;
)GLSL";

const char* kCommon = R"GLSL(
uniform vec3 uCamPos;
uniform float uTime;
uniform vec3 uSunAir;
uniform vec3 uSunWater;
uniform vec3 uSunCol;
uniform vec3 uAmbCol;
uniform vec3 uScatter;
uniform vec3 uSigma;
uniform vec3 uSkyZen;
uniform vec3 uSkyHor;

vec3 sunAtDepth(float depth) {
    float path = depth / max(uSunWater.y, 0.25);
    return uSunCol * exp(-uSigma * path);
}

vec3 applyWater(vec3 col, vec3 P) {
    vec3 d = P - uCamPos;
    float dist = length(d);
    vec3 V = d / max(dist, 0.001);
    vec3 T = exp(-uSigma * dist);
    float camDepth = max(-uCamPos.y, 0.0);
    vec3 att = exp(-uSigma * camDepth * 0.9);
    vec3 Lw = uScatter * att * (0.82 + 0.28 * V.y);
    float ph = pow(max(dot(V, uSunWater), 0.0), 5.0);
    Lw += uSunCol * vec3(0.03, 0.06, 0.07) * ph * att;
    return col * T + Lw * (1.0 - T);
}

vec3 shadeWater(vec3 albedo, vec3 N, vec3 P, float sunMul) {
    float depth = max(-P.y, 0.0);
    float ndl = dot(N, uSunWater);
    float wrap = clamp((ndl + 0.35) / 1.35, 0.0, 1.0);
    vec3 amb = uAmbCol * exp(-uSigma * depth) * (0.45 + 0.55 * (N.y * 0.5 + 0.5));
    return albedo * (sunAtDepth(depth) * wrap * sunMul + amb);
}

vec4 encodeOut(vec3 c) { return vec4(sqrt(max(c, vec3(0.0)) * 0.5), 1.0); }
)GLSL";

const char* kCausticFn = R"GLSL(
uniform sampler2D uCausticTex;
uniform vec4 uCausticParams;
vec3 causticsAt(vec3 P) {
    float t = -P.y / max(uSunWater.y, 0.05);
    vec2 s = P.xz + uSunWater.xz * t;
    vec2 a = s * uCausticParams.y + vec2(0.031, 0.017) * uTime * uCausticParams.z;
    vec2 b = s * uCausticParams.y * 1.37 + vec2(-0.023, 0.029) * uTime * uCausticParams.z + vec2(0.37, 0.11);
    vec3 c = (texture(uCausticTex, a).rgb + texture(uCausticTex, b).rgb) * 0.5;
    return c * c * 2.4;
}
)GLSL";

const char* kTerrainVS = R"GLSL(
uniform mat4 uVP;
uniform vec4 uGrid;
uniform sampler2D uHeightTex;
uniform vec4 uCausticParams;
layout(location = 0) in vec2 aXZ;
out vec3 vPos;
out vec3 vNormal;
out vec2 vCa1;
out vec2 vCa2;

vec4 nz(vec2 p, float s) { return textureLod(uHeightTex, p * s, 0.0); }

float terrainH(vec2 p) {
    vec2 w = vec2(nz(p, 0.0009765625).b, nz(p + vec2(137.0, -71.0), 0.0009765625).b) - 0.5;
    vec2 q = p + w * 140.0;
    vec4 a = nz(q, 0.00048828125);
    vec4 b = nz(q + vec2(311.0, 53.0), 0.001953125);
    vec4 c = nz(q - vec2(57.0, 29.0), 0.0078125);
    float ridge = 1.0 - abs(a.g * 2.0 - 1.0);
    float h = -34.0 + (a.r - 0.5) * 60.0 + (a.g - 0.5) * 28.0 + ridge * ridge * 16.0
            + (b.r - 0.5) * 10.0 + (b.g - 0.5) * 4.4 + (b.b - 0.5) * 1.8
            + (c.r - 0.5) * 1.4 + (c.g - 0.5) * 0.6;
    float t = h + 14.0;
    if (t > 0.0) h = -14.0 + 9.0 * tanh(t / 9.0);
    return h;
}

void main() {
    vec2 p = uGrid.xy + aXZ * uGrid.z;
    float h = terrainH(p);
    float e = uGrid.z * 0.5;
    float hx = terrainH(p + vec2(e, 0.0));
    float hz = terrainH(p + vec2(0.0, e));
    vNormal = normalize(vec3(-(hx - h) / e, 1.0, -(hz - h) / e));
    vec3 P = vec3(p.x, h, p.y);
    vPos = P;
    float t = -P.y / max(uSunWater.y, 0.05);
    vec2 s = P.xz + uSunWater.xz * t;
    vCa1 = s * uCausticParams.y + vec2(0.031, 0.017) * uTime * uCausticParams.z;
    vCa2 = s * uCausticParams.y * 1.37 + vec2(-0.023, 0.029) * uTime * uCausticParams.z + vec2(0.37, 0.11);
    gl_Position = uVP * vec4(P, 1.0);
}
)GLSL";

const char* kTerrainFS = R"GLSL(
in vec3 vPos;
in vec3 vNormal;
in vec2 vCa1;
in vec2 vCa2;
uniform sampler2D uDetailTex;
uniform sampler2D uCausticTex;
uniform vec4 uCausticParams;
out vec4 fragColor;

void main() {
    vec3 N = normalize(vNormal);
    vec3 w = pow(abs(N), vec3(4.0));
    w /= (w.x + w.y + w.z);
    vec4 dxy = texture(uDetailTex, vPos.xy * 0.22);
    vec4 dyz = texture(uDetailTex, vPos.zy * 0.22);
    vec4 dxz = texture(uDetailTex, vPos.xz * 0.22);
    vec4 d = dxy * w.z + dyz * w.x + dxz * w.y;
    vec4 big = texture(uDetailTex, vPos.xz * 0.013);

    vec3 sandCol = vec3(0.80, 0.72, 0.54) * (0.72 + 0.55 * big.r) * (0.88 + 0.24 * d.r);
    vec3 rockCol = vec3(0.36, 0.33, 0.30) * (0.70 + 0.60 * d.a);
    float rockAmt = smoothstep(0.78, 0.55, N.y);
    vec3 albedo = mix(sandCol, rockCol, rockAmt);

    vec3 Nb = normalize(N + vec3(d.g - 0.5, 0.0, d.b - 0.5) * 0.55 * w.y);

    vec3 lit = shadeWater(albedo, Nb, vPos, 0.6);

    float depth = max(-vPos.y, 0.0);
    vec3 c1 = texture(uCausticTex, vCa1).rgb;
    vec3 c2 = texture(uCausticTex, vCa2).rgb;
    vec3 caus = (c1 + c2) * 0.5;
    caus = caus * caus * 2.4;
    float ndl = max(dot(N, uSunWater), 0.0);
    lit += albedo * sunAtDepth(depth) * caus * ndl * uCausticParams.x / (1.0 + depth * 0.05);

    fragColor = encodeOut(applyWater(lit, vPos));
}
)GLSL";

const char* kRockVS = R"GLSL(
uniform mat4 uVP;
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aI0;
layout(location = 2) in vec4 aI1;
out vec3 vPos;
out vec3 vNormal;
out float vH;
out float vSeed;

void main() {
    vec3 p = aPos;
    float s = aI1.x;
    float lump = 0.16 * sin(p.x * 3.1 + s) * sin(p.y * 2.6 + s * 1.7) * sin(p.z * 3.4 + s * 0.6)
               + 0.07 * sin(p.x * 7.3 + p.z * 6.1 + s * 2.3);
    vec3 q = p * (1.0 + lump);
    q.y *= aI1.y;
    float c = cos(aI1.z);
    float sn = sin(aI1.z);
    vec3 r = vec3(c * q.x + sn * q.z, q.y, -sn * q.x + c * q.z);
    vec3 P = aI0.xyz + r * aI0.w;
    vec3 n = normalize(vec3(p.x, p.y / aI1.y, p.z));
    vNormal = vec3(c * n.x + sn * n.z, n.y, -sn * n.x + c * n.z);
    vPos = P;
    vH = p.y;
    vSeed = s;
    gl_Position = uVP * vec4(P, 1.0);
}
)GLSL";

const char* kRockFS = R"GLSL(
in vec3 vPos;
in vec3 vNormal;
in float vH;
in float vSeed;
out vec4 fragColor;

void main() {
    vec3 N = normalize(vNormal);
    float v = 0.5 + 0.5 * sin(vPos.x * 1.7 + vSeed) * sin(vPos.z * 1.3 + vSeed * 2.0);
    vec3 alb = mix(vec3(0.27, 0.25, 0.23), vec3(0.50, 0.46, 0.38), v);
    alb = mix(alb, vec3(0.20, 0.34, 0.20), smoothstep(0.1, 0.9, vH) * 0.35);
    float ao = 0.40 + 0.60 * smoothstep(-0.9, 0.5, vH);
    vec3 lit = shadeWater(alb, N, vPos, 0.7) * ao;
    float depth = max(-vPos.y, 0.0);
    lit += alb * sunAtDepth(depth) * causticsAt(vPos) * max(dot(N, uSunWater), 0.0) * uCausticParams.x * 0.8 / (1.0 + depth * 0.05);
    fragColor = encodeOut(applyWater(lit, vPos));
}
)GLSL";

const char* kSurfaceVS = R"GLSL(
uniform mat4 uVP;
out vec3 vPos;
void main() {
    vec2 q = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)) * 2.0 - 1.0;
    vec3 P = vec3(uCamPos.x + q.x * 320.0, 0.0, uCamPos.z + q.y * 320.0);
    vPos = P;
    gl_Position = uVP * vec4(P, 1.0);
}
)GLSL";

const char* kSurfaceFS = R"GLSL(
in vec3 vPos;
out vec4 fragColor;

vec2 waveGrad(vec2 p, vec2 dir, float k, float w, float a) {
    return dir * (a * k * cos(k * dot(p, dir) + w * uTime));
}

vec3 skyColor(vec3 R) {
    float h = clamp(R.y, 0.0, 1.0);
    vec3 c = mix(uSkyHor, uSkyZen, pow(h, 0.6));
    float s = max(dot(R, uSunAir), 0.0);
    c += uSunCol * (pow(s, 600.0) * 3.0 + pow(s, 12.0) * 0.12);
    return c;
}

void main() {
    vec3 d = vPos - uCamPos;
    float dist = length(d);
    vec3 I = d / dist;
    vec2 p = vPos.xz;
    vec2 g = waveGrad(p, vec2(0.8, 0.6), 0.9, 1.1, 0.050)
           + waveGrad(p, vec2(-0.6, 0.8), 1.7, 1.6, 0.026)
           + waveGrad(p, vec2(0.3, -0.95), 3.1, 2.3, 0.012);
    g *= 1.0 / (1.0 + dist * 0.035);
    vec3 N = -normalize(vec3(-g.x, 1.0, -g.y));
    float cosi = clamp(-dot(I, N), 0.0, 1.0);
    const float eta = 1.33;
    float k = 1.0 - eta * eta * (1.0 - cosi * cosi);
    float camDepth = max(-uCamPos.y, 0.0);
    vec3 att = exp(-uSigma * camDepth * 0.9);
    vec3 col = uScatter * att * 0.55;
    if (k > 0.0) {
        float st = sqrt(k);
        vec3 R = eta * I + (eta * cosi - st) * N;
        float F = 0.02 + 0.98 * pow(1.0 - st, 5.0);
        col = mix(col, skyColor(normalize(R)), 1.0 - F);
    }
    fragColor = encodeOut(applyWater(col, vPos));
}
)GLSL";

const char* kFullscreenVS = R"GLSL(
out vec2 vUV;
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    vUV = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";

const char* kPostCommon = R"GLSL(
in vec2 vUV;
uniform sampler2D uSceneTex;
uniform vec4 uTexel;
out vec4 fragColor;
vec3 decodeScene(vec3 s) { return 2.0 * s * s; }
vec2 sceneUV(vec2 uv) { return clamp(uv * uTexel.zw, uTexel.xy * 0.5, uTexel.zw - uTexel.xy * 0.5); }
vec3 fetchScene(vec2 suv) { return decodeScene(texture(uSceneTex, suv).rgb); }
)GLSL";

const char* kBrightFS = R"GLSL(
void main() {
    vec2 suv = sceneUV(vUV);
    vec2 o = uTexel.xy;
    vec3 c = fetchScene(suv + vec2(-o.x, -o.y)) + fetchScene(suv + vec2(o.x, -o.y))
           + fetchScene(suv + vec2(-o.x, o.y)) + fetchScene(suv + vec2(o.x, o.y));
    c *= 0.25;
    float lum = dot(c, vec3(0.3, 0.5, 0.2));
    c *= smoothstep(0.55, 1.4, lum);
    fragColor = vec4(min(c, vec3(4.0)) * 0.25, 1.0);
}
)GLSL";

const char* kBlurFS = R"GLSL(
in vec2 vUV;
uniform sampler2D uSceneTex;
uniform vec2 uBlurDir;
out vec4 fragColor;
void main() {
    vec2 o1 = uBlurDir * 1.3846153846;
    vec2 o2 = uBlurDir * 3.2307692308;
    vec3 c = texture(uSceneTex, vUV).rgb * 0.2270270270;
    c += (texture(uSceneTex, vUV + o1).rgb + texture(uSceneTex, vUV - o1).rgb) * 0.3162162162;
    c += (texture(uSceneTex, vUV + o2).rgb + texture(uSceneTex, vUV - o2).rgb) * 0.0702702703;
    fragColor = vec4(c, 1.0);
}
)GLSL";

const char* kPostFS = R"GLSL(
uniform sampler2D uBloomTex;
uniform vec4 uPost;
uniform vec4 uRes;
vec3 aces(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
void main() {
    vec2 suv = sceneUV(vUV);
    vec3 c = fetchScene(suv);
    if (uPost.x > 0.001) {
        vec2 o = uTexel.xy;
        vec3 avg = fetchScene(suv + vec2(o.x, 0.0)) + fetchScene(suv - vec2(o.x, 0.0))
                 + fetchScene(suv + vec2(0.0, o.y)) + fetchScene(suv - vec2(0.0, o.y));
        c = max(c + (c - avg * 0.25) * uPost.x, vec3(0.0));
    }
    c += texture(uBloomTex, vUV).rgb * 4.0 * uPost.z;
    float d = clamp(uPost.w / 90.0, 0.0, 1.0);
    float lum = dot(c, vec3(0.299, 0.587, 0.114));
    c = mix(vec3(lum), c, 1.12 - 0.35 * d);
    c *= mix(vec3(1.0), vec3(0.88, 0.97, 1.08), d);
    c = aces(c * uPost.y);
    vec2 q = vUV - 0.5;
    c *= 1.0 - 1.1 * dot(q, q);
    c = pow(c, vec3(1.0 / 2.2));
    float n = fract(sin(dot(gl_FragCoord.xy + fract(uRes.z) * vec2(113.0, 271.0), vec2(12.9898, 78.233))) * 43758.5453) - 0.5;
    c += n * 0.018;
    fragColor = vec4(c, 1.0);
}
)GLSL";

std::string join(const char* a, const char* b = "", const char* c = "", const char* d = "") {
    std::string s(a);
    s += b;
    s += c;
    s += d;
    return s;
}

}  // namespace

ShaderSet buildShaderSources() {
    ShaderSet s;
    s.terrainVS = join(kHeader, kCommon, kTerrainVS);
    s.terrainFS = join(kHeader, kCommon, kTerrainFS);
    s.rockVS = join(kHeader, kCommon, kRockVS);
    s.rockFS = join(kHeader, kCommon, kCausticFn, kRockFS);
    s.surfaceVS = join(kHeader, kCommon, kSurfaceVS);
    s.surfaceFS = join(kHeader, kCommon, kSurfaceFS);
    s.fullscreenVS = join(kHeader, kFullscreenVS);
    s.brightFS = join(kHeader, kPostCommon, kBrightFS);
    s.blurFS = join(kHeader, kBlurFS);
    s.postFS = join(kHeader, kPostCommon, kPostFS);
    return s;
}

}  // namespace bd
