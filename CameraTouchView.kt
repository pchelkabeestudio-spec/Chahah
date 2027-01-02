package com.bluedrift.game

import android.content.Context
import android.view.GestureDetector
import android.view.MotionEvent
import android.view.View

class CameraTouchView(
    ctx: Context,
    private val toolProvider: () -> Tool,
    private val onTap: () -> Unit
) : View(ctx) {
    private var lastX = 0f
    private var lastY = 0f
    private var lastDist = 0f
    private var isSingle = false
    private var isMulti = false
    private var moved = false
    private var hitGizmo = false

    private val gestureDetector = GestureDetector(ctx, object : GestureDetector.SimpleOnGestureListener() {
        override fun onSingleTapConfirmed(e: MotionEvent): Boolean {
            if (!moved) onTap()
            return true
        }
        override fun onDoubleTap(e: MotionEvent): Boolean {
            Native.focusTarget(0f, 0f, 0f, 5f)
            return true
        }
    })

    private fun nx(x: Float): Float = if (width > 0) x / width * 2f - 1f else 0f
    private fun ny(y: Float): Float = if (height > 0) 1f - y / height * 2f else 0f

    override fun onTouchEvent(e: MotionEvent): Boolean {
        gestureDetector.onTouchEvent(e)
        when (e.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                lastX = e.x; lastY = e.y
                moved = false
                isSingle = true; isMulti = false
                hitGizmo = if (toolProvider() != Tool.HAND)
                    Native.touchDown(nx(e.x), ny(e.y))
                else false
            }
            MotionEvent.ACTION_POINTER_DOWN -> {
                if (e.pointerCount == 2) {
                    lastDist = dist(e)
                    isSingle = false; isMulti = true
                    hitGizmo = false
                    Native.touchUp()
                }
            }
            MotionEvent.ACTION_MOVE -> {
                if (e.pointerCount == 1 && isSingle) {
                    val dx = e.x - lastX
                    val dy = e.y - lastY
                    if (Math.abs(dx) > 3 || Math.abs(dy) > 3) moved = true
                    if (hitGizmo) {
                        Native.touchMove(nx(e.x), ny(e.y))
                    } else {
                        Native.cameraOrbit(-dx * 0.006f, dy * 0.006f)
                    }
                    lastX = e.x; lastY = e.y
                } else if (e.pointerCount == 2 && isMulti) {
                    val d = dist(e)
                    if (lastDist > 0f) Native.cameraZoom(d / lastDist)
                    lastDist = d
                }
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> {
                if (hitGizmo) Native.touchUp()
                hitGizmo = false
                isSingle = false; isMulti = false
            }
            MotionEvent.ACTION_POINTER_UP -> {
                if (e.pointerCount - 1 == 1) {
                    isMulti = false; isSingle = true
                    val idx = if (e.actionIndex == 0) 1 else 0
                    lastX = e.getX(idx); lastY = e.getY(idx)
                }
            }
        }
        return true
    }

    private fun dist(e: MotionEvent): Float {
        val dx = e.getX(0) - e.getX(1)
        val dy = e.getY(0) - e.getY(1)
        return Math.sqrt((dx * dx + dy * dy).toDouble()).toFloat()
    }
}
