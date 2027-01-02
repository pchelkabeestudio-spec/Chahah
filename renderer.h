#pragma once
#include <GLES3/gl3.h>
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

    // Для скайбокса — направления камеры (без yaw/pitch)
    Vec3 camRight;
    Vec3 camUp;
    Vec3 camFwd;
};

struct CubeDraw {
    Mat4 model;
};

enum class GizmoMode { NONE, MOVE, ROTATE, SCALE };

struct GizmoState {
    GizmoMode mode = GizmoMode::NONE;
    Vec3 origin;
    Vec3 camPos;
    float scale = 1.0f;
    int activeAxis = -1;
};

class Renderer {
public:
    bool init(int outW, int outH);
    void shutdown();
    bool resize(int outW, int outH);
    void render(const SceneParams& sp, const std::vector<CubeDraw>& cubes, const GizmoState& gz, float resScale);
    int sceneW() const { return sceneW_; }
    int sceneH() const { return sceneH_; }
    int drawCalls() const { return drawCalls_; }
    int triangles() const { return triangles_; }

private:
    bool createTargets(int w, int h);
    void destroyTargets();
    bool createCubeMesh();
    bool createGizmoMesh();
    void drawGizmo(const GizmoState& gz, const SceneParams& sp);

    GLuint skyProg_ = 0, cubeProg_ = 0, gizmoProg_ = 0;
    GLuint cubeVao_ = 0, cubeVbo_ = 0, cubeIbo_ = 0;
    GLuint gizmoVao_ = 0, gizmoVbo_ = 0;
    GLuint emptyVao_ = 0;
    GLuint sceneTex_ = 0, sceneFbo_ = 0, sceneDepth_ = 0;
    int outW_ = 0, outH_ = 0, sceneW_ = 0, sceneH_ = 0, bloomW_ = 0, bloomH_ = 0;
    int cubeIndexCount_ = 0;
    int gizmoMoveStart_ = 0, gizmoMoveCount_ = 0;
    int gizmoRotateStart_ = 0, gizmoRotateCount_ = 0;
    int gizmoScaleStart_ = 0, gizmoScaleCount_ = 0;
    int gizmoTotalCount_ = 0;
    int drawCalls_ = 0, triangles_ = 0;
    bool ready_ = false;
};

}  // namespace bd
