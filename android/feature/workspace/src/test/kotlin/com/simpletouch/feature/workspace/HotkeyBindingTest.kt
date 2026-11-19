package com.simpletouch.feature.workspace

import com.simpletouch.protocol.Capabilities
import com.simpletouch.protocol.CustomHotkey
import com.simpletouch.protocol.HotkeyStep
import com.simpletouch.protocol.InputEvent
import com.simpletouch.protocol.ProtocolConsts
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * 触发绑定统一抽象单测（纯 JVM，0.18.0）：解析/门控/标签/去重键——
 * 替代散落在旧 sendClick/bindingEnabled/bindingLabel 的同构分支（各处等价语义在此一处覆盖）。
 */
class HotkeyBindingTest {

    private val caps = Capabilities(
        textInject = true, clipboard = true, macros = true, consumer = true, customKeys = true,
    )
    private val capsNoCustom = caps.copy(customKeys = false)
    private val keys = listOf(
        CustomHotkey(7L, "静音组合", listOf(HotkeyStep(ProtocolConsts.KeyMods.CTRL, 0x41))),
    )

    // ---------- resolveEvent ----------

    @Test
    fun `Preset 解析为 HOTKEY 事件`() {
        val event = HotkeyBinding.Preset(ProtocolConsts.HotkeyPreset.VOLUME_UP).resolveEvent(emptyList())
        assertEquals(InputEvent.HotkeyTrigger(ProtocolConsts.HotkeyPreset.VOLUME_UP), event)
    }

    @Test
    fun `Custom 解析为 HOTKEY_KEYS 事件`() {
        val event = HotkeyBinding.Custom(7L).resolveEvent(keys)
        assertEquals(InputEvent.HotkeyKeys(keys[0].steps), event)
    }

    @Test
    fun `无效预置 id 解析为 null`() {
        assertNull(HotkeyBinding.Preset(0xFFFF).resolveEvent(emptyList()))
    }

    @Test
    fun `Gamepad 解析为 GAMEPAD_TAP 事件`() {
        val event = HotkeyBinding.Gamepad(ProtocolConsts.GamepadButton.A).resolveEvent(emptyList())
        assertEquals(InputEvent.GamepadTap(ProtocolConsts.GamepadButton.A), event)
        val dpad = HotkeyBinding.Gamepad(ProtocolConsts.GamepadButton.DPAD_RIGHT).resolveEvent(emptyList())
        assertEquals(InputEvent.GamepadTap(ProtocolConsts.GamepadButton.DPAD_RIGHT), dpad)
    }

    @Test
    fun `越界手柄键解析为 null`() {
        assertNull(HotkeyBinding.Gamepad(0).resolveEvent(emptyList()))
        assertNull(HotkeyBinding.Gamepad(0x11).resolveEvent(emptyList()))
    }

    @Test
    fun `已删除的自定义键解析为 null`() {
        assertNull(HotkeyBinding.Custom(999L).resolveEvent(keys))
    }

    // ---------- isSupported ----------

    @Test
    fun `consumer 类预置需要 CONSUMER 位`() {
        assertTrue(HotkeyBinding.Preset(ProtocolConsts.HotkeyPreset.VOLUME_UP).isSupported(caps, emptyList()))
        assertFalse(HotkeyBinding.Preset(ProtocolConsts.HotkeyPreset.VOLUME_UP).isSupported(caps.copy(consumer = false), emptyList()))
    }

    @Test
    fun `macros 类预置需要 MACROS 位`() {
        assertTrue(HotkeyBinding.Preset(ProtocolConsts.HotkeyPreset.F5).isSupported(caps, emptyList()))
        assertFalse(HotkeyBinding.Preset(ProtocolConsts.HotkeyPreset.F5).isSupported(caps.copy(macros = false), emptyList()))
    }

    @Test
    fun `自定义键需要 customKeys 位且引用存在`() {
        assertTrue(HotkeyBinding.Custom(7L).isSupported(caps, keys))
        assertFalse(HotkeyBinding.Custom(7L).isSupported(capsNoCustom, keys))
        assertFalse(HotkeyBinding.Custom(999L).isSupported(caps, keys))
    }

    @Test
    fun `无效预置 id 门控恒 false`() {
        assertFalse(HotkeyBinding.Preset(0xFFFF).isSupported(caps, emptyList()))
    }

    @Test
    fun `手柄键需要 gamepad 位且值域有效`() {
        val capsGp = caps.copy(gamepad = true)
        assertTrue(HotkeyBinding.Gamepad(ProtocolConsts.GamepadButton.A).isSupported(capsGp, emptyList()))
        assertFalse(HotkeyBinding.Gamepad(ProtocolConsts.GamepadButton.A).isSupported(caps, emptyList()))
        assertFalse(HotkeyBinding.Gamepad(0x11).isSupported(capsGp, emptyList()))
    }

    // ---------- label ----------

    @Test
    fun `预置标签查表`() {
        assertEquals("音量+", HotkeyBinding.Preset(ProtocolConsts.HotkeyPreset.VOLUME_UP).label(emptyList()))
    }

    @Test
    fun `自定义标签查键表_已删除显示已失效`() {
        assertEquals("静音组合", HotkeyBinding.Custom(7L).label(keys))
        assertEquals(HotkeyBinding.LABEL_INVALID, HotkeyBinding.Custom(999L).label(keys))
    }

    @Test
    fun `无效预置标签显示已失效`() {
        assertEquals(HotkeyBinding.LABEL_INVALID, HotkeyBinding.Preset(0xFFFF).label(emptyList()))
    }

    @Test
    fun `手柄键标签查表_越界显示已失效`() {
        assertEquals("A", HotkeyBinding.Gamepad(ProtocolConsts.GamepadButton.A).label(emptyList()))
        assertEquals("十字→", HotkeyBinding.Gamepad(ProtocolConsts.GamepadButton.DPAD_RIGHT).label(emptyList()))
        assertEquals(HotkeyBinding.LABEL_INVALID, HotkeyBinding.Gamepad(0x11).label(emptyList()))
    }

    // ---------- dedupKey ----------

    @Test
    fun `去重键按类型与 id 区分`() {
        assertEquals("preset" to 1L, HotkeyBinding.Preset(1).dedupKey)
        assertEquals("custom" to 7L, HotkeyBinding.Custom(7L).dedupKey)
        assertEquals("gamepad" to 1L, HotkeyBinding.Gamepad(1).dedupKey)
        assertTrue(HotkeyBinding.Preset(1).dedupKey != HotkeyBinding.Custom(1L).dedupKey)
        assertTrue(HotkeyBinding.Preset(1).dedupKey != HotkeyBinding.Gamepad(1).dedupKey)
    }

    // ---------- fromJsonKeys ----------

    @Test
    fun `serde 键解析与畸形拒绝`() {
        assertEquals(HotkeyBinding.Preset(1), HotkeyBinding.fromJsonKeys("preset", 1L))
        assertEquals(HotkeyBinding.Custom(7L), HotkeyBinding.fromJsonKeys("custom", 7L))
        assertNull(HotkeyBinding.fromJsonKeys("bogus", 1L))
        assertNull(HotkeyBinding.fromJsonKeys("preset", 0L))
        assertNull(HotkeyBinding.fromJsonKeys(null, 1L))
    }

    @Test
    fun `serde 手柄键解析与值域拒绝`() {
        assertEquals(HotkeyBinding.Gamepad(0x10), HotkeyBinding.fromJsonKeys("gamepad", 0x10L))
        assertEquals(HotkeyBinding.Gamepad(1), HotkeyBinding.fromJsonKeys("gamepad", 1L))
        assertNull(HotkeyBinding.fromJsonKeys("gamepad", 0L))
        assertNull(HotkeyBinding.fromJsonKeys("gamepad", 0x11L))
        assertNull(HotkeyBinding.fromJsonKeys("gamepad", -1L))
    }
}
