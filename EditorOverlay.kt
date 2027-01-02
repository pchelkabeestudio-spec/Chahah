package com.bluedrift.game

import android.app.Activity
import android.content.Context
import android.content.Intent
import android.graphics.Color
import android.net.Uri
import android.text.InputType
import android.view.Gravity
import android.view.MotionEvent
import android.view.View
import android.view.ViewGroup
import android.widget.Button
import android.widget.EditText
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView

class EditorOverlay(
    ctx: Context,
    private val scene: SceneManager,
    private val onSceneChanged: () -> Unit,
    private val onToolChanged: () -> Unit
) : FrameLayout(ctx) {

    private val projectList = LinearLayout(ctx).apply { orientation = LinearLayout.VERTICAL }
    private val inspectorBox = LinearLayout(ctx).apply { orientation = LinearLayout.VERTICAL }
    private val assetsBox = LinearLayout(ctx).apply { orientation = LinearLayout.VERTICAL }
    private val toolButtons = mutableMapOf<Tool, Button>()

    private val panelWidth = dp(180)
    private val topBarHeight = dp(56)
    private val assetsHeight = dp(140)
    private var touchDownX = 0f
    private var touchDownY = 0f

    init {
        setBackgroundColor(Color.TRANSPARENT)

        // ---- TOP BAR ----
        val topBar = LinearLayout(ctx).apply {
            orientation = LinearLayout.HORIZONTAL
            setBackgroundColor(0xCC101820.toInt())
            setPadding(12, 10, 12, 10)
            isClickable = true
            setOnClickListener {
                scene.clearSelection()
                clearFocus()
                onToolChanged()
                refresh()
            }
        }
        fun topBtn(text: String, action: () -> Unit) {
            val b = Button(ctx)
            b.text = text
            b.textSize = 11f
            b.setPadding(16, 8, 16, 8)
            b.setOnClickListener { action(); refresh() }
            topBar.addView(b)
        }
        topBtn("+ CUBE") {
            val x = scene.objects.size * 1.5f
            scene.addObject("Cube", "cube", x, 0f, 0f)
            onSceneChanged()
        }
        topBtn("UNDO") { scene.undo(); onSceneChanged() }
        topBtn("REDO") { scene.redo(); onSceneChanged() }
        topBtn("SAVE") { scene.save() }
        addView(topBar, LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT, Gravity.TOP))

        // ---- LEFT: PROJECT ----
        val leftScroll = ScrollView(ctx).apply {
            setBackgroundColor(0xAA0A0F14.toInt())
            isClickable = true
            isFocusable = true
            addView(projectList)
            setOnTouchListener { v, e ->
                when (e.actionMasked) {
                    MotionEvent.ACTION_DOWN -> { touchDownX = e.x; touchDownY = e.y }
                    MotionEvent.ACTION_UP -> {
                        if (Math.abs(e.x - touchDownX) < 20 && Math.abs(e.y - touchDownY) < 20) {
                            scene.clearSelection()
                            clearFocus()
                            onToolChanged()
                            refresh()
                        }
                    }
                }
                false
            }
        }
        projectList.isClickable = false
        projectList.isFocusable = false
        addView(leftScroll, LayoutParams(panelWidth, LayoutParams.MATCH_PARENT, Gravity.START or Gravity.TOP).apply {
            topMargin = topBarHeight
        })

        // ---- RIGHT: INSPECTOR ----
        val rightScroll = ScrollView(ctx).apply {
            setBackgroundColor(0xAA0A0F14.toInt())
            addView(inspectorBox)
        }
        addView(rightScroll, LayoutParams(panelWidth, LayoutParams.MATCH_PARENT, Gravity.END or Gravity.TOP).apply {
            topMargin = topBarHeight
        })

        // ---- TOOLBAR ----
        val toolbar = LinearLayout(ctx).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(0, 0, 0, 0)
            gravity = Gravity.START
        }
        fun toolBtn(t: Tool, label: String) {
            val b = Button(ctx)
            b.text = label
            b.textSize = 11f
            b.setPadding(14, 8, 14, 8)
            b.setBackgroundColor(0xFF000000.toInt())
            b.setTextColor(Color.WHITE)
            b.setOnClickListener {
                scene.changeTool(t)
                onToolChanged()
                refresh()
            }
            toolButtons[t] = b
            toolbar.addView(b)
        }
        toolBtn(Tool.HAND, "HAND")
        toolBtn(Tool.MOVE, "MOVE")
        toolBtn(Tool.ROTATE, "ROTATE")
        toolBtn(Tool.SCALE, "SCALE")
        addView(toolbar, LayoutParams(LayoutParams.WRAP_CONTENT, LayoutParams.WRAP_CONTENT, Gravity.TOP or Gravity.START).apply {
            topMargin = topBarHeight
            leftMargin = panelWidth
        })

        // ---- BOTTOM: ASSETS ----
        val assetsScroll = ScrollView(ctx).apply {
            setBackgroundColor(0xAA0A0F14.toInt())
            addView(assetsBox)
        }
        addView(assetsScroll, LayoutParams(LayoutParams.MATCH_PARENT, assetsHeight, Gravity.BOTTOM).apply {
            leftMargin = panelWidth
            rightMargin = panelWidth
        })

        refresh()
    }

    private fun dp(v: Int): Int = (v * resources.displayMetrics.density).toInt()

    fun refresh() {
        clearFocus()
        // PROJECT
        projectList.removeAllViews()
        val title = TextView(context).apply {
            text = "PROJECT"
            setTextColor(Color.WHITE)
            textSize = 12f
            setPadding(12, 10, 12, 10)
            setBackgroundColor(0xFF1A2630.toInt())
            setOnClickListener {
                scene.clearSelection()
                onToolChanged()
                refresh()
            }
        }
        projectList.addView(title)

        for (o in scene.objects) {
            val tv = TextView(context).apply {
                text = "  " + o.name + " #" + o.id
                setTextColor(if (scene.selectedId == o.id) Color.YELLOW else Color.WHITE)
                textSize = 12f
                setPadding(12, 14, 12, 14)
                setBackgroundColor(if (scene.selectedId == o.id) 0xFF203040.toInt() else Color.TRANSPARENT)
                setOnClickListener {
                    scene.select(o.id)
                    onToolChanged()
                    refresh()
                }
            }
            projectList.addView(tv)
        }

        // INSPECTOR
        inspectorBox.removeAllViews()
        val ititle = TextView(context).apply {
            text = "INSPECTOR"
            setTextColor(Color.WHITE)
            textSize = 12f
            setPadding(12, 10, 12, 10)
            setBackgroundColor(0xFF1A2630.toInt())
        }
        inspectorBox.addView(ititle)

        val sel = scene.selected()
        if (sel == null) {
            val tv = TextView(context).apply {
                text = "Ничего не выбрано.\nНажми на объект."
                setTextColor(Color.LTGRAY)
                setPadding(12, 12, 12, 12)
            }
            inspectorBox.addView(tv)
        } else {
            val focusBtn = Button(context).apply {
                text = "FOCUS (F)"
                setOnClickListener { Native.focusTarget(sel.px, sel.py, sel.pz, 4f) }
            }
            inspectorBox.addView(focusBtn)

            addField("X", sel.px) { sel.px = it; scene.updateTransform(sel); onSceneChanged() }
            addField("Y", sel.py) { sel.py = it; scene.updateTransform(sel); onSceneChanged() }
            addField("Z", sel.pz) { sel.pz = it; scene.updateTransform(sel); onSceneChanged() }
            addField("Rot X", sel.rx) { sel.rx = it; scene.updateTransform(sel); onSceneChanged() }
            addField("Rot Y", sel.ry) { sel.ry = it; scene.updateTransform(sel); onSceneChanged() }
            addField("Rot Z", sel.rz) { sel.rz = it; scene.updateTransform(sel); onSceneChanged() }
            addField("Scale X", sel.sx) { sel.sx = it; scene.updateTransform(sel); onSceneChanged() }
            addField("Scale Y", sel.sy) { sel.sy = it; scene.updateTransform(sel); onSceneChanged() }
            addField("Scale Z", sel.sz) { sel.sz = it; scene.updateTransform(sel); onSceneChanged() }

            val del = Button(context).apply {
                text = "УДАЛИТЬ"
                setOnClickListener {
                    scene.removeObject(sel.id)
                    onSceneChanged()
                    refresh()
                }
            }
            inspectorBox.addView(del)
        }

        // ASSETS
        assetsBox.removeAllViews()
        val atitle = LinearLayout(context).apply {
            orientation = LinearLayout.HORIZONTAL
            setBackgroundColor(0xFF1A2630.toInt())
            setPadding(8, 4, 8, 4)
        }
        val atv = TextView(context).apply {
            text = "ASSETS"
            setTextColor(Color.WHITE)
            textSize = 12f
            layoutParams = LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f)
        }
        val addBtn = Button(context).apply {
            text = "+ ФАЙЛ"
            textSize = 10f
            setPadding(10, 4, 10, 4)
            setOnClickListener { pickAsset() }
        }
        atitle.addView(atv)
        atitle.addView(addBtn)
        assetsBox.addView(atitle)

        val files = scene.listAssets()
        if (files.isEmpty()) {
            val tv = TextView(context).apply {
                text = "Папка assets пуста.\nНажми «+ ФАЙЛ», чтобы добавить."
                setTextColor(Color.LTGRAY)
                setTextSize(11f)
                setPadding(12, 8, 12, 8)
            }
            assetsBox.addView(tv)
        } else {
            for (f in files) {
                val row = LinearLayout(context).apply {
                    orientation = LinearLayout.HORIZONTAL
                    setPadding(8, 6, 8, 6)
                }
                val nameTv = TextView(context).apply {
                    text = f.name
                    setTextColor(Color.WHITE)
                    textSize = 11f
                    layoutParams = LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f)
                }
                val delBtn = Button(context).apply {
                    text = "X"
                    textSize = 10f
                    setPadding(8, 2, 8, 2)
                    setOnClickListener {
                        scene.deleteAsset(f)
                        refresh()
                    }
                }
                row.addView(nameTv)
                row.addView(delBtn)
                assetsBox.addView(row)
            }
        }

        for ((t, b) in toolButtons) {
            b.setBackgroundColor(if (scene.tool == t) 0xFF2E6A3F.toInt() else 0xFF000000.toInt())
            b.setTextColor(Color.WHITE)
        }
    }

    private fun pickAsset() {
        val act = context as? Activity ?: return
        val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            type = "*/*"
        }
        act.startActivityForResult(intent, REQ_ASSET)
    }

    fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        if (requestCode == REQ_ASSET && resultCode == Activity.RESULT_OK) {
            val uri: Uri = data?.data ?: return
            scene.importAsset(context, uri)
            refresh()
        }
    }

    private fun addField(label: String, value: Float, onChange: (Float) -> Unit) {
        val row = LinearLayout(context).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(8, 6, 8, 6)
        }
        val l = TextView(context).apply {
            text = label
            setTextColor(Color.WHITE)
            textSize = 11f
            layoutParams = LinearLayout.LayoutParams(dp(60), ViewGroup.LayoutParams.WRAP_CONTENT)
        }
        val e = EditText(context).apply {
            setText(value.toString())
            setTextColor(Color.WHITE)
            textSize = 11f
            inputType = InputType.TYPE_CLASS_NUMBER or InputType.TYPE_NUMBER_FLAG_DECIMAL or InputType.TYPE_NUMBER_FLAG_SIGNED
            setBackgroundColor(0xFF15202A.toInt())
            layoutParams = LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f)
        }
        e.setOnFocusChangeListener { _, hasFocus ->
            if (!hasFocus) {
                val f = e.text.toString().toFloatOrNull()
                if (f != null) onChange(f)
            }
        }
        row.addView(l)
        row.addView(e)
        inspectorBox.addView(row)
    }

    companion object {
        const val REQ_ASSET = 1001
    }
}
