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
JNIEXPORT void JNICALL Java_com_bluedrift_game_Native_surfaceChanged(JNIEnv*, jobject, jint w, jint h) {
    bd::engine().surfaceChanged(w, h);
}
JNIEXPORT void JNICALL Java_com_bluedrift_game_Native_surfaceDestroyed(JNIEnv*, jobject) {
    bd::engine().surfaceDestroyed();
}
JNIEXPORT void JNICALL Java_com_bluedrift_game_Native_frame(JNIEnv*, jobject, jlong ns) {
    bd::engine().frame(static_cast<int64_t>(ns));
}
JNIEXPORT void JNICALL Java_com_bluedrift_game_Native_cameraOrbit(JNIEnv*, jobject, jfloat dx, jfloat dy) {
    bd::engine().cameraOrbit(dx, dy);
}
JNIEXPORT void JNICALL Java_com_bluedrift_game_Native_cameraZoom(JNIEnv*, jobject, jfloat s) {
    bd::engine().cameraZoom(s);
}
JNIEXPORT void JNICALL Java_com_bluedrift_game_Native_pick(JNIEnv*, jobject, jfloat x, jfloat y) {
    bd::engine().pick(x, y);
}
JNIEXPORT void JNICALL Java_com_bluedrift_game_Native_focusTarget(JNIEnv*, jobject, jfloat x, jfloat y, jfloat z, jfloat d) {
    bd::engine().focusTarget(x, y, z, d);
}
JNIEXPORT void JNICALL Java_com_bluedrift_game_Native_setScene(JNIEnv* env, jobject, jfloatArray arr) {
    jsize n = env->GetArrayLength(arr);
    std::vector<jfloat> buf(n);
    env->GetFloatArrayRegion(arr, 0, n, buf.data());
    std::vector<bd::SceneObj> objs;
    for (jsize i = 0; i + 10 < n; i += 11) {
        bd::SceneObj o;
        o.id = static_cast<int>(buf[i]);
        o.px = buf[i + 1]; o.py = buf[i + 2]; o.pz = buf[i + 3];
        o.rx = buf[i + 4]; o.ry = buf[i + 5]; o.rz = buf[i + 6];
        o.sx = buf[i + 7]; o.sy = buf[i + 8]; o.sz = buf[i + 9];
        o.visible = buf[i + 10] > 0.5f ? 1 : 0;
        objs.push_back(o);
    }
    bd::engine().setScene(objs);
}
JNIEXPORT void JNICALL Java_com_bluedrift_game_Native_setEditorState(JNIEnv*, jobject, jint selectedId, jint mode) {
    bd::engine().setSelected(selectedId);
    bd::engine().setGizmoMode(mode);
}
JNIEXPORT jboolean JNICALL Java_com_bluedrift_game_Native_touchDown(JNIEnv*, jobject, jfloat nx, jfloat ny) {
    return bd::engine().touchDown(nx, ny) ? JNI_TRUE : JNI_FALSE;
}
JNIEXPORT void JNICALL Java_com_bluedrift_game_Native_touchMove(JNIEnv*, jobject, jfloat nx, jfloat ny) {
    bd::engine().touchMove(nx, ny);
}
JNIEXPORT void JNICALL Java_com_bluedrift_game_Native_touchUp(JNIEnv*, jobject) {
    bd::engine().touchUp();
}
JNIEXPORT jfloatArray JNICALL Java_com_bluedrift_game_Native_getScene(JNIEnv* env, jobject) {
    std::vector<float> arr;
    bd::engine().getSceneArray(arr);
    jfloatArray res = env->NewFloatArray((jsize)arr.size());
    env->SetFloatArrayRegion(res, 0, (jsize)arr.size(), arr.data());
    return res;
}
JNIEXPORT void JNICALL Java_com_bluedrift_game_Native_setOption(JNIEnv*, jobject, jint id, jfloat v) {
    bd::engine().setOption(id, v);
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
