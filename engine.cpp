#include "engine.h"

#include <GLES3/gl3.h>
#include <android/native_window.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

#include "dlog.h"

namespace bd {
namespace {

constexpr float kPi = 3.14159265f;

double nowMs() {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

Mat4 identityMat() {
    Mat4 m{};
    for (int i = 0; i < 16; ++i) m.m[i] = 0.f;
    m.m[0] = m.m[5] = m.m[10] = m.m[15] = 1.f;
    return m;
}

void computeSky(float tod, SceneParams& sp) {
    float ang = (tod - 0.25f) * 2.0f * kPi;
    float elev = std::sin(ang);
    float dayF = smoothstepf(-0.08f, 0.22f, elev);
    sp.sunAir = normalize(Vec3(std::cos(ang) * 0.85f, std::max(elev, 0.15f), std::cos(ang) * 0.35f));
    sp.sunCol = Vec3(1.0f, 0.95f, 0.86f) * (2.0f * dayF + 0.2f);
    sp.ambCol = lerp3(Vec3(0.05f, 0.07f, 0.12f), Vec3(0.35f, 0.50f, 0.75f), dayF);
    sp.skyZen = lerp3(Vec3(0.02f, 0.04f, 0.10f), Vec3(0.22f, 0.48f, 0.95f), dayF);
    Vec3 hor = lerp3(Vec3(0.05f, 0.08f, 0.14f), Vec3(0.75f, 0.88f, 1.0f), dayF);
    sp.skyHor = hor;
    sp.exposure = 1.0f;
}

Mat4 makeModel(const SceneObj& o) {
    Mat4 sc = identityMat();
    sc.m[0] = o.sx; sc.m[5] = o.sy; sc.m[10] = o.sz;
    Mat4 ry = identityMat();
    float cy = std::cos(o.ry), sy = std::sin(o.ry);
    ry.m[0] = cy; ry.m[2] = -sy; ry.m[8] = sy; ry.m
