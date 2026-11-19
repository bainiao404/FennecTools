package com.simpletouch.feature.workspace

import com.simpletouch.protocol.ProtocolConsts

/**
 * 工作台布局方案数据模型（0.10.0）。
 *
 * 设计要点：
 * - 方案绑定单场景朝向（[SchemeOrientation]）：激活方案时设备锁定到该朝向
 *   （MainActivity requestedOrientation），因此坐标无需存双份、旋转不产生形变
 * - 所有几何量为画布比例（0..1）：x/w 相对画布宽度、y/h 相对画布高度，
 *   由 WorkspaceScreen 的 BoxWithConstraints 换算为像素
 * - 触摸板与快捷键按钮都是画布组件：触摸板每方案有且仅有一个（不可删除），
 *   按钮 z 序=列表顺序（后加的在上层）
 * - 持久化在 settings.json（version=3，见 app SettingsStore；畸形数据解析时跳过+钳制）
 */
enum class SchemeOrientation { LANDSCAPE, PORTRAIT }

/** 按钮组件形状（v1 二选：胶囊/方角；颜色跟随主题）。 */
object ButtonShape {
    const val PILL = "pill"
    const val RECT = "rect"
    val ALL = listOf(PILL, RECT)
}

/** 按钮组件种类：refId 语义随 kind 而定。 */
object ButtonKind {
    /** 预置键：refId = HOTKEY presetId（ProtocolConsts.HotkeyPreset，0x22 旧路径）。 */
    const val PRESET = "preset"

    /** 自定义键：refId = CustomHotkey.id（HOTKEY_KEYS 0x23 直传）。 */
    const val CUSTOM = "custom"

    /** 文本输入（0.11.0）：点按弹出底部输入层直注 TEXT；refId 恒为哨兵值，每方案至多一个。 */
    const val TEXT = "text"

    /**
     * 旋钮（0.12.0）：绕组件中心旋转，按方向触发绑定按键（顺/逆时针各绑一键）；
     * refId=创建时的 widget id（方案内唯一、无外部语义——配合 (kind, refId) 去重
     * 不塌缩多个旋钮），配置在 [ButtonWidget.knob]。
     */
    const val KNOB = "knob"

    /**
     * 滚轮（0.13.0）：沿组件轴向拖动，每滑过固定距离按滚动方向触发绑定按键
     * （正/负向各绑一键，纵向上/下、横向左/右）；refId=创建时的 widget id（同旋钮，
     * 方案内唯一、可多个），配置在 [ButtonWidget.wheel]。
     */
    const val WHEEL = "wheel"

    /**
     * 方向摇杆（0.14.0）：从中心推向 8 方位，**按住式**语义——推住方向=绑定按键按下
     * （KEY 0x20 down/up，真 WASD 手感）、回中/松手=抬起；4 向绑定（上/下/左/右各一单键）
     * + 斜向=相邻两键组合（推左上=按住 上+左 两键）；中心圆可另绑一键（按住中心）。
     * refId=创建时的 widget id（同旋钮，方案内唯一、可多个），配置在 [ButtonWidget.joystick]。
     */
    const val JOYSTICK = "joystick"
}

/** 旋钮方向绑定（0.12.0；0.13.0 起滚轮方向绑定共用）：[kind] 限 preset/custom，refId 语义与画布按钮一致。 */
data class KnobBinding(val kind: String, val refId: Long)

/** 滚轮组件轴向（0.13.0）：纵向=上下拖动、横向=左右拖动。 */
object WheelOrientation {
    const val VERTICAL = "vertical"
    const val HORIZONTAL = "horizontal"
}

/**
 * 旋钮组件配置（0.12.0）：[stepDegrees]=触发灵敏度（每转过 N° 触发一次方向绑定按键，
 * 手抬起后重置当前段已走弧度）；[cw]/[ccw]=顺/逆时针绑定，null=该向不触发。
 */
data class KnobConfig(
    val stepDegrees: Int = DEFAULT_STEP_DEGREES,
    val cw: KnobBinding? = DEFAULT.cw,
    val ccw: KnobBinding? = DEFAULT.ccw,
) {
    /** step 钳制到合法域（settings.json 解析与编辑输入统一走此兜底）。 */
    fun normalized(): KnobConfig = copy(stepDegrees = stepDegrees.coerceIn(STEP_MIN_DEGREES, STEP_MAX_DEGREES))

    companion object {
        const val STEP_MIN_DEGREES = 5
        const val STEP_MAX_DEGREES = 90
        const val DEFAULT_STEP_DEGREES = 15

        /** 出厂默认配置：预绑定 音量+（顺时针）/音量−（逆时针），开箱即用、可改绑。 */
        val DEFAULT = KnobConfig(
            stepDegrees = DEFAULT_STEP_DEGREES,
            cw = KnobBinding(ButtonKind.PRESET, ProtocolConsts.HotkeyPreset.VOLUME_UP.toLong()),
            ccw = KnobBinding(ButtonKind.PRESET, ProtocolConsts.HotkeyPreset.VOLUME_DOWN.toLong()),
        )
    }
}

/**
 * 滚轮组件配置（0.13.0）：[stepDp]=触发灵敏度（每沿轴滑过 N dp 触发一次方向绑定按键，
 * 手抬起后重置当前段已走距离）；[positive]/[negative]=方向绑定，null=该向不触发。
 * 方向语义：纵向 向上=正/向下=负、横向 向左=正/向右=负（轴向取负号，朝起点方向为正），
 * 切换朝向时两槽绑定保留、仅配置弹层行标签随朝向变化。
 */
data class WheelConfig(
    val orientation: String = WheelOrientation.VERTICAL,
    val stepDp: Int = DEFAULT_STEP_DP,
    val positive: KnobBinding? = DEFAULT.positive,
    val negative: KnobBinding? = DEFAULT.negative,
) {
    /** step 钳制到合法域、orientation 非法回退纵向（settings.json 解析与编辑输入统一走此兜底）。 */
    fun normalized(): WheelConfig = copy(
        orientation = if (orientation == WheelOrientation.HORIZONTAL) WheelOrientation.HORIZONTAL else WheelOrientation.VERTICAL,
        stepDp = stepDp.coerceIn(STEP_MIN_DP, STEP_MAX_DP),
    )

    companion object {
        const val STEP_MIN_DP = 16
        const val STEP_MAX_DP = 96
        const val DEFAULT_STEP_DP = 32

        /** 出厂默认配置：预绑定 音量+（向上/向左）/音量−（向下/向右），开箱即用、可改绑。 */
        val DEFAULT = WheelConfig(
            orientation = WheelOrientation.VERTICAL,
            stepDp = DEFAULT_STEP_DP,
            positive = KnobBinding(ButtonKind.PRESET, ProtocolConsts.HotkeyPreset.VOLUME_UP.toLong()),
            negative = KnobBinding(ButtonKind.PRESET, ProtocolConsts.HotkeyPreset.VOLUME_DOWN.toLong()),
        )
    }
}

/**
 * 方向摇杆组件配置（0.14.0）：[deadZonePercent]=死区半径占组件短边半宽的百分比
 * （推入死区内=回中不触发，防误触）；[up]/[down]/[left]/[right]/[center]=各向绑定的
 * 单键 HID usage（Keyboard 页，取值域见 [JoystickKeys]），null=该向不触发。
 *
 * 键位语义为**按住式**（推住方向=按键按下、回中/松手=抬起），出厂默认预绑 WASD
 * （上=W、下=S、左=A、右=D）开箱即用、可改绑；斜向（NE/SE/SW/NW）无需配置，
 * 自动展开为相邻两向的组合键（推左上=按住 上+左）。
 */
data class JoystickConfig(
    val deadZonePercent: Int = DEFAULT_DEAD_ZONE_PERCENT,
    val up: Int? = DEFAULT_UP,
    val down: Int? = DEFAULT_DOWN,
    val left: Int? = DEFAULT_LEFT,
    val right: Int? = DEFAULT_RIGHT,
    val center: Int? = null,
) {
    /** deadZone 钳制到合法域；usage 合法性由触发/解析路径校验（无效视为未绑定）。 */
    fun normalized(): JoystickConfig = copy(
        deadZonePercent = deadZonePercent.coerceIn(DEAD_ZONE_MIN_PERCENT, DEAD_ZONE_MAX_PERCENT),
    )

    companion object {
        const val DEAD_ZONE_MIN_PERCENT = 10
        const val DEAD_ZONE_MAX_PERCENT = 50
        const val DEFAULT_DEAD_ZONE_PERCENT = 25

        /** 出厂默认键位（HID usage，Keyboard 页）：W/A/S/D（与 PC HidToVk 字母段一致）。 */
        const val DEFAULT_UP = 0x1A      // W
        const val DEFAULT_DOWN = 0x16    // S
        const val DEFAULT_LEFT = 0x04    // A
        const val DEFAULT_RIGHT = 0x07   // D

        /** 出厂默认配置：预绑定 WASD，中心不绑定（纯回中死区）。 */
        val DEFAULT = JoystickConfig(
            deadZonePercent = DEFAULT_DEAD_ZONE_PERCENT,
            up = DEFAULT_UP,
            down = DEFAULT_DOWN,
            left = DEFAULT_LEFT,
            right = DEFAULT_RIGHT,
            center = null,
        )
    }
}

/** 画布矩形（比例坐标）。 */
data class LayoutRect(val x: Float, val y: Float, val w: Float, val h: Float)

/** 快捷键按钮组件（王者式可摆位按键）。 */
data class ButtonWidget(
    val id: Long,
    val kind: String,
    val refId: Long,
    val shape: String = ButtonShape.PILL,
    val x: Float,
    val y: Float,
    val w: Float,
    val h: Float,
    /** 旋钮配置（0.12.0）：仅 kind=[ButtonKind.KNOB] 非空。 */
    val knob: KnobConfig? = null,
    /** 滚轮配置（0.13.0）：仅 kind=[ButtonKind.WHEEL] 非空。 */
    val wheel: WheelConfig? = null,
    /** 方向摇杆配置（0.14.0）：仅 kind=[ButtonKind.JOYSTICK] 非空。 */
    val joystick: JoystickConfig? = null,
    /**
     * 触发音效（0.15.0）：运行态点按发送成功后本地播放的音效标识，null=静音。
     * 内置音效 `builtin:<名>`（SoundEffectPlayer 内置表）、自定义 `file:<文件名>`
     * （app filesDir/sounds/ 导入文件）；对 kind=preset/custom（点按）与 knob/wheel
     * （0.15.2 手势触发，单事件一次——多格连发只播一声）语义有效，joystick（按住式
     * 无触发沿）/text 不播。标识无效时播放静默跳过，不影响组件与触发链路。
     */
    val sound: String? = null,
    /**
     * 组件音效音量（0.15.4，0..1）：null=跟随设置页全局音量；配置后覆盖全局
     * （试听与触发同源）。仅 [sound] 非空时有实际语义（静音组件的音量配置无副作用）。
     */
    val soundVolume: Float? = null,
    /**
     * 自定义图标（0.16.0）：非空时画布渲染图标替代文字标签，null=文字标签（现行为）。
     * 内置图标 `builtin:<名>`（BuiltinIcons 内置表，矢量随主题色着色）、自定义
     * `file:<文件名>`（app filesDir/icons/ 导入图片，原样显示）；对 kind=preset/custom
     * 与 text（点按语义按钮，ICON_WIDGET_KINDS）语义有效，旋钮/滚轮/摇杆有专属视觉
     * 不参与。标识无效/文件被删/解码失败时渲染回退文字标签，不影响组件与触发链路。
     */
    val icon: String? = null,
    /**
     * 触发震动（0.17.0）：运行态触发发送成功后本地震动的模式标识，null=不震。
     * 内置模式 `builtin:<名>`（VibrationPlayer 内置表）、自定义 `file:<文件名>`
     * （app filesDir/vibes/ 编辑器保存的波形文件）；对 kind=preset/custom（点按）
     * 与 knob/wheel（手势触发，单事件一次——多格连发只震一次）语义有效，joystick
     * （按住式无触发沿）/text 不震。标识无效时静默跳过，不影响组件与触发链路。
     */
    val vibration: String? = null,
    /**
     * 组件震动强度（0.17.0，0..1）：null=跟随设置页全局强度；配置后覆盖全局
     * （试震与触发同源）。仅 [vibration] 非空时有实际语义（不震组件的强度配置无副作用）。
     */
    val vibrationIntensity: Float? = null,
) {
    val rect: LayoutRect get() = LayoutRect(x, y, w, h)
}

/**
 * 震动波形段（0.17.0）：自定义震动模式的最小编排单元——[durationMs] 持续时长
 * （10..1000ms）、[amplitude] 振幅（0..255，0=停顿段）。纯数据模型，编辑器
 * （VibePickSheet）与播放器（app VibrationPlayer，序列化为 filesDir/vibes/ 目录 JSON）共用。
 */
data class VibeSegment(val durationMs: Int, val amplitude: Int) {
    /** 钳制到合法域（编辑输入与 settings 外部文件解析统一走此兜底）。 */
    fun normalized(): VibeSegment = copy(
        durationMs = durationMs.coerceIn(DURATION_MIN_MS, DURATION_MAX_MS),
        amplitude = amplitude.coerceIn(AMPLITUDE_MIN, AMPLITUDE_MAX),
    )

    val isPause: Boolean get() = amplitude <= 0

    companion object {
        const val DURATION_MIN_MS = 10
        const val DURATION_MAX_MS = 1000
        const val AMPLITUDE_MIN = 0
        const val AMPLITUDE_MAX = 255

        /** 单模式段数上限（编辑器「添加段」禁用阈值 + app 层保存/解析拒绝阈值，两侧同源）。 */
        const val MAX_SEGMENTS = 12

        /** 单模式总时长上限 ms（编辑器提示 + app 层保存/解析拒绝阈值，两侧同源）。 */
        const val MAX_TOTAL_MS = 3000
    }
}

/**
 * 工作台布局方案：触摸板 + 快捷键按钮集合，绑定 [orientation] 场景朝向。
 */
data class LayoutScheme(
    val id: Long,
    val name: String,
    val orientation: SchemeOrientation,
    val touchpad: LayoutRect,
    val buttons: List<ButtonWidget>,
)
