package com.simpletouch.feature.workspace

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * 方案组件操作单测（纯 JVM）：宽/高独立配置（0.10.1）、移动钳制、形状/增删、
 * 配置/反馈/图标通道独立（0.12.0–0.17.0 语义在 0.18.0 sealed 模型下的等价回归）。
 */
class SchemeOpsTest {

    private fun presetAction(id: Long, presetId: Int = 1) = Action(
        id = id,
        rect = LayoutRect(0.2f, 0.2f, 0.2f, 0.2f),
        trigger = HotkeyBinding.Preset(presetId),
    )

    private fun scheme() = LayoutScheme(
        id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
        touchpad = LayoutRect(0f, 0.55f, 1f, 0.45f),
        widgets = listOf(presetAction(1L)),
    )

    // ---------- resizeWidget 宽高独立 ----------

    @Test
    fun `resizeWidget 只改宽时高保持不变`() {
        val resized = scheme().resizeWidget(1L, newW = 0.3f, newH = null)
        val w = resized.findWidget(1L)!!
        assertEquals(0.3f, w.rect.w, 1e-4f)
        assertEquals(0.2f, w.rect.h, 1e-4f)
    }

    @Test
    fun `resizeWidget 只改高时宽保持不变`() {
        val resized = scheme().resizeWidget(1L, newW = null, newH = 0.35f)
        val w = resized.findWidget(1L)!!
        assertEquals(0.2f, w.rect.w, 1e-4f)
        assertEquals(0.35f, w.rect.h, 1e-4f)
    }

    @Test
    fun `resizeWidget 宽高同时改且位置不动`() {
        val resized = scheme().resizeWidget(1L, newW = 0.25f, newH = 0.3f)
        val w = resized.findWidget(1L)!!
        assertEquals(0.25f, w.rect.w, 1e-4f)
        assertEquals(0.3f, w.rect.h, 1e-4f)
        assertEquals(0.2f, w.rect.x, 1e-4f)
        assertEquals(0.2f, w.rect.y, 1e-4f)
    }

    @Test
    fun `resizeWidget 组件宽高钳到上下限`() {
        val over = scheme().resizeWidget(1L, newW = 0.9f, newH = 0.01f)
        val w = over.findWidget(1L)!!
        assertEquals(WorkspaceGeometry.WIDGET_MAX, w.rect.w, 1e-4f)
        assertEquals(WorkspaceGeometry.WIDGET_MIN, w.rect.h, 1e-4f)
    }

    @Test
    fun `resizeWidget 触摸板宽高独立且各用各自范围钳制`() {
        val t = scheme().resizeWidget(WorkspaceGeometry.TOUCHPAD_WIDGET_ID, newW = 0.2f, newH = 0.05f).touchpad
        assertEquals(WorkspaceGeometry.TOUCHPAD_MIN_W, t.w, 1e-4f)
        assertEquals(WorkspaceGeometry.TOUCHPAD_MIN_H, t.h, 1e-4f)
        val full = scheme().resizeWidget(WorkspaceGeometry.TOUCHPAD_WIDGET_ID, newW = 1f, newH = 1f).touchpad
        assertEquals(1f, full.w, 1e-4f)
        assertEquals(1f, full.h, 1e-4f)
    }

    // ---------- 其他操作回归 ----------

    @Test
    fun `moveWidget 越界收回画布内`() {
        val moved = scheme().moveWidget(1L, 0.9f, 0.9f).findWidget(1L)!!
        assertTrue(moved.rect.x + moved.rect.w <= 1f)
        assertTrue(moved.rect.y + moved.rect.h <= 1f)
    }

    @Test
    fun `withoutWidget 与 withAddedWidget 对称`() {
        val added = scheme().withAddedWidget(presetAction(2L, presetId = 9))
        assertEquals(2, added.widgets.size)
        assertEquals(1, added.withoutWidget(2L).widgets.size)
    }

    @Test
    fun `withShape 只对 Action 生效`() {
        val mixed = scheme().copy(
            widgets = scheme().widgets + listOf(
                Knob(id = 2L, rect = LayoutRect(0.5f, 0.3f, 0.2f, 0.2f)),
            ),
        )
        val updated = mixed.withShape(1L, ButtonShape.RECT).withShape(2L, ButtonShape.RECT)
        assertEquals(ButtonShape.RECT, (updated.findWidget(1L) as Action).shape)
        assertEquals(ButtonShape.PILL, (updated.findWidget(2L) as Knob).shape)
    }

    // ---------- withTrigger 换绑（0.19.0 统一属性面板） ----------

    @Test
    fun `withTrigger 更换预置绑定`() {
        val updated = scheme().withTrigger(1L, HotkeyBinding.Preset(0x0003))
        assertEquals(HotkeyBinding.Preset(0x0003), (updated.findWidget(1L) as Action).trigger)
    }

    @Test
    fun `withTrigger 换绑为自定义键`() {
        val updated = scheme().withTrigger(1L, HotkeyBinding.Custom(7L))
        assertEquals(HotkeyBinding.Custom(7L), (updated.findWidget(1L) as Action).trigger)
    }

    @Test
    fun `withTrigger 位置与尺寸保持`() {
        val updated = scheme().withTrigger(1L, HotkeyBinding.Preset(0x0005))
        val w = updated.findWidget(1L)!!
        assertEquals(0.2f, w.rect.x, 1e-4f)
        assertEquals(0.2f, w.rect.y, 1e-4f)
        assertEquals(0.2f, w.rect.w, 1e-4f)
    }

    @Test
    fun `withTrigger 对文本组件无操作（不转换）`() {
        val text = Action(id = 5L, rect = LayoutRect(0.1f, 0.1f, 0.1f, 0.1f), trigger = null)
        val s = scheme().copy(widgets = listOf(text))
        val updated = s.withTrigger(5L, HotkeyBinding.Preset(1))
        assertNull((updated.findWidget(5L) as Action).trigger)
    }

    @Test
    fun `withTrigger 对手势组件无操作`() {
        val s = scheme().copy(
            widgets = scheme().widgets + listOf(
                Knob(id = 2L, rect = LayoutRect(0.5f, 0.3f, 0.2f, 0.2f)),
            ),
        )
        val updated = s.withTrigger(2L, HotkeyBinding.Preset(1))
        assertTrue(updated.findWidget(2L) is Knob)
    }

    @Test
    fun `withTrigger 对不存在的 id 无操作`() {
        val unchanged = scheme().withTrigger(99L, HotkeyBinding.Preset(9))
        assertEquals(HotkeyBinding.Preset(1), (unchanged.findWidget(1L) as Action).trigger)
    }

    // ---------- withKnobConfig（0.12.0） ----------

    private fun knobScheme() = LayoutScheme(
        id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
        touchpad = LayoutRect(0f, 0.55f, 1f, 0.45f),
        widgets = listOf(
            presetAction(1L),
            Knob(id = 2L, rect = LayoutRect(0.4f, 0.3f, 0.2f, 0.2f), config = KnobConfig.DEFAULT),
        ),
    )

    @Test
    fun `withKnobConfig 更新指定旋钮且不影响其他组件`() {
        val updated = knobScheme().withKnobConfig(
            2L,
            KnobConfig(stepDegrees = 45, cw = null, ccw = HotkeyBinding.Preset(0x0003)),
        )
        val knob = updated.findWidget(2L) as Knob
        assertEquals(45, knob.config.stepDegrees)
        assertEquals(null, knob.config.cw)
        assertEquals(0x0003, (knob.config.ccw as HotkeyBinding.Preset).presetId)
        // 其他组件与旋钮位置不动
        assertEquals(0.2f, updated.findWidget(1L)!!.rect.x, 1e-4f)
        assertEquals(0.4f, knob.rect.x, 1e-4f)
    }

    @Test
    fun `withKnobConfig 灵敏度钳制到合法域`() {
        val updated = knobScheme().withKnobConfig(2L, KnobConfig(stepDegrees = 180))
        assertEquals(KnobConfig.STEP_MAX_DEGREES, (updated.findWidget(2L) as Knob).config.stepDegrees)
    }

    @Test
    fun `withKnobConfig 对非旋钮 id 无操作`() {
        val unchanged = knobScheme().withKnobConfig(1L, KnobConfig(stepDegrees = 90))
        assertTrue(unchanged.findWidget(1L) is Action)
    }

    // ---------- withWheelConfig（0.13.0） ----------

    private fun wheelScheme() = LayoutScheme(
        id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
        touchpad = LayoutRect(0f, 0.55f, 1f, 0.45f),
        widgets = listOf(
            presetAction(1L),
            Wheel(id = 3L, rect = LayoutRect(0.4f, 0.1f, 0.1f, 0.3f), config = WheelConfig.DEFAULT),
        ),
    )

    @Test
    fun `withWheelConfig 更新指定滚轮且不影响其他组件`() {
        val updated = wheelScheme().withWheelConfig(
            3L,
            WheelConfig(orientation = WheelOrientation.HORIZONTAL, stepDp = 64, positive = null),
        )
        val wheel = updated.findWidget(3L) as Wheel
        assertEquals(WheelOrientation.HORIZONTAL, wheel.config.orientation)
        assertEquals(64, wheel.config.stepDp)
        assertEquals(null, wheel.config.positive)
        assertEquals(WheelConfig.DEFAULT.negative, wheel.config.negative)
        // 其他组件与滚轮位置不动
        assertEquals(0.2f, updated.findWidget(1L)!!.rect.x, 1e-4f)
        assertEquals(0.4f, wheel.rect.x, 1e-4f)
    }

    @Test
    fun `withWheelConfig 灵敏度与朝向钳制到合法域`() {
        val updated = wheelScheme().withWheelConfig(3L, WheelConfig(stepDp = 500, orientation = "bogus"))
        val config = (updated.findWidget(3L) as Wheel).config
        assertEquals(WheelConfig.STEP_MAX_DP, config.stepDp)
        assertEquals(WheelOrientation.VERTICAL, config.orientation)
    }

    @Test
    fun `withWheelConfig 对非滚轮 id 无操作`() {
        val unchanged = wheelScheme().withWheelConfig(1L, WheelConfig(stepDp = 96))
        assertTrue(unchanged.findWidget(1L) is Action)
    }

    // ---------- withSound 触发音效（0.15.0 语义） ----------

    @Test
    fun `withSound 设置预置组件内置音效`() {
        val updated = scheme().withSound(1L, ResourceRef.Builtin("ding"))
        assertEquals(ResourceRef.Builtin("ding"), (updated.findWidget(1L) as Action).feedback.sound)
    }

    @Test
    fun `withSound 设置自定义音效`() {
        val updated = scheme().withSound(1L, ResourceRef.File("my_tone.mp3"))
        assertEquals(ResourceRef.File("my_tone.mp3"), (updated.findWidget(1L) as Action).feedback.sound)
    }

    @Test
    fun `withSound null 清除音效`() {
        val withSound = scheme().withSound(1L, ResourceRef.Builtin("ding"))
        assertNull((withSound.withSound(1L, null).findWidget(1L) as Action).feedback.sound)
    }

    @Test
    fun `withSound 音量回写且钳制到0到1`() {
        val normal = (scheme().withSound(1L, ResourceRef.Builtin("ding"), 0.4f).findWidget(1L) as Action).feedback
        assertEquals(0.4f, normal.soundGain!!, 1e-4f)
        // 0.15.4：组件音量超界钳制（null=跟随全局）
        val high = (scheme().withSound(1L, ResourceRef.Builtin("ding"), 1.5f).findWidget(1L) as Action).feedback
        assertEquals(1f, high.soundGain!!, 1e-4f)
        val low = (scheme().withSound(1L, ResourceRef.Builtin("ding"), -0.2f).findWidget(1L) as Action).feedback
        assertEquals(0f, low.soundGain!!, 1e-4f)
        assertNull((scheme().withSound(1L, ResourceRef.Builtin("ding")).findWidget(1L) as Action).feedback.soundGain)
    }

    @Test
    fun `withSound 对旋钮滚轮生效_摇杆文本不生效`() {
        val mixed = scheme().copy(
            widgets = scheme().widgets + listOf(
                Knob(id = 2L, rect = LayoutRect(0.5f, 0.3f, 0.2f, 0.2f)),
                Wheel(id = 3L, rect = LayoutRect(0.6f, 0.3f, 0.2f, 0.2f)),
                Joystick(id = 4L, rect = LayoutRect(0.7f, 0.3f, 0.2f, 0.2f)),
                Action(id = 5L, rect = LayoutRect(0.8f, 0.3f, 0.2f, 0.2f), trigger = null),
            ),
        )
        val updated = mixed.withSound(2L, ResourceRef.Builtin("ding"))
            .withSound(3L, ResourceRef.Builtin("ding"))
            .withSound(4L, ResourceRef.Builtin("ding"))
            .withSound(5L, ResourceRef.Builtin("ding"))
        // 0.15.2 起 knob/wheel 手势触发支持音效（单事件一次）；joystick（按住式）/text 不播
        assertEquals(ResourceRef.Builtin("ding"), (updated.findWidget(2L) as Knob).feedback.sound)
        assertEquals(ResourceRef.Builtin("ding"), (updated.findWidget(3L) as Wheel).feedback.sound)
        assertNull((updated.findWidget(4L) as Joystick).feedbackOrNull)
        assertNull((updated.findWidget(5L) as Action).feedback.sound)
    }

    @Test
    fun `withSound 对不存在的 id 无操作`() {
        val unchanged = scheme().withSound(99L, ResourceRef.Builtin("ding"))
        assertNull((unchanged.findWidget(1L) as Action).feedback.sound)
    }

    // ---------- withIcon 自定义图标（0.16.0 语义） ----------

    @Test
    fun `withIcon 设置点按组件内置图标`() {
        val updated = scheme().withIcon(1L, ResourceRef.Builtin("volume_up"))
        assertEquals(ResourceRef.Builtin("volume_up"), (updated.findWidget(1L) as Action).icon)
    }

    @Test
    fun `withIcon 设置自定义图片`() {
        val updated = scheme().withIcon(1L, ResourceRef.File("icon.png"))
        assertEquals(ResourceRef.File("icon.png"), (updated.findWidget(1L) as Action).icon)
    }

    @Test
    fun `withIcon null 清除图标回文字标签`() {
        val withIcon = scheme().withIcon(1L, ResourceRef.Builtin("star"))
        assertNull((withIcon.withIcon(1L, null).findWidget(1L) as Action).icon)
    }

    @Test
    fun `withIcon 对文本生效_旋钮滚轮摇杆不生效`() {
        val mixed = scheme().copy(
            widgets = scheme().widgets + listOf(
                Knob(id = 2L, rect = LayoutRect(0.5f, 0.3f, 0.2f, 0.2f)),
                Wheel(id = 3L, rect = LayoutRect(0.6f, 0.3f, 0.2f, 0.2f)),
                Joystick(id = 4L, rect = LayoutRect(0.7f, 0.3f, 0.2f, 0.2f)),
                Action(id = 5L, rect = LayoutRect(0.8f, 0.3f, 0.2f, 0.2f), trigger = null),
            ),
        )
        val updated = mixed.withIcon(1L, ResourceRef.Builtin("star"))
            .withIcon(2L, ResourceRef.Builtin("star"))
            .withIcon(3L, ResourceRef.Builtin("star"))
            .withIcon(4L, ResourceRef.Builtin("star"))
            .withIcon(5L, ResourceRef.Builtin("star"))
        // 0.16.0 组件域：点按语义组件（含文本）；手势组件专属视觉不参与
        assertEquals(ResourceRef.Builtin("star"), (updated.findWidget(1L) as Action).icon)
        assertNull((updated.findWidget(2L) as Knob).iconOrNull())
        assertEquals(ResourceRef.Builtin("star"), (updated.findWidget(5L) as Action).icon)
    }

    @Test
    fun `withIcon 对不存在的 id 无操作`() {
        val unchanged = scheme().withIcon(99L, ResourceRef.Builtin("star"))
        assertNull((unchanged.findWidget(1L) as Action).icon)
    }

    @Test
    fun `withIcon 与 sound 互不干扰`() {
        val updated = scheme()
            .withSound(1L, ResourceRef.Builtin("ding"))
            .withIcon(1L, ResourceRef.Builtin("star"))
        val action = updated.findWidget(1L) as Action
        assertEquals(ResourceRef.Builtin("ding"), action.feedback.sound)
        assertEquals(ResourceRef.Builtin("star"), action.icon)
    }

    // ---------- withVibration 触发震动（0.17.0 语义） ----------

    @Test
    fun `withVibration 设置预置组件震动模式`() {
        val updated = scheme().withVibration(1L, ResourceRef.Builtin("click"))
        assertEquals(ResourceRef.Builtin("click"), (updated.findWidget(1L) as Action).feedback.vibration)
    }

    @Test
    fun `withVibration 设置自定义震动模式`() {
        val updated = scheme().withVibration(1L, ResourceRef.File("我的震动"))
        assertEquals(ResourceRef.File("我的震动"), (updated.findWidget(1L) as Action).feedback.vibration)
    }

    @Test
    fun `withVibration null 清除震动`() {
        val withVibe = scheme().withVibration(1L, ResourceRef.Builtin("click"))
        assertNull((withVibe.withVibration(1L, null).findWidget(1L) as Action).feedback.vibration)
    }

    @Test
    fun `withVibration 强度回写且钳制到0到1`() {
        val normal = (scheme().withVibration(1L, ResourceRef.Builtin("click"), 0.4f).findWidget(1L) as Action).feedback
        assertEquals(0.4f, normal.vibeGain!!, 1e-4f)
        // 组件强度超界钳制（null=跟随全局）
        val high = (scheme().withVibration(1L, ResourceRef.Builtin("click"), 1.5f).findWidget(1L) as Action).feedback
        assertEquals(1f, high.vibeGain!!, 1e-4f)
        val low = (scheme().withVibration(1L, ResourceRef.Builtin("click"), -0.2f).findWidget(1L) as Action).feedback
        assertEquals(0f, low.vibeGain!!, 1e-4f)
        assertNull((scheme().withVibration(1L, ResourceRef.Builtin("click")).findWidget(1L) as Action).feedback.vibeGain)
    }

    @Test
    fun `withVibration 对旋钮滚轮生效_摇杆文本不生效`() {
        val mixed = scheme().copy(
            widgets = scheme().widgets + listOf(
                Knob(id = 2L, rect = LayoutRect(0.5f, 0.3f, 0.2f, 0.2f)),
                Wheel(id = 3L, rect = LayoutRect(0.6f, 0.3f, 0.2f, 0.2f)),
                Joystick(id = 4L, rect = LayoutRect(0.7f, 0.3f, 0.2f, 0.2f)),
                Action(id = 5L, rect = LayoutRect(0.8f, 0.3f, 0.2f, 0.2f), trigger = null),
            ),
        )
        val updated = mixed.withVibration(2L, ResourceRef.Builtin("click"))
            .withVibration(3L, ResourceRef.Builtin("click"))
            .withVibration(4L, ResourceRef.Builtin("click"))
            .withVibration(5L, ResourceRef.Builtin("click"))
        // 与音效域一致：knob/wheel 手势触发支持震动（单事件一次）；joystick（按住式）/text 不震
        assertEquals(ResourceRef.Builtin("click"), (updated.findWidget(2L) as Knob).feedback.vibration)
        assertEquals(ResourceRef.Builtin("click"), (updated.findWidget(3L) as Wheel).feedback.vibration)
        assertNull((updated.findWidget(4L) as Joystick).feedbackOrNull)
        assertNull((updated.findWidget(5L) as Action).feedback.vibration)
    }

    @Test
    fun `withVibration 与音效图标通道互不干扰`() {
        // 三反馈通道独立：改震动不动 sound/icon，反之亦然
        val updated = scheme()
            .withSound(1L, ResourceRef.Builtin("ding"))
            .withIcon(1L, ResourceRef.Builtin("star"))
            .withVibration(1L, ResourceRef.Builtin("click"))
        val action = updated.findWidget(1L) as Action
        assertEquals(ResourceRef.Builtin("ding"), action.feedback.sound)
        assertEquals(ResourceRef.Builtin("star"), action.icon)
        assertEquals(ResourceRef.Builtin("click"), action.feedback.vibration)
    }

    @Test
    fun `VibeSegment normalized 钳制时长与振幅_停顿判定`() {
        assertEquals(VibeSegment(10, 0), VibeSegment(1, 0).normalized())
        assertEquals(VibeSegment(1000, 255), VibeSegment(5000, 999).normalized())
        assertTrue(VibeSegment(100, 0).isPause)
        assertTrue(!VibeSegment(100, 1).isPause)
    }

    @Test
    fun `widgetTag 与 0_17_0 标签值保持一致`() {
        assertEquals("workspace_btn_preset_1", widgetTag(presetAction(1L)))
        assertEquals("workspace_btn_text_1", widgetTag(Action(id = 5L, rect = LayoutRect(0f, 0f, 0.1f, 0.1f))))
        assertEquals("workspace_btn_custom_7", widgetTag(Action(id = 5L, rect = LayoutRect(0f, 0f, 0.1f, 0.1f), trigger = HotkeyBinding.Custom(7L))))
        assertEquals("workspace_btn_knob_9", widgetTag(Knob(id = 9L, rect = LayoutRect(0f, 0f, 0.1f, 0.1f))))
        assertEquals("workspace_btn_wheel_11", widgetTag(Wheel(id = 11L, rect = LayoutRect(0f, 0f, 0.1f, 0.1f))))
        assertEquals("workspace_btn_joystick_12", widgetTag(Joystick(id = 12L, rect = LayoutRect(0f, 0f, 0.1f, 0.1f))))
    }

    // ---------- withTaskbarConfig（0.25.0） ----------

    private fun taskbarScheme() = LayoutScheme(
        id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
        touchpad = LayoutRect(0f, 0.55f, 1f, 0.45f),
        widgets = listOf(
            presetAction(1L),
            Taskbar(id = 2L, rect = LayoutRect(0.14f, 0.8f, 0.72f, 0.12f)),
        ),
    )

    @Test
    fun `withTaskbarConfig 更新图标大小与堆叠开关且不影响其他组件`() {
        val updated = taskbarScheme().withTaskbarConfig(
            2L,
            TaskbarConfig(iconSizeDp = 56, stack = false),
        )
        val taskbar = updated.findWidget(2L) as Taskbar
        assertEquals(56, taskbar.config.iconSizeDp)
        assertFalse(taskbar.config.stack)
        assertEquals(0.2f, updated.findWidget(1L)!!.rect.x, 1e-4f)
    }

    @Test
    fun `withTaskbarConfig 图标大小钳制到合法域`() {
        val updated = taskbarScheme().withTaskbarConfig(2L, TaskbarConfig(iconSizeDp = 200))
        assertEquals(TaskbarConfig.ICON_SIZE_MAX_DP, (updated.findWidget(2L) as Taskbar).config.iconSizeDp)
        val under = taskbarScheme().withTaskbarConfig(2L, TaskbarConfig(iconSizeDp = 1))
        assertEquals(TaskbarConfig.ICON_SIZE_MIN_DP, (under.findWidget(2L) as Taskbar).config.iconSizeDp)
    }

    @Test
    fun `withTaskbarConfig 对非任务栏 id 无操作`() {
        val unchanged = taskbarScheme().withTaskbarConfig(1L, TaskbarConfig(iconSizeDp = 64, stack = false))
        assertTrue(unchanged.findWidget(1L) is Action)
    }
}

/** Knob/Wheel 无 icon 字段——经 feedbackOrNull 域查询断言「图标域不参与」。 */
private fun CanvasWidget.iconOrNull(): ResourceRef? = when (this) {
    is Action -> icon
    else -> null
}
