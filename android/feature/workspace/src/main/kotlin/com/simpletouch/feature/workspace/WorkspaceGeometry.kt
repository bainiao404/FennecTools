package com.simpletouch.feature.workspace

import com.simpletouch.protocol.CustomHotkey

/**
 * 工作台几何约束（0.10.0；0.18.0 适配 sealed 组件模型）：比例坐标的钳制、组件上限与方案规整。
 * 纯 Kotlin 无 Android 依赖，JVM 单测覆盖（WorkspaceGeometryTest）。
 *
 * 所有几何量均为画布比例（x/w 相对宽度、y/h 相对高度）；方案绑定朝向后画布形状稳定，
 * 钳制无需感知像素宽高比。
 */
object WorkspaceGeometry {

    /** 组件最小宽/高（画布比例；2560px 宽 ≈ 154px ≈ 60dp 可点区）。 */
    const val WIDGET_MIN = 0.06f

    /** 组件最大宽/高。 */
    const val WIDGET_MAX = 0.5f

    /** 触摸板最小宽（保可用手势区）。 */
    const val TOUCHPAD_MIN_W = 0.3f

    /** 触摸板最小高（双指滚动/长按拖拽需要纵向空间）。 */
    const val TOUCHPAD_MIN_H = 0.15f

    /** 新建点按组件默认尺寸（画布比例）。 */
    val DEFAULT_WIDGET_RECT = LayoutRect(x = 0.45f, y = 0.1f, w = 0.1f, h = 0.14f)

    /** 每方案组件数上限（预置+自定义+文本+手势组件的自然上限）。 */
    const val MAX_WIDGETS_PER_SCHEME = 27

    /** 方案总数上限。 */
    const val MAX_SCHEMES = 20

    /** 方案名长度上限。 */
    const val MAX_NAME_LENGTH = 20

    /** 触摸板组件在编辑器选择状态中的哨兵 id（组件 id 恒为正，不会冲突）。 */
    const val TOUCHPAD_WIDGET_ID = 0L

    /** 生成方案内未使用的新组件 id（现有最大 id + 1）。 */
    fun newWidgetId(widgets: List<CanvasWidget>): Long = (widgets.maxOfOrNull { it.id } ?: 0L) + 1

    /** 矩形钳制：尺寸先夹到 [minW,minH]..1，再整体收回画布内（x+w≤1、y+h≤1）。 */
    fun clampRect(rect: LayoutRect, minW: Float, minH: Float): LayoutRect {
        val w = rect.w.coerceIn(minW, 1f)
        val h = rect.h.coerceIn(minH, 1f)
        val x = rect.x.coerceIn(0f, 1f - w)
        val y = rect.y.coerceIn(0f, 1f - h)
        return LayoutRect(x, y, w, h)
    }

    /** 组件钳制：几何收回画布内 + 各类型配置归一化（旋钮/滚轮灵敏度、摇杆死区、反馈增益）。 */
    fun clampWidget(widget: CanvasWidget): CanvasWidget = when (widget) {
        is Action -> widget.copy(rect = clampWidgetRect(widget.rect), feedback = widget.feedback.normalized())
        is Knob -> widget.copy(rect = clampWidgetRect(widget.rect), config = widget.config.normalized())
        is Wheel -> widget.copy(rect = clampWidgetRect(widget.rect), config = widget.config.normalized())
        is Joystick -> widget.copy(rect = clampWidgetRect(widget.rect), config = widget.config.normalized())
    }

    private fun clampWidgetRect(rect: LayoutRect): LayoutRect =
        clampRect(rect, WIDGET_MIN, WIDGET_MIN).let {
            LayoutRect(it.x, it.y, it.w.coerceIn(WIDGET_MIN, WIDGET_MAX), it.h.coerceIn(WIDGET_MIN, WIDGET_MAX))
        }

    fun clampTouchpad(rect: LayoutRect): LayoutRect = clampRect(rect, TOUCHPAD_MIN_W, TOUCHPAD_MIN_H)

    /**
     * 方案规整：名称截断、触摸板/全部组件钳制、同方案去重（[CanvasWidget.dedupKey]：
     * 预置/自定义按绑定值、文本组件全方案唯一、手势组件按自身 id 永不塌缩）、组件数截断。
     * settings.json 加载与编辑态保存统一走此入口。
     */
    fun normalizeScheme(scheme: LayoutScheme): LayoutScheme = scheme.copy(
        name = scheme.name.trim().take(MAX_NAME_LENGTH).ifEmpty { "未命名" },
        touchpad = clampTouchpad(scheme.touchpad),
        widgets = scheme.widgets
            .distinctBy { it.dedupKey }
            .take(MAX_WIDGETS_PER_SCHEME)
            .map { clampWidget(it) },
    )

    /** 过滤孤儿组件：自定义键引用在 [customHotkeys] 中无定义的 Action（其余组件恒保留）。 */
    fun filterOrphans(widgets: List<CanvasWidget>, customHotkeys: List<CustomHotkey>): List<CanvasWidget> {
        val customIds = customHotkeys.map { it.id }.toSet()
        return widgets.filterNot {
            it is Action && it.trigger is HotkeyBinding.Custom && it.trigger.hotkeyId !in customIds
        }
    }
}
