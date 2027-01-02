package com.bluedrift.game

import android.content.Context
import android.net.Uri
import android.provider.OpenableColumns
import org.json.JSONArray
import org.json.JSONObject
import java.io.File

enum class Tool { HAND, MOVE, ROTATE, SCALE }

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

    var selectedId: Int = -1
        private set

    private var _tool: Tool = Tool.HAND
    val tool: Tool get() = _tool

    val assetsDir: File = File(filesDir, "assets").apply { mkdirs() }

    fun selected(): SceneObject? = objects.firstOrNull { it.id == selectedId }
    fun select(id: Int) { selectedId = id }
    fun clearSelection() { selectedId = -1 }
    fun changeTool(t: Tool) { _tool = t }

    fun updateFromNative(arr: FloatArray) {
        val count = arr.size / 11
        if (count == 0) return
        for (i in 0 until count) {
            val base = i * 11
            val id = arr[base].toInt()
            val o = objects.firstOrNull { it.id == id } ?: continue
            o.px = arr[base + 1]
            o.py = arr[base + 2]
            o.pz = arr[base + 3]
            o.rx = arr[base + 4]
            o.ry = arr[base + 5]
            o.rz = arr[base + 6]
            o.sx = arr[base + 7]
            o.sy = arr[base + 8]
            o.sz = arr[base + 9]
        }
    }

    fun load() {
        val f = File(filesDir, "scene.json")
        if (!f.exists()) {
            addObject("Cube", "cube", 0f, 0f, 0f)
            return
        }
        val root = JSONObject(f.readText())
        val arr = root.getJSONArray("objects")
        objects.clear()
        for (i in 0 until arr.length()) {
            val o = arr.getJSONObject(i)
            objects.add(parseObj(o))
            nextId = maxOf(nextId, o.getInt("id") + 1)
        }
    }

    fun save() {
        val arr = JSONArray()
        for (o in objects) arr.put(toJson(o))
        File(filesDir, "scene.json").writeText(JSONObject().put("objects", arr).toString(2))
    }

    fun addObject(name: String, type: String, x: Float, y: Float, z: Float): SceneObject {
        pushUndo()
        val o = SceneObject(nextId++, name, type, x, y, z, 0f, 0f, 0f, 1f, 1f, 1f)
        objects.add(o)
        selectedId = o.id
        return o
    }

    fun removeObject(id: Int) {
        pushUndo()
        objects.removeAll { it.id == id }
        if (selectedId == id) selectedId = -1
    }

    fun updateTransform(o: SceneObject) {
        pushUndo()
    }

    fun toNativeArray(): FloatArray {
        val arr = FloatArray(objects.size * 11)
        var i = 0
        for (o in objects) {
            arr[i++] = o.id.toFloat()
            arr[i++] = o.px; arr[i++] = o.py; arr[i++] = o.pz
            arr[i++] = o.rx; arr[i++] = o.ry; arr[i++] = o.rz
            arr[i++] = o.sx; arr[i++] = o.sy; arr[i++] = o.sz
            arr[i++] = 1f
        }
        return arr
    }

    // ---------- ASSETS ----------

    fun listAssets(): List<File> {
        return assetsDir.listFiles()?.sortedBy { it.name } ?: emptyList()
    }

    fun importAsset(ctx: Context, uri: Uri): File? {
        return try {
            val name = displayName(ctx, uri) ?: "asset_${System.currentTimeMillis()}"
            val dst = File(assetsDir, name)
            ctx.contentResolver.openInputStream(uri)?.use { ins ->
                dst.outputStream().use { outs -> ins.copyTo(outs) }
            }
            dst
        } catch (_: Throwable) {
            null
        }
    }

    fun deleteAsset(f: File) {
        try { f.delete() } catch (_: Throwable) {}
    }

    private fun displayName(ctx: Context, uri: Uri): String? {
        var name: String? = null
        try {
            ctx.contentResolver.query(uri, null, null, null, null)?.use { c ->
                val idx = c.getColumnIndex(OpenableColumns.DISPLAY_NAME)
                if (idx >= 0 && c.moveToFirst()) name = c.getString(idx)
            }
        } catch (_: Throwable) {}
        return name
    }

    // ---------- undo/redo ----------

    private fun pushUndo() {
        undoStack.addLast(serialize())
        if (undoStack.size > 50) undoStack.removeFirst()
        redoStack.clear()
    }

    fun undo(): Boolean {
        val prev = undoStack.removeLastOrNull() ?: return false
        redoStack.addLast(serialize())
        restore(prev)
        return true
    }

    fun redo(): Boolean {
        val next = redoStack.removeLastOrNull() ?: return false
        undoStack.addLast(serialize())
        restore(next)
        return true
    }

    private fun restore(json: String) {
        val arr = JSONObject(json).getJSONArray("objects")
        objects.clear()
        for (i in 0 until arr.length()) objects.add(parseObj(arr.getJSONObject(i)))
    }

    private fun serialize(): String {
        val arr = JSONArray()
        for (o in objects) arr.put(toJson(o))
        return JSONObject().put("objects", arr).toString()
    }

    private fun toJson(o: SceneObject): JSONObject = JSONObject().apply {
        put("id", o.id); put("name", o.name); put("type", o.type)
        put("px", o.px.toDouble()); put("py", o.py.toDouble()); put("pz", o.pz.toDouble())
        put("rx", o.rx.toDouble()); put("ry", o.ry.toDouble()); put("rz", o.rz.toDouble())
        put("sx", o.sx.toDouble()); put("sy", o.sy.toDouble()); put("sz", o.sz.toDouble())
    }

    private fun parseObj(o: JSONObject): SceneObject = SceneObject(
        o.getInt("id"), o.getString("name"), o.getString("type"),
        o.getDouble("px").toFloat(), o.getDouble("py").toFloat(), o.getDouble("pz").toFloat(),
        o.getDouble("rx").toFloat(), o.getDouble("ry").toFloat(), o.getDouble("rz").toFloat(),
        o.getDouble("sx").toFloat(), o.getDouble("sy").toFloat(), o.getDouble("sz").toFloat()
    )
}
