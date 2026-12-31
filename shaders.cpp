#include "shaders.h"

namespace bd {
namespace {

const char* kHeader = R"GLSL(#version 300 es
precision highp float;
precision highp int;
precision highp sampler2D;
)GLSL";

// ---------- SKY (градиент + облака) ----------
const char* kSkyVS = R"GLSL(
uniform mat4 uVP;
uniform vec3 uCamPos;
out vec3 vDir;
void main() {
    vec2 q = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    vDir = normalize(vec3(q * 2.0 - 1.0, 0.5));
    gl_Position = vec4(q * 2.0 - 1.0, 1.0, 1.0);
}
)GLSL";

const char* kSkyFS = R"GLSL(
in vec3 vDir;
uniform vec3 uSkyZen;
uniform vec3 uSkyHor;
uniform vec3 uSunAir;
uniform vec3 uSunCol;
uniform float uTime;
out vec4 fragColor;

float hash(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}
float noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    float a = hash(i);
    float b = hash(i + vec2(1.0, 0.0));
    float c = hash(i + vec2(0.0, 1.0));
    float d = hash(i + vec2(1.0, 1.0));
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}
float fbm(vec2 p) {
    float v = 0.0;
    float amp = 0.5;
    for (int i = 0; i < 5; i++) {
        v += amp * noise(p);
        p *= 2.03;
        amp *= 0.5;
    }
    return v;
}

void main() {
    vec3 d = normalize(vDir);
    float h = clamp(d.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 sky = mix(uSkyHor, uSkyZen, pow(h, 0.7));

    // Облака на верхней полусфере
    if (d.y > 0.02) {
        vec2 uv = d.xz / (d.y + 0.15);
        float clouds = fbm(uv * 1.3 + vec2(uTime * 0.01, 0.0));
        clouds = smoothstep(0.45, 0.78, clouds);
        float fade = smoothstep(0.02, 0.25, d.y);
        sky = mix(sky, vec3(1.0), clouds * fade * 0.85);
    }

    // Солнце
    float s = max(dot(d, uSunAir), 0.0);
    sky += uSunCol * (pow(s, 400.0) * 2.0 + pow(s, 8.0) * 0.15);

    fragColor = vec4(sky, 1.0);
}
)GLSL";

// ---------- CUBE ----------
const char* kCubeVS = R"GLSL(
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

const char* kCubeFS = R"GLSL(
in vec3 vNormal;
in vec3 vWorld;
uniform vec3 uCamPos;
uniform vec3 uSunAir;
uniform vec3 uSunCol;
uniform vec3 uAmbCol;
out vec4 fragColor;

void main() {
    vec3 N = normalize(vNormal);
    float ndl = max(dot(N, normalize(uSunAir)), 0.0);
    vec3 col = vec3(0.8, 0.82, 0.85) * (0.25 + 0.75 * ndl) + uAmbCol * 0.35;
    // подстветка от камеры, чтобы тёмная сторона была видна
    float camLight = max(dot(N, normalize(uCamPos - vWorld)), 0.0) * 0.35;
    col += vec3(1.0) * camLight;
    fragColor = vec4(pow(col, vec3(1.0 / 2.2)), 1.0);
}
)GLSL";

// ---------- FULLSCREEN ----------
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
    s += b; s += c; s += d;
    return s;
}

}  // namespace

ShaderSet buildShaderSources() {
    ShaderSet s;
    s.skyVS = join(kHeader, kSkyVS);
    s.skyFS = join(kHeader, kSkyFS);
    s.cubeVS = join(kHeader, kCubeVS);
    s.cubeFS = join(kHeader, kCubeFS);
    s.fullscreenVS = join(kHeader, kFullscreenVS);
    s.brightFS = join(kHeader, kPostCommon, kBrightFS);
    s.blurFS = join(kHeader, kBlurFS);
    s.postFS = join(kHeader, kPostCommon, kPostFS);
    return s;
}

}  // namespace bd
