package com.bluedrift.game

import org.json.JSONArray
import org.json.JSONObject
import java.io.File

data class SceneObject(
    var id: Int,
    var name: String,
    var type: String,
    var px: Float, var py: Float, var pz: Float,
    var rx: Float, var ry: Float, var rz: Float,
    var sx: Float, var sy: Float, var sz: Float
)

class SceneManager(private val filesDir: String) {
    val objects = mutableListOf<SceneObject>()
    private val undoStack = ArrayDeque<String>()
    private val redoStack = ArrayDeque<String>()
    private var nextId = 1

    fun load() {
        val f = File(filesDir, "scene.json")
        if (!f.exists()) {
            addObject("Cube", "cube", 0f, 0f, 0f)
            addObject("Camera", "camera", 0f, 2f, 6f)
            return
        }
        val root = JSONObject(f.readText())
        val arr = root.getJSONArray("objects")
        objects.clear()
        for (i in 0 until arr.length()) {
            val o = arr.getJSONObject(i)
            objects.add(
                SceneObject(
                    o.getInt("id"), o.getString("name"), o.getString("type"),
                    o.getDouble("px").toFloat(), o.getDouble("py").toFloat(), o.getDouble("pz").toFloat(),
                    o.getDouble("rx").toFloat(), o.getDouble("ry").toFloat(), o.getDouble("rz").toFloat(),
                    o.getDouble("sx").toFloat(), o.getDouble("sy").toFloat(), o.getDouble("sz").toFloat()
                )
            )
            nextId = maxOf(nextId, o.getInt("id") + 1)
        }
    }

    fun save() {
        val arr = JSONArray()
        for (o in objects) {
            arr.put(JSONObject().apply {
                put("id", o.id); put("name", o.name); put("type", o.type)
                put("px", o.px.toDouble()); put("py", o.py.toDouble()); put("pz", o.pz.toDouble())
                put("rx", o.rx.toDouble()); put("ry", o.ry.toDouble()); put("rz", o.rz.toDouble())
                put("sx", o.sx.toDouble()); put("sy", o.sy.toDouble()); put("sz", o.sz.toDouble())
            })
        }
        File(filesDir, "scene.json").writeText(JSONObject().put("objects", arr).toString(2))
    }

    fun addObject(name: String, type: String, x: Float, y: Float, z: Float): SceneObject {
        pushUndo()
        val o = SceneObject(nextId++, name, type, x, y, z, 0f, 0f, 0f, 1f, 1f, 1f)
        objects.add(o)
        return o
    }

    fun removeObject(id: Int) {
        pushUndo()
        objects.removeAll { it.id == id }
    }

    fun updateTransform(o: SceneObject) {
        pushUndo()
    }

    private fun pushUndo() {
        undoStack.addLast(snapshot())
        if (undoStack.size > 50) undoStack.removeFirst()
        redoStack.clear()
    }

    fun undo(): Boolean {
        val prev = undoStack.removeLastOrNull() ?: return false
        redoStack.addLast(snapshot())
        restore(prev)
        return true
    }

    fun redo(): Boolean {
        val next = redoStack.removeLastOrNull() ?: return false
        undoStack.addLast(snapshot())
        restore(next)
        return true
    }

    private fun snapshot(): String = serialize()

    private fun restore(json: String) {
        val arr = JSONObject(json).getJSONArray("objects")
        objects.clear()
        for (i in 0 until arr.length()) {
            val o = arr.getJSONObject(i)
            objects.add(
                SceneObject(
                    o.getInt("id"), o.getString("name"), o.getString("type"),
                    o.getDouble("px").toFloat(), o.getDouble("py").toFloat(), o.getDouble("pz").toFloat(),
                    o.getDouble("rx").toFloat(), o.getDouble("ry").toFloat(), o.getDouble("rz").toFloat(),
                    o.getDouble("sx").toFloat(), o.getDouble("sy").toFloat(), o.getDouble("sz").toFloat()
                )
            )
        }
    }

    private fun serialize(): String {
        val arr = JSONArray()
        for (o in objects) {
            arr.put(JSONObject().apply {
                put("id", o.id); put("name", o.name); put("type", o.type)
                put("px", o.px.toDouble()); put("py", o.py.toDouble()); put("pz", o.pz.toDouble())
                put("rx", o.rx.toDouble()); put("ry", o.ry.toDouble()); put("rz", o.rz.toDouble())
                put("sx", o.sx.toDouble()); put("sy", o.sy.toDouble()); put("sz", o.sz.toDouble())
            })
        }
        return JSONObject().put("objects", arr).toString()
    }
}
