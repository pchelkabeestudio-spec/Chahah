#include "renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "dlog.h"
#include "procgen.h"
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
    generateTextures();
    ShaderSet s = buildShaderSources();
    bool ok = true;
    ok &= buildProgram(terrain_, "terrain", s.terrainVS.c_str(), s.terrainFS.c_str());
    ok &= buildProgram(rock_, "rock", s.rockVS.c_str(), s.rockFS.c_str());
    ok &= buildProgram(surface_, "surface", s.surfaceVS.c_str(), s.surfaceFS.c_str());
    ok &= buildProgram(bright_, "bright", s.fullscreenVS.c_str(), s.brightFS.c_str());
    ok &= buildProgram(blur_, "blur", s.fullscreenVS.c_str(), s.blurFS.c_str());
    ok &= buildProgram(post_, "post", s.fullscreenVS.c_str(), s.postFS.c_str());
    if (!ok) {
        logf("Renderer.init: shader build failed -> safe mode (red screen). Read the log above.");
        return false;
    }
    if (!createTextures()) return false;
    if (!createMeshes()) return false;
    if (!createTargets(outW, outH)) return false;

    glUseProgram(bright_.id);
    u1i(bright_, U_SCENETEX, 0);
    glUseProgram(blur_.id);
    u1i(blur_, U_SCENETEX, 0);
    glUseProgram(post_.id);
    u1i(post_, U_SCENETEX, 0);
    u1i(post_, U_BLOOMTEX, 1);
    glUseProgram(0);
    if (glCheck("Renderer.init end")) logf("warning: GL errors during init (see above)");
    ready_ = true;
    logf("Renderer ready (skybox only): out %dx%d, bloom %dx%d", outW_, outH_, bloomW_, bloomH_);
    return true;
}

bool Renderer::createTextures() {
    // Текстуры воды/террейна больше не нужны, но оставляем пустые 1x1, чтобы не ломать шейдеры постобработки
    glGenTextures(1, &heightTex_);
    glBindTexture(GL_TEXTURE_2D, heightTex_);
    texParams(GL_LINEAR, GL_LINEAR, GL_REPEAT);

    glGenTextures(1, &detailTex_);
    glBindTexture(GL_TEXTURE_2D, detailTex_);
    texParams(GL_LINEAR, GL_LINEAR, GL_REPEAT);

    glGenTextures(1, &causticTex_);
    glBindTexture(GL_TEXTURE_2D, causticTex_);
    texParams(GL_LINEAR, GL_LINEAR, GL_REPEAT);

    glBindTexture(GL_TEXTURE_2D, 0);
    return !glCheck("textures");
}

bool Renderer::createMeshes() {
    glGenVertexArrays(1, &emptyVao_);
    glBindVertexArray(0);
    return !glCheck("meshes");
}

bool Renderer::createTargets(int w, int h) {
    outW_ = std::max(w, 64);
    outH_ = std::max(h, 64);
    bloomW_ = std::max(16, outW_ / 4);
    bloomH_ = std::max(16, outH_ / 4);

    glGenTextures(1, &sceneTex_);
    glGenRenderbuffers(1, &sceneDepth_);
    glGenFramebuffers(1, &sceneFbo_);

    struct Combo { GLenum ifmt, fmt, type, depthFmt; const char* name; };
    const Combo combos[3] = {
        {GL_RGB10_A2, GL_RGBA, GL_UNSIGNED_INT_2_10_10_10_REV, GL_DEPTH_COMPONENT24, "RGB10_A2 + D24"},
        {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_DEPTH_COMPONENT24, "RGBA8 + D24"},
        {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_DEPTH_COMPONENT16, "RGBA8 + D16"}};
    bool ok = false;
    for (int i = 0; i < 3 && !ok; ++i) {
        glBindTexture(GL_TEXTURE_2D, sceneTex_);
        texParams(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(combos[i].ifmt), outW_, outH_, 0, combos[i].fmt, combos[i].type, nullptr);
        glBindRenderbuffer(GL_RENDERBUFFER, sceneDepth_);
        glRenderbufferStorage(GL_RENDERBUFFER, combos[i].depthFmt, outW_, outH_);
        glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo_);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sceneTex_, 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, sceneDepth_);
        GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        if (st == GL_FRAMEBUFFER_COMPLETE) {
            ok = true;
            logf("scene target: %s at %dx%d", combos[i].name, outW_, outH_);
        } else {
            logf("scene target %s incomplete (0x%04X), trying next", combos[i].name, static_cast<unsigned>(st));
            glGetError();
        }
    }
    if (!ok) {
        logf("FATAL: no usable scene framebuffer format");
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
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
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            logf("FATAL: bloom framebuffer %d incomplete", i);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            return false;
        }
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
    terrain_.destroy(); rock_.destroy(); surface_.destroy();
    bright_.destroy(); blur_.destroy(); post_.destroy();
    GLuint tex[3] = {heightTex_, detailTex_, causticTex_};
    glDeleteTextures(3, tex);
    heightTex_ = detailTex_ = causticTex_ = 0;
    if (emptyVao_) glDeleteVertexArrays(1, &emptyVao_);
    emptyVao_ = 0;
    ready_ = false;
}

void Renderer::setSceneUniforms(const Program& p, const SceneParams& sp) {
    if (p.loc[U_VP] >= 0) glUniformMatrix4fv(p.loc[U_VP], 1, GL_FALSE, sp.vp.m);
    u3(p, U_CAMPOS, sp.cam);
    u1(p, U_TIME, sp.time);
    u3(p, U_SUN_AIR, sp.sunAir);
    u3(p, U_SUN_WATER, sp.sunWater);
    u3(p, U_SUN_COL, sp.sunCol);
    u3(p, U_AMB_COL, sp.ambCol);
    u3(p, U_SCATTER, sp.scatter);
    u3(p, U_SIGMA, sp.sigma);
    u3(p, U_SKY_ZEN, sp.skyZen);
    u3(p, U_SKY_HOR, sp.skyHor);
    u4(p, U_CAUSTIC_PARAMS, sp.causticGain, 0.11f, 1.0f, 0.f);
}

void Renderer::fullscreen() {
    glBindVertexArray(emptyVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    ++drawCalls_;
}

void Renderer::render(const SceneParams& sp, float resScale) {
    if (!ready_) return;
    drawCalls_ = 0;
    triangles_ = 0;
    float sc = clampf(resScale, 0.4f, 1.0f);
    sceneW_ = std::min(outW_, std::max(64, static_cast<int>(static_cast<float>(outW_) * sc) & ~1));
    sceneH_ = std::min(outH_, std::max(64, static_cast<int>(static_cast<float>(outH_) * sc) & ~1));
    const float uvx = static_cast<float>(sceneW_) / static_cast<float>(outW_);
    const float uvy = static_cast<float>(sceneH_) / static_cast<float>(outH_);

    // Pass 1: пустое небо (градиент зенит-горизонт)
    glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo_);
    glViewport(0, 0, sceneW_, sceneH_);
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, sceneW_, sceneH_);
    {
        glClearColor(sp.skyZen.x * 0.7f + sp.skyHor.x * 0.3f,
                     sp.skyZen.y * 0.7f + sp.skyHor.y * 0.3f,
                     sp.skyZen.z * 0.7f + sp.skyHor.z * 0.3f,
                     1.f);
    }
    glDepthMask(GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);

    // TODO: здесь будет рендер 3D-объектов сцены (куб, сфера, загруженные модели)

    // Pass 2: bloom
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

    // Pass 3: финальный пост на экран
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, outW_, outH_);
    glUseProgram(post_.id);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, sceneTex_);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, bloomTex_[0]);
    u4(post_, U_TEXEL, 1.f / static_cast<float>(outW_), 1.f / static_cast<float>(outH_), uvx, uvy);
    u4(post_, U_POST, (sc < 0.99f ? sp.sharpen : 0.f), sp.exposure, sp.bloomStrength, sp.camDepth);
    u4(post_, U_RES, static_cast<float>(outW_), static_cast<float>(outH_), sp.time, 0.f);
    fullscreen();

    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
}

}  // namespace bd
