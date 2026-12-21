package com.fennectools.feature.workspace

import com.fennectools.core.protocol.ProtocolConsts
import org.json.JSONArray
import org.json.JSONObject

/**
 * settings.json v4 方案/组件序列化（0.18.0）：模型与 serde 同居 workspace 模块——
 * 模型字段变更时编译期即可发现 serde 缺口（修复旧版「模型在 workspace、16 个手写
 * serde 在 app SettingsStore」的跨模块劈叉）。
 *
 * - 组件多态：type 标签（action/knob/wheel/joystick/taskbar/clipboard）分发，逐子类一对
 *   write/parse；畸形条目跳过、配置块缺失/畸形回退出厂默认（健壮性而非向后兼容，与 0.10.0 前例一致）
 * - 触发绑定对象：`{"preset":N}` / `{"custom":id}` / `{"gamepad":N}`（0.21.0 起），null=文本组件（trigger 缺省）
 * - 反馈对象：sound/soundGain/vibration/vibeGain 非空才写（空反馈不写 feedback 键）
 * - 旧 v3 settings.json 由 app SettingsStore 按版本号整体重置，本类不承担迁移
 *
 * ⚠ org.json 在 android library 的 JVM 单元测试中不可 mock——本类的测试放
 * androidTest（WorkspaceJsonTest），先例=app 模块 VibrationPlayerTest。
 */
object WorkspaceJson {

    // ---------- 方案 ----------

    fun writeSchemes(schemes: List<LayoutScheme>): JSONArray = JSONArray().apply {
        schemes.forEach { put(writeScheme(it)) }
    }

    /** 解析方案数组：畸形方案整条跳过、总量截断到上限（全部畸形由调用方出厂兜底）。 */
    fun parseSchemes(array: JSONArray?): List<LayoutScheme> {
        if (array == null) return emptyList()
        val parsed = mutableListOf<LayoutScheme>()
        for (i in 0 until array.length()) {
            val obj = array.optJSONObject(i) ?: continue
            parseScheme(obj)?.let { parsed.add(it) }
            if (parsed.size >= WorkspaceGeometry.MAX_SCHEMES) break
        }
        return parsed
    }

    /**
     * 写出方案（0.27.0 页结构双格式）：
     * - 单页方案=与 0.26.x 格式逐字段一致（touchpad+widgets，无 pages 键）——存量文件零扰动
     * - 多页方案=写 pages:[{touchpad,widgets}...] 并把第 1 页镜像到旧 touchpad/widgets 字段
     *   （旧版 App 读新文件仍可用第 1 页，沿 0.22.0 双格式先例）
     */
    fun writeScheme(scheme: LayoutScheme): JSONObject = JSONObject().apply {
        put("id", scheme.id)
        put("name", scheme.name)
        put("orientation", scheme.orientation.name.lowercase())
        if (scheme.pages.size == 1) {
            writePageInto(this, scheme.pages.first())
        } else {
            val pages = JSONArray().apply { scheme.pages.forEach { put(writePage(it)) } }
            put("pages", pages)
            // 旧字段镜像第 1 页：旧版 App 忽略未知 pages 键、按 touchpad/widgets 渲染第 1 页
            writePageInto(this, scheme.pages.first())
        }
    }

    /**
     * 页对象 → 写入目标 JSONObject 的 touchpad/widgets 字段（单页直写与多页镜像共用）。
     * 触摸板已移除（[CanvasPage.touchpad]=null）写显式 JSON null——键缺失仍是畸形页，
     * 两种语义不混用（旧版 App 两种都视为无效页，不影响新版往返）。
     */
    private fun writePageInto(target: JSONObject, page: CanvasPage) {
        target.put("touchpad", page.touchpad?.let { writeRect(it) } ?: JSONObject.NULL)
        target.put("widgets", JSONArray().apply { page.widgets.forEach { put(writeWidget(it)) } })
    }

    fun writePage(page: CanvasPage): JSONObject = JSONObject().apply { writePageInto(this, page) }

    /**
     * 解析方案（0.27.0 双格式）：有 pages 数组 → 逐页解析（畸形页跳过、全部失效回退旧字段）；
     * 无 pages 键（0.26.x 及更早）→ 旧 touchpad+widgets 包成单页。version 仍 4 不 bump。
     */
    fun parseScheme(obj: JSONObject): LayoutScheme? {
        val id = obj.optLong("id", 0L)
        if (id == 0L) return null
        val orientation = when (obj.optString("orientation")) {
            "landscape" -> SchemeOrientation.LANDSCAPE
            "portrait" -> SchemeOrientation.PORTRAIT
            else -> return null
        }
        val name = obj.optString("name", "").trim().ifEmpty { "未命名" }
        val pages = mutableListOf<CanvasPage>()
        obj.optJSONArray("pages")?.let { arr ->
            for (j in 0 until arr.length()) {
                val p = arr.optJSONObject(j) ?: continue
                parsePage(p)?.let { pages.add(it) }
            }
        }
        if (pages.isEmpty()) {
            // 旧格式（或 pages 全失效）：touchpad+widgets 单页（旧根对象与页对象同构，复用 parsePage）
            parsePage(obj)?.let { pages.add(it) }
        }
        if (pages.isEmpty()) return null
        return WorkspaceGeometry.normalizeScheme(LayoutScheme(id, name, orientation, pages))
    }

    /** 解析单页对象（{touchpad,widgets}；touchpad 键缺失=畸形页整页无效，显式 null=触摸板已移除）。 */
    fun parsePage(obj: JSONObject): CanvasPage? {
        // 键缺失=畸形（旧格式/防御路径语义不变）；显式 null=触摸板已移除（可空字段的合法值）
        if (!obj.has("touchpad")) return null
        val touchpad: LayoutRect? = when {
            obj.isNull("touchpad") -> null
            else -> parseRect(obj.optJSONObject("touchpad")) ?: return null
        }
        val widgets = mutableListOf<CanvasWidget>()
        obj.optJSONArray("widgets")?.let { arr ->
            for (j in 0 until arr.length()) {
                val w = arr.optJSONObject(j) ?: continue
                parseWidget(w)?.let { widgets.add(it) }
            }
        }
        return CanvasPage(touchpad, widgets)
    }

    // ---------- 组件（多态） ----------

    fun writeWidget(widget: CanvasWidget): JSONObject = JSONObject().apply {
        put("type", widget.typeTag)
        put("id", widget.id)
        put("shape", widget.shape)
        put("rect", writeRect(widget.rect))
        when (widget) {
            is Action -> {
                put("trigger", widget.trigger?.let { writeBinding(it) } ?: JSONObject.NULL)
                widget.icon?.let { put("icon", it.toTag()) }
                if (!widget.feedback.isEmpty) put("feedback", writeFeedback(widget.feedback))
            }
            is Knob -> {
                put(
                    "config",
                    JSONObject().apply {
                        put("step", widget.config.stepDegrees)
                        put("cw", widget.config.cw?.let { writeBinding(it) } ?: JSONObject.NULL)
                        put("ccw", widget.config.ccw?.let { writeBinding(it) } ?: JSONObject.NULL)
                    },
                )
                if (!widget.feedback.isEmpty) put("feedback", writeFeedback(widget.feedback))
            }
            is Wheel -> {
                put(
                    "config",
                    JSONObject().apply {
                        put("orientation", widget.config.orientation)
                        put("step", widget.config.stepDp)
                        put("positive", widget.config.positive?.let { writeBinding(it) } ?: JSONObject.NULL)
                        put("negative", widget.config.negative?.let { writeBinding(it) } ?: JSONObject.NULL)
                    },
                )
                if (!widget.feedback.isEmpty) put("feedback", writeFeedback(widget.feedback))
            }
            is Joystick -> {
                put(
                    "config",
                    JSONObject().apply {
                        put("deadZone", widget.config.deadZonePercent)
                        // 输出模式（0.23.0 可加性）：缺省 keys=按键绑定
                        put("output", widget.config.output)
                        // 槽位=绑定对象 {"key":N}|{"gamepad":N}（0.22.0），0=未绑定（沿用 0.14.0 旧 int 约定）
                        put("up", widget.config.up?.let { writeHeldBinding(it) } ?: 0)
                        put("down", widget.config.down?.let { writeHeldBinding(it) } ?: 0)
                        put("left", widget.config.left?.let { writeHeldBinding(it) } ?: 0)
                        put("right", widget.config.right?.let { writeHeldBinding(it) } ?: 0)
                        put("center", widget.config.center?.let { writeHeldBinding(it) } ?: 0)
                    },
                )
            }
            // 任务栏（0.24.0；0.25.0 追加 config=可加性，缺失=出厂默认，v4 不 bump）
            is Taskbar -> {
                put(
                    "config",
                    JSONObject().apply {
                        put("iconSize", widget.config.iconSizeDp)
                        put("stack", widget.config.stack)
                    },
                )
            }
            // 剪贴板（0.35.0；0.38.0 内嵌列表；0.50.0 追加 config.table 可加性）
            is Clipboard -> {
                put("config", JSONObject().apply {
                    put("table", if (widget.table == 0) "pc" else "android")
                })
            }
            // 文件夹（0.36.0 可加性：config 缺失=默认 dock，v4 不 bump；folderId 仅 card/inline）
            is Folder -> {
                put(
                    "config",
                    JSONObject().apply {
                        put("mode", widget.config.mode)
                        widget.config.folderId?.let { put("folder", it) }
                        put("tap", widget.config.tapAction)
                    },
                )
            }
            // 磁贴板（0.42.0 可加性：config 缺失/board 非法=跟随 PC 默认板；v4 不 bump）
            is TileBoard -> {
                put(
                    "config",
                    JSONObject().apply {
                        widget.config.boardId?.let { put("board", it) }
                    },
                )
            }
        }
    }

    fun parseWidget(obj: JSONObject): CanvasWidget? {
        val id = obj.optLong("id", 0L)
        if (id == 0L) return null
        val rect = parseRect(obj.optJSONObject("rect")) ?: return null
        val shape = if (obj.optString("shape") == ButtonShape.RECT) ButtonShape.RECT else ButtonShape.PILL
        return when (obj.optString("type")) {
            CanvasWidget.TYPE_ACTION -> Action(
                id = id,
                rect = rect,
                shape = shape,
                trigger = parseBinding(obj.optJSONObject("trigger")),
                icon = ResourceRef.parse(obj.optString("icon")),
                feedback = parseFeedback(obj.optJSONObject("feedback")),
            )
            CanvasWidget.TYPE_KNOB -> Knob(
                id = id,
                rect = rect,
                shape = shape,
                config = parseKnobConfig(obj.optJSONObject("config")),
                feedback = parseFeedback(obj.optJSONObject("feedback")),
            )
            CanvasWidget.TYPE_WHEEL -> Wheel(
                id = id,
                rect = rect,
                shape = shape,
                config = parseWheelConfig(obj.optJSONObject("config")),
                feedback = parseFeedback(obj.optJSONObject("feedback")),
            )
            CanvasWidget.TYPE_JOYSTICK -> Joystick(
                id = id,
                rect = rect,
                shape = shape,
                config = parseJoystickConfig(obj.optJSONObject("config")),
            )
            CanvasWidget.TYPE_TASKBAR -> Taskbar(
                id = id,
                rect = rect,
                shape = shape,
                config = parseTaskbarConfig(obj.optJSONObject("config")),
            )
            // 0.50.0：config.table 可加性（缺失=安卓表）；0.35.0 config.tap 读入时忽略
            CanvasWidget.TYPE_CLIPBOARD -> Clipboard(
                id = id,
                rect = rect,
                shape = shape,
                table = if (obj.optJSONObject("config")
                        ?.optString("table", "android") == "pc"
                ) 0 else 1,
            )
            CanvasWidget.TYPE_FOLDER -> Folder(
                id = id,
                rect = rect,
                shape = shape,
                config = parseFolderConfig(obj.optJSONObject("config")),
            )
            CanvasWidget.TYPE_TILE_BOARD -> TileBoard(
                id = id,
                rect = rect,
                shape = shape,
                config = parseTileBoardConfig(obj.optJSONObject("config")),
            )
            else -> null
        }
    }

    // ---------- 触发绑定 ----------

    fun writeBinding(binding: HotkeyBinding): JSONObject = when (binding) {
        is HotkeyBinding.Preset -> JSONObject().put(HotkeyBinding.KEY_PRESET, binding.presetId)
        is HotkeyBinding.Custom -> JSONObject().put(HotkeyBinding.KEY_CUSTOM, binding.hotkeyId)
        is HotkeyBinding.Gamepad -> JSONObject().put(HotkeyBinding.KEY_GAMEPAD, binding.buttonId)
    }

    /** 按住绑定写出（0.22.0）：摇杆槽位对象形式 {"key":N}|{"gamepad":N}。 */
    fun writeHeldBinding(binding: HeldBinding): JSONObject = when (binding) {
        is HeldBinding.Key -> JSONObject().put(HeldBinding.KEY_KEY, binding.usage)
        is HeldBinding.Gamepad -> JSONObject().put(HeldBinding.KEY_GAMEPAD, binding.buttonId)
    }

    /** 解析触发绑定对象（{"preset":N}|{"custom":id}|{"gamepad":N}）；缺对象/缺键/畸形返回 null。 */
    fun parseBinding(obj: JSONObject?): HotkeyBinding? {
        if (obj == null) return null
        return when {
            obj.has(HotkeyBinding.KEY_PRESET) ->
                HotkeyBinding.fromJsonKeys(HotkeyBinding.KEY_PRESET, obj.optLong(HotkeyBinding.KEY_PRESET, 0L))
            obj.has(HotkeyBinding.KEY_CUSTOM) ->
                HotkeyBinding.fromJsonKeys(HotkeyBinding.KEY_CUSTOM, obj.optLong(HotkeyBinding.KEY_CUSTOM, 0L))
            obj.has(HotkeyBinding.KEY_GAMEPAD) ->
                HotkeyBinding.fromJsonKeys(HotkeyBinding.KEY_GAMEPAD, obj.optLong(HotkeyBinding.KEY_GAMEPAD, 0L))
            else -> null
        }
    }

    // ---------- 触发反馈 ----------

    fun writeFeedback(feedback: TriggerFeedback): JSONObject = JSONObject().apply {
        feedback.sound?.let { put("sound", it.toTag()) }
        feedback.soundGain?.let { put("soundGain", it.toDouble()) }
        feedback.vibration?.let { put("vibration", it.toTag()) }
        feedback.vibeGain?.let { put("vibeGain", it.toDouble()) }
    }

    fun parseFeedback(obj: JSONObject?): TriggerFeedback {
        if (obj == null) return TriggerFeedback()
        return TriggerFeedback(
            sound = ResourceRef.parse(obj.optString("sound")),
            soundGain = parseGain(obj, "soundGain"),
            vibration = ResourceRef.parse(obj.optString("vibration")),
            vibeGain = parseGain(obj, "vibeGain"),
        ).normalized()
    }

    /** 组件增益解析：缺失/null 回 null=跟随全局；NaN 视为未配置、超界钳制 0..1（沿用 0.15.4 语义）。 */
    private fun parseGain(obj: JSONObject, key: String): Float? {
        if (!obj.has(key) || obj.isNull(key)) return null
        val v = obj.optDouble(key, Double.NaN).toFloat()
        return if (v.isNaN()) null else v.coerceIn(0f, 1f)
    }

    // ---------- 几何与配置 ----------

    fun writeRect(rect: LayoutRect): JSONObject = JSONObject().apply {
        put("x", rect.x.toDouble())
        put("y", rect.y.toDouble())
        put("w", rect.w.toDouble())
        put("h", rect.h.toDouble())
    }

    fun parseRect(obj: JSONObject?): LayoutRect? {
        if (obj == null) return null
        val x = obj.optDouble("x", Double.NaN).toFloat()
        val y = obj.optDouble("y", Double.NaN).toFloat()
        val w = obj.optDouble("w", Double.NaN).toFloat()
        val h = obj.optDouble("h", Double.NaN).toFloat()
        if (floatArrayOf(x, y, w, h).any { it.isNaN() || !it.isFinite() }) return null
        return LayoutRect(x, y, w, h)
    }

    /** 解析旋钮配置：块缺失/畸形回退出厂默认（预绑定音量+/−），step 钳制、绑定畸形置空。 */
    private fun parseKnobConfig(obj: JSONObject?): KnobConfig {
        if (obj == null) return KnobConfig.DEFAULT
        return KnobConfig(
            stepDegrees = obj.optInt("step", KnobConfig.DEFAULT_STEP_DEGREES)
                .coerceIn(KnobConfig.STEP_MIN_DEGREES, KnobConfig.STEP_MAX_DEGREES),
            cw = parseBinding(obj.optJSONObject("cw")),
            ccw = parseBinding(obj.optJSONObject("ccw")),
        )
    }

    /** 解析滚轮配置：块缺失/畸形回退出厂默认，step 钳制、朝向非法回退纵向。 */
    private fun parseWheelConfig(obj: JSONObject?): WheelConfig {
        if (obj == null) return WheelConfig.DEFAULT
        val orientation = when (obj.optString("orientation")) {
            WheelOrientation.VERTICAL -> WheelOrientation.VERTICAL
            WheelOrientation.HORIZONTAL -> WheelOrientation.HORIZONTAL
            else -> WheelConfig.DEFAULT.orientation
        }
        return WheelConfig(
            orientation = orientation,
            stepDp = obj.optInt("step", WheelConfig.DEFAULT_STEP_DP)
                .coerceIn(WheelConfig.STEP_MIN_DP, WheelConfig.STEP_MAX_DP),
            positive = parseBinding(obj.optJSONObject("positive")),
            negative = parseBinding(obj.optJSONObject("negative")),
        )
    }

    /** 解析摇杆配置：块缺失回退出厂默认（预绑 WASD），deadZone 钳制、绑定无效置空（该向无操作不丢组件）。
     *  槽位双格式（0.22.0）：旧版 int（usage，0=未绑定）兼容读取、升级不重置，新版为绑定对象；
     *  output（0.23.0 可加性）缺失/非法回退按键模式。 */
    /** 任务栏配置解析（0.25.0 可加性：config 缺失/畸形=出厂默认，iconSize 越界钳制）。 */
    private fun parseTaskbarConfig(obj: JSONObject?): TaskbarConfig {
        if (obj == null) return TaskbarConfig.DEFAULT
        return TaskbarConfig(
            iconSizeDp = obj.optInt("iconSize", TaskbarConfig.DEFAULT_ICON_SIZE_DP),
            stack = obj.optBoolean("stack", TaskbarConfig.DEFAULT_STACK),
        ).normalized()
    }

    /**
     * 文件夹配置解析（0.36.0 可加性：config 缺失/畸形=默认 dock；mode/tap 未知回退；
     * folderId 非 32 位 hex 视为 null=跟随第一个文件夹）。
     */
    private fun parseFolderConfig(obj: JSONObject?): FolderConfig {
        if (obj == null) return FolderConfig.DEFAULT
        return FolderConfig(
            mode = obj.optString("mode", FolderConfig.MODE_DOCK),
            folderId = obj.optString("folder", "").takeIf { it.isNotEmpty() },
            tapAction = obj.optString("tap", FolderConfig.TAP_OPEN),
        ).normalized()
    }

    /** 磁贴板配置解析（0.42.0 可加性：config/board 缺失或非法=跟随 PC 默认板）。 */
    private fun parseTileBoardConfig(obj: JSONObject?): TileBoardConfig {
        if (obj == null) return TileBoardConfig.DEFAULT
        return TileBoardConfig(
            boardId = obj.optString("board", "").takeIf { it.isNotEmpty() },
        ).normalized()
    }

    private fun parseJoystickConfig(obj: JSONObject?): JoystickConfig {
        if (obj == null) return JoystickConfig.DEFAULT
        return JoystickConfig(
            deadZonePercent = obj.optInt("deadZone", JoystickConfig.DEFAULT_DEAD_ZONE_PERCENT)
                .coerceIn(JoystickConfig.DEAD_ZONE_MIN_PERCENT, JoystickConfig.DEAD_ZONE_MAX_PERCENT),
            output = if (obj.optString("output") == JoystickOutput.GAMEPAD_AXIS) {
                JoystickOutput.GAMEPAD_AXIS
            } else {
                JoystickOutput.KEYS
            },
            up = parseHeldSlot(obj, "up"),
            down = parseHeldSlot(obj, "down"),
            left = parseHeldSlot(obj, "left"),
            right = parseHeldSlot(obj, "right"),
            center = parseHeldSlot(obj, "center"),
        )
    }

    /** 摇杆槽位解析（双格式）：对象→按住绑定；旧版 int（0=未绑定）→单键；畸形/值域无效→null。 */
    private fun parseHeldSlot(obj: JSONObject, key: String): HeldBinding? {
        if (obj.isNull(key)) return null
        obj.optJSONObject(key)?.let { return parseHeldBinding(it) }
        val usage = obj.optInt(key, 0)
        return if (usage != 0 && JoystickKeys.isValid(usage)) HeldBinding.Key(usage) else null
    }

    /** 解析按住绑定对象（{"key":N}|{"gamepad":N}）；缺对象/缺键/值域无效返回 null。 */
    private fun parseHeldBinding(obj: JSONObject): HeldBinding? = when {
        obj.has(HeldBinding.KEY_KEY) -> {
            val usage = obj.optInt(HeldBinding.KEY_KEY, 0)
            if (usage != 0 && JoystickKeys.isValid(usage)) HeldBinding.Key(usage) else null
        }
        obj.has(HeldBinding.KEY_GAMEPAD) -> {
            val buttonId = obj.optInt(HeldBinding.KEY_GAMEPAD, 0)
            if (ProtocolConsts.GamepadButton.isValid(buttonId)) {
                HeldBinding.Gamepad(buttonId)
            } else {
                null
            }
        }
        else -> null
    }
}
