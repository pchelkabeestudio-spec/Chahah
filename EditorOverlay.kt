package com.bluedrift.game

import android.content.Context
import android.graphics.Color
import android.text.InputType
import android.view.Gravity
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
    private val onSceneChanged: () -> Unit
) : FrameLayout(ctx) {

    private val projectList = LinearLayout(ctx).apply { orientation = LinearLayout.VERTICAL }
    private val inspectorBox = LinearLayout(ctx).apply { orientation = LinearLayout.VERTICAL }
    private val toolButtons = mutableMapOf<Tool, Button>()

    private val panelWidth = dp(200)   // ширина PROJECT и INSPECTOR
    private val topBarHeight = dp(56)
    private val toolbarHeight = dp(48)

    init {
        setBackgroundColor(Color.TRANSPARENT)

        // ---- TOP BAR (кнопки сцены) ----
        val topBar = LinearLayout(ctx).apply {
            orientation = LinearLayout.HORIZONTAL
            setBackgroundColor(0xCC101820.toInt())
            setPadding(12, 10, 12, 10)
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
            addView(projectList)
        }
        leftScroll.setOnClickListener {
            scene.clearSelection()
            onSceneChanged()
            refresh()
        }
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

        // ---- TOOLBAR (между PROJECT и INSPECTOR) ----
        val toolbar = LinearLayout(ctx).apply {
            orientation = LinearLayout.HORIZONTAL
            setBackgroundColor(0xCC101820.toInt())
            setPadding(8, 4, 8, 4)
            gravity = Gravity.CENTER
        }
        fun toolBtn(t: Tool, label: String) {
            val b = Button(ctx)
            b.text = label
            b.textSize = 11f
            b.setPadding(12, 6, 12, 6)
            b.setOnClickListener {
                scene.changeTool(t)
                refresh()
            }
            toolButtons[t] = b
            toolbar.addView(b)
        }
        toolBtn(Tool.HAND, "HAND")
        toolBtn(Tool.MOVE, "MOVE")
        toolBtn(Tool.ROTATE, "ROTATE")
        toolBtn(Tool.SCALE, "SCALE")
        addView(toolbar, LayoutParams(LayoutParams.MATCH_PARENT, toolbarHeight, Gravity.TOP).apply {
            topMargin = topBarHeight
            leftMargin = panelWidth
            rightMargin = panelWidth
        })

        refresh()
    }

    private fun dp(v: Int): Int = (v * resources.displayMetrics.density).toInt()

    fun refresh() {
        projectList.removeAllViews()
        val title = TextView(context).apply {
            text = "PROJECT"
            setTextColor(Color.WHITE)
            textSize = 12f
            setPadding(12, 10, 12, 10)
            setBackgroundColor(0xFF1A2630.toInt())
            setOnClickListener {
                scene.clearSelection()
                onSceneChanged()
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
                    onSceneChanged()
                    refresh()
                }
            }
            projectList.addView(tv)
        }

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

        for ((t, b) in toolButtons) {
            b.setBackgroundColor(if (scene.tool == t) 0xFF2E6A3F.toInt() else 0xFF15202A.toInt())
            b.setTextColor(Color.WHITE)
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
}
