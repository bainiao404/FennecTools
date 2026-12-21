package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import android.content.Context
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import com.fennectools.core.designsystem.MiThemeMode
import com.fennectools.feature.touchpad.TouchpadConfig
import com.fennectools.core.workspace.DefaultSchemes
import com.fennectools.core.workspace.SchemeLibrary
import com.fennectools.core.workspace.WorkspaceJson
import com.fennectools.core.protocol.CustomHotkey
import com.fennectools.core.protocol.HotkeyStep
import com.fennectools.core.protocol.MAX_CUSTOM_HOTKEYS
import com.fennectools.core.protocol.MAX_HOTKEY_STEPS
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.security.SecureRandom
import java.util.Base64
import java.util.concurrent.Executors

/**
 * 设置持久化（0.10.0 版本化；0.18.0 重构）：
 * - settings.json 带 [SETTINGS_VERSION] 版本号；读取时版本不符或解析失败 → **整体重置出厂默认**
 *   （不向后兼容旧格式，数据以可维护和规范为准）
 * - 内容：触摸板参数 / 自定义快捷键 / 工作台布局方案库 + 当前激活方案 id
 *   + 音效/震动两反馈通道的全局开关与增益
 * - **方案/组件序列化委托 workspace [WorkspaceJson]**、**方案生命周期委托
 *   workspace [SchemeLibrary]**（模型/serde/状态机同居一处；本类只管文件 IO、
 *   版本门禁与触摸板/反馈全局参数）
 * - 写盘走单线程执行器，主线程只改内存态（Compose mutableStateOf），异步落盘全量
 */
class SettingsStore(context: Context) {

    var config by mutableStateOf(TouchpadConfig())
        private set

    var customHotkeys by mutableStateOf<List<CustomHotkey>>(emptyList())
        private set

    /** 触发音效总开关（0.15.0）：关=所有快捷键触发静默（各组件音效配置保留、试听不受限）。 */
    var soundEnabled by mutableStateOf(true)
        private set

    /** 音效音量（0.15.3，0..1）：所有触发与试听统一增益，缺失/畸形回默认 1.0。 */
    var soundVolume by mutableStateOf(1f)
        private set

    /** 触发震动总开关（0.17.0）：关=所有快捷键触发不震（各组件模式配置保留、试震不受限）。 */
    var vibrationEnabled by mutableStateOf(true)
        private set

    /** 震动强度（0.17.0，0..1）：振幅缩放增益，缺失/畸形回默认 1.0；无振幅控制硬件被系统忽略。 */
    var vibrationIntensity by mutableStateOf(1f)
        private set

    /** 剪贴板同步总开关（0.30.0，默认开）：关=丢弃 PC 推送（图片回 ACK 4），历史不再增长。 */
    var clipboardEnabled by mutableStateOf(true)
        private set

    /** 安卓本机剪贴板采集（v3，默认开）：仅前台监听并写入安卓表。 */
    var clipboardLocalCaptureEnabled by mutableStateOf(true)
        private set

    /** 剪贴板相关开关变更回调（由 Application 注入，用于立即挂/断双表同步）。 */
    var clipboardSettingsChanged: (() -> Unit)? = null

    /**
     * 外观模式（0.32.0 P6，默认跟随系统）：System/Light/Dark。
     * 手动模式优先于系统深色开关；settings.json 缺失/未知值回落 System（v4 可加性，不 bump）。
     */
    var themeMode by mutableStateOf(MiThemeMode.System)
        private set

    // ---------- 0.37.0 局域网直连（客户端侧） ----------

    /** 允许局域网连接（关闭后 P5 不自动连接；P3 仅影响 UI/未来）。 */
    var lanClientEnabled by mutableStateOf(true)
        private set

    /** 启动时自动尝试局域网（P5 生效）。 */
    var lanAutoConnect by mutableStateOf(true)
        private set

    /** 后台周期发现（P4 生效）。 */
    var lanDiscoveryPeriodic by mutableStateOf(true)
        private set

    /** 本机稳定随机身份 16B（32 位小写 hex）。 */
    var lanDeviceId by mutableStateOf("")
        private set

    /** 上次使用的已配对 PC（pcId）。 */
    var lastPcId by mutableStateOf<String?>(null)
        private set

    /** 已配对 PC 列表（最多 4；settings.json lanPairs[]）。 */
    var lanPairs by mutableStateOf<List<LanPair>>(emptyList())
        private set

    /**
     * 方案库（workspace SchemeLibrary 状态机）：schemes/activeSchemeId/draftScheme
     * 与全部生命周期操作；persist 经 [SchemeLibrary] 的 onPersist 回调接线。
     */
    val schemeLibrary: SchemeLibrary

    private val file = File(context.filesDir, "settings.json")
    private val executor = Executors.newSingleThreadExecutor { r -> Thread(r, "settings-writer") }

    init {
        // 先读后建：library 构造一次（onPersist 接线 persist；persist 读 library 最新快照）
        var parsedSchemes = DefaultSchemes.createDefaults()
        var parsedActiveId = DefaultSchemes.DEFAULT_SCHEME_ID
        runCatching {
            if (file.exists()) {
                val json = JSONObject(file.readText())
                if (json.optInt(KEY_VERSION, 0) == SETTINGS_VERSION) {
                    val touchpad = json.optJSONObject(KEY_TOUCHPAD)
                    config = TouchpadConfig(
                        sensitivity = touchpad?.optDouble("sensitivity", TouchpadConfig().sensitivity.toDouble())
                            ?.toFloat()?.coerceIn(MIN_SENSITIVITY, MAX_SENSITIVITY)
                            ?: TouchpadConfig().sensitivity,
                        naturalScroll = touchpad?.optBoolean("naturalScroll", false) ?: false,
                        scrollThreshold = touchpad?.optDouble("scrollThreshold", TouchpadConfig().scrollThreshold.toDouble())
                            ?.toFloat()?.coerceIn(MIN_THRESHOLD, MAX_THRESHOLD)
                            ?: TouchpadConfig().scrollThreshold,
                    )
                    customHotkeys = parseCustomHotkeys(json.optJSONArray(KEY_CUSTOM_HOTKEYS))
                    soundEnabled = json.optBoolean(KEY_SOUND_ENABLED, true)
                    soundVolume = json.optDouble(KEY_SOUND_VOLUME, 1.0).toFloat().coerceIn(0f, 1f)
                    vibrationEnabled = json.optBoolean(KEY_VIBRATION_ENABLED, true)
                    vibrationIntensity = json.optDouble(KEY_VIBRATION_INTENSITY, 1.0).toFloat().coerceIn(0f, 1f)
                    // 0.30.0：剪贴板同步开关（缺失→默认开，v4 可加性兼容，不 bump 版本）
                    clipboardEnabled = json.optBoolean(KEY_CLIPBOARD_ENABLED, true)
                    clipboardLocalCaptureEnabled =
                        json.optBoolean(KEY_CLIPBOARD_LOCAL_CAPTURE_ENABLED, true)
                    // 0.32.0 P6：外观模式（缺失/未知→跟随系统）
                    themeMode = MiThemeMode.fromKey(json.optString(KEY_THEME_MODE, "system"))
                    // 0.37.0：局域网客户端设置（v4 可加性，不 bump 版本）
                    lanClientEnabled = json.optBoolean(KEY_LAN_CLIENT_ENABLED, true)
                    lanAutoConnect = json.optBoolean(KEY_LAN_AUTO_CONNECT, true)
                    lanDiscoveryPeriodic = json.optBoolean(KEY_LAN_DISCOVERY_PERIODIC, true)
                    lanDeviceId = json.optString(KEY_LAN_DEVICE_ID, "").let { if (isHex32(it)) it else "" }
                    lastPcId = json.optString(KEY_LAST_PC_ID, "").takeIf { isHex32(it) }
                    lanPairs = parseLanPairs(json.optJSONArray(KEY_LAN_PAIRS))
                    // 方案/组件（v4）：serde 全权委托 workspace WorkspaceJson（畸形方案跳过+钳制）
                    parsedSchemes = WorkspaceJson.parseSchemes(json.optJSONArray(KEY_SCHEMES))
                        .ifEmpty { DefaultSchemes.createDefaults() }
                    parsedActiveId = json.optLong(KEY_ACTIVE_SCHEME_ID, -1)
                } else {
                    // 版本不符（旧格式或未来版本）→ 整体重置，不向后兼容
                    resetToDefaults()
                }
            }
        }.onFailure {
            // 坏文件不阻塞启动，保留默认值；下次保存时覆盖
            android.util.Log.w("SettingsStore", "settings.json 读取失败，使用默认值", it)
        }
        schemeLibrary = SchemeLibrary(parsedSchemes, parsedActiveId, onPersist = { persist() })
        if (!isHex32(lanDeviceId)) {
            lanDeviceId = generateLanDeviceId()
            persist()
        }
    }

    /** 版本不符/解析失败：非方案字段恢复出厂（方案库在 init 末尾以出厂默认构造=重置语义）。 */
    private fun resetToDefaults() {
        customHotkeys = emptyList()
        soundEnabled = true
        soundVolume = 1f
        vibrationEnabled = true
        vibrationIntensity = 1f
        clipboardEnabled = true
        clipboardLocalCaptureEnabled = true
        themeMode = MiThemeMode.System
        lanClientEnabled = true
        lanAutoConnect = true
        lanDiscoveryPeriodic = true
        lanDeviceId = ""
        lastPcId = null
        lanPairs = emptyList()
        config = TouchpadConfig()
    }

    // ---------- 触摸板参数 ----------

    /** 更新触摸板设置：立即生效（Compose 状态），异步落盘。 */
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

    // ---------- 触发音效（0.15.0） ----------

    /** 更新触发音效总开关：立即生效（Compose 状态），异步落盘。 */
    fun updateSoundEnabled(enabled: Boolean) {
        soundEnabled = enabled
        persist()
    }

    /** 更新音效音量（0..1 钳制）：立即生效（Compose 状态），异步落盘。 */
    fun updateSoundVolume(volume: Float) {
        soundVolume = volume.coerceIn(0f, 1f)
        persist()
    }

    // ---------- 触发震动（0.17.0） ----------

    /** 更新触发震动总开关：立即生效（Compose 状态），异步落盘。 */
    fun updateVibrationEnabled(enabled: Boolean) {
        vibrationEnabled = enabled
        persist()
    }

    /** 剪贴板同步开关（0.30.0）：立即生效，异步落盘。 */
    fun updateClipboardEnabled(enabled: Boolean) {
        clipboardEnabled = enabled
        persist()
        clipboardSettingsChanged?.invoke()
    }

    fun updateClipboardLocalCaptureEnabled(enabled: Boolean) {
        clipboardLocalCaptureEnabled = enabled
        persist()
        clipboardSettingsChanged?.invoke()
    }

    /** 外观模式（0.32.0 P6）：立即重组生效（Compose 状态），异步落盘。 */
    fun updateThemeMode(mode: MiThemeMode) {
        themeMode = mode
        persist()
    }

    /** 更新震动强度（0..1 钳制）：立即生效（Compose 状态），异步落盘。 */
    fun updateVibrationIntensity(intensity: Float) {
        vibrationIntensity = intensity.coerceIn(0f, 1f)
        persist()
    }

    // ---------- 0.37.0 局域网直连（客户端） ----------

    fun updateLanClientEnabled(enabled: Boolean) {
        lanClientEnabled = enabled
        persist()
    }

    fun updateLanAutoConnect(enabled: Boolean) {
        lanAutoConnect = enabled
        persist()
    }

    fun updateLanDiscoveryPeriodic(enabled: Boolean) {
        lanDiscoveryPeriodic = enabled
        persist()
    }

    /** 新增/更新已配对 PC（按 pcId 匹配；上限 4，满时淘汰 lastUsedAt 最小者）。 */
    fun upsertLanPair(pair: LanPair) {
        val next = if (lanPairs.any { it.pcId == pair.pcId }) {
            lanPairs.map { if (it.pcId == pair.pcId) pair else it }
        } else {
            val trimmed = if (lanPairs.size >= MAX_LAN_PAIRS) {
                lanPairs.sortedBy { it.lastUsedAt }.drop(1)
            } else {
                lanPairs
            }
            trimmed + pair
        }
        lanPairs = next
        persist()
    }

    fun removeLanPair(pcId: String) {
        lanPairs = lanPairs.filterNot { it.pcId == pcId }
        if (lastPcId == pcId) lastPcId = lanPairs.firstOrNull()?.pcId
        persist()
    }

    fun updateLastPcId(pcId: String?) {
        lastPcId = pcId?.takeIf { isHex32(it) }
        persist()
    }

    /** 更新上次成功连接方式（P5 断线同方式优先/UI 展示）。 */
    fun updateLanPairLastUsed(pcId: String, transport: String, nowMs: Long) {
        val normalized = if (transport == "bt") "bt" else "lan"
        lanPairs = lanPairs.map {
            if (it.pcId == pcId) it.copy(lastTransport = normalized, lastUsedAt = nowMs) else it
        }
        persist()
    }

    private fun parseLanPairs(array: JSONArray?): List<LanPair> {
        if (array == null) return emptyList()
        val parsed = mutableListOf<LanPair>()
        for (i in 0 until array.length()) {
            val obj = array.optJSONObject(i) ?: continue
            val pcId = obj.optString("pcId", "").lowercase()
            if (!isHex32(pcId)) continue
            val token = try {
                Base64.getDecoder().decode(obj.optString("token", ""))
            } catch (_: IllegalArgumentException) {
                null
            } ?: continue
            if (token.size != 32) continue
            val port = obj.optInt("port", 47821)
            if (port !in 1..65535) continue
            val addresses = obj.optJSONArray("addresses")?.let { arr ->
                (0 until arr.length()).mapNotNull { j ->
                    arr.optString(j, "").takeIf { isIpv4(it) }
                }
            } ?: emptyList()
            val name = obj.optString("name", "").ifBlank { "PC" }
            val lastTransport = obj.optString("lastTransport", "lan").takeIf { it == "lan" || it == "bt" } ?: "lan"
            parsed.add(
                LanPair(
                    pcId = pcId,
                    name = name,
                    addresses = addresses.take(MAX_LAN_PAIR_ADDRESSES),
                    port = port,
                    token = token,
                    lastTransport = lastTransport,
                    lastUsedAt = obj.optLong("lastUsedAt", 0L),
                )
            )
            if (parsed.size >= MAX_LAN_PAIRS) break
        }
        return parsed
    }

    private fun writeLanPairs(pairs: List<LanPair>): JSONArray = JSONArray().apply {
        pairs.forEach { pair ->
            put(
                JSONObject().apply {
                    put("pcId", pair.pcId)
                    put("name", pair.name)
                    put(
                        "addresses",
                        JSONArray().apply { pair.addresses.forEach { address -> put(address) } },
                    )
                    put("port", pair.port)
                    put("token", Base64.getEncoder().encodeToString(pair.token))
                    put("lastTransport", pair.lastTransport)
                    put("lastUsedAt", pair.lastUsedAt)
                }
            )
        }
    }

    private fun generateLanDeviceId(): String {
        val bytes = ByteArray(16)
        SecureRandom().nextBytes(bytes)
        return bytes.joinToString("") { "%02x".format(it) }
    }

    private fun isHex32(value: String): Boolean =
        value.length == 32 && value.all { it in '0'..'9' || it in 'a'..'f' || it in 'A'..'F' }

    private fun isIpv4(value: String): Boolean {
        val parts = value.split('.')
        return parts.size == 4 && parts.all { part ->
            part.isNotEmpty() && part.length <= 3 && part.all { it in '0'..'9' } &&
                part.toIntOrNull()?.let { it in 0..255 } == true
        }
    }

    // ---------- 自定义快捷键 ----------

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

    // ---------- 落盘 ----------

    private fun persist() {
        val snapshot = config
        val hotkeys = customHotkeys
        val schemeSnapshot = schemeLibrary.schemes
        val activeId = schemeLibrary.activeSchemeId
        val lanPairsSnapshot = lanPairs
        val lanClientEnabledSnapshot = lanClientEnabled
        val lanAutoConnectSnapshot = lanAutoConnect
        val lanDiscoveryPeriodicSnapshot = lanDiscoveryPeriodic
        val lanDeviceIdSnapshot = lanDeviceId
        val lastPcIdSnapshot = lastPcId
        executor.execute {
            runCatching {
                file.writeText(
                    JSONObject().apply {
                        put(KEY_VERSION, SETTINGS_VERSION)
                        put(
                            KEY_TOUCHPAD,
                            JSONObject().apply {
                                put("sensitivity", snapshot.sensitivity.toDouble())
                                put("naturalScroll", snapshot.naturalScroll)
                                put("scrollThreshold", snapshot.scrollThreshold.toDouble())
                            },
                        )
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
                            },
                        )
                        put(KEY_SOUND_ENABLED, soundEnabled)
                        put(KEY_SOUND_VOLUME, soundVolume.toDouble())
                        put(KEY_VIBRATION_ENABLED, vibrationEnabled)
                        put(KEY_VIBRATION_INTENSITY, vibrationIntensity.toDouble())
                        // 0.30.0：剪贴板同步开关（v4 可加性，不 bump 版本）
                        put(KEY_CLIPBOARD_ENABLED, clipboardEnabled)
                        put(KEY_CLIPBOARD_LOCAL_CAPTURE_ENABLED, clipboardLocalCaptureEnabled)
                        // 0.32.0 P6：外观模式（v4 可加性，不 bump 版本；缺失=跟随系统）
                        put(KEY_THEME_MODE, themeMode.key)
                        // 0.37.0 局域网客户端（v4 可加性，不 bump 版本）
                        put(KEY_LAN_CLIENT_ENABLED, lanClientEnabledSnapshot)
                        put(KEY_LAN_AUTO_CONNECT, lanAutoConnectSnapshot)
                        put(KEY_LAN_DISCOVERY_PERIODIC, lanDiscoveryPeriodicSnapshot)
                        put(KEY_LAN_DEVICE_ID, lanDeviceIdSnapshot)
                        put(KEY_LAST_PC_ID, lastPcIdSnapshot ?: "")
                        put(KEY_LAN_PAIRS, writeLanPairs(lanPairsSnapshot))
                        put(KEY_ACTIVE_SCHEME_ID, activeId)
                        // 方案/组件（v4）：serde 全权委托 workspace WorkspaceJson
                        put(KEY_SCHEMES, WorkspaceJson.writeSchemes(schemeSnapshot))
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
        const val SETTINGS_VERSION = 4
        const val KEY_VERSION = "version"
        const val KEY_TOUCHPAD = "touchpad"
        const val KEY_CUSTOM_HOTKEYS = "customHotkeys"
        const val KEY_ACTIVE_SCHEME_ID = "activeSchemeId"
        const val KEY_SOUND_ENABLED = "soundEnabled"
        const val KEY_SOUND_VOLUME = "soundVolume"
        const val KEY_VIBRATION_ENABLED = "vibrationEnabled"
        const val KEY_VIBRATION_INTENSITY = "vibrationIntensity"
        const val KEY_CLIPBOARD_ENABLED = "clipboardEnabled"
        const val KEY_CLIPBOARD_LOCAL_CAPTURE_ENABLED = "clipboardLocalCaptureEnabled"
        const val KEY_THEME_MODE = "themeMode"
        const val KEY_SCHEMES = "schemes"
        const val KEY_LAN_CLIENT_ENABLED = "lanClientEnabled"
        const val KEY_LAN_AUTO_CONNECT = "lanAutoConnect"
        const val KEY_LAN_DISCOVERY_PERIODIC = "lanDiscoveryPeriodic"
        const val KEY_LAN_DEVICE_ID = "lanDeviceId"
        const val KEY_LAST_PC_ID = "lastPcId"
        const val KEY_LAN_PAIRS = "lanPairs"
        const val MAX_LAN_PAIRS = 4
        const val MAX_LAN_PAIR_ADDRESSES = 4
        const val MIN_SENSITIVITY = 0.5f
        const val MAX_SENSITIVITY = 3f
        const val MIN_THRESHOLD = 8f
        const val MAX_THRESHOLD = 64f
    }
}
