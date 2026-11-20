package com.simpletouch.feature.workspace

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * 摇杆组件配置单测（纯 JVM，0.14.0）：normalized 死区钳制、出厂默认预绑定 WASD。
 *
 * 方位判定/按住键集展开见 JoystickMathTest；手势与触发由 androidTest 覆盖。
 */
class JoystickConfigTest {

    // ---------- JoystickConfig.normalized ----------

    @Test
    fun `JoystickConfig_normalized 钳制死区到合法域`() {
        assertEquals(JoystickConfig.DEAD_ZONE_MAX_PERCENT, JoystickConfig(deadZonePercent = 200).normalized().deadZonePercent)
        assertEquals(JoystickConfig.DEAD_ZONE_MIN_PERCENT, JoystickConfig(deadZonePercent = 1).normalized().deadZonePercent)
        assertEquals(30, JoystickConfig(deadZonePercent = 30).normalized().deadZonePercent)
    }

    @Test
    fun `JoystickConfig_normalized 非法output回退按键模式`() {
        assertEquals(JoystickOutput.KEYS, JoystickConfig.DEFAULT.output)
        assertEquals(JoystickOutput.GAMEPAD_AXIS, JoystickConfig(output = JoystickOutput.GAMEPAD_AXIS).normalized().output)
        assertEquals(JoystickOutput.KEYS, JoystickConfig(output = "bogus").normalized().output)
    }

    @Test
    fun `JoystickConfig_normalized 不动键位绑定`() {
        val config = JoystickConfig(
            up = HeldBinding.Key(0x1A), down = null,
            left = HeldBinding.Key(0x04), right = null,
            center = HeldBinding.Key(0x2C),
        )
        val normalized = config.normalized()
        assertEquals(HeldBinding.Key(0x1A), normalized.up)
        assertNull(normalized.down)
        assertEquals(HeldBinding.Key(0x04), normalized.left)
        assertNull(normalized.right)
        assertEquals(HeldBinding.Key(0x2C), normalized.center)
    }

    // ---------- JoystickConfig.DEFAULT ----------

    @Test
    fun `JoystickConfig_DEFAULT 预绑定WASD且中心不绑定`() {
        assertEquals(JoystickConfig.DEFAULT_DEAD_ZONE_PERCENT, JoystickConfig.DEFAULT.deadZonePercent)
        assertEquals(HeldBinding.Key(JoystickConfig.DEFAULT_UP), JoystickConfig.DEFAULT.up)       // W
        assertEquals(HeldBinding.Key(JoystickConfig.DEFAULT_DOWN), JoystickConfig.DEFAULT.down)   // S
        assertEquals(HeldBinding.Key(JoystickConfig.DEFAULT_LEFT), JoystickConfig.DEFAULT.left)   // A
        assertEquals(HeldBinding.Key(JoystickConfig.DEFAULT_RIGHT), JoystickConfig.DEFAULT.right) // D
        assertNull(JoystickConfig.DEFAULT.center)
    }

    @Test
    fun `JoystickConfig_DEFAULT 出厂键位均在目录内`() {
        listOf(
            JoystickConfig.DEFAULT_UP,
            JoystickConfig.DEFAULT_DOWN,
            JoystickConfig.DEFAULT_LEFT,
            JoystickConfig.DEFAULT_RIGHT,
        ).forEach { assertTrue(JoystickKeys.isValid(it)) }
    }
}
