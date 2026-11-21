package com.simpletouch.feature.workspace

/**
 * 组件工厂（0.18.0；0.19.0 落位升级）：新建组件的 id 分配/默认几何/默认落位统一入口——
 * 替代旧 WorkspaceScreen 里 5 处 ButtonWidget 构造点。默认落位走
 * [WorkspaceGeometry.findDropPosition] 智能空位优先（避开既有组件与触摸板），
 * 无空位回退按数量错开（normalizeScheme 兜底钳制）。
 */
object WidgetFactory {

    /** 手势组件新建默认尺寸（画布比例；缩放手柄可再调）。 */
    private const val WHEEL_DEFAULT_W = 0.10f
    private const val WHEEL_DEFAULT_H = 0.30f
    private const val JOYSTICK_DEFAULT_W = 0.12f
    private const val JOYSTICK_DEFAULT_H = 0.20f

    /** 任务栏组件新建默认尺寸（横条 dock，画布比例；缩放手柄可再调）。 */
    private const val TASKBAR_DEFAULT_W = 0.72f
    private const val TASKBAR_DEFAULT_H = 0.12f

    /** picker 选键（预置/自定义绑定）→ 点按组件。 */
    fun action(scheme: LayoutScheme, trigger: HotkeyBinding): Action = Action(
        id = WorkspaceGeometry.newWidgetId(scheme.widgets),
        rect = dropRect(scheme, WorkspaceGeometry.DEFAULT_WIDGET_RECT.w, WorkspaceGeometry.DEFAULT_WIDGET_RECT.h),
        trigger = trigger,
    )

    /** picker 文本行 → 文本输入组件（trigger=null，每方案至多一个由 normalize 保证）。 */
    fun textWidget(scheme: LayoutScheme): Action = Action(
        id = WorkspaceGeometry.newWidgetId(scheme.widgets),
        rect = dropRect(scheme, WorkspaceGeometry.DEFAULT_WIDGET_RECT.w, WorkspaceGeometry.DEFAULT_WIDGET_RECT.h),
        trigger = null,
    )

    /** picker 旋钮行 → 旋钮组件（默认配置=音量+/−，先放置后配置）。 */
    fun knob(scheme: LayoutScheme, config: KnobConfig = KnobConfig.DEFAULT): Knob = Knob(
        id = WorkspaceGeometry.newWidgetId(scheme.widgets),
        rect = dropRect(scheme, WorkspaceGeometry.DEFAULT_WIDGET_RECT.w, WorkspaceGeometry.DEFAULT_WIDGET_RECT.h),
        config = config,
    )

    /** picker 滚轮行 → 滚轮组件（默认纵向长条，先放置后配置）。 */
    fun wheel(scheme: LayoutScheme, config: WheelConfig = WheelConfig.DEFAULT): Wheel = Wheel(
        id = WorkspaceGeometry.newWidgetId(scheme.widgets),
        rect = dropRect(scheme, WHEEL_DEFAULT_W, WHEEL_DEFAULT_H),
        config = config,
    )

    /** picker 摇杆行 → 摇杆组件（默认近似方形圆盘，先放置后配置）。 */
    fun joystick(scheme: LayoutScheme, config: JoystickConfig = JoystickConfig.DEFAULT): Joystick = Joystick(
        id = WorkspaceGeometry.newWidgetId(scheme.widgets),
        rect = dropRect(scheme, JOYSTICK_DEFAULT_W, JOYSTICK_DEFAULT_H),
        config = config,
    )

    /** picker 任务栏行 → 任务栏组件（0.24.0：零配置横条 dock，每方案至多一个由 normalize 保证）。 */
    fun taskbar(scheme: LayoutScheme): Taskbar = Taskbar(
        id = WorkspaceGeometry.newWidgetId(scheme.widgets),
        rect = dropRect(scheme, TASKBAR_DEFAULT_W, TASKBAR_DEFAULT_H),
    )

    /** 默认落位：智能空位优先（占用=既有组件矩形+触摸板），画布满时回退数量错开。 */
    private fun dropRect(scheme: LayoutScheme, w: Float, h: Float): LayoutRect =
        WorkspaceGeometry.findDropPosition(
            occupied = scheme.widgets.map { it.rect } + scheme.touchpad,
            w = w,
            h = h,
            existingCount = scheme.widgets.size,
        )
}
