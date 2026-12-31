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

    private val gestureDetector = GestureDetector(ctx, object : GestureDetector.SimpleOnGestureListener() {
        override fun onSingleTapConfirmed(e: MotionEvent): Boolean {
            onTap()
            return true
        }
        override fun onDoubleTap(e: MotionEvent): Boolean {
            Native.focusTarget(0f, 0f, 0f, 5f)
            return true
        }
    })

    override fun onTouchEvent(e: MotionEvent): Boolean {
        gestureDetector.onTouchEvent(e)
        when (e.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                lastX = e.x; lastY = e.y
                isSingle = true; isMulti = false
            }
            MotionEvent.ACTION_POINTER_DOWN -> {
                if (e.pointerCount == 2) {
                    lastDist = dist(e)
                    isSingle = false; isMulti = true
                }
            }
            MotionEvent.ACTION_MOVE -> {
                if (e.pointerCount == 1 && isSingle) {
                    val dx = e.x - lastX
                    val dy = e.y - lastY
                    val tool = toolProvider()
                    if (tool == Tool.HAND) {
                        Native.cameraOrbit(-dx * 0.006f, dy * 0.006f)
                    } else {
                        // MOVE / ROTATE / SCALE — тащим гизмо
                        Native.dragGizmo(dx * 0.01f, dy * 0.01f)
                    }
                    lastX = e.x; lastY = e.y
                } else if (e.pointerCount == 2 && isMulti) {
                    val d = dist(e)
                    if (lastDist > 0f) Native.cameraZoom(d / lastDist)
                    lastDist = d
                }
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> {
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
