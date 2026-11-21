package com.simpletouch.feature.workspace

/**
 * 方案组件操作（0.10.0；0.18.0 适配 sealed 组件模型）：编辑态画布对方案做的不可变变换，
 * 全部经 [WorkspaceGeometry] 钳制；纯 Kotlin，JVM 可测。
 *
 * 组件寻址：[WorkspaceGeometry.TOUCHPAD_WIDGET_ID]=触摸板，其余=CanvasWidget.id。
 * 类型相关变换（withKnobConfig 等）以 `is 子类` 守卫——新组件类型接入时按需扩展，
 * 不再有与 kind 常量联动的镜像分支。
 */

/** 平移组件（触摸板或画布组件）：位移为画布比例增量，钳制收回画布内。 */
fun LayoutScheme.moveWidget(id: Long, dxFrac: Float, dyFrac: Float): LayoutScheme {
    if (id == WorkspaceGeometry.TOUCHPAD_WIDGET_ID) {
        val t = touchpad
        return copy(
            touchpad = WorkspaceGeometry.clampTouchpad(
                t.copy(x = t.x + dxFrac, y = t.y + dyFrac)
            )
        )
    }
    val target = widgets.firstOrNull { it.id == id } ?: return this
    val moved = target.withRect(
        target.rect.copy(x = target.rect.x + dxFrac, y = target.rect.y + dyFrac)
    )
    return copy(widgets = widgets.map { if (it.id == id) WorkspaceGeometry.clampWidget(moved) else it })
}

/**
 * 调整组件尺寸（宽/高可独立配置，0.10.1）：[newW]/[newH] 传 null 表示保持原值，
 * 位置保持左上角，钳制收回画布内。
 */
fun LayoutScheme.resizeWidget(id: Long, newW: Float?, newH: Float?): LayoutScheme {
    if (id == WorkspaceGeometry.TOUCHPAD_WIDGET_ID) {
        val w = (newW ?: touchpad.w).coerceIn(WorkspaceGeometry.TOUCHPAD_MIN_W, 1f)
        val h = (newH ?: touchpad.h).coerceIn(WorkspaceGeometry.TOUCHPAD_MIN_H, 1f)
        return copy(touchpad = WorkspaceGeometry.clampTouchpad(LayoutRect(touchpad.x, touchpad.y, w, h)))
    }
    val target = widgets.firstOrNull { it.id == id } ?: return this
    val w = (newW ?: target.rect.w).coerceIn(WorkspaceGeometry.WIDGET_MIN, WorkspaceGeometry.WIDGET_MAX)
    val h = (newH ?: target.rect.h).coerceIn(WorkspaceGeometry.WIDGET_MIN, WorkspaceGeometry.WIDGET_MAX)
    val resized = target.withRect(target.rect.copy(w = w, h = h))
    return copy(
        widgets = widgets.map {
            if (it.id == id) WorkspaceGeometry.clampWidget(resized) else it
        }
    )
}

/** 接口无 copy：按具体类型换矩形（exhaustive when，新增组件类型编译器强制同步）。 */
private fun CanvasWidget.withRect(rect: LayoutRect): CanvasWidget = when (this) {
    is Action -> copy(rect = rect)
    is Knob -> copy(rect = rect)
    is Wheel -> copy(rect = rect)
    is Joystick -> copy(rect = rect)
    is Taskbar -> copy(rect = rect)
}

/** 切换组件形状（点按语义组件与任务栏条；手势组件视觉自带形状、触摸板无形状概念）。 */
fun LayoutScheme.withShape(id: Long, shape: String): LayoutScheme = copy(
    widgets = widgets.map {
        when {
            it.id == id && it is Action -> it.copy(shape = shape)
            it.id == id && it is Taskbar -> it.copy(shape = shape)
            else -> it
        }
    }
)

/**
 * 更换点按组件绑定（0.19.0 统一属性面板）：仅对已有绑定的 Action 生效（文本组件无绑定
 * 语义、不转换）；调用方以 placedKeys 排除自身后过滤已放置键防重复（normalizeScheme 去重兜底）。
 */
fun LayoutScheme.withTrigger(id: Long, trigger: HotkeyBinding): LayoutScheme = copy(
    widgets = widgets.map {
        if (it.id == id && it is Action && it.trigger != null) it.copy(trigger = trigger) else it
    }
)

/** 更新旋钮组件配置（0.12.0：灵敏度/方向绑定；仅对 Knob 生效，经 [KnobConfig.normalized] 钳制）。 */
fun LayoutScheme.withKnobConfig(id: Long, knob: KnobConfig): LayoutScheme = copy(
    widgets = widgets.map {
        if (it.id == id && it is Knob) it.copy(config = knob.normalized()) else it
    }
)

/** 更新滚轮组件配置（0.13.0：朝向/灵敏度/方向绑定；仅对 Wheel 生效，经 [WheelConfig.normalized] 钳制）。 */
fun LayoutScheme.withWheelConfig(id: Long, wheel: WheelConfig): LayoutScheme = copy(
    widgets = widgets.map {
        if (it.id == id && it is Wheel) it.copy(config = wheel.normalized()) else it
    }
)

/** 更新摇杆组件配置（0.14.0：死区/方向单键绑定；仅对 Joystick 生效，经 [JoystickConfig.normalized] 钳制）。 */
fun LayoutScheme.withJoystickConfig(id: Long, joystick: JoystickConfig): LayoutScheme = copy(
    widgets = widgets.map {
        if (it.id == id && it is Joystick) it.copy(config = joystick.normalized()) else it
    }
)

/** 更新任务栏组件配置（0.25.0：图标大小/堆叠开关；仅对 Taskbar 生效，经 [TaskbarConfig.normalized] 钳制）。 */
fun LayoutScheme.withTaskbarConfig(id: Long, taskbar: TaskbarConfig): LayoutScheme = copy(
    widgets = widgets.map {
        if (it.id == id && it is Taskbar) it.copy(config = taskbar.normalized()) else it
    }
)

/**
 * 设置组件触发反馈（音效/震动通道统一入口，0.18.0 收敛替代 withWidgetSound/withWidgetVibration
 * 与三张域表双写）：对支持反馈的组件（Action/Knob/Wheel——[CanvasWidget.feedbackOrNull] 域）
 * 生效，Joystick/触摸板原样返回。[transform] 只改目标通道、原样返回其余通道（两通道独立）。
 */
fun LayoutScheme.withFeedback(id: Long, transform: (TriggerFeedback) -> TriggerFeedback): LayoutScheme = copy(
    widgets = widgets.map {
        if (it.id == id && it.feedbackOrNull != null) {
            when (it) {
                is Action -> it.copy(feedback = transform(it.feedback).normalized())
                is Knob -> it.copy(feedback = transform(it.feedback).normalized())
                is Wheel -> it.copy(feedback = transform(it.feedback).normalized())
                is Joystick -> it
                is Taskbar -> it
            }
        } else {
            it
        }
    }
)

/** 设置组件音效（0.15.0 语义）：[sound] null=静音；[soundGain] null=跟随全局，不触碰震动通道。 */
fun LayoutScheme.withSound(id: Long, sound: ResourceRef?, soundGain: Float? = null): LayoutScheme =
    withFeedback(id) { it.copy(sound = sound, soundGain = soundGain?.coerceIn(0f, 1f)) }

/** 设置组件震动（0.17.0 语义）：[vibration] null=不震；[vibeGain] null=跟随全局，不触碰音效通道。 */
fun LayoutScheme.withVibration(id: Long, vibration: ResourceRef?, vibeGain: Float? = null): LayoutScheme =
    withFeedback(id) { it.copy(vibration = vibration, vibeGain = vibeGain?.coerceIn(0f, 1f)) }

/**
 * 设置组件自定义图标（0.16.0 语义）：[icon] null=清除（回退文字标签）。
 * 仅对 Action（点按语义组件）生效——图标域由类型表达；触摸板与其余组件原样返回。
 */
fun LayoutScheme.withIcon(id: Long, icon: ResourceRef?): LayoutScheme = copy(
    widgets = widgets.map { if (it.id == id && it is Action) it.copy(icon = icon) else it }
)

/** 删除组件（触摸板不可删——调用方以 id 守卫）。 */
fun LayoutScheme.withoutWidget(id: Long): LayoutScheme = copy(
    widgets = widgets.filterNot { it.id == id }
)

/** 添加组件（追加到列表尾=最上层）。 */
fun LayoutScheme.withAddedWidget(widget: CanvasWidget): LayoutScheme = copy(
    widgets = widgets + widget
)

fun LayoutScheme.findWidget(id: Long): CanvasWidget? = widgets.firstOrNull { it.id == id }

/** 文本组件 testTag 的 id 段（历史值：旧 TEXT_WIDGET_REF_ID 哨兵，保持标签不变）。 */
private const val TEXT_TAG_ID = 1L

/** 组件 testTag（androidTest 与运行时共用；值与 0.17.0 及之前保持一致）。 */
fun widgetTag(widget: CanvasWidget): String = when (widget) {
    is Action -> "workspace_btn_${widget.trigger?.dedupKey?.first ?: "text"}_${widget.trigger?.dedupKey?.second ?: TEXT_TAG_ID}"
    is Knob -> "workspace_btn_${CanvasWidget.TYPE_KNOB}_${widget.id}"
    is Wheel -> "workspace_btn_${CanvasWidget.TYPE_WHEEL}_${widget.id}"
    is Joystick -> "workspace_btn_${CanvasWidget.TYPE_JOYSTICK}_${widget.id}"
    is Taskbar -> "workspace_btn_${CanvasWidget.TYPE_TASKBAR}_${widget.id}"
}
