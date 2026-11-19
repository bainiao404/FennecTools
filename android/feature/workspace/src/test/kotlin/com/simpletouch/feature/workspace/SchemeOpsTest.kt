package com.simpletouch.feature.workspace

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/** 方案组件操作单测（纯 JVM）：宽/高独立配置（0.10.1）、移动钳制、形状/增删。 */
class SchemeOpsTest {

    private fun scheme() = LayoutScheme(
        id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
        touchpad = LayoutRect(0f, 0.55f, 1f, 0.45f),
        buttons = listOf(
            ButtonWidget(id = 1L, kind = ButtonKind.PRESET, refId = 1L, x = 0.2f, y = 0.2f, w = 0.2f, h = 0.2f),
        ),
    )

    // ---------- resizeWidget 宽高独立 ----------

    @Test
    fun `resizeWidget 只改宽时高保持不变`() {
        val resized = scheme().resizeWidget(1L, newW = 0.3f, newH = null)
        val b = resized.findButton(1L)!!
        assertEquals(0.3f, b.w, 1e-4f)
        assertEquals(0.2f, b.h, 1e-4f)
    }

    @Test
    fun `resizeWidget 只改高时宽保持不变`() {
        val resized = scheme().resizeWidget(1L, newW = null, newH = 0.35f)
        val b = resized.findButton(1L)!!
        assertEquals(0.2f, b.w, 1e-4f)
        assertEquals(0.35f, b.h, 1e-4f)
    }

    @Test
    fun `resizeWidget 宽高同时改且位置不动`() {
        val resized = scheme().resizeWidget(1L, newW = 0.25f, newH = 0.3f)
        val b = resized.findButton(1L)!!
        assertEquals(0.25f, b.w, 1e-4f)
        assertEquals(0.3f, b.h, 1e-4f)
        assertEquals(0.2f, b.x, 1e-4f)
        assertEquals(0.2f, b.y, 1e-4f)
    }

    @Test
    fun `resizeWidget 按钮宽高钳到上下限`() {
        val over = scheme().resizeWidget(1L, newW = 0.9f, newH = 0.01f)
        val b = over.findButton(1L)!!
        assertEquals(WorkspaceGeometry.BUTTON_MAX, b.w, 1e-4f)
        assertEquals(WorkspaceGeometry.BUTTON_MIN, b.h, 1e-4f)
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
        val moved = scheme().moveWidget(1L, 0.9f, 0.9f).findButton(1L)!!
        assertTrue(moved.x + moved.w <= 1f)
        assertTrue(moved.y + moved.h <= 1f)
    }

    @Test
    fun `withoutButton 与 withAddedButton 对称`() {
        val added = scheme().withAddedButton(
            ButtonWidget(id = 2L, kind = ButtonKind.PRESET, refId = 9L, x = 0f, y = 0f, w = 0.1f, h = 0.1f)
        )
        assertEquals(2, added.buttons.size)
        assertEquals(1, added.withoutButton(2L).buttons.size)
    }

    // ---------- withKnobConfig（0.12.0） ----------

    private fun knobScheme() = LayoutScheme(
        id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
        touchpad = LayoutRect(0f, 0.55f, 1f, 0.45f),
        buttons = listOf(
            ButtonWidget(id = 1L, kind = ButtonKind.PRESET, refId = 1L, x = 0.2f, y = 0.2f, w = 0.2f, h = 0.2f),
            ButtonWidget(
                id = 2L, kind = ButtonKind.KNOB, refId = 2L, x = 0.4f, y = 0.3f, w = 0.2f, h = 0.2f,
                knob = KnobConfig.DEFAULT,
            ),
        ),
    )

    @Test
    fun `withKnobConfig 更新指定旋钮且不影响其他组件`() {
        val updated = knobScheme().withKnobConfig(
            2L,
            KnobConfig(stepDegrees = 45, cw = null, ccw = KnobBinding(ButtonKind.PRESET, 0x0003L)),
        )
        val knob = updated.findButton(2L)!!
        assertEquals(45, knob.knob!!.stepDegrees)
        assertEquals(null, knob.knob!!.cw)
        assertEquals(0x0003L, knob.knob!!.ccw!!.refId)
        // 其他组件与旋钮位置不动
        assertEquals(0.2f, updated.findButton(1L)!!.x, 1e-4f)
        assertEquals(0.4f, knob.x, 1e-4f)
    }

    @Test
    fun `withKnobConfig 灵敏度钳制到合法域`() {
        val updated = knobScheme().withKnobConfig(2L, KnobConfig(stepDegrees = 180))
        assertEquals(KnobConfig.STEP_MAX_DEGREES, updated.findButton(2L)!!.knob!!.stepDegrees)
    }

    @Test
    fun `withKnobConfig 对非旋钮 id 无操作`() {
        val unchanged = knobScheme().withKnobConfig(1L, KnobConfig(stepDegrees = 90))
        assertEquals(null, unchanged.findButton(1L)!!.knob)
    }

    // ---------- withWheelConfig（0.13.0） ----------

    private fun wheelScheme() = LayoutScheme(
        id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
        touchpad = LayoutRect(0f, 0.55f, 1f, 0.45f),
        buttons = listOf(
            ButtonWidget(id = 1L, kind = ButtonKind.PRESET, refId = 1L, x = 0.2f, y = 0.2f, w = 0.2f, h = 0.2f),
            ButtonWidget(
                id = 3L, kind = ButtonKind.WHEEL, refId = 3L, x = 0.4f, y = 0.1f, w = 0.1f, h = 0.3f,
                wheel = WheelConfig.DEFAULT,
            ),
        ),
    )

    @Test
    fun `withWheelConfig 更新指定滚轮且不影响其他组件`() {
        val updated = wheelScheme().withWheelConfig(
            3L,
            WheelConfig(orientation = WheelOrientation.HORIZONTAL, stepDp = 64, positive = null),
        )
        val wheel = updated.findButton(3L)!!
        assertEquals(WheelOrientation.HORIZONTAL, wheel.wheel!!.orientation)
        assertEquals(64, wheel.wheel!!.stepDp)
        assertEquals(null, wheel.wheel!!.positive)
        assertEquals(WheelConfig.DEFAULT.negative, wheel.wheel!!.negative)
        // 其他组件与滚轮位置不动
        assertEquals(0.2f, updated.findButton(1L)!!.x, 1e-4f)
        assertEquals(0.4f, wheel.x, 1e-4f)
    }

    @Test
    fun `withWheelConfig 灵敏度与朝向钳制到合法域`() {
        val updated = wheelScheme().withWheelConfig(3L, WheelConfig(stepDp = 500, orientation = "bogus"))
        val wheel = updated.findButton(3L)!!.wheel!!
        assertEquals(WheelConfig.STEP_MAX_DP, wheel.stepDp)
        assertEquals(WheelOrientation.VERTICAL, wheel.orientation)
    }

    @Test
    fun `withWheelConfig 对非滚轮 id 无操作`() {
        val unchanged = wheelScheme().withWheelConfig(1L, WheelConfig(stepDp = 96))
        assertEquals(null, unchanged.findButton(1L)!!.wheel)
    }

    // ---------- withWidgetSound 触发音效（0.15.0） ----------

    @Test
    fun `withWidgetSound 设置预置按钮音效标识`() {
        val updated = scheme().withWidgetSound(1L, "builtin:ding")
        assertEquals("builtin:ding", updated.findButton(1L)!!.sound)
    }

    @Test
    fun `withWidgetSound 设置自定义音效标识`() {
        val updated = scheme().withWidgetSound(1L, "file:my_tone.mp3")
        assertEquals("file:my_tone.mp3", updated.findButton(1L)!!.sound)
    }

    @Test
    fun `withWidgetSound null 清除音效`() {
        val withSound = scheme().withWidgetSound(1L, "builtin:ding")
        assertEquals(null, withSound.withWidgetSound(1L, null).findButton(1L)!!.sound)
    }

    @Test
    fun `withWidgetSound 空白标识归 null 静音`() {
        assertEquals(null, scheme().withWidgetSound(1L, "   ").findButton(1L)!!.sound)
        assertEquals(null, scheme().withWidgetSound(1L, "").findButton(1L)!!.sound)
    }

    @Test
    fun `withWidgetSound 音量回写且钳制到0到1`() {
        val normal = scheme().withWidgetSound(1L, "builtin:ding", 0.4f).findButton(1L)!!
        assertEquals("builtin:ding", normal.sound)
        assertEquals(0.4f, normal.soundVolume!!, 1e-4f)
        // 0.15.4：组件音量超界钳制（null=跟随全局）
        assertEquals(1f, scheme().withWidgetSound(1L, "builtin:ding", 1.5f).findButton(1L)!!.soundVolume!!, 1e-4f)
        assertEquals(0f, scheme().withWidgetSound(1L, "builtin:ding", -0.2f).findButton(1L)!!.soundVolume!!, 1e-4f)
        assertEquals(null, scheme().withWidgetSound(1L, "builtin:ding").findButton(1L)!!.soundVolume)
    }

    @Test
    fun `withWidgetSound 对旋钮滚轮生效_摇杆文本不生效`() {
        val mixed = scheme().copy(
            buttons = scheme().buttons + listOf(
                ButtonWidget(
                    id = 2L, kind = ButtonKind.KNOB, refId = 2L,
                    x = 0.5f, y = 0.3f, w = 0.2f, h = 0.2f, knob = KnobConfig.DEFAULT,
                ),
                ButtonWidget(
                    id = 3L, kind = ButtonKind.WHEEL, refId = 3L,
                    x = 0.6f, y = 0.3f, w = 0.2f, h = 0.2f, wheel = WheelConfig.DEFAULT,
                ),
                ButtonWidget(
                    id = 4L, kind = ButtonKind.JOYSTICK, refId = 4L,
                    x = 0.7f, y = 0.3f, w = 0.2f, h = 0.2f, joystick = JoystickConfig.DEFAULT,
                ),
                ButtonWidget(
                    id = 5L, kind = ButtonKind.TEXT, refId = WorkspaceGeometry.TEXT_WIDGET_REF_ID,
                    x = 0.8f, y = 0.3f, w = 0.2f, h = 0.2f,
                ),
            ),
        )
        val updated = mixed.withWidgetSound(2L, "builtin:ding")
            .withWidgetSound(3L, "builtin:ding")
            .withWidgetSound(4L, "builtin:ding")
            .withWidgetSound(5L, "builtin:ding")
        // 0.15.2 起 knob/wheel 手势触发支持音效（单事件一次）；joystick（按住式）/text 不播
        assertEquals("builtin:ding", updated.findButton(2L)!!.sound)
        assertEquals("builtin:ding", updated.findButton(3L)!!.sound)
        assertEquals(null, updated.findButton(4L)!!.sound)
        assertEquals(null, updated.findButton(5L)!!.sound)
    }

    @Test
    fun `withWidgetSound 对不存在的 id 无操作`() {
        val unchanged = scheme().withWidgetSound(99L, "builtin:ding")
        assertEquals(null, unchanged.findButton(1L)!!.sound)
    }

    // ---------- withWidgetIcon 自定义图标（0.16.0） ----------

    @Test
    fun `withWidgetIcon 设置预置按钮内置图标标识`() {
        val updated = scheme().withWidgetIcon(1L, "builtin:volume_up")
        assertEquals("builtin:volume_up", updated.findButton(1L)!!.icon)
    }

    @Test
    fun `withWidgetIcon 设置自定义图片标识`() {
        val updated = scheme().withWidgetIcon(1L, "file:icon.png")
        assertEquals("file:icon.png", updated.findButton(1L)!!.icon)
    }

    @Test
    fun `withWidgetIcon null 清除图标回文字标签`() {
        val withIcon = scheme().withWidgetIcon(1L, "builtin:star")
        assertEquals(null, withIcon.withWidgetIcon(1L, null).findButton(1L)!!.icon)
    }

    @Test
    fun `withWidgetIcon 空白标识归 null`() {
        assertEquals(null, scheme().withWidgetIcon(1L, "   ").findButton(1L)!!.icon)
        assertEquals(null, scheme().withWidgetIcon(1L, "").findButton(1L)!!.icon)
    }

    @Test
    fun `withWidgetIcon 对文本生效_旋钮滚轮摇杆不生效`() {
        val mixed = scheme().copy(
            buttons = scheme().buttons + listOf(
                ButtonWidget(
                    id = 2L, kind = ButtonKind.KNOB, refId = 2L,
                    x = 0.5f, y = 0.3f, w = 0.2f, h = 0.2f, knob = KnobConfig.DEFAULT,
                ),
                ButtonWidget(
                    id = 3L, kind = ButtonKind.WHEEL, refId = 3L,
                    x = 0.6f, y = 0.3f, w = 0.2f, h = 0.2f, wheel = WheelConfig.DEFAULT,
                ),
                ButtonWidget(
                    id = 4L, kind = ButtonKind.JOYSTICK, refId = 4L,
                    x = 0.7f, y = 0.3f, w = 0.2f, h = 0.2f, joystick = JoystickConfig.DEFAULT,
                ),
                ButtonWidget(
                    id = 5L, kind = ButtonKind.TEXT, refId = WorkspaceGeometry.TEXT_WIDGET_REF_ID,
                    x = 0.8f, y = 0.3f, w = 0.2f, h = 0.2f,
                ),
            ),
        )
        val updated = mixed.withWidgetIcon(1L, "builtin:star")
            .withWidgetIcon(2L, "builtin:star")
            .withWidgetIcon(3L, "builtin:star")
            .withWidgetIcon(4L, "builtin:star")
            .withWidgetIcon(5L, "builtin:star")
        // 0.16.0 组件域：preset/custom/text 点按语义按钮；knob/wheel/joystick 专属视觉不参与
        assertEquals("builtin:star", updated.findButton(1L)!!.icon)
        assertEquals(null, updated.findButton(2L)!!.icon)
        assertEquals(null, updated.findButton(3L)!!.icon)
        assertEquals(null, updated.findButton(4L)!!.icon)
        assertEquals("builtin:star", updated.findButton(5L)!!.icon)
    }

    @Test
    fun `withWidgetIcon 对不存在的 id 无操作`() {
        val unchanged = scheme().withWidgetIcon(99L, "builtin:star")
        assertEquals(null, unchanged.findButton(1L)!!.icon)
    }

    @Test
    fun `withWidgetIcon 与 sound 互不干扰`() {
        val updated = scheme().withWidgetSound(1L, "builtin:ding").withWidgetIcon(1L, "builtin:star")
        assertEquals("builtin:ding", updated.findButton(1L)!!.sound)
        assertEquals("builtin:star", updated.findButton(1L)!!.icon)
    }

    // ---------- withWidgetVibration 触发震动（0.17.0） ----------

    @Test
    fun `withWidgetVibration 设置预置按钮震动标识`() {
        val updated = scheme().withWidgetVibration(1L, "builtin:click")
        assertEquals("builtin:click", updated.findButton(1L)!!.vibration)
    }

    @Test
    fun `withWidgetVibration 设置自定义震动标识`() {
        val updated = scheme().withWidgetVibration(1L, "file:我的震动")
        assertEquals("file:我的震动", updated.findButton(1L)!!.vibration)
    }

    @Test
    fun `withWidgetVibration null 清除震动`() {
        val withVibe = scheme().withWidgetVibration(1L, "builtin:click")
        assertEquals(null, withVibe.withWidgetVibration(1L, null).findButton(1L)!!.vibration)
    }

    @Test
    fun `withWidgetVibration 空白标识归 null 不震`() {
        assertEquals(null, scheme().withWidgetVibration(1L, "   ").findButton(1L)!!.vibration)
        assertEquals(null, scheme().withWidgetVibration(1L, "").findButton(1L)!!.vibration)
    }

    @Test
    fun `withWidgetVibration 强度回写且钳制到0到1`() {
        val normal = scheme().withWidgetVibration(1L, "builtin:click", 0.4f).findButton(1L)!!
        assertEquals("builtin:click", normal.vibration)
        assertEquals(0.4f, normal.vibrationIntensity!!, 1e-4f)
        // 组件强度超界钳制（null=跟随全局）
        assertEquals(1f, scheme().withWidgetVibration(1L, "builtin:click", 1.5f).findButton(1L)!!.vibrationIntensity!!, 1e-4f)
        assertEquals(0f, scheme().withWidgetVibration(1L, "builtin:click", -0.2f).findButton(1L)!!.vibrationIntensity!!, 1e-4f)
        assertEquals(null, scheme().withWidgetVibration(1L, "builtin:click").findButton(1L)!!.vibrationIntensity)
    }

    @Test
    fun `withWidgetVibration 对旋钮滚轮生效_摇杆文本不生效`() {
        val mixed = scheme().copy(
            buttons = scheme().buttons + listOf(
                ButtonWidget(
                    id = 2L, kind = ButtonKind.KNOB, refId = 2L,
                    x = 0.5f, y = 0.3f, w = 0.2f, h = 0.2f, knob = KnobConfig.DEFAULT,
                ),
                ButtonWidget(
                    id = 3L, kind = ButtonKind.WHEEL, refId = 3L,
                    x = 0.6f, y = 0.3f, w = 0.2f, h = 0.2f, wheel = WheelConfig.DEFAULT,
                ),
                ButtonWidget(
                    id = 4L, kind = ButtonKind.JOYSTICK, refId = 4L,
                    x = 0.7f, y = 0.3f, w = 0.2f, h = 0.2f, joystick = JoystickConfig.DEFAULT,
                ),
                ButtonWidget(
                    id = 5L, kind = ButtonKind.TEXT, refId = WorkspaceGeometry.TEXT_WIDGET_REF_ID,
                    x = 0.8f, y = 0.3f, w = 0.2f, h = 0.2f,
                ),
            ),
        )
        val updated = mixed.withWidgetVibration(2L, "builtin:click")
            .withWidgetVibration(3L, "builtin:click")
            .withWidgetVibration(4L, "builtin:click")
            .withWidgetVibration(5L, "builtin:click")
        // 与音效域一致：knob/wheel 手势触发支持震动（单事件一次）；joystick（按住式）/text 不震
        assertEquals("builtin:click", updated.findButton(2L)!!.vibration)
        assertEquals("builtin:click", updated.findButton(3L)!!.vibration)
        assertEquals(null, updated.findButton(4L)!!.vibration)
        assertEquals(null, updated.findButton(5L)!!.vibration)
    }

    @Test
    fun `withWidgetVibration 对不存在的 id 无操作`() {
        val unchanged = scheme().withWidgetVibration(99L, "builtin:click")
        assertEquals(null, unchanged.findButton(1L)!!.vibration)
    }

    @Test
    fun `withWidgetVibration 与音效图标通道互不干扰`() {
        // 三反馈通道独立：改震动不动 sound/icon，反之亦然
        val updated = scheme()
            .withWidgetSound(1L, "builtin:ding")
            .withWidgetIcon(1L, "builtin:star")
            .withWidgetVibration(1L, "builtin:click")
        assertEquals("builtin:ding", updated.findButton(1L)!!.sound)
        assertEquals("builtin:star", updated.findButton(1L)!!.icon)
        assertEquals("builtin:click", updated.findButton(1L)!!.vibration)
    }

    @Test
    fun `VibeSegment normalized 钳制时长与振幅_停顿判定`() {
        assertEquals(VibeSegment(10, 0), VibeSegment(1, 0).normalized())
        assertEquals(VibeSegment(1000, 255), VibeSegment(5000, 999).normalized())
        assertTrue(VibeSegment(100, 0).isPause)
        assertTrue(!VibeSegment(100, 1).isPause)
    }
}
