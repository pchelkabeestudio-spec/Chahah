#pragma once
#include <EGL/egl.h>
#include <android/native_window.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>

#include "mathx.h"
#include "renderer.h"

namespace bd {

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
    void focusTarget(float x, float y, float z, float dist); // NEW: F-фокус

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

    std::atomic<ANativeWindow*> window_{nullptr};
    EGLDisplay dpy_ = EGL_NO_DISPLAY;
    EGLSurface surf_ = EGL_NO_SURFACE;
    EGLContext ctx_ = EGL_NO_CONTEXT;
    EGLConfig cfg_ = nullptr;
    bool eglReady_ = false;
    bool safeMode_ = false;
    int outW_ = 0, outH_ = 0;
    int recreateTries_ = 0;
    Renderer renderer_;

    std::atomic<int> optFps_{60};
    std::atomic<float> optRes_{0.75f};
    std::atomic<int> optTod_{0};

    float camYaw_ = 0.0f;
    float camPitch_ = 0.25f;
    float camDist_ = 8.0f;
    Vec3 camTarget_ = Vec3(0.f, 0.f, 0.f);
    Vec3 targetGoal_ = Vec3(0.f, 0.f, 0.f);
    float distGoal_ = 8.0f;
    bool focusing_ = false;

    std::mutex camMu_;
    float pendingOrbitDx_ = 0.f, pendingOrbitDy_ = 0.f, pendingZoom_ = 1.f;
    bool hasZoom_ = false;

    int64_t lastRenderNs_ = 0;
    double simTime_ = 0.0;

    std::mutex statsMu_;
    double accCpu_ = 0, accSwap_ = 0, maxCpu_ = 0;
    int accFrames_ = 0;
    int64_t statsStartNs_ = 0;
    double fps_ = 0, cpuAvg_ = 0, cpuMax_ = 0, swapAvg_ = 0;
    int sceneW_ = 0, sceneH_ = 0, draws_ = 0, tris_ = 0;
};

Engine& engine();

}  // namespace bd
