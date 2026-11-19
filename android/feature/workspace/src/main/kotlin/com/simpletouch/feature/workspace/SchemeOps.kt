package com.simpletouch.feature.workspace

/**
 * 方案组件操作（0.10.0）：编辑态画布对方案做的不可变变换，全部经 [WorkspaceGeometry]
 * 钳制；纯 Kotlin，JVM 可测。
 *
 * 组件寻址：[WorkspaceGeometry.TOUCHPAD_WIDGET_ID]=触摸板，其余=ButtonWidget.id。
 */

/** 平移组件（触摸板或按钮）：位移为画布比例增量，钳制收回画布内。 */
fun LayoutScheme.moveWidget(id: Long, dxFrac: Float, dyFrac: Float): LayoutScheme {
    if (id == WorkspaceGeometry.TOUCHPAD_WIDGET_ID) {
        val t = touchpad
        return copy(
            touchpad = WorkspaceGeometry.clampTouchpad(
                t.copy(x = t.x + dxFrac, y = t.y + dyFrac)
            )
        )
    }
    val b = buttons.firstOrNull { it.id == id } ?: return this
    val moved = b.copy(x = b.x + dxFrac, y = b.y + dyFrac)
    return copy(buttons = buttons.map { if (it.id == id) WorkspaceGeometry.clampButton(moved) else it })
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
    val b = buttons.firstOrNull { it.id == id } ?: return this
    val w = (newW ?: b.w).coerceIn(WorkspaceGeometry.BUTTON_MIN, WorkspaceGeometry.BUTTON_MAX)
    val h = (newH ?: b.h).coerceIn(WorkspaceGeometry.BUTTON_MIN, WorkspaceGeometry.BUTTON_MAX)
    return copy(
        buttons = buttons.map {
            if (it.id == id) WorkspaceGeometry.clampButton(b.copy(w = w, h = h)) else it
        }
    )
}

/** 切换按钮形状（仅按钮；触摸板无形状概念）。 */
fun LayoutScheme.withButtonShape(id: Long, shape: String): LayoutScheme = copy(
    buttons = buttons.map { if (it.id == id) it.copy(shape = shape) else it }
)

/** 更新旋钮组件配置（0.12.0：灵敏度/方向绑定；仅对 kind=knob 组件生效，step 经 [KnobConfig.normalized] 钳制）。 */
fun LayoutScheme.withKnobConfig(id: Long, knob: KnobConfig): LayoutScheme = copy(
    buttons = buttons.map {
        if (it.id == id && it.kind == ButtonKind.KNOB) it.copy(knob = knob.normalized()) else it
    }
)

/** 更新滚轮组件配置（0.13.0：朝向/灵敏度/方向绑定；仅对 kind=wheel 组件生效，经 [WheelConfig.normalized] 钳制）。 */
fun LayoutScheme.withWheelConfig(id: Long, wheel: WheelConfig): LayoutScheme = copy(
    buttons = buttons.map {
        if (it.id == id && it.kind == ButtonKind.WHEEL) it.copy(wheel = wheel.normalized()) else it
    }
)

/** 更新摇杆组件配置（0.14.0：死区/方向单键绑定；仅对 kind=joystick 组件生效，经 [JoystickConfig.normalized] 钳制）。 */
fun LayoutScheme.withJoystickConfig(id: Long, joystick: JoystickConfig): LayoutScheme = copy(
    buttons = buttons.map {
        if (it.id == id && it.kind == ButtonKind.JOYSTICK) it.copy(joystick = joystick.normalized()) else it
    }
)

/**
 * 设置按钮触发音效（0.15.0）：[sound]=音效标识（builtin:xxx / file:xxx），null=静音；
 * [soundVolume]=组件音量 0..1（0.15.4，null=跟随设置页全局音量）。
 * 对 kind=preset/custom（点按）与 knob/wheel（手势触发，单事件一次）生效（0.15.2 放开
 * 旋钮/滚轮）；joystick（按住式无触发沿）/text/触摸板不播，其余组件原样返回。
 */
fun LayoutScheme.withWidgetSound(id: Long, sound: String?, soundVolume: Float? = null): LayoutScheme = copy(
    buttons = buttons.map {
        if (it.id == id && it.kind in setOf(ButtonKind.PRESET, ButtonKind.CUSTOM, ButtonKind.KNOB, ButtonKind.WHEEL)) {
            it.copy(
                sound = sound?.takeIf { s -> s.isNotBlank() },
                soundVolume = soundVolume?.coerceIn(0f, 1f),
            )
        } else {
            it
        }
    }
)

/**
 * 设置按钮自定义图标（0.16.0）：[icon]=图标标识（builtin:xxx / file:xxx），null=清除
 * （回退文字标签）。对 kind=preset/custom 与 text（点按语义按钮，ICON_WIDGET_KINDS）
 * 生效；旋钮/滚轮/摇杆有专属视觉（圆盘/刻度带/摇杆球）不参与，触摸板与其余组件原样返回。
 */
fun LayoutScheme.withWidgetIcon(id: Long, icon: String?): LayoutScheme = copy(
    buttons = buttons.map {
        if (it.id == id && it.kind in setOf(ButtonKind.PRESET, ButtonKind.CUSTOM, ButtonKind.TEXT)) {
            it.copy(icon = icon?.takeIf { s -> s.isNotBlank() })
        } else {
            it
        }
    }
)

/**
 * 设置按钮触发震动（0.17.0）：[vibration]=震动模式标识（builtin:xxx / file:xxx），
 * null=不震；[vibrationIntensity]=组件强度 0..1（null=跟随设置页全局强度）。
 * 域与 [withWidgetSound] 一致（preset/custom 点按 + knob/wheel 手势触发，单事件一次）；
 * joystick（按住式无触发沿）/text/触摸板不震，其余组件原样返回。与音效通道独立，
 * 不触碰 sound/soundVolume 字段。
 */
fun LayoutScheme.withWidgetVibration(id: Long, vibration: String?, vibrationIntensity: Float? = null): LayoutScheme = copy(
    buttons = buttons.map {
        if (it.id == id && it.kind in setOf(ButtonKind.PRESET, ButtonKind.CUSTOM, ButtonKind.KNOB, ButtonKind.WHEEL)) {
            it.copy(
                vibration = vibration?.takeIf { v -> v.isNotBlank() },
                vibrationIntensity = vibrationIntensity?.coerceIn(0f, 1f),
            )
        } else {
            it
        }
    }
)

/** 删除按钮（触摸板不可删——调用方以 id 守卫）。 */
fun LayoutScheme.withoutButton(id: Long): LayoutScheme = copy(
    buttons = buttons.filterNot { it.id == id }
)

/** 添加按钮（追加到列表尾=最上层）。 */
fun LayoutScheme.withAddedButton(widget: ButtonWidget): LayoutScheme = copy(
    buttons = buttons + widget
)

fun LayoutScheme.findButton(id: Long): ButtonWidget? = buttons.firstOrNull { it.id == id }

/** 按钮 testTag（androidTest 与运行时共用；kind∈preset/custom/text/knob/wheel/joystick）。 */
fun buttonTag(kind: String, refId: Long): String = "workspace_btn_${kind}_$refId"
