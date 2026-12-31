#include <android/native_window_jni.h>
#include <jni.h>

#include <string>
#include <vector>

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
JNIEXPORT
