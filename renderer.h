#pragma once
#include "gl_util.h"
#include "mathx.h"
#include <vector>

namespace bd {

struct SceneParams {
    Mat4 vp;
    Vec3 cam;
    float time = 0.f;
    Vec3 sunAir, sunCol, ambCol;
    Vec3 skyZen, skyHor;
    float exposure = 1.0f;
};

struct CubeDraw {
    Mat4 model;
};

class Renderer {
public:
    bool init(int outW, int outH);
    void shutdown();
    bool resize(int outW, int outH);
    void render(const SceneParams& sp, const std::vector<CubeDraw>& cubes, float resScale);
    int sceneW() const { return sceneW_; }
    int sceneH() const { return sceneH_; }
    int drawCalls() const { return drawCalls_; }
    int triangles() const { return triangles_; }

private:
    bool createTargets(int w, int h);
    void destroyTargets();
    bool createCubeMesh();
    void fullscreen();

    Program sky_, cube_, bright_, blur_, post_;
    GLuint cubeVao_ = 0, cubeVbo_ = 0, cubeIbo_ = 0;
    GLuint emptyVao_ = 0;
    GLuint sceneTex_ = 0, sceneFbo_ = 0, sceneDepth_ = 0;
    GLuint bloomTex_[2] = {0, 0}, bloomFbo_[2] = {0, 0};
    int outW_ = 0, outH_ = 0, sceneW_ = 0, sceneH_ = 0, bloomW_ = 0, bloomH_ = 0;
    int cubeIndexCount_ = 0;
    int drawCalls_ = 0, triangles_ = 0;
    bool ready_ = false;
};

}  // namespace bd
