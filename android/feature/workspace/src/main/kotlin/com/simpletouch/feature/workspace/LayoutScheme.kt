package com.simpletouch.feature.workspace

/**
 * 工作台布局方案数据模型（0.10.0 引入；0.18.0 重构为 sealed 多态组件，见 [CanvasWidget]；
 * 0.27.0 引入方案内多页画布，见 [CanvasPage]）。
 *
 * 设计要点：
 * - 方案绑定单场景朝向（[SchemeOrientation]）：激活方案时设备锁定到该朝向
 *   （MainActivity requestedOrientation），因此坐标无需存双份、旋转不产生形变
 * - 所有几何量为画布比例（0..1）：x/w 相对画布宽度、y/h 相对画布高度，
 *   由 WorkspaceScreen 的 BoxWithConstraints 换算为像素
 * - 触摸板与快捷键组件都是画布组件；0.27.0 起方案含 1..N 页（[CanvasPage]），
 *   每页各自持有触摸板矩形与组件，运行态横向翻页切换
 * - 持久化在 settings.json（version=4，序列化在本模块 [WidgetJson]；畸形数据解析时
 *   跳过+钳制，旧版本文件整体重置不迁移；页结构双格式兼容——无 pages 键=单页）
 */
enum class SchemeOrientation { LANDSCAPE, PORTRAIT }

/** 组件形状（v1 二选：胶囊/方角；颜色跟随主题）。 */
object ButtonShape {
    const val PILL = "pill"
    const val RECT = "rect"
    val ALL = listOf(PILL, RECT)
}

/** 滚轮组件轴向（0.13.0）：纵向=上下拖动、横向=左右拖动。 */
object WheelOrientation {
    const val VERTICAL = "vertical"
    const val HORIZONTAL = "horizontal"
}

/**
 * 摇杆输出模式（0.23.0，二选互斥）：[KEYS]=按住式按键绑定（五槽位生效，0.14.0 语义）；
 * [GAMEPAD_AXIS]=虚拟手柄左摇杆轴（连续模拟量，五槽位不生效——连续量与边沿按键语义不可混用）。
 */
object JoystickOutput {
    const val KEYS = "keys"
    const val GAMEPAD_AXIS = "gamepadAxis"
}

/**
 * 旋钮组件配置（0.12.0）：[stepDegrees]=触发灵敏度（每转过 N° 触发一次方向绑定按键，
 * 手抬起后重置当前段已走弧度）；[cw]/[ccw]=顺/逆时针绑定（[HotkeyBinding]），null=该向不触发。
 */
data class KnobConfig(
    val stepDegrees: Int = DEFAULT_STEP_DEGREES,
    val cw: HotkeyBinding? = DEFAULT.cw,
    val ccw: HotkeyBinding? = DEFAULT.ccw,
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
            cw = HotkeyBinding.Preset(com.simpletouch.protocol.ProtocolConsts.HotkeyPreset.VOLUME_UP),
            ccw = HotkeyBinding.Preset(com.simpletouch.protocol.ProtocolConsts.HotkeyPreset.VOLUME_DOWN),
        )
    }
}

/**
 * 滚轮组件配置（0.13.0）：[stepDp]=触发灵敏度（每沿轴滑过 N dp 触发一次方向绑定按键，
 * 手抬起后重置当前段已走距离）；[positive]/[negative]=方向绑定（[HotkeyBinding]），null=该向不触发。
 * 方向语义：纵向 向上=正/向下=负、横向 向左=正/向右=负（轴向取负号，朝起点方向为正），
 * 切换朝向时两槽绑定保留、仅配置弹层行标签随朝向变化。
 */
data class WheelConfig(
    val orientation: String = WheelOrientation.VERTICAL,
    val stepDp: Int = DEFAULT_STEP_DP,
    val positive: HotkeyBinding? = DEFAULT.positive,
    val negative: HotkeyBinding? = DEFAULT.negative,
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
            positive = HotkeyBinding.Preset(com.simpletouch.protocol.ProtocolConsts.HotkeyPreset.VOLUME_UP),
            negative = HotkeyBinding.Preset(com.simpletouch.protocol.ProtocolConsts.HotkeyPreset.VOLUME_DOWN),
        )
    }
}

/**
 * 方向摇杆组件配置（0.14.0；0.22.0 槽位类型化、0.23.0 输出模式）：[deadZonePercent]=死区
 * 半径占组件短边半宽的百分比（推入死区内=回中不触发，防误触；轴模式下为轴值低端死区）；
 * [up]/[down]/[left]/[right]/[center]=各向绑定（[HeldBinding]：单键 HID usage 或手柄按键
 * 按住式），null=该向不触发（仅 [JoystickOutput.KEYS] 模式生效）；[output]=输出模式
 * （[JoystickOutput]，0.23.0 起二选互斥）。
 *
 * KEYS 模式语义为**按住式**（推住方向=按键按下、回中/松手=抬起），出厂默认预绑 WASD
 * （上=W、下=S、左=A、右=D）开箱即用、可改绑；斜向（NE/SE/SW/NW）无需配置，
 * 自动展开为相邻两向的组合键（推左上=按住 上+左）。
 */
data class JoystickConfig(
    val deadZonePercent: Int = DEFAULT_DEAD_ZONE_PERCENT,
    val output: String = JoystickOutput.KEYS,
    val up: HeldBinding? = HeldBinding.Key(DEFAULT_UP),
    val down: HeldBinding? = HeldBinding.Key(DEFAULT_DOWN),
    val left: HeldBinding? = HeldBinding.Key(DEFAULT_LEFT),
    val right: HeldBinding? = HeldBinding.Key(DEFAULT_RIGHT),
    val center: HeldBinding? = null,
) {
    /** deadZone 钳制到合法域、output 非法回退按键模式；绑定合法性由触发/解析路径校验。 */
    fun normalized(): JoystickConfig = copy(
        deadZonePercent = deadZonePercent.coerceIn(DEAD_ZONE_MIN_PERCENT, DEAD_ZONE_MAX_PERCENT),
        output = if (output == JoystickOutput.GAMEPAD_AXIS) JoystickOutput.GAMEPAD_AXIS else JoystickOutput.KEYS,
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

        /** 出厂默认配置：预绑定 WASD（单键按住），中心不绑定（纯回中死区）。 */
        val DEFAULT = JoystickConfig(
            deadZonePercent = DEFAULT_DEAD_ZONE_PERCENT,
            up = HeldBinding.Key(DEFAULT_UP),
            down = HeldBinding.Key(DEFAULT_DOWN),
            left = HeldBinding.Key(DEFAULT_LEFT),
            right = HeldBinding.Key(DEFAULT_RIGHT),
            center = null,
        )
    }
}

/**
 * 任务栏组件配置（0.25.0，原零配置组件新增显示配置）：[iconSizeDp]=图标格子边长
 * （24–64dp，列/行数由组件宽高与此值换算——组件高度容纳第二行时自动换行为网格布局）；
 * [stack]=同应用多窗口堆叠开关（开启时 iconId 相同的窗口合并为一格+计数角标，点按/
 * 长按弹出组内窗口列表；关闭时每窗口独立一格=0.24.0 平铺行为）。
 */
data class TaskbarConfig(
    val iconSizeDp: Int = DEFAULT_ICON_SIZE_DP,
    val stack: Boolean = DEFAULT_STACK,
) {
    /** iconSize 钳制到合法域（settings.json 解析与编辑输入统一走此兜底）。 */
    fun normalized(): TaskbarConfig = copy(iconSizeDp = iconSizeDp.coerceIn(ICON_SIZE_MIN_DP, ICON_SIZE_MAX_DP))

    companion object {
        const val ICON_SIZE_MIN_DP = 24
        const val ICON_SIZE_MAX_DP = 64
        const val DEFAULT_ICON_SIZE_DP = 40
        const val DEFAULT_STACK = true

        /** 出厂默认配置：40dp 格子+堆叠开启。 */
        val DEFAULT = TaskbarConfig()
    }
}

/**
 * 剪贴板组件配置（0.35.0）：[tapAction] 决定运行态**点按**行为——[TAP_OPEN_SHEET] 打开
 * 历史弹层（默认，防误触直接粘贴），[TAP_PASTE_LATEST] 直接粘贴最新一条；长按始终执行
 * 另一种操作。历史来源/上限由 ClipboardPort 决定（PC → 手机同步历史，最多 50 条）。
 */
data class ClipboardConfig(
    val tapAction: String = TAP_OPEN_SHEET,
) {
    /** 未知值回退默认（settings.json 解析与编辑输入统一走此兜底）。 */
    fun normalized(): ClipboardConfig =
        copy(tapAction = if (tapAction == TAP_PASTE_LATEST) TAP_PASTE_LATEST else TAP_OPEN_SHEET)

    companion object {
        const val TAP_OPEN_SHEET = "sheet"
        const val TAP_PASTE_LATEST = "latest"

        /** 出厂默认：点按打开历史（安全默认），长按直接粘贴最新。 */
        val DEFAULT = ClipboardConfig()
    }
}

/**
 * PC 共享文件夹组件配置（0.36.0）：
 * - [mode]：dock（全部文件夹磁贴）/ card（单文件夹卡片）/ inline（组件内嵌列表）/
 *   shortcut（仅磁贴，点按=PC 资源管理器打开）
 * - [folderId]：仅 card/inline 使用（32 位小写 hex）；null=跟随 PC 配置的第一个文件夹
 * - [tapAction]：非 shortcut 模式下的文件点按动作（open=PC 默认应用 / download / preview）；
 *   长按菜单恒含全部动作
 */
data class FolderConfig(
    val mode: String = MODE_DOCK,
    val folderId: String? = null,
    val tapAction: String = TAP_OPEN,
) {
    fun normalized(): FolderConfig = copy(
        mode = if (mode in MODES) mode else MODE_DOCK,
        folderId = folderId?.trim()?.lowercase()?.takeIf { id ->
            id.length == 32 && id.all { it in '0'..'9' || it in 'a'..'f' }
        },
        tapAction = if (tapAction in TAP_ACTIONS) tapAction else TAP_OPEN,
    )

    companion object {
        const val MODE_DOCK = "dock"
        const val MODE_CARD = "card"
        const val MODE_INLINE = "inline"
        const val MODE_SHORTCUT = "shortcut"

        const val TAP_OPEN = "open"
        const val TAP_DOWNLOAD = "download"
        const val TAP_PREVIEW = "preview"

        val MODES = setOf(MODE_DOCK, MODE_CARD, MODE_INLINE, MODE_SHORTCUT)
        val TAP_ACTIONS = setOf(TAP_OPEN, TAP_DOWNLOAD, TAP_PREVIEW)

        val DEFAULT = FolderConfig()
    }
}

/** 画布矩形（比例坐标）。 */
data class LayoutRect(val x: Float, val y: Float, val w: Float, val h: Float)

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
 * 画布页（0.27.0）：一页=完整迷你画布（触摸板矩形 + 组件集合），方案内横向翻页切换
 * （类安卓桌面分页）。触摸板每页有且仅有一个（不可删除）；组件 z 序=列表顺序（后加的
 * 在上层）；去重/组件上限均以页为域（文本/任务栏每页至多一个、每页 ≤[WorkspaceGeometry.MAX_WIDGETS_PER_PAGE]）。
 */
data class CanvasPage(
    val touchpad: LayoutRect,
    val widgets: List<CanvasWidget> = emptyList(),
)

/**
 * 工作台布局方案：1..N 页画布（[CanvasPage]）+ 场景朝向绑定 [orientation]；组件 id
 * 全方案唯一（跨页分配，见 [WorkspaceGeometry.newWidgetId]），保证编辑寻址/摇杆按住
 * 计数/属性面板跨页不歧义。
 */
data class LayoutScheme(
    val id: Long,
    val name: String,
    val orientation: SchemeOrientation,
    val pages: List<CanvasPage>,
)
