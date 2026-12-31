#include "engine.h"

#include <GLES3/gl3.h>
#include <android/native_window.h>

#include <chrono>
#include <cmath>
#include <cstdio>

#include "dlog.h"

namespace bd {
namespace {

constexpr float kPi = 3.14159265f;

double nowMs() {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void computeSkyOnly(float tod, SceneParams& sp) {
    float ang = (tod - 0.25f) * 2.0f * kPi;
    float elev = std::sin(ang);
    float dayF = smoothstepf(-0.08f, 0.22f, elev);

    sp.sunAir = normalize(Vec3(std::cos(ang) * 0.85f, elev, std::cos(ang) * 0.35f));
    sp.sunWater = sp.sunAir;
    sp.sunCol = Vec3(1.0f, 0.95f, 0.86f) * (2.4f * dayF);
    sp.ambCol = lerp3(Vec3(0.015f, 0.025f, 0.07f), Vec3(0.27f, 0.47f, 0.86f), dayF);
    sp.scatter = Vec3(0.04f, 0.52f, 0.60f) * dayF;
    sp.sigma = Vec3(0.30f, 0.070f, 0.045f);

    sp.skyZen = lerp3(Vec3(0.006f, 0.010f, 0.030f), Vec3(0.24f, 0.55f, 1.10f), dayF);
    Vec3 hor = lerp3(Vec3(0.010f, 0.015f, 0.040f), Vec3(0.85f, 1.00f, 1.20f), dayF);
    float sunset = (1.f - smoothstepf(0.05f, 0.40f, elev)) * dayF;
    sp.skyHor = lerp3(hor, Vec3(1.2f, 0.55f, 0.30f), sunset * 0.7f);
    sp.exposure = lerpf(1.9f, 1.0f, dayF);
}

}  // namespace

Engine& engine() {
    static Engine e;
    return e;
}

void Engine::init(const std::string& filesDir) {
    logInit(filesDir.c_str());
    logf("BlueDrift Engine (Editor mode) init");
}

void Engine::setWindow(ANativeWindow* w) {
    ANativeWindow* old = window_.exchange(w);
    if (old && old != w) ANativeWindow_release(old);
}

bool Engine::createEgl() {
    ANativeWindow* win = window_.load();
    if (!win) return false;
    dpy_ = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGLint maj = 0, min = 0;
    if (!eglInitialize(dpy_, &maj, &min)) return false;
    const EGLint attr[] = {EGL_RENDERABLE_TYPE, 0x0040, EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
                           EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
                           EGL_DEPTH_SIZE, 0, EGL_STENCIL_SIZE, 0, EGL_NONE};
    EGLint n = 0;
    if (!eglChooseConfig(dpy_, attr, &cfg_, 1, &n) || n < 1) return false;
    EGLint visual = 0;
    eglGetConfigAttrib(dpy_, cfg_, EGL_NATIVE_VISUAL_ID, &visual);
    ANativeWindow_setBuffersGeometry(win, 0, 0, visual);
    surf_ = eglCreateWindowSurface(dpy_, cfg_, win, nullptr);
    if (surf_ == EGL_NO_SURFACE) return false;
    const EGLint ctxAttr[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    ctx_ = eglCreateContext(dpy_, cfg_, EGL_NO_CONTEXT, ctxAttr);
    if (ctx_ == EGL_NO_CONTEXT) return false;
    if (!eglMakeCurrent(dpy_, surf_, surf_, ctx_)) return false;
    eglSwapInterval(dpy_, 1);
    EGLint w = 0, h = 0;
    eglQuerySurface(dpy_, surf_, EGL_WIDTH, &w);
    eglQuerySurface(dpy_, surf_, EGL_HEIGHT, &h);
    outW_ = w; outH_ = h;
    eglReady_ = true;
    return true;
}

void Engine::destroyEgl() {
    if (dpy_ != EGL_NO_DISPLAY) {
        eglMakeCurrent(dpy_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (ctx_ != EGL_NO_CONTEXT) eglDestroyContext(dpy_, ctx_);
        if (surf_ != EGL_NO_SURFACE) eglDestroySurface(dpy_, surf_);
    }
    ctx_ = EGL_NO_CONTEXT; surf_ = EGL_NO_SURFACE; eglReady_ = false;
}

void Engine::createGl() {
    logf("GL_RENDERER %s", reinterpret_cast<const char*>(glGetString(GL_RENDERER)));
    safeMode_ = !renderer_.init(outW_, outH_);
}

void Engine::destroyGl() {
    if (eglReady_) renderer_.shutdown();
}

void Engine::surfaceChanged(int w, int h) {
    if (!window_.load()) return;
    if (!eglReady_) {
        if (!createEgl()) { destroyEgl(); return; }
        createGl();
        lastRenderNs_ = 0;
    } else {
        if (w != outW_ || h != outH_) {
            outW_ = w; outH_ = h;
            if (!safeMode_) renderer_.resize(outW_, outH_);
        }
    }
}

void Engine::surfaceDestroyed() {
    destroyGl();
    destroyEgl();
    ANativeWindow* old = window_.exchange(nullptr);
    if (old) ANativeWindow_release(old);
}

void Engine::cameraOrbit(float dx, float dy) {
    std::lock_guard<std::mutex> lk(camMu_);
    pendingOrbitDx_ += dx;
    pendingOrbitDy_ += dy;
}

void Engine::cameraZoom(float scale) {
    if (scale <= 0.f) return;
    std::lock_guard<std::mutex> lk(camMu_);
    pendingZoom_ *= scale;
    hasZoom_ = true;
}

void Engine::pick(float x, float y) {
    logf("pick at %.2f, %.2f (raycast to be added)", x, y);
}

void Engine::focusTarget(float x, float y, float z, float dist) {
    std::lock_guard<std::mutex> lk(camMu_);
    targetGoal_ = Vec3(x, y, z);
    distGoal_ = clampf(dist, 1.5f, 100.f);
    focusing_ = true;
}

void Engine::setOption(int id, float value) {
    switch (id) {
        case 0: optFps_.store(value >= 45.f ? 60 : 30); break;
        case 1: optRes_.store(clampf(value, 0.4f, 1.0f)); break;
        case 2: optTod_.store(static_cast<int>(value)); break;
        default: break;
    }
}

void Engine::update(double dt) {
    float odx, ody, zoom = 1.f; bool hz = false;
    {
        std::lock_guard<std::mutex> lk(camMu_);
        odx = pendingOrbitDx_; ody = pendingOrbitDy_;
        pendingOrbitDx_ = pendingOrbitDy_ = 0.f;
        zoom = pendingZoom_; hz = hasZoom_;
        pendingZoom_ = 1.f; hasZoom_ = false;
    }
    camYaw_ += odx;
    camPitch_ = clampf(camPitch_ + ody, -1.35f, 1.35f);
    if (hz) camDist_ = clampf(camDist_ / zoom, 1.5f, 100.0f);

    if (focusing_) {
        float k = 1.f - std::exp(-static_cast<float>(dt) * 8.f);
        camTarget_ = lerp3(camTarget_, targetGoal_, k);
        camDist_ = lerpf(camDist_, distGoal_, k);
        if (length(camTarget_ - targetGoal_) < 0.01f && std::fabs(camDist_ - distGoal_) < 0.01f) {
            camTarget_ = targetGoal_;
            camDist_ = distGoal_;
            focusing_ = false;
        }
    }

    simTime_ += dt;
}

void Engine::buildScene(SceneParams& sp) {
    float cp = std::cos(camPitch_), sp_ = std::sin(camPitch_);
    Vec3 dir(std::sin(camYaw_) * cp, sp_, std::cos(camYaw_) * cp);
    Vec3 eye = camTarget_ + dir * camDist_;
    Vec3 fwd = normalize(camTarget_ - eye);
    Vec3 up = Vec3(0.f, 1.f, 0.f);

    float fov = 60.f * kPi / 180.f;
    float aspect = outH_ > 0 ? static_cast<float>(outW_) / static_cast<float>(outH_) : 1.78f;
    Mat4 proj = perspective(fov, aspect, 0.1f, 500.f);
    Mat4 view = lookAt(eye, fwd, up);
    sp.vp = mul(proj, view);
    sp.cam = eye;
    sp.time = static_cast<float>(std::fmod(simTime_, 3600.0));
    sp.bloomStrength = 0.0f;
    sp.sharpen = 0.0f;
    sp.causticGain = 0.f;
    computeSkyOnly(0.40f, sp);
}

void Engine::recordStats(double cpuMs, double swapMs, int64_t ns) {
    accCpu_ += cpuMs; accSwap_ += swapMs;
    if (cpuMs > maxCpu_) maxCpu_ = cpuMs;
    ++accFrames_;
    if (statsStartNs_ == 0) statsStartNs_ = ns;
    int64_t span = ns - statsStartNs_;
    if (span >= 500000000LL) {
        std::lock_guard<std::mutex> lk(statsMu_);
        fps_ = accFrames_ * 1e9 / static_cast<double>(span);
        cpuAvg_ = accCpu_ / accFrames_;
        swapAvg_ = accSwap_ / accFrames_;
        cpuMax_ = maxCpu_;
        sceneW_ = renderer_.sceneW();
        sceneH_ = renderer_.sceneH();
        draws_ = renderer_.drawCalls();
        tris_ = renderer_.triangles();
        accCpu_ = accSwap_ = maxCpu_ = 0;
        accFrames_ = 0;
        statsStartNs_ = ns;
    }
}

void Engine::frame(int64_t ns) {
    if (!eglReady_) return;
    const int fps = optFps_.load();
    const int64_t targetNs = static_cast<int64_t>(1.0e9 / static_cast<double>(fps));
    if (lastRenderNs_ != 0 && (ns - lastRenderNs_) < (targetNs - 3000000LL)) return;
    double dt = lastRenderNs_ != 0 ? static_cast<double>(ns - lastRenderNs_) * 1e-9 : 0.0;
    lastRenderNs_ = ns;
    if (dt > 0.1) dt = 0.1;

    double t0 = nowMs();
    if (safeMode_) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, outW_, outH_);
        glClearColor(0.45f, 0.02f, 0.02f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);
    } else {
        update(dt);
        SceneParams sp;
        buildScene(sp);
        renderer_.render(sp, optRes_.load());
    }
    double t1 = nowMs();
    if (!eglSwapBuffers(dpy_, surf_)) return;
    double t2 = nowMs();
    recordStats(t1 - t0, t2 - t1, ns);
}

std::string Engine::debugText() {
    char head[256];
    {
        std::lock_guard<std::mutex> lk(statsMu_);
        std::snprintf(head, sizeof(head), "FPS %.1f  dist %.1f  yaw %.2f  pitch %.2f\n",
                      fps_, camDist_, camYaw_, camPitch_);
    }
    return std::string(head);
}

}  // namespace bd
