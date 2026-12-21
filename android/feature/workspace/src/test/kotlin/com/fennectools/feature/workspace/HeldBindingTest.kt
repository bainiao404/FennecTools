package com.fennectools.feature.workspace

import com.fennectools.core.protocol.Capabilities
import com.fennectools.core.protocol.InputEvent
import com.fennectools.core.protocol.ProtocolConsts
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * 摇杆按住式绑定单测（纯 JVM，0.22.0）：值域校验/caps 门控/事件解析/标签——
 * 单键无 caps 门控（KEY 为 v1 核心）、手柄键查 gamepadBtn 位、无效绑定恒不支持。
 */
class HeldBindingTest {

    private val baseCaps = Capabilities(
        textInject = true, clipboard = true, macros = true, consumer = true, customKeys = true,
    )
    private val capsWithGamepad = baseCaps.copy(gamepadBtn = true)

    // ---------- isValid ----------

    @Test
    fun `单键值域校验走JoystickKeys目录`() {
        assertTrue(HeldBinding.Key(0x1A).isValid())
        assertFalse(HeldBinding.Key(0x99).isValid())
    }

    @Test
    fun `手柄键值域校验走协议GamepadButton`() {
        assertTrue(HeldBinding.Gamepad(ProtocolConsts.GamepadButton.A).isValid())
        assertTrue(HeldBinding.Gamepad(0x10).isValid())
        assertFalse(HeldBinding.Gamepad(0).isValid())
        assertFalse(HeldBinding.Gamepad(0x11).isValid())
    }

    // ---------- isSupported ----------

    @Test
    fun `单键无caps门控`() {
        assertTrue(HeldBinding.Key(0x1A).isSupported(baseCaps))
        assertTrue(HeldBinding.Key(0x1A).isSupported(capsWithGamepad))
        assertFalse(HeldBinding.Key(0x99).isSupported(capsWithGamepad)) // 无效恒 false
    }

    @Test
    fun `手柄键查gamepadBtn位`() {
        assertFalse(HeldBinding.Gamepad(ProtocolConsts.GamepadButton.RT).isSupported(baseCaps))
        assertTrue(HeldBinding.Gamepad(ProtocolConsts.GamepadButton.RT).isSupported(capsWithGamepad))
        assertFalse(HeldBinding.Gamepad(0x11).isSupported(capsWithGamepad)) // 越界恒 false
    }

    // ---------- toEvent ----------

    @Test
    fun `单键解析为KEY_down_up对`() {
        assertEquals(InputEvent.KeyPress(0x1A, down = true, mods = 0), HeldBinding.Key(0x1A).toEvent(down = true))
        assertEquals(InputEvent.KeyPress(0x1A, down = false, mods = 0), HeldBinding.Key(0x1A).toEvent(down = false))
    }

    @Test
    fun `手柄键解析为GAMEPAD_BTN_down_up对`() {
        assertEquals(
            InputEvent.GamepadBtn(ProtocolConsts.GamepadButton.A, down = true),
            HeldBinding.Gamepad(ProtocolConsts.GamepadButton.A).toEvent(down = true),
        )
        assertEquals(
            InputEvent.GamepadBtn(ProtocolConsts.GamepadButton.RT, down = false),
            HeldBinding.Gamepad(ProtocolConsts.GamepadButton.RT).toEvent(down = false),
        )
    }

    // ---------- label ----------

    @Test
    fun `标签_单键查目录_手柄键查目录_无效已失效`() {
        assertEquals("W", HeldBinding.Key(0x1A).label())
        assertEquals("A", HeldBinding.Gamepad(ProtocolConsts.GamepadButton.A).label())
        assertEquals("RT", HeldBinding.Gamepad(ProtocolConsts.GamepadButton.RT).label())
        assertEquals(HeldBinding.LABEL_INVALID, HeldBinding.Key(0x99).label())
        assertEquals(HeldBinding.LABEL_INVALID, HeldBinding.Gamepad(0x11).label())
    }
}
