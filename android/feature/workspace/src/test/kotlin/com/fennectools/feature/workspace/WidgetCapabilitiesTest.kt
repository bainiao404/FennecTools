package com.fennectools.feature.workspace

import com.fennectools.core.protocol.Capabilities
import com.fennectools.core.protocol.CustomHotkey
import com.fennectools.core.protocol.HotkeyStep
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * 组件能力域查询单测（纯 JVM，0.18.0）：isEnabled 门控与 label——
 * 替代旧 WorkspaceScreen 私有 widgetEnabled/knobEnabled/wheelEnabled/joystickEnabled/
 * buttonLabel 五个函数的合并语义。
 */
class WidgetCapabilitiesTest {

    private val caps = Capabilities(
        textInject = true, clipboard = true, macros = true, consumer = true, customKeys = true,
    )
    private val keys = listOf(CustomHotkey(7L, "静音组合", listOf(HotkeyStep(0, 0x41))))
    private val rect = LayoutRect(0.2f, 0.2f, 0.2f, 0.2f)

    // ---------- isEnabled：Action ----------

    @Test
    fun `预置组件按 consumer 或 macros 位门控`() {
        val volumeUp = Action(id = 1, rect = rect, trigger = HotkeyBinding.Preset(ProtocolConstsPreset.VOLUME_UP))
        assertTrue(WidgetCapabilities.isEnabled(volumeUp, caps, emptyList()))
        assertFalse(WidgetCapabilities.isEnabled(volumeUp, caps.copy(consumer = false), emptyList()))
        val f5 = Action(id = 2, rect = rect, trigger = HotkeyBinding.Preset(ProtocolConstsPreset.F5))
        assertFalse(WidgetCapabilities.isEnabled(f5, caps.copy(macros = false), emptyList()))
    }

    @Test
    fun `自定义组件需要 customKeys 位且引用存在`() {
        val custom = Action(id = 1, rect = rect, trigger = HotkeyBinding.Custom(7L))
        assertTrue(WidgetCapabilities.isEnabled(custom, caps, keys))
        assertFalse(WidgetCapabilities.isEnabled(custom, caps.copy(customKeys = false), keys))
        assertFalse(WidgetCapabilities.isEnabled(custom, caps, emptyList()))
    }

    @Test
    fun `自定义鼠标键同样按 customKeys 位门控与标签`() {
        val mouseKeys = listOf(
            CustomHotkey(8L, "左键", listOf(HotkeyStep(0, CustomMouseKeys.LEFT))),
        )
        val action = Action(id = 1, rect = rect, trigger = HotkeyBinding.Custom(8L))
        assertTrue(WidgetCapabilities.isEnabled(action, caps, mouseKeys))
        assertFalse(WidgetCapabilities.isEnabled(action, caps.copy(customKeys = false), mouseKeys))
        assertEquals("左键", WidgetCapabilities.label(action, mouseKeys))
    }

    @Test
    fun `文本组件查 textInject 位`() {
        val text = Action(id = 1, rect = rect, trigger = null)
        assertTrue(WidgetCapabilities.isEnabled(text, caps, emptyList()))
        assertFalse(WidgetCapabilities.isEnabled(text, caps.copy(textInject = false), emptyList()))
    }

    // ---------- isEnabled：Knob / Wheel / Joystick ----------

    @Test
    fun `旋钮可用=任一方向绑定可解析`() {
        val bothValid = Knob(id = 1, rect = rect)
        assertTrue(WidgetCapabilities.isEnabled(bothValid, caps, emptyList()))
        // 单侧失效只影响该向，另一向照常触发（0.12.0 语义）
        val oneSideDead = Knob(
            id = 2, rect = rect,
            config = KnobConfig(cw = HotkeyBinding.Custom(999L), ccw = HotkeyBinding.Preset(1)),
        )
        assertTrue(WidgetCapabilities.isEnabled(oneSideDead, caps, keys))
        val noneBound = Knob(id = 3, rect = rect, config = KnobConfig(cw = null, ccw = null))
        assertFalse(WidgetCapabilities.isEnabled(noneBound, caps, keys))
    }

    @Test
    fun `滚轮可用=任一方向绑定可解析（语义同旋钮）`() {
        val wheel = Wheel(id = 1, rect = rect)
        assertTrue(WidgetCapabilities.isEnabled(wheel, caps, emptyList()))
        val noneBound = Wheel(
            id = 2, rect = rect,
            config = WheelConfig(positive = null, negative = HotkeyBinding.Custom(999L)),
        )
        assertFalse(WidgetCapabilities.isEnabled(noneBound, caps, keys))
    }

    @Test
    fun `摇杆可用=任一方向绑定有效单键_无 caps 门控`() {
        val joystick = Joystick(id = 1, rect = rect)
        assertTrue(WidgetCapabilities.isEnabled(joystick, caps.copy(consumer = false, customKeys = false), emptyList()))
        val noneBound = Joystick(id = 2, rect = rect, config = JoystickConfig(up = null, down = null, left = null, right = null, center = null))
        assertFalse(WidgetCapabilities.isEnabled(noneBound, caps, emptyList()))
    }

    @Test
    fun `任务栏组件查 taskbar 位_零配置组件`() {
        val taskbar = Taskbar(id = 1, rect = rect)
        assertTrue(WidgetCapabilities.isEnabled(taskbar, caps.copy(taskbar = true), emptyList()))
        assertFalse(WidgetCapabilities.isEnabled(taskbar, caps, emptyList()))
        assertEquals("任务栏", WidgetCapabilities.label(taskbar, keys))
        // 零配置组件无反馈域（0.24.0）
        assertTrue(taskbar.feedbackOrNull == null)
    }

    // ---------- isEnabled / label：Clipboard（0.35.0） ----------

    @Test
    fun `剪贴板组件查 clipboardTables 位_无反馈域`() {
        val clipboard = Clipboard(id = 1, rect = rect)
        assertTrue(WidgetCapabilities.isEnabled(clipboard, caps.copy(clipboardTables = true), emptyList()))
        assertFalse(WidgetCapabilities.isEnabled(clipboard, caps, emptyList()))
        assertEquals("剪贴板", WidgetCapabilities.label(clipboard, keys))
        // v1 无组件反馈域（0.35.0 D7）
        assertTrue(clipboard.feedbackOrNull == null)
    }

    // ---------- label ----------

    @Test
    fun `组件标签按类型与绑定`() {
        assertEquals("音量+", WidgetCapabilities.label(Action(id = 1, rect = rect, trigger = HotkeyBinding.Preset(ProtocolConstsPreset.VOLUME_UP)), keys))
        assertEquals("静音组合", WidgetCapabilities.label(Action(id = 1, rect = rect, trigger = HotkeyBinding.Custom(7L)), keys))
        assertEquals(HotkeyBinding.LABEL_INVALID, WidgetCapabilities.label(Action(id = 1, rect = rect, trigger = HotkeyBinding.Custom(999L)), keys))
        assertEquals("文本", WidgetCapabilities.label(Action(id = 1, rect = rect, trigger = null), keys))
        assertEquals("旋钮", WidgetCapabilities.label(Knob(id = 1, rect = rect), keys))
        assertEquals("滚轮", WidgetCapabilities.label(Wheel(id = 1, rect = rect), keys))
        assertEquals("摇杆", WidgetCapabilities.label(Joystick(id = 1, rect = rect), keys))
    }

    // ---------- feedbackOrNull 域 ----------

    @Test
    fun `反馈域 点按触发Action与Knob Wheel 参与_文本与Joystick 排除`() {
        val withFeedback = TriggerFeedback(sound = ResourceRef.Builtin("ding"))
        assertTrue(Action(id = 1, rect = rect, trigger = HotkeyBinding.Preset(1), feedback = withFeedback).feedbackOrNull == withFeedback)
        assertTrue(Knob(id = 1, rect = rect, feedback = withFeedback).feedbackOrNull == withFeedback)
        assertTrue(Wheel(id = 1, rect = rect, feedback = withFeedback).feedbackOrNull == withFeedback)
        // 文本组件（trigger=null）与 Joystick（按住式）不参与反馈域（0.15.0/0.17.0 组件域语义）
        assertTrue(Action(id = 2, rect = rect, trigger = null, feedback = withFeedback).feedbackOrNull == null)
        assertTrue(Joystick(id = 1, rect = rect).feedbackOrNull == null)
    }

    /** 协议预置常量短引用（可读性）。 */
    private object ProtocolConstsPreset {
        val VOLUME_UP = com.fennectools.core.protocol.ProtocolConsts.HotkeyPreset.VOLUME_UP
        val F5 = com.fennectools.core.protocol.ProtocolConsts.HotkeyPreset.F5
    }
}
