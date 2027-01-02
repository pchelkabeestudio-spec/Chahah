package com.bluedrift.game

import android.app.Activity
import android.content.Intent
import android.graphics.Color
import android.os.Bundle
import android.os.Handler
import android.os.HandlerThread
import android.os.Looper
import android.util.Log
import android.view.Choreographer
import android.view.SurfaceHolder
import android.view.SurfaceView
import android.view.View
import android.view.ViewGroup
import android.view.WindowManager
import android.widget.FrameLayout
import android.widget.TextView
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit

class MainActivity : Activity(), SurfaceHolder.Callback {
    private val ui = Handler(Looper.getMainLooper())
    private var renderThread: HandlerThread? = null
    private var renderHandler: Handler? = null
    private var choreographer: Choreographer? = null
    private var looping = false
    @Volatile private var resumed = false
    @Volatile private var surfaceReady = false
    private var nativeOk = false
    private var scene: SceneManager? = null
    private var overlay: EditorOverlay? = null

    private val frameCb = object : Choreographer.FrameCallback {
        override fun doFrame(frameTimeNanos: Long) {
            if (!looping) return
            Native.frame(frameTimeNanos)
            choreographer?.postFrameCallback(this)
        }
    }

    private val poller = object : Runnable {
        override fun run() {
            val sm = scene
            if (sm != null) {
                try {
                    val arr = Native.getScene()
                    sm.updateFromNative(arr)
                } catch (_: Throwable) {}
            }
            if (resumed) ui.postDelayed(this, 150)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)

        try {
            Native.init(filesDir.absolutePath)
            nativeOk = true
        } catch (t: Throwable) {
            val tv = TextView(this)
            tv.setTextColor(Color.WHITE)
            tv.setBackgroundColor(Color.rgb(90, 0, 0))
            tv.textSize = 12f
            tv.text = "Native failed:\n" + Log.getStackTraceString(t)
            setContentView(tv)
            return
        }

        val thread = HandlerThread("EditorRender")
        thread.start()
        renderThread = thread
        val rh = Handler(thread.looper)
        renderHandler = rh
        rh.post { choreographer = Choreographer.getInstance() }

        val sm = SceneManager(filesDir.absolutePath)
        sm.load()
        scene = sm

        fun pushScene() {
            try {
                Native.setScene(sm.toNativeArray())
                val mode = when (sm.tool) {
                    Tool.HAND -> 0
                    Tool.MOVE -> 1
                    Tool.ROTATE -> 2
                    Tool.SCALE -> 3
                }
                Native.setEditorState(sm.selectedId, mode)
            } catch (_: Throwable) {}
        }

        fun pushEditorState() {
            try {
                val mode = when (sm.tool) {
                    Tool.HAND -> 0
                    Tool.MOVE -> 1
                    Tool.ROTATE -> 2
                    Tool.SCALE -> 3
                }
                Native.setEditorState(sm.selectedId, mode)
            } catch (_: Throwable) {}
        }

        pushScene()

        val root = FrameLayout(this)
        val surface = SurfaceView(this)
        surface.holder.addCallback(this)
        root.addView(surface, FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT))

        val cam = CameraTouchView(this, { sm.tool }) {
            sm.clearSelection()
            overlay?.refresh()
            pushEditorState()
        }
        root.addView(cam, FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT))

        val ov = EditorOverlay(this, sm,
            onSceneChanged = { pushScene() },
            onToolChanged = { pushEditorState() }
        )
        overlay = ov
        root.addView(ov, FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT))

        setContentView(root)
    }

    @Deprecated("Deprecated in Java")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        overlay?.onActivityResult(requestCode, resultCode, data)
    }

    private fun hideSystemUi() {
        @Suppress("DEPRECATION")
        window.decorView.systemUiVisibility = (View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
            or View.SYSTEM_UI_FLAG_HIDE_NAVIGATION or View.SYSTEM_UI_FLAG_FULLSCREEN
            or View.SYSTEM_UI_FLAG_LAYOUT_STABLE or View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
            or View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN)
    }

    private fun updateLoop() {
        val want = resumed && surfaceReady
        val c = choreographer ?: return
        if (want && !looping) { looping = true; c.postFrameCallback(frameCb) }
        else if (!want && looping) { looping = false; c.removeFrameCallback(frameCb) }
    }

    override fun onResume() {
        super.onResume()
        if (!nativeOk) return
        hideSystemUi()
        resumed = true
        renderHandler?.post { updateLoop() }
        ui.post(poller)
    }

    override fun onPause() {
        super.onPause()
        if (!nativeOk) return
        resumed = false
        renderHandler?.post { updateLoop() }
    }

    override fun onDestroy() {
        super.onDestroy()
        renderThread?.quitSafely()
    }

    override fun surfaceCreated(holder: SurfaceHolder) { Native.setSurface(holder.surface) }

    override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {
        renderHandler?.post {
            Native.surfaceChanged(width, height)
            surfaceReady = true
            updateLoop()
        }
    }

    override fun surfaceDestroyed(holder: SurfaceHolder) {
        val latch = CountDownLatch(1)
        val rh = renderHandler ?: return
        rh.post {
            surfaceReady = false
            updateLoop()
            Native.surfaceDestroyed()
            latch.countDown()
        }
        latch.await(2, TimeUnit.SECONDS)
    }
}
