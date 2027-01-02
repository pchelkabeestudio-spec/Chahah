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
    sp.skyHor = lerp3(Vec3(0.05f, 0.08f, 0.14f), Vec3(0.75f, 0.88f, 1.0f), dayF);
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

bool projectToNdc(const Mat4& vp, const Vec3& p, float& outX, float& outY) {
    float x = vp.m[0]*p.x + vp.m[4]*p.y + vp.m[8]*p.z + vp.m[12];
    float y = vp.m[1]*p.x + vp.m[5]*p.y + vp.m[9]*p.z + vp.m[13];
    float w = vp.m[3]*p.x + vp.m[7]*p.y + vp.m[11]*p.z + vp.m[15];
    if (std::fabs(w) < 1e-5f) return false;
    outX = x / w;
    outY = y / w;
    return w > 0.f;
}

float dist2D(float x1, float y1, float x2, float y2) {
    float dx = x1 - x2, dy = y1 - y2;
    return std::sqrt(dx*dx + dy*dy);
}

float distToSegment2D(float px, float py, float ax, float ay, float bx, float by) {
    float dx = bx - ax, dy = by - ay;
    float len2 = dx*dx + dy*dy;
    if (len2 < 1e-8f) return dist2D(px, py, ax, ay);
    float t = ((px - ax) * dx + (py - ay) * dy) / len2;
    t = clampf(t, 0.f, 1.f);
    float cx = ax + dx * t, cy = ay + dy * t;
    return dist2D(px, py, cx, cy);
}

}  // namespace

Engine& engine() { static Engine e; return e; }

void Engine::init(const std::string& filesDir) {
    logInit(filesDir.c_str());
    logf("BlueDrift Engine (gizmo axis projection) init");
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

void Engine::getSceneArray(std::vector<float>& out) {
    std::lock_guard<std::mutex> lk(sceneMu_);
    out.clear();
    out.reserve(currentScene_.size() * 11);
    for (const auto& o : currentScene_) {
        out.push_back((float)o.id);
        out.push_back(o.px); out.push_back(o.py); out.push_back(o.pz);
        out.push_back(o.rx); out.push_back(o.ry); out.push_back(o.rz);
        out.push_back(o.sx); out.push_back(o.sy); out.push_back(o.sz);
        out.push_back(o.visible ? 1.f : 0.f);
    }
}

// Экранное направление осей (в NDC) для выбранного объекта
void Engine::computeGizmoScreenAxes(const SceneObj& o, Vec3 screenAxis[3], float& scaleOut) {
    float cp = std::cos(camPitch_), sp_ = std::sin(camPitch_);
    Vec3 dir(std::sin(camYaw_) * cp, sp_, std::cos(camYaw_) * cp);
    Vec3 eye = camTarget_ + dir * camDist_;
    Vec3 fwd = normalize(camTarget_ - eye);
    Vec3 up = Vec3(0.f, 1.f, 0.f);
    float fov = 60.f * kPi / 180.f;
    float aspect = outH_ > 0 ? static_cast<float>(outW_) / static_cast<float>(outH_) : 1.78f;
    Mat4 proj = perspective(fov, aspect, 0.1f, 500.f);
    Mat4 view = lookAt(eye, fwd, up);
    Mat4 vp = mul(proj, view);

    Vec3 origin(o.px, o.py, o.pz);
    float distCam = length(eye - origin);
    float s = std::max(0.3f, distCam * 0.25f);
    scaleOut = s;

    float ox, oy;
    projectToNdc(vp, origin, ox, oy);
    Vec3 ends[3] = {
        origin + Vec3(1.3f * s, 0, 0),
        origin + Vec3(0, 1.3f * s, 0),
        origin + Vec3(0, 0, 1.3f * s)
    };
    for (int i = 0; i < 3; ++i) {
        float ex, ey;
        projectToNdc(vp, ends[i], ex, ey);
        screenAxis[i] = Vec3(ex - ox, ey - oy, 0.f);
    }
}

bool Engine::touchDown(float nx, float ny) {
    std::lock_guard<std::mutex> lk(gizmoMu_);
    activeAxis_ = -1;
    touchStartNx_ = touchLastNx_ = nx;
    touchStartNy_ = touchLastNy_ = ny;
    ringInit_ = false;

    if (selectedId_ < 0 || gizmoMode_ == GizmoMode::NONE) return false;

    SceneObj obj;
    bool found = false;
    {
        std::lock_guard<std::mutex> lk2(sceneMu_);
        for (const auto& o : currentScene_) {
            if (o.id == selectedId_) { obj = o; found = true; break; }
        }
    }
    if (!found) return false;

    float s;
    computeGizmoScreenAxes(obj, screenAxis_, s);

    float cp = std::cos(camPitch_), sp_ = std::sin(camPitch_);
    Vec3 dir(std::sin(camYaw_) * cp, sp_, std::cos(camYaw_) * cp);
    Vec3 eye = camTarget_ + dir * camDist_;
    Vec3 fwd = normalize(camTarget_ - eye);
    Vec3 up = Vec3(0.f, 1.f, 0.f);
    float fov = 60.f * kPi / 180.f;
    float aspect = outH_ > 0 ? static_cast<float>(outW_) / static_cast<float>(outH_) : 1.78f;
    Mat4 proj = perspective(fov, aspect, 0.1f, 500.f);
    Mat4 view = lookAt(eye, fwd, up);
    Mat4 vp = mul(proj, view);

    Vec3 origin(obj.px, obj.py, obj.pz);
    float ox, oy;
    if (!projectToNdc(vp, origin, ox, oy)) return false;

    float endX[3][2];
    Vec3 axisEnd[3] = {
        origin + Vec3(1.3f * s, 0, 0),
        origin + Vec3(0, 1.3f * s, 0),
        origin + Vec3(0, 0, 1.3f * s)
    };
    for (int i = 0; i < 3; ++i) {
        if (!projectToNdc(vp, axisEnd[i], endX[i][0], endX[i][1])) return false;
    }

    float best = 1e9f;
    int bestAxis = -1;
    for (int i = 0; i < 3; ++i) {
        float d = distToSegment2D(nx, ny, ox, oy, endX[i][0], endX[i][1]);
        if (gizmoMode_ == GizmoMode::ROTATE) {
            float r = dist2D(ox, oy, endX[i][0], endX[i][1]);
            float dr = std::fabs(dist2D(nx, ny, ox, oy) - r);
            d = dr;
        }
        if (d < best) { best = d; bestAxis = i; }
    }

    float threshold = 0.10f;
    if (best < threshold) {
        activeAxis_ = bestAxis;
        return true;
    }
    return false;
}

void Engine::touchMove(float nx, float ny) {
    std::lock_guard<std::mutex> lk(gizmoMu_);
    float dx = nx - touchLastNx_;
    float dy = ny - touchLastNy_;
    touchLastNx_ = nx;
    touchLastNy_ = ny;
    if (activeAxis_ < 0) return;
    dragDx_ += dx;
    dragDy_ += dy;
}

void Engine::touchUp() {
    std::lock_guard<std::mutex> lk(gizmoMu_);
    activeAxis_ = -1;
    ringInit_ = false;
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

    {
        std::lock_guard<std::mutex> lk(sceneMu_);
        if (hasScene_) { currentScene_ = pendingScene_; hasScene_ = false; }
    }

    int axis;
    float ddx, ddy;
    Vec3 saxes[3];
    {
        std::lock_guard<std::mutex> lk(gizmoMu_);
        axis = activeAxis_;
        ddx = dragDx_; ddy = dragDy_;
        dragDx_ = dragDy_ = 0.f;
        for (int i = 0; i < 3; ++i) saxes[i] = screenAxis_[i];
    }
    if (axis >= 0 && selectedId_ >= 0 && gizmoMode_ != GizmoMode::NONE) {
        std::lock_guard<std::mutex> lk(sceneMu_);
        for (auto& o : currentScene_) {
            if (o.id != selectedId_) continue;
            float distCam = length(Vec3(o.px, o.py, o.pz) - camTarget_) + 1.0f;
            float moveSpeed = distCam * 0.15f;
            float scaleSpeed = distCam * 0.12f;

            // Движение пальца в NDC
            Vec3 move(ddx, ddy, 0.f);

            if (gizmoMode_ == GizmoMode::MOVE || gizmoMode_ == GizmoMode::SCALE) {
                // Проекция движения пальца на экранное направление оси
                Vec3 ax = saxes[axis];
                float axLen = length(ax);
                float proj = 0.f;
                if (axLen > 1e-5f) {
                    Vec3 n = ax * (1.f / axLen);
                    proj = dot(move, n) * axLen; // в единицах NDC-длины оси
                }
                if (gizmoMode_ == GizmoMode::MOVE) {
                    // знак: проекция уже учитывает направление оси на экране
                    float delta = proj * moveSpeed;
                    if (axis == 0) o.px += delta;
                    else if (axis == 1) o.py += delta;
                    else o.pz += delta;
                } else {
                    float delta = proj * scaleSpeed;
                    if (axis == 0) o.sx = clampf(o.sx + delta, 0.1f, 10.f);
                    else if (axis == 1) o.sy = clampf(o.sy + delta, 0.1f, 10.f);
                    else o.sz = clampf(o.sz + delta, 0.1f, 10.f);
                }
            } else if (gizmoMode_ == GizmoMode::ROTATE) {
                // Вращение вокруг выбранной оси: угол = проекция на касательную
                float rotSpeed = 1.8f;
                // Используем перпендикуляр к экранному направлению оси
                Vec3 ax = saxes[axis];
                float axLen = length(ax);
                float angle = 0.f;
                if (axLen > 1e-5f) {
                    Vec3 n = ax * (1.f / axLen);
                    Vec3 tangent(-n.y, n.x, 0.f);
                    angle = dot(move, tangent);
                }
                float delta = angle * rotSpeed;
                if (axis == 0) o.rx += delta;
                else if (axis == 1) o.ry += delta;
                else o.rz += delta;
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
        if (selectedId_ >= 0 && gizmoMode_ != GizmoMode::NONE) {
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
        std::snprintf(head, sizeof(head), "FPS %.1f  dist %.1f  sel %d  gz %d\n",
                      fps_, camDist_, selectedId_, (int)gizmoMode_);
    }
    return std::string(head);
}

}  // namespace bd
