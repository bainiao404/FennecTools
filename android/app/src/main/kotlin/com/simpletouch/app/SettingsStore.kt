package com.simpletouch.app

import android.content.Context
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import com.simpletouch.feature.hotkeys.CustomHotkey
import com.simpletouch.feature.hotkeys.MAX_CUSTOM_HOTKEYS
import com.simpletouch.feature.hotkeys.MAX_HOTKEY_STEPS
import com.simpletouch.protocol.HotkeyStep
import com.simpletouch.feature.touchpad.TouchpadConfig
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.util.concurrent.Executors

/**
 * M2 设置持久化（执行文档 §5：JSON 持久化，双端各自一份）。
 * 存 filesDir/settings.json；写盘走单线程执行器，主线程只改内存态。
 * 0.7.0 起增 [customHotkeys]（自定义快捷键：id/label/steps[mods+vk]），CRUD 即时生效异步落盘。
 */
class SettingsStore(context: Context) {

    var config by mutableStateOf(TouchpadConfig())
        private set

    var customHotkeys by mutableStateOf<List<CustomHotkey>>(emptyList())
        private set

    private val file = File(context.filesDir, "settings.json")
    private val executor = Executors.newSingleThreadExecutor { r -> Thread(r, "settings-writer") }

    init {
        runCatching {
            if (file.exists()) {
                val json = JSONObject(file.readText())
                config = TouchpadConfig(
                    sensitivity = json.optDouble(KEY_SENSITIVITY, TouchpadConfig().sensitivity.toDouble())
                        .toFloat().coerceIn(MIN_SENSITIVITY, MAX_SENSITIVITY),
                    naturalScroll = json.optBoolean(KEY_NATURAL_SCROLL, false),
                    scrollThreshold = json.optDouble(KEY_SCROLL_THRESHOLD, TouchpadConfig().scrollThreshold.toDouble())
                        .toFloat().coerceIn(MIN_THRESHOLD, MAX_THRESHOLD),
                )
                customHotkeys = parseCustomHotkeys(json.optJSONArray(KEY_CUSTOM_HOTKEYS))
            }
        }.onFailure {
            // 坏文件不阻塞启动，保留默认值；下次保存时覆盖
            android.util.Log.w("SettingsStore", "settings.json 读取失败，使用默认值", it)
        }
    }

    /** 更新触摸板设置：立即生效（Compose 状态），异步落盘（含 customHotkeys 全量）。 */
    fun update(
        sensitivity: Float = config.sensitivity,
        naturalScroll: Boolean = config.naturalScroll,
        scrollThreshold: Float = config.scrollThreshold,
    ) {
        config = TouchpadConfig(
            sensitivity = sensitivity.coerceIn(MIN_SENSITIVITY, MAX_SENSITIVITY),
            naturalScroll = naturalScroll,
            scrollThreshold = scrollThreshold.coerceIn(MIN_THRESHOLD, MAX_THRESHOLD),
        )
        persist()
    }

    /** 新增或更新自定义快捷键（按 id 匹配）；到上限时替换仍允许、新增忽略。 */
    fun upsertCustomHotkey(entry: CustomHotkey) {
        val current = customHotkeys
        val next = if (current.any { it.id == entry.id }) {
            current.map { if (it.id == entry.id) entry else it }
        } else {
            if (current.size >= MAX_CUSTOM_HOTKEYS) return
            current + entry
        }
        customHotkeys = next
        persist()
    }

    fun deleteCustomHotkey(id: Long) {
        customHotkeys = customHotkeys.filterNot { it.id == id }
        persist()
    }

    private fun persist() {
        val snapshot = config
        val hotkeys = customHotkeys
        executor.execute {
            runCatching {
                file.writeText(
                    JSONObject().apply {
                        put(KEY_SENSITIVITY, snapshot.sensitivity.toDouble())
                        put(KEY_NATURAL_SCROLL, snapshot.naturalScroll)
                        put(KEY_SCROLL_THRESHOLD, snapshot.scrollThreshold.toDouble())
                        put(
                            KEY_CUSTOM_HOTKEYS,
                            JSONArray().apply {
                                hotkeys.forEach { h ->
                                    put(
                                        JSONObject().apply {
                                            put("id", h.id)
                                            put("label", h.label)
                                            put(
                                                "steps",
                                                JSONArray().apply {
                                                    h.steps.forEach { s ->
                                                        put(
                                                            JSONObject().apply {
                                                                put("mods", s.mods)
                                                                put("vk", s.vk)
                                                            }
                                                        )
                                                    }
                                                }
                                            )
                                        }
                                    )
                                }
                            }
                        )
                    }.toString()
                )
            }
        }
    }

    /** 解析 customHotkeys 数组；畸形条目（步数/vk 越界、空标签）跳过，总量截到上限。 */
    private fun parseCustomHotkeys(array: JSONArray?): List<CustomHotkey> {
        if (array == null) return emptyList()
        val parsed = mutableListOf<CustomHotkey>()
        for (i in 0 until array.length()) {
            val obj = array.optJSONObject(i) ?: continue
            val id = obj.optLong("id", 0L)
            val label = obj.optString("label", "").trim()
            val stepsJson = obj.optJSONArray("steps") ?: continue
            val steps = (0 until stepsJson.length()).mapNotNull { j ->
                val s = stepsJson.optJSONObject(j) ?: return@mapNotNull null
                val mods = s.optInt("mods", -1)
                val vk = s.optInt("vk", -1)
                if (mods in 0..0x0F && vk in 1..0xFF) HotkeyStep(mods, vk) else null
            }
            if (id != 0L && label.isNotEmpty() && steps.isNotEmpty() && steps.size <= MAX_HOTKEY_STEPS) {
                parsed.add(CustomHotkey(id, label, steps))
            }
            if (parsed.size >= MAX_CUSTOM_HOTKEYS) break
        }
        return parsed
    }

    private companion object {
        const val KEY_SENSITIVITY = "sensitivity"
        const val KEY_NATURAL_SCROLL = "naturalScroll"
        const val KEY_SCROLL_THRESHOLD = "scrollThreshold"
        const val KEY_CUSTOM_HOTKEYS = "customHotkeys"
        const val MIN_SENSITIVITY = 0.5f
        const val MAX_SENSITIVITY = 3f
        const val MIN_THRESHOLD = 8f
        const val MAX_THRESHOLD = 64f
    }
}
