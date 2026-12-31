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
    ry.m[0] = cy; ry.m[2] = -sy; ry.m[8] = sy; ry.m[10] = cy;
    Mat4 rx = identityMat();
    float cx = std::cos(o.rx), sx = std::sin(o.rx);
    rx.m[5] = cx; rx.m[6] = sx; rx.m[9] = -sx; rx.m[10] = cx;
    Mat4 rz = identityMat();
    float cz = std::cos(o.rz), sz = std::sin(o.rz);
    rz.m[0] = cz; rz.m[1] = sz; rz.m[4] = -sz; rz.m[5] = cz;
    Mat4 r = mul(rz, mul(rx, ry));
    Mat4 m = mul(r, sc);
    m.m[12] = o.px; m.m[13] = o.py; m.m[14] = o.pz;
    return m;
}

}  // namespace

Engine& engine() { static Engine e; return e; }

void Engine::init(const std::string& filesDir) {
    logInit(filesDir.c_str());
    logf("BlueDrift Engine (Cube+Gizmo) init");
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

void Engine::createGl() { safeMode_ = !renderer_.init(outW_, outH_); }
void Engine::destroyGl() { if (eglReady_) renderer_.shutdown(); }

void Engine::surfaceChanged(int w, int h) {
    if (!window_.load()) return;
    if (!eglReady_) {
        if (!createEgl()) { destroyEgl(); return; }
        createGl(); lastRenderNs_ = 0;
    } else if (w != outW_ || h != outH_) {
        outW_ = w; outH_ = h;
        if (!safeMode_) renderer_.resize(outW_, outH_);
    }
}

void Engine::surfaceDestroyed() {
    destroyGl(); destroyEgl();
    ANativeWindow* old = window_.exchange(nullptr);
    if (old) ANativeWindow_release(old);
}

void Engine::cameraOrbit(float dx, float dy) {
    std::lock_guard<std::mutex> lk(camMu_);
    pendingOrbitDx_ += dx; pendingOrbitDy_ += dy; focusing_ = false;
}
void Engine::cameraZoom(float scale) {
    if (scale <= 0.f) return;
    std::lock_guard<std::mutex> lk(camMu_);
    pendingZoom_ *= scale; hasZoom_ = true; focusing_ = false;
}

void Engine::pick(float x, float y) { logf("pick %.2f %.2f", x, y); }
void Engine::focusTarget(float x, float y, float z, float dist) {
    std::lock_guard<std::mutex> lk(camMu_);
    targetGoal_ = Vec3(x, y, z); distGoal_ = clampf(dist, 1.5f, 100.f); focusing_ = true;
}

void Engine::setScene(const std::vector<SceneObj>& objs) {
    std::lock_guard<std::mutex> lk(sceneMu_);
    pendingScene_ = objs; hasScene_ = true;
}

void Engine::setGizmoMode(int mode) {
    if (mode == 0) gizmoMode_ = GizmoMode::NONE;
    else if (mode == 1) gizmoMode_ = GizmoMode::MOVE;
    else if (mode == 2) gizmoMode_ = GizmoMode::ROTATE;
    else if (mode == 3) gizmoMode_ = GizmoMode::SCALE;
}

void Engine::setSelected(int id) { selectedId_ = id; }

void Engine::dragGizmo(float dx, float dy) {
    std::lock_guard<std::mutex> lk(gizmoMu_);
    dragDx_ += dx; dragDy_ += dy;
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
            camTarget_ = targetGoal_; camDist_ = distGoal_; focusing_ = false;
        }
    }

    // Забираем новую сцену под мьютексом
    {
        std::lock_guard<std::mutex> lk(sceneMu_);
        if (hasScene_) { currentScene_ = pendingScene_; hasScene_ = false; }
    }

    // Применяем drag к выбранному объекту — ПОД sceneMu_
    float ddx, ddy;
    {
        std::lock_guard<std::mutex> lk(gizmoMu_);
        ddx = dragDx_; ddy = dragDy_; dragDx_ = dragDy_ = 0.f;
    }
    if ((ddx != 0.f || ddy != 0.f) && selectedId_ >= 0) {
        std::lock_guard<std::mutex> lk(sceneMu_);
        for (auto& o : currentScene_) {
            if (o.id != selectedId_) continue;
            float moveScale = camDist_ * 0.004f;
            if (gizmoMode_ == GizmoMode::MOVE) {
                o.px += ddx * moveScale;
                o.py -= ddy * moveScale;
            } else if (gizmoMode_ == GizmoMode::ROTATE) {
                o.ry += ddx * 0.02f;
                o.rx += ddy * 0.02f;
            } else if (gizmoMode_ == GizmoMode::SCALE) {
                o.sx = clampf(o.sx + ddx * 0.01f, 0.1f, 10.f);
                o.sy = clampf(o.sy + ddy * 0.01f, 0.1f, 10.f);
                o.sz = clampf(o.sz + (ddx + ddy) * 0.005f, 0.1f, 10.f);
            }
            break;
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
    computeSky(0.40f, sp);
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

    if (safeMode_) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, outW_, outH_);
        glClearColor(0.45f, 0.02f, 0.02f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);
    } else {
        update(dt);
        SceneParams sp;
        buildScene(sp);

        // Копируем сцену под мьютексом, чтобы не гонять рендер по живым данным
        std::vector<SceneObj> snapshot;
        {
            std::lock_guard<std::mutex> lk(sceneMu_);
            snapshot = currentScene_;
        }

        std::vector<CubeDraw> cubes;
        for (const auto& o : snapshot) {
            if (!o.visible) continue;
            CubeDraw cd; cd.model = makeModel(o); cubes.push_back(cd);
        }

        GizmoState gz;
        gz.mode = GizmoMode::NONE;
        gz.camPos = sp.cam;
        if (selectedId_ >= 0) {
            for (const auto& o : snapshot) {
                if (o.id == selectedId_) {
                    gz.mode = gizmoMode_;
                    gz.origin = Vec3(o.px, o.py, o.pz);
                    break;
                }
            }
        }
        renderer_.render(sp, cubes, gz, optRes_.load());
    }
    if (!eglSwapBuffers(dpy_, surf_)) return;
    recordStats(0, 0, ns);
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
