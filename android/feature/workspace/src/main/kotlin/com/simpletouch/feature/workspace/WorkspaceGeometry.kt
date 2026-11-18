package com.simpletouch.feature.workspace

import com.simpletouch.protocol.CustomHotkey

/**
 * 工作台几何约束（0.10.0）：比例坐标的钳制、组件上限与方案规整。
 * 纯 Kotlin 无 Android 依赖，JVM 单测覆盖（WorkspaceGeometryTest）。
 *
 * 所有几何量均为画布比例（x/w 相对宽度、y/h 相对高度）；方案绑定朝向后画布形状稳定，
 * 钳制无需感知像素宽高比。
 */
object WorkspaceGeometry {

    /** 按钮最小宽/高（画布比例；2560px 宽 ≈ 154px ≈ 60dp 可点区）。 */
    const val BUTTON_MIN = 0.06f

    /** 按钮最大宽/高。 */
    const val BUTTON_MAX = 0.5f

    /** 触摸板最小宽（保可用手势区）。 */
    const val TOUCHPAD_MIN_W = 0.3f

    /** 触摸板最小高（双指滚动/长按拖拽需要纵向空间）。 */
    const val TOUCHPAD_MIN_H = 0.15f

    /** 新建按钮默认尺寸（画布比例）。 */
    val DEFAULT_BUTTON_RECT = LayoutRect(x = 0.45f, y = 0.1f, w = 0.1f, h = 0.14f)

    /** 每方案按钮数上限（refId 唯一约束下 11 预置+16 自定义的自然上限）。 */
    const val MAX_BUTTONS_PER_SCHEME = 27

    /** 方案总数上限。 */
    const val MAX_SCHEMES = 20

    /** 方案名长度上限。 */
    const val MAX_NAME_LENGTH = 20

    /** 触摸板组件在编辑器选择状态中的哨兵 id（按钮 id 恒为正，不会冲突）。 */
    const val TOUCHPAD_WIDGET_ID = 0L

    /**
     * 文本输入组件的 refId 哨兵（0.11.0）：refId 无协议语义，恒为该值；
     * 配合 normalizeScheme 的 (kind, refId) 去重实现「每方案至多一个」。
     */
    const val TEXT_WIDGET_REF_ID = 1L

    /** 生成方案内未使用的新按钮组件 id（现有最大 id + 1）。 */
    fun newWidgetId(buttons: List<ButtonWidget>): Long = (buttons.maxOfOrNull { it.id } ?: 0L) + 1

    /** 矩形钳制：尺寸先夹到 [minW,minH]..1，再整体收回画布内（x+w≤1、y+h≤1）。 */
    fun clampRect(rect: LayoutRect, minW: Float, minH: Float): LayoutRect {
        val w = rect.w.coerceIn(minW, 1f)
        val h = rect.h.coerceIn(minH, 1f)
        val x = rect.x.coerceIn(0f, 1f - w)
        val y = rect.y.coerceIn(0f, 1f - h)
        return LayoutRect(x, y, w, h)
    }

    fun clampButton(button: ButtonWidget): ButtonWidget {
        val w = button.w.coerceIn(BUTTON_MIN, BUTTON_MAX)
        val h = button.h.coerceIn(BUTTON_MIN, BUTTON_MAX)
        val r = clampRect(LayoutRect(button.x, button.y, w, h), BUTTON_MIN, BUTTON_MIN)
        val clamped = button.copy(x = r.x, y = r.y, w = r.w, h = r.h)
        // 旋钮/滚轮/摇杆配置钳制兜底（0.12.0/0.13.0/0.14.0：畸形参数在规整路径统一收回合法域）
        return when {
            clamped.knob != null -> clamped.copy(knob = clamped.knob.normalized())
            clamped.wheel != null -> clamped.copy(wheel = clamped.wheel.normalized())
            clamped.joystick != null -> clamped.copy(joystick = clamped.joystick.normalized())
            else -> clamped
        }
    }

    fun clampTouchpad(rect: LayoutRect): LayoutRect = clampRect(rect, TOUCHPAD_MIN_W, TOUCHPAD_MIN_H)

    /**
     * 方案规整：名称截断、触摸板/全部按钮钳制、同方案 refId 去重（保留先出现者）、
     * 按钮数截断到上限。settings.json 加载与编辑态保存统一走此入口。
     */
    fun normalizeScheme(scheme: LayoutScheme): LayoutScheme = scheme.copy(
        name = scheme.name.trim().take(MAX_NAME_LENGTH).ifEmpty { "未命名" },
        touchpad = clampTouchpad(scheme.touchpad),
        buttons = scheme.buttons
            .distinctBy { it.kind to it.refId }
            .take(MAX_BUTTONS_PER_SCHEME)
            .map { clampButton(it) },
    )

    /** 过滤孤儿按钮：custom refId 在 [customHotkeys] 中无定义的组件（预置键恒有效）。 */
    fun filterOrphans(buttons: List<ButtonWidget>, customHotkeys: List<CustomHotkey>): List<ButtonWidget> {
        val customIds = customHotkeys.map { it.id }.toSet()
        return buttons.filter {
            it.kind != ButtonKind.CUSTOM || it.refId in customIds
        }
    }
}
