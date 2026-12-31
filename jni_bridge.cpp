#include <android/native_window_jni.h>
#include <jni.h>

#include <string>

#include "dlog.h"
#include "engine.h"

namespace {
std::string toStd(JNIEnv* env, jstring s) {
    if (!s) return std::string();
    const char* c = env->GetStringUTFChars(s, nullptr);
    std::string out = c ? c : "";
    if (c) env->ReleaseStringUTFChars(s, c);
    return out;
}
}  // namespace

extern "C" {

JNIEXPORT void JNICALL Java_com_bluedrift_game_Native_init(JNIEnv* env, jobject, jstring dir) {
    bd::engine().init(toStd(env, dir));
}

JNIEXPORT void JNICALL Java_com_bluedrift_game_Native_setSurface(JNIEnv* env, jobject, jobject surface) {
    ANativeWindow* w = ANativeWindow_fromSurface(env, surface);
    bd::engine().setWindow(w);
}

JNIEXPORT void JNICALL Java_com_bluedrift_game_Native_surfaceChanged(JNIEnv*, jobject, jint w, jint h) {
    bd::engine().surfaceChanged(w, h);
}

JNIEXPORT void JNICALL Java_com_bluedrift_game_Native_surfaceDestroyed(JNIEnv*, jobject) {
    bd::engine().surfaceDestroyed();
}

JNIEXPORT void JNICALL Java_com_bluedrift_game_Native_frame(JNIEnv*, jobject, jlong frameTimeNanos) {
    bd::engine().frame(static_cast<int64_t>(frameTimeNanos));
}

JNIEXPORT void JNICALL Java_com_bluedrift_game_Native_cameraOrbit(JNIEnv*, jobject, jfloat dx, jfloat dy) {
    bd::engine().cameraOrbit(dx, dy);
}

JNIEXPORT void JNICALL Java_com_bluedrift_game_Native_cameraZoom(JNIEnv*, jobject, jfloat scale) {
    bd::engine().cameraZoom(scale);
}

JNIEXPORT void JNICALL Java_com_bluedrift_game_Native_pick(JNIEnv*, jobject, jfloat x, jfloat y) {
    bd::engine().pick(x, y);
}

JNIEXPORT void JNICALL Java_com_bluedrift_game_Native_focusTarget(JNIEnv*, jobject, jfloat x, jfloat y, jfloat z, jfloat dist) {
    bd::engine().focusTarget(x, y, z, dist);
}

JNIEXPORT void JNICALL Java_com_bluedrift_game_Native_setOption(JNIEnv*, jobject, jint id, jfloat value) {
    bd::engine().setOption(id, value);
}

JNIEXPORT jstring JNICALL Java_com_bluedrift_game_Native_getDebugText(JNIEnv* env, jobject) {
    return env->NewStringUTF(bd::engine().debugText().c_str());
}

JNIEXPORT jstring JNICALL Java_com_bluedrift_game_Native_getReport(JNIEnv* env, jobject) {
    return env->NewStringUTF(bd::logAll().c_str());
}

JNIEXPORT void JNICALL Java_com_bluedrift_game_Native_logLine(JNIEnv* env, jobject, jstring s) {
    bd::logLine(toStd(env, s));
}

}  // extern "C"
