package com.simpletouch.feature.workspace

/**
 * 组件工厂（0.18.0）：新建组件的 id 分配/默认几何/默认落位统一入口——
 * 替代旧 WorkspaceScreen 里 5 处 ButtonWidget 构造点（picker 预置/自定义/文本 +
 * 旋钮/滚轮/摇杆弹层确认）。默认落位按已有数量错开避免堆叠（normalizeScheme 兜底钳制）。
 */
object WidgetFactory {

    /** 手势组件新建默认尺寸（画布比例；宽/高滑杆可再调）。 */
    private const val WHEEL_DEFAULT_W = 0.10f
    private const val WHEEL_DEFAULT_H = 0.30f
    private const val JOYSTICK_DEFAULT_W = 0.12f
    private const val JOYSTICK_DEFAULT_H = 0.20f

    /** picker 选键（预置/自定义绑定）→ 点按组件。 */
    fun action(existing: List<CanvasWidget>, trigger: HotkeyBinding): Action = Action(
        id = WorkspaceGeometry.newWidgetId(existing),
        rect = defaultRect(existing, WorkspaceGeometry.DEFAULT_WIDGET_RECT.w, WorkspaceGeometry.DEFAULT_WIDGET_RECT.h),
        trigger = trigger,
    )

    /** picker 文本行 → 文本输入组件（trigger=null，每方案至多一个由 normalize 保证）。 */
    fun textWidget(existing: List<CanvasWidget>): Action = Action(
        id = WorkspaceGeometry.newWidgetId(existing),
        rect = defaultRect(existing, WorkspaceGeometry.DEFAULT_WIDGET_RECT.w, WorkspaceGeometry.DEFAULT_WIDGET_RECT.h),
        trigger = null,
    )

    /** 旋钮配置弹层确认 → 旋钮组件。 */
    fun knob(existing: List<CanvasWidget>, config: KnobConfig): Knob = Knob(
        id = WorkspaceGeometry.newWidgetId(existing),
        rect = defaultRect(existing, WorkspaceGeometry.DEFAULT_WIDGET_RECT.w, WorkspaceGeometry.DEFAULT_WIDGET_RECT.h),
        config = config,
    )

    /** 滚轮配置弹层确认 → 滚轮组件（默认纵向长条）。 */
    fun wheel(existing: List<CanvasWidget>, config: WheelConfig): Wheel = Wheel(
        id = WorkspaceGeometry.newWidgetId(existing),
        rect = defaultRect(existing, WHEEL_DEFAULT_W, WHEEL_DEFAULT_H),
        config = config,
    )

    /** 摇杆配置弹层确认 → 摇杆组件（默认近似方形圆盘）。 */
    fun joystick(existing: List<CanvasWidget>, config: JoystickConfig): Joystick = Joystick(
        id = WorkspaceGeometry.newWidgetId(existing),
        rect = defaultRect(existing, JOYSTICK_DEFAULT_W, JOYSTICK_DEFAULT_H),
        config = config,
    )

    /** 默认落位：按已有组件数量错开，避免新组件堆叠（钳制在 normalizeScheme 统一收口）。 */
    private fun defaultRect(existing: List<CanvasWidget>, w: Float, h: Float): LayoutRect {
        val count = existing.size
        return LayoutRect(
            x = 0.45f + (count % 4) * 0.11f,
            y = 0.08f + (count % 3) * 0.22f,
            w = w,
            h = h,
        )
    }
}
