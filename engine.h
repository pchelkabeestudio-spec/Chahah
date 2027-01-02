#pragma once
#include <EGL/egl.h>
#include <android/native_window.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "mathx.h"
#include "renderer.h"

namespace bd {

struct SceneObj {
    int id = 0;
    float px = 0, py = 0, pz = 0;
    float rx = 0, ry = 0, rz = 0;
    float sx = 1, sy = 1, sz = 1;
    int visible = 1;
};

class Engine {
public:
    void init(const std::string& filesDir);
    void setWindow(ANativeWindow* w);
    void surfaceChanged(int w, int h);
    void surfaceDestroyed();
    void frame(int64_t frameTimeNs);

    void cameraOrbit(float dx, float dy);
    void cameraZoom(float scale);
    void pick(float x, float y);
    void focusTarget(float x, float y, float z, float dist);
    void setScene(const std::vector<SceneObj>& objs);
    void setGizmoMode(int mode);
    void setSelected(int id);

    bool touchDown(float nx, float ny);
    void touchMove(float nx, float ny);
    void touchUp();

    void getSceneArray(std::vector<float>& out);

    void setOption(int id, float value);
    std::string debugText();

private:
    bool createEgl();
    void destroyEgl();
    void createGl();
    void destroyGl();
    void update(double dt);
    void buildScene(SceneParams& sp);
    void recordStats(double cpuMs, double swapMs, int64_t ns);
    void computeGizmoScreenAxes(const SceneObj& o, Vec3 screenAxis[3], float& scaleOut);
    float projectAngleOnRing(float nx, float ny, const Vec3& origin, const Vec3& normal);

    std::atomic<ANativeWindow*> window_{nullptr};
    EGLDisplay dpy_ = EGL_NO_DISPLAY;
    EGLSurface surf_ = EGL_NO_SURFACE;
    EGLContext ctx_ = EGL_NO_CONTEXT;
    EGLConfig cfg_ = nullptr;
    bool eglReady_ = false;
    bool safeMode_ = false;
    int outW_ = 0, outH_ = 0;
    Renderer renderer_;

    std::atomic<int> optFps_{60};
    std::atomic<float> optRes_{0.75f};
    std::atomic<int> optTod_{0};

    float camYaw_ = 0.6f;
    float camPitch_ = 0.35f;
    float camDist_ = 8.0f;
    Vec3 camTarget_ = Vec3(0.f, 0.f, 0.f);
    Vec3 targetGoal_ = Vec3(0.f, 0.f, 0.f);
    float distGoal_ = 8.0f;
    bool focusing_ = false;

    std::mutex camMu_;
    float pendingOrbitDx_ = 0.f, pendingOrbitDy_ = 0.f, pendingZoom_ = 1.f;
    bool hasZoom_ = false;

    std::mutex sceneMu_;
    std::vector<SceneObj> pendingScene_;
    bool hasScene_ = false;
    std::vector<SceneObj> currentScene_;

    int selectedId_ = -1;
    GizmoMode gizmoMode_ = GizmoMode::NONE;

    std::mutex gizmoMu_;
    int activeAxis_ = -1;
    float touchStartNx_ = 0.f, touchStartNy_ = 0.f;
    float touchLastNx_ = 0.f, touchLastNy_ = 0.f;
    float dragDx_ = 0.f, dragDy_ = 0.f;

    // Для rotate: накопленный угол и старт
    float lastRingAngle_ = 0.f;
    bool ringInit_ = false;
    float startRingAngle_ = 0.f;

    // Экранные направления осей (посчитаны при touchDown)
    Vec3 screenAxis_[3];

    int64_t lastRenderNs_ = 0;
    double simTime_ = 0.0;

    std::mutex statsMu_;
    double accCpu_ = 0, accSwap_ = 0, maxCpu_ = 0;
    int accFrames_ = 0;
    int64_t statsStartNs_ = 0;
    double fps_ = 0, cpuAvg_ = 0, cpuMax_ = 0, swapAvg_ = 0;
    int draws_ = 0, tris_ = 0;
};

Engine& engine();

}  // namespace bd
