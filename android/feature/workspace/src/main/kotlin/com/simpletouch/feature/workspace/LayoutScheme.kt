package com.simpletouch.feature.workspace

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
) {
    val rect: LayoutRect get() = LayoutRect(x, y, w, h)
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
