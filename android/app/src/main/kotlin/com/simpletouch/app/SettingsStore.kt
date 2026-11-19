package com.simpletouch.app

import android.content.Context
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import com.simpletouch.feature.touchpad.TouchpadConfig
import com.simpletouch.feature.workspace.ButtonKind
import com.simpletouch.feature.workspace.ButtonShape
import com.simpletouch.feature.workspace.ButtonWidget
import com.simpletouch.feature.workspace.DefaultSchemes
import com.simpletouch.feature.workspace.JoystickConfig
import com.simpletouch.feature.workspace.JoystickKeys
import com.simpletouch.feature.workspace.KnobBinding
import com.simpletouch.feature.workspace.KnobConfig
import com.simpletouch.feature.workspace.LayoutRect
import com.simpletouch.feature.workspace.LayoutScheme
import com.simpletouch.feature.workspace.SchemeOrientation
import com.simpletouch.feature.workspace.WheelConfig
import com.simpletouch.feature.workspace.WheelOrientation
import com.simpletouch.feature.workspace.WorkspaceGeometry
import com.simpletouch.protocol.CustomHotkey
import com.simpletouch.protocol.HotkeyStep
import com.simpletouch.protocol.MAX_CUSTOM_HOTKEYS
import com.simpletouch.protocol.MAX_HOTKEY_STEPS
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.util.concurrent.Executors

/**
 * 设置持久化（0.10.0 版本化重构）：
 * - settings.json 带 [SETTINGS_VERSION] 版本号；读取时版本不符或解析失败 → **整体重置出厂默认**
 *   （0.10.0 起不向后兼容旧格式，数据以可维护和规范为准）
 * - 内容：触摸板参数 / 自定义快捷键 / 工作台布局方案库（默认+经典双方案）+ 当前激活方案 id
 * - 写盘走单线程执行器，主线程只改内存态（Compose mutableStateOf），异步落盘全量
 * - [draftScheme] 仅内存：布局编辑草稿（编辑态=draftScheme!=null），旋转/切页不丢、进程死亡丢弃
 */
class SettingsStore(context: Context) {

    var config by mutableStateOf(TouchpadConfig())
        private set

    var customHotkeys by mutableStateOf<List<CustomHotkey>>(emptyList())
        private set

    /** 方案库（已规整：名称截断/几何钳制/refId 去重）。 */
    var schemes by mutableStateOf(DefaultSchemes.createDefaults())
        private set

    var activeSchemeId by mutableStateOf(DefaultSchemes.DEFAULT_SCHEME_ID)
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

    /** 编辑草稿（内存态）；null=非编辑态。 */
    var draftScheme by mutableStateOf<LayoutScheme?>(null)
        private set

    /** 当前生效方案：编辑态返回草稿（画布实时预览），否则激活方案；兜底首方案。 */
    val activeScheme: LayoutScheme
        get() = draftScheme
            ?: schemes.firstOrNull { it.id == activeSchemeId }
            ?: schemes.first()

    private val file = File(context.filesDir, "settings.json")
    private val executor = Executors.newSingleThreadExecutor { r -> Thread(r, "settings-writer") }

    init {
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
                    schemes = parseSchemes(json.optJSONArray(KEY_SCHEMES))
                    activeSchemeId = schemes.firstOrNull { it.id == json.optLong(KEY_ACTIVE_SCHEME_ID, -1) }?.id
                        ?: DefaultSchemes.DEFAULT_SCHEME_ID
                } else {
                    // 版本不符（旧格式或未来版本）→ 整体重置，不向后兼容
                    resetToDefaults()
                }
            }
        }.onFailure {
            // 坏文件不阻塞启动，保留默认值；下次保存时覆盖
            android.util.Log.w("SettingsStore", "settings.json 读取失败，使用默认值", it)
        }
    }

    /** 版本不符/解析失败：方案库恢复出厂双方案，旧数据不迁移。 */
    private fun resetToDefaults() {
        schemes = DefaultSchemes.createDefaults()
        activeSchemeId = DefaultSchemes.DEFAULT_SCHEME_ID
        customHotkeys = emptyList()
        soundEnabled = true
        soundVolume = 1f
        vibrationEnabled = true
        vibrationIntensity = 1f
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

    /** 更新震动强度（0..1 钳制）：立即生效（Compose 状态），异步落盘。 */
    fun updateVibrationIntensity(intensity: Float) {
        vibrationIntensity = intensity.coerceIn(0f, 1f)
        persist()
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

    // ---------- 方案管理 ----------

    /** 切换激活方案（方案须存在）。朝向自动切换由 MainActivity 监听 activeScheme 实现。 */
    fun selectScheme(id: Long) {
        if (draftScheme != null) return // 编辑态禁止切换（保存/取消后再切）
        if (schemes.none { it.id == id }) return
        activeSchemeId = id
        persist()
    }

    /** 进入编辑态：草稿=当前激活方案的副本。 */
    fun startEdit() {
        if (draftScheme == null) draftScheme = activeScheme
    }

    /** 更新草稿（画布拖动/滑杆/形状/增删按键实时预览）；统一规整钳制。 */
    fun updateDraft(scheme: LayoutScheme) {
        if (draftScheme == null) return
        draftScheme = WorkspaceGeometry.normalizeScheme(scheme)
    }

    /** 保存草稿：写回方案库并激活；仍处编辑态布局变化时需重新 startEdit。 */
    fun saveDraft() {
        val draft = draftScheme ?: return
        val normalized = WorkspaceGeometry.normalizeScheme(draft)
        schemes = upsertInList(schemes, normalized)
        activeSchemeId = normalized.id
        draftScheme = null
        persist()
    }

    /** 草稿另存为新方案（复制+改名+新 id）：到 [WorkspaceGeometry.MAX_SCHEMES] 上限返回 false。 */
    fun saveDraftAsNew(name: String): Boolean {
        val draft = draftScheme ?: return false
        if (schemes.size >= WorkspaceGeometry.MAX_SCHEMES) return false
        val copy = WorkspaceGeometry.normalizeScheme(
            draft.copy(id = newSchemeId(), name = name)
        )
        schemes = schemes + copy
        activeSchemeId = copy.id
        draftScheme = null
        persist()
        return true
    }

    /** 放弃编辑：丢弃草稿。 */
    fun discardDraft() {
        draftScheme = null
    }

    /** 新建方案（空白模板或复制几何，由调用方组装）；到上限返回 false。 */
    fun addScheme(scheme: LayoutScheme): Boolean {
        if (schemes.size >= WorkspaceGeometry.MAX_SCHEMES) return false
        val normalized = WorkspaceGeometry.normalizeScheme(
            scheme.copy(id = newSchemeId())
        )
        schemes = schemes + normalized
        activeSchemeId = normalized.id
        persist()
        return true
    }

    fun renameScheme(id: Long, name: String) {
        schemes = schemes.map { if (it.id == id) it.copy(name = name) else it }
        persist()
    }

    /**
     * 删除方案：「默认」(id=1) 不可删；仅剩 1 个不可删；删除当前激活方案回落「默认」。
     * @return 是否实际删除。
     */
    fun deleteScheme(id: Long): Boolean {
        if (id == DefaultSchemes.DEFAULT_SCHEME_ID) return false
        if (schemes.size <= 1) return false
        if (schemes.none { it.id == id }) return false
        schemes = schemes.filterNot { it.id == id }
        if (activeSchemeId == id) activeSchemeId = DefaultSchemes.DEFAULT_SCHEME_ID
        persist()
        return true
    }

    /** 新方案 id：时间戳，与现有方案冲突时递增。 */
    private fun newSchemeId(): Long {
        var id = System.currentTimeMillis()
        while (schemes.any { it.id == id } || id == DefaultSchemes.DEFAULT_SCHEME_ID) id++
        return id
    }

    private fun upsertInList(list: List<LayoutScheme>, scheme: LayoutScheme): List<LayoutScheme> =
        if (list.any { it.id == scheme.id }) list.map { if (it.id == scheme.id) scheme else it }
        else list + scheme

    // ---------- 落盘 ----------

    private fun persist() {
        val snapshot = config
        val hotkeys = customHotkeys
        val schemeSnapshot = schemes
        val activeId = activeSchemeId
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
                        put(KEY_ACTIVE_SCHEME_ID, activeId)
                        put(KEY_SCHEMES, JSONArray().apply {
                            schemeSnapshot.forEach { scheme ->
                                put(
                                    JSONObject().apply {
                                        put("id", scheme.id)
                                        put("name", scheme.name)
                                        put("orientation", scheme.orientation.name.lowercase())
                                        put("touchpad", rectJson(scheme.touchpad))
                                        put(
                                            "buttons",
                                            JSONArray().apply {
                                                scheme.buttons.forEach { b ->
                                                    put(
                                                        JSONObject().apply {
                                                            put("id", b.id)
                                                            put("kind", b.kind)
                                                            put("refId", b.refId)
                                                            put("shape", b.shape)
                                                            put("x", b.x.toDouble())
                                                            put("y", b.y.toDouble())
                                                            put("w", b.w.toDouble())
                                                            put("h", b.h.toDouble())
                                                            // 触发音效（0.15.0）：非空才写（settings.json v3 可加性，
                                                            // 旧版 App 读到未知字段忽略）
                                                            b.sound?.let { put("sound", it) }
                                                            // 组件音量（0.15.4）：非空才写，null=跟随全局
                                                            b.soundVolume?.let { put("soundVolume", it.toDouble()) }
                                                            // 自定义图标（0.16.0）：非空才写（settings.json v3 可加性）
                                                            b.icon?.let { put("icon", it) }
                                                            // 触发震动（0.17.0）：非空才写（settings.json v3 可加性）
                                                            b.vibration?.let { put("vibration", it) }
                                                            // 组件震动强度（0.17.0）：非空才写，null=跟随全局
                                                            b.vibrationIntensity?.let { put("vibrationIntensity", it.toDouble()) }
                                                            // 旋钮/滚轮/摇杆配置（0.12.0/0.13.0/0.14.0）：kind 对应时追加
                                                            // （settings.json v3 可加性兼容，旧版 App 读到未知 kind 静默跳过）
                                                            if (b.kind == ButtonKind.KNOB) {
                                                                b.knob?.let { put("knob", knobJson(it)) }
                                                            }
                                                            if (b.kind == ButtonKind.WHEEL) {
                                                                b.wheel?.let { put("wheel", wheelJson(it)) }
                                                            }
                                                            if (b.kind == ButtonKind.JOYSTICK) {
                                                                b.joystick?.let { put("joystick", joystickJson(it)) }
                                                            }
                                                        }
                                                    )
                                                }
                                            },
                                        )
                                    }
                                )
                            }
                        })
                    }.toString()
                )
            }
        }
    }

    private fun rectJson(rect: LayoutRect) = JSONObject().apply {
        put("x", rect.x.toDouble())
        put("y", rect.y.toDouble())
        put("w", rect.w.toDouble())
        put("h", rect.h.toDouble())
    }

    // ---------- 旋钮配置序列化（0.12.0） ----------

    private fun knobJson(knob: KnobConfig) = JSONObject().apply {
        put("step", knob.stepDegrees)
        put("cw", bindingJson(knob.cw))
        put("ccw", bindingJson(knob.ccw))
    }

    private fun bindingJson(binding: KnobBinding?): Any = binding?.let {
        JSONObject().apply {
            put("kind", it.kind)
            put("refId", it.refId)
        }
    } ?: JSONObject.NULL

    /** 解析旋钮配置；字段缺失/畸形回退出厂默认（预绑定音量+/−），step 钳制、非法方向绑定置空。 */
    private fun parseKnob(obj: JSONObject?): KnobConfig {
        if (obj == null) return KnobConfig.DEFAULT
        val step = obj.optInt("step", KnobConfig.DEFAULT_STEP_DEGREES)
            .coerceIn(KnobConfig.STEP_MIN_DEGREES, KnobConfig.STEP_MAX_DEGREES)
        return KnobConfig(
            stepDegrees = step,
            cw = parseBinding(obj.optJSONObject("cw")),
            ccw = parseBinding(obj.optJSONObject("ccw")),
        )
    }

    private fun parseBinding(obj: JSONObject?): KnobBinding? {
        if (obj == null) return null
        val kind = obj.optString("kind")
        val refId = obj.optLong("refId", 0L)
        if ((kind != ButtonKind.PRESET && kind != ButtonKind.CUSTOM) || refId == 0L) return null
        return KnobBinding(kind, refId)
    }

    // ---------- 滚轮配置序列化（0.13.0） ----------

    private fun wheelJson(wheel: WheelConfig) = JSONObject().apply {
        put("orientation", wheel.orientation)
        put("step", wheel.stepDp)
        put("positive", bindingJson(wheel.positive))
        put("negative", bindingJson(wheel.negative))
    }

    /** 解析滚轮配置；字段缺失/畸形回退出厂默认（预绑定音量+/−），step 钳制、朝向非法回退纵向。 */
    private fun parseWheel(obj: JSONObject?): WheelConfig {
        if (obj == null) return WheelConfig.DEFAULT
        val step = obj.optInt("step", WheelConfig.DEFAULT_STEP_DP)
            .coerceIn(WheelConfig.STEP_MIN_DP, WheelConfig.STEP_MAX_DP)
        val orientation = when (obj.optString("orientation")) {
            WheelOrientation.VERTICAL -> WheelOrientation.VERTICAL
            WheelOrientation.HORIZONTAL -> WheelOrientation.HORIZONTAL
            else -> WheelConfig.DEFAULT.orientation
        }
        return WheelConfig(
            orientation = orientation,
            stepDp = step,
            positive = parseBinding(obj.optJSONObject("positive")),
            negative = parseBinding(obj.optJSONObject("negative")),
        )
    }

    // ---------- 摇杆配置序列化（0.14.0） ----------

    /**
     * 摇杆配置：deadZone 存百分比，各向存 HID usage（0=未绑定，与 null 等价）；
     * usage 合法性以 JoystickKeys 目录（PC HidToVk 镜像）为准，无效视为未绑定。
     */
    private fun joystickJson(joystick: JoystickConfig) = JSONObject().apply {
        put("deadZone", joystick.deadZonePercent)
        put("up", joystick.up ?: 0)
        put("down", joystick.down ?: 0)
        put("left", joystick.left ?: 0)
        put("right", joystick.right ?: 0)
        put("center", joystick.center ?: 0)
    }

    /** 解析摇杆配置；块缺失回退出厂默认（预绑定 WASD），deadZone 钳制、usage 无效/0 置空（该向无操作不丢组件）。 */
    private fun parseJoystick(obj: JSONObject?): JoystickConfig {
        if (obj == null) return JoystickConfig.DEFAULT
        fun usage(key: String): Int? = obj.optInt(key, 0).takeIf { it != 0 && JoystickKeys.isValid(it) }
        return JoystickConfig(
            deadZonePercent = obj.optInt("deadZone", JoystickConfig.DEFAULT_DEAD_ZONE_PERCENT)
                .coerceIn(JoystickConfig.DEAD_ZONE_MIN_PERCENT, JoystickConfig.DEAD_ZONE_MAX_PERCENT),
            up = usage("up"),
            down = usage("down"),
            left = usage("left"),
            right = usage("right"),
            center = usage("center"),
        )
    }

    // ---------- 解析（畸形条目跳过+钳制：健壮性而非向后兼容） ----------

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

    /** 解析方案库；畸形方案（缺 id/朝向非法/缺触摸板）整条跳过，按钮畸形项跳过，总量截到上限。 */
    private fun parseSchemes(array: JSONArray?): List<LayoutScheme> {
        if (array == null) return emptyList()
        val parsed = mutableListOf<LayoutScheme>()
        for (i in 0 until array.length()) {
            val obj = array.optJSONObject(i) ?: continue
            val id = obj.optLong("id", 0L)
            if (id == 0L) continue
            val orientation = when (obj.optString("orientation")) {
                "landscape" -> SchemeOrientation.LANDSCAPE
                "portrait" -> SchemeOrientation.PORTRAIT
                else -> continue
            }
            val name = obj.optString("name", "").trim().ifEmpty { "未命名" }
            val touchpadJson = obj.optJSONObject("touchpad") ?: continue
            val touchpad = parseRect(touchpadJson) ?: continue
            val buttons = mutableListOf<ButtonWidget>()
            obj.optJSONArray("buttons")?.let { buttonsJson ->
                for (j in 0 until buttonsJson.length()) {
                    val b = buttonsJson.optJSONObject(j) ?: continue
                    val kind = when (b.optString("kind")) {
                        ButtonKind.PRESET -> ButtonKind.PRESET
                        ButtonKind.CUSTOM -> ButtonKind.CUSTOM
                        ButtonKind.TEXT -> ButtonKind.TEXT
                        ButtonKind.KNOB -> ButtonKind.KNOB
                        ButtonKind.WHEEL -> ButtonKind.WHEEL
                        ButtonKind.JOYSTICK -> ButtonKind.JOYSTICK
                        else -> continue
                    }
                    val refId = b.optLong("refId", 0L)
                    if (refId == 0L) continue
                    val x = b.optDouble("x", Double.NaN).toFloat()
                    val y = b.optDouble("y", Double.NaN).toFloat()
                    val w = b.optDouble("w", Double.NaN).toFloat()
                    val h = b.optDouble("h", Double.NaN).toFloat()
                    if (listOf(x, y, w, h).any { it.isNaN() || !it.isFinite() }) continue
                    // 旋钮/滚轮/摇杆配置（0.12.0/0.13.0/0.14.0）：缺失/畸形回退出厂默认，不丢组件位置
                    val knob = if (kind == ButtonKind.KNOB) parseKnob(b.optJSONObject("knob")) else null
                    val wheel = if (kind == ButtonKind.WHEEL) parseWheel(b.optJSONObject("wheel")) else null
                    val joystick = if (kind == ButtonKind.JOYSTICK) parseJoystick(b.optJSONObject("joystick")) else null
                    buttons.add(
                        ButtonWidget(
                            id = b.optLong("id", refId),
                            kind = kind,
                            refId = refId,
                            shape = if (b.optString("shape") == ButtonShape.RECT) ButtonShape.RECT else ButtonShape.PILL,
                            x = x, y = y, w = w, h = h,
                            sound = parseSound(b),
                            soundVolume = parseSoundVolume(b),
                            icon = parseIcon(b),
                            vibration = parseVibration(b),
                            vibrationIntensity = parseVibrationIntensity(b),
                            knob = knob,
                            wheel = wheel,
                            joystick = joystick,
                        )
                    )
                }
            }
            parsed.add(WorkspaceGeometry.normalizeScheme(LayoutScheme(id, name, orientation, touchpad, buttons)))
            if (parsed.size >= WorkspaceGeometry.MAX_SCHEMES) break
        }
        // 全部畸形 → 出厂双方案兜底
        return parsed.ifEmpty { DefaultSchemes.createDefaults() }
    }

    private fun parseRect(obj: JSONObject): LayoutRect? {
        val x = obj.optDouble("x", Double.NaN).toFloat()
        val y = obj.optDouble("y", Double.NaN).toFloat()
        val w = obj.optDouble("w", Double.NaN).toFloat()
        val h = obj.optDouble("h", Double.NaN).toFloat()
        if (!floatArrayOf(x, y, w, h).all { !it.isNaN() && it.isFinite() }) return null
        return LayoutRect(x, y, w, h)
    }

    /** 音效标识解析（0.15.0）：缺失/空/"null"（JSONObject.NULL 的 optString 产物）回 null 静音；非法标识播放侧静默兜底。 */
    private fun parseSound(obj: JSONObject): String? =
        obj.optString("sound").takeIf { it.isNotEmpty() && it != "null" }

    /** 图标标识解析（0.16.0）：缺失/空/"null" 回 null=文字标签；非法标识渲染侧静默回退文字。 */
    private fun parseIcon(obj: JSONObject): String? =
        obj.optString("icon").takeIf { it.isNotEmpty() && it != "null" }

    /** 组件音量解析（0.15.4）：缺失/null 回 null=跟随全局；超界钳制 0..1、NaN 视为未配置。 */
    private fun parseSoundVolume(obj: JSONObject): Float? {
        if (!obj.has("soundVolume") || obj.isNull("soundVolume")) return null
        val v = obj.optDouble("soundVolume", Double.NaN).toFloat()
        return if (v.isNaN()) null else v.coerceIn(0f, 1f)
    }

    /** 震动模式标识解析（0.17.0）：缺失/空/"null" 回 null 不震；非法标识播放侧静默兜底。 */
    private fun parseVibration(obj: JSONObject): String? =
        obj.optString("vibration").takeIf { it.isNotEmpty() && it != "null" }

    /** 组件震动强度解析（0.17.0）：缺失/null 回 null=跟随全局；超界钳制 0..1、NaN 视为未配置。 */
    private fun parseVibrationIntensity(obj: JSONObject): Float? {
        if (!obj.has("vibrationIntensity") || obj.isNull("vibrationIntensity")) return null
        val v = obj.optDouble("vibrationIntensity", Double.NaN).toFloat()
        return if (v.isNaN()) null else v.coerceIn(0f, 1f)
    }

    private companion object {
        const val SETTINGS_VERSION = 3
        const val KEY_VERSION = "version"
        const val KEY_TOUCHPAD = "touchpad"
        const val KEY_CUSTOM_HOTKEYS = "customHotkeys"
        const val KEY_ACTIVE_SCHEME_ID = "activeSchemeId"
        const val KEY_SOUND_ENABLED = "soundEnabled"
        const val KEY_SOUND_VOLUME = "soundVolume"
        const val KEY_VIBRATION_ENABLED = "vibrationEnabled"
        const val KEY_VIBRATION_INTENSITY = "vibrationIntensity"
        const val KEY_SCHEMES = "schemes"
        const val MIN_SENSITIVITY = 0.5f
        const val MAX_SENSITIVITY = 3f
        const val MIN_THRESHOLD = 8f
        const val MAX_THRESHOLD = 64f
    }
}
