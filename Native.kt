package com.bluedrift.game

object Native {
    init { System.loadLibrary("bluedrift") }

    external fun init(filesDir: String)
    external fun setSurface(surface: android.view.Surface)
    external fun surfaceChanged(w: Int, h: Int)
    external fun surfaceDestroyed()
    external fun frame(frameTimeNanos: Long)

    external fun cameraOrbit(dx: Float, dy: Float)
    external fun cameraZoom(scale: Float)
    external fun pick(x: Float, y: Float)
    external fun focusTarget(x: Float, y: Float, z: Float, dist: Float)

    external fun setScene(floats: FloatArray)
    external fun setEditorState(selectedId: Int, mode: Int)

    external fun touchDown(nx: Float, ny: Float): Boolean
    external fun touchMove(nx: Float, ny: Float)
    external fun touchUp()
    external fun getScene(): FloatArray

    external fun setOption(id: Int, value: Float)
    external fun getDebugText(): String
    external fun getReport(): String
    external fun logLine(s: String)
}
