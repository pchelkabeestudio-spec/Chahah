#include "renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "dlog.h"
#include "shaders.h"

namespace bd {
namespace {

inline void u1(const Program& p, UniformId id, float v) { if (p.loc[id] >= 0) glUniform1f(p.loc[id], v); }
inline void u2(const Program& p, UniformId id, float a, float b) { if (p.loc[id] >= 0) glUniform2f(p.loc[id], a, b); }
inline void u3(const Program& p, UniformId id, const Vec3& v) { if (p.loc[id] >= 0) glUniform3f(p.loc[id], v.x, v.y, v.z); }
inline void u4(const Program& p, UniformId id, float a, float b, float c, float d) { if (p.loc[id] >= 0) glUniform4f(p.loc[id], a, b, c, d); }
inline void u1i(const Program& p, UniformId id, int v) { if (p.loc[id] >= 0) glUniform1i(p.loc[id], v); }

void texParams(GLenum minF, GLenum magF, GLenum wrap) {
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, static_cast<GLint>(minF));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, static_cast<GLint>(magF));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, static_cast<GLint>(wrap));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, static_cast<GLint>(wrap));
}

}  // namespace

bool Renderer::init(int outW, int outH) {
    ready_ = false;
    ShaderSet s = buildShaderSources();
    bool ok = true;
    ok &= buildProgram(sky_, "sky", s.skyVS.c_str(), s.skyFS.c_str());
    ok &= buildProgram(cube_, "cube", s.cubeVS.c_str(), s.cubeFS.c_str());
    ok &= buildProgram(bright_, "bright", s.fullscreenVS.c_str(), s.brightFS.c_str());
    ok &= buildProgram(blur_, "blur", s.fullscreenVS.c_str(), s.blurFS.c_str());
    ok &= buildProgram(post_, "post", s.fullscreenVS.c_str(), s.postFS.c_str());
    if (!ok) {
        logf("Renderer.init: shader build failed -> safe mode");
        return false;
    }
    if (!createCubeMesh()) return false;
    if (!createTargets(outW, outH)) return false;

    glUseProgram(bright_.id);
    u1i(bright_, U_SCENETEX, 0);
    glUseProgram(blur_.id);
    u1i(blur_, U_SCENETEX, 0);
    glUseProgram(post_.id);
    u1i(post_, U_SCENETEX, 0);
    u1i(post_, U_BLOOMTEX, 1);
    glUseProgram(0);

    glGenVertexArrays(1, &emptyVao_);
    ready_ = true;
    logf("Renderer ready: sky + cube, out %dx%d", outW_, outH_);
    return true;
}

bool Renderer::createCubeMesh() {
    const float v[] = {
        // +X
         0.5f,-0.5f,-0.5f,  1,0,0,   0.5f, 0.5f,-0.5f,  1,0,0,   0.5f, 0.5f, 0.5f,  1,0,0,   0.5f,-0.5f, 0.5f,  1,0,0,
        // -X
        -0.5f,-0.5f, 0.5f, -1,0,0,  -0.5f, 0.5f, 0.5f, -1,0,0,  -0.5f, 0.5f,-0.5f, -1,0,0,  -0.5f,-0.5f,-0.5f, -1,0,0,
        // +Y
        -0.5f, 0.5f,-0.5f,  0,1,0,  -0.5f, 0.5f, 0.5f,  0,1,0,   0.5f, 0.5f, 0.5f,  0,1,0,   0.5f, 0.5f,-0.5f,  0,1,0,
        // -Y
        -0.5f,-0.5f, 0.5f,  0,-1,0, -0.5f,-0.5f,-0.5f,  0,-1,0,  0.5f,-0.5f,-0.5f,  0,-1,0,  0.5f,-0.5f, 0.5f,  0,-1,0,
        // +Z
        -0.5f,-0.5f, 0.5f,  0,0,1,   0.5f,-0.5f, 0.5f,  0,0,1,   0.5f, 0.5f, 0.5f,  0,0,1,  -0.5f, 0.5f, 0.5f,  0,0,1,
        // -Z
         0.5f,-0.5f,-0.5f,  0,0,-1, -0.5f,-0.5f,-0.5f,  0,0,-1, -0.5f, 0.5f,-0.5f,  0,0,-1,  0.5f, 0.5f,-0.5f,  0,0,-1
    };
    const uint16_t idx[] = {
        0,1,2, 0,2,3,  4,5,6, 4,6,7,  8,9,10, 8,10,11,
        12,13,14, 12,14,15,  16,17,18, 16,18,19,  20,21,22, 20,22,23
    };
    cubeIndexCount_ = sizeof(idx) / sizeof(idx[0]);
    glGenVertexArrays(1, &cubeVao_);
    glBindVertexArray(cubeVao_);
    glGenBuffers(1, &cubeVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, cubeVbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(v), v, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), reinterpret_cast<const void*>(3 * sizeof(float)));
    glGenBuffers(1, &cubeIbo_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, cubeIbo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(idx), idx, GL_STATIC_DRAW);
    glBindVertexArray(0);
    return !glCheck("cube mesh");
}

bool Renderer::createTargets(int w, int h) {
    outW_ = std::max(w, 64);
    outH_ = std::max(h, 64);
    bloomW_ = std::max(16, outW_ / 4);
    bloomH_ = std::max(16, outH_ / 4);

    glGenTextures(1, &sceneTex_);
    glGenRenderbuffers(1, &sceneDepth_);
    glGenFramebuffers(1, &sceneFbo_);

    glBindTexture(GL_TEXTURE_2D, sceneTex_);
    texParams(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, outW_, outH_, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glBindRenderbuffer(GL_RENDERBUFFER, sceneDepth_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, outW_, outH_);
    glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sceneTex_, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, sceneDepth_);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        logf("FATAL: scene FBO incomplete");
        return false;
    }

    glGenTextures(2, bloomTex_);
    glGenFramebuffers(2, bloomFbo_);
    for (int i = 0; i < 2; ++i) {
        glBindTexture(GL_TEXTURE_2D, bloomTex_[i]);
        texParams(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, bloomW_, bloomH_, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo_[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, bloomTex_[i], 0);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
    return !glCheck("targets");
}

void Renderer::destroyTargets() {
    if (sceneFbo_) glDeleteFramebuffers(1, &sceneFbo_);
    if (sceneTex_) glDeleteTextures(1, &sceneTex_);
    if (sceneDepth_) glDeleteRenderbuffers(1, &sceneDepth_);
    if (bloomFbo_[0]) glDeleteFramebuffers(2, bloomFbo_);
    if (bloomTex_[0]) glDeleteTextures(2, bloomTex_);
    sceneFbo_ = sceneTex_ = sceneDepth_ = 0;
    bloomFbo_[0] = bloomFbo_[1] = 0;
    bloomTex_[0] = bloomTex_[1] = 0;
}

bool Renderer::resize(int outW, int outH) {
    if (!ready_) return false;
    if (outW == outW_ && outH == outH_) return true;
    destroyTargets();
    bool ok = createTargets(outW, outH);
    if (!ok) ready_ = false;
    return ok;
}

void Renderer::shutdown() {
    destroyTargets();
    sky_.destroy(); cube_.destroy();
    bright_.destroy(); blur_.destroy(); post_.destroy();
    if (cubeVbo_) glDeleteBuffers(1, &cubeVbo_);
    if (cubeIbo_) glDeleteBuffers(1, &cubeIbo_);
    if (cubeVao_) glDeleteVertexArrays(1, &cubeVao_);
    if (emptyVao_) glDeleteVertexArrays(1, &emptyVao_);
    cubeVbo_ = cubeIbo_ = cubeVao_ = emptyVao_ = 0;
    ready_ = false;
}

void Renderer::fullscreen() {
    glBindVertexArray(emptyVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    ++drawCalls_;
}

void Renderer::render(const SceneParams& sp, const std::vector<CubeDraw>& cubes, float resScale) {
    if (!ready_) return;
    drawCalls_ = 0;
    triangles_ = 0;
    float sc = clampf(resScale, 0.4f, 1.0f);
    sceneW_ = std::min(outW_, std::max(64, static_cast<int>(static_cast<float>(outW_) * sc) & ~1));
    sceneH_ = std::min(outH_, std::max(64, static_cast<int>(static_cast<float>(outH_) * sc) & ~1));
    const float uvx = static_cast<float>(sceneW_) / static_cast<float>(outW_);
    const float uvy = static_cast<float>(sceneH_) / static_cast<float>(outH_);

    glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo_);
    glViewport(0, 0, sceneW_, sceneH_);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glClearColor(sp.skyHor.x, sp.skyHor.y, sp.skyHor.z, 1.f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // --- SKY ---
    glDisable(GL_DEPTH_TEST);
    glUseProgram(sky_.id);
    u3(sky_, U_SKY_ZEN, sp.skyZen);
    u3(sky_, U_SKY_HOR, sp.skyHor);
    u3(sky_, U_SUN_AIR, sp.sunAir);
    u3(sky_, U_SUN_COL, sp.sunCol);
    u1(sky_, U_TIME, sp.time);
    fullscreen();

    // --- CUBES ---
    glEnable(GL_DEPTH_TEST);
    glUseProgram(cube_.id);
    glUniformMatrix4fv(cube_.loc[U_VP], 1, GL_FALSE, sp.vp.m);
    u3(cube_, U_CAMPOS, sp.cam);
    u3(cube_, U_SUN_AIR, sp.sunAir);
    u3(cube_, U_SUN_COL, sp.sunCol);
    u3(cube_, U_AMB_COL, sp.ambCol);
    glBindVertexArray(cubeVao_);
    for (const auto& c : cubes) {
        glUniformMatrix4fv(cube_.loc[U_MODEL], 1, GL_FALSE, c.model.m);
        glDrawElements(GL_TRIANGLES, cubeIndexCount_, GL_UNSIGNED_SHORT, nullptr);
        ++drawCalls_;
        triangles_ += cubeIndexCount_ / 3;
    }

    // --- POST ---
    glDisable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo_[0]);
    glViewport(0, 0, bloomW_, bloomH_);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, sceneTex_);
    glUseProgram(bright_.id);
    u4(bright_, U_TEXEL, 1.f / static_cast<float>(outW_), 1.f / static_cast<float>(outH_), uvx, uvy);
    fullscreen();

    glUseProgram(blur_.id);
    glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo_[1]);
    glBindTexture(GL_TEXTURE_2D, bloomTex_[0]);
    u2(blur_, U_BLURDIR, 1.f / static_cast<float>(bloomW_), 0.f);
    fullscreen();
    glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo_[0]);
    glBindTexture(GL_TEXTURE_2D, bloomTex_[1]);
    u2(blur_, U_BLURDIR, 0.f, 1.f / static_cast<float>(bloomH_));
    fullscreen();

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, outW_, outH_);
    glUseProgram(post_.id);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, sceneTex_);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, bloomTex_[0]);
    u4(post_, U_TEXEL, 1.f / static_cast<float>(outW_), 1.f / static_cast<float>(outH_), uvx, uvy);
    u4(post_, U_POST, 0.f, sp.exposure, 0.0f, 0.f);
    u4(post_, U_RES, static_cast<float>(outW_), static_cast<float>(outH_), sp.time, 0.f);
    fullscreen();

    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
}

}  // namespace bd
