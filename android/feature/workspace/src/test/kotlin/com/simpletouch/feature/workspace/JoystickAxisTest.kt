package com.simpletouch.feature.workspace

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import kotlin.math.abs

/**
 * 摇杆轴值计算单测（纯 JVM，0.23.0）：死区连续重映射（无边缘跳变）、方向归一缩放、
 * 斜推满=32767/√2≈23170（与协议向量 gamepad_axis_ne_full 同源）、端值钳制、y 轴取负。
 */
class JoystickAxisTest {

    private val maxR = 165f
    private val deadR = maxR * 0.25f // 41.25（死区 25%）

    @Test
    fun `死区内恒为零`() {
        assertEquals(0 to 0, joystickAxis(0f, 0f, maxR, deadR))
        assertEquals(0 to 0, joystickAxis(20f, -20f, maxR, deadR))       // 模长 28 < 41
        assertEquals(0 to 0, joystickAxis(0f, -deadR, maxR, deadR))      // 恰在死区边界
    }

    @Test
    fun `死区边缘连续重映射_无跳变`() {
        // 死区边界外 0.5px：轴值应接近 0（而非数千跳变）；上推（dy<0）→ y 正（-dy 对齐 XInput）
        val (x, y) = joystickAxis(0f, -(deadR + 0.5f), maxR, deadR)
        assertTrue("死区边缘轴值应接近零，实际 y=$y", y in 1..300)
        assertEquals(0, x)
    }

    @Test
    fun `上推满=正向满值_y取负对齐XInput`() {
        val (x, y) = joystickAxis(0f, -maxR, maxR, deadR)
        assertEquals(0, x)
        assertEquals(JOYSTICK_AXIS_MAX, y) // 屏幕上推（dy<0）→ XInput y 正向拉满
    }

    @Test
    fun `下推满=负向满值_左右推满各归其位`() {
        assertEquals(-JOYSTICK_AXIS_MAX, joystickAxis(0f, maxR, maxR, deadR).second)
        assertEquals(JOYSTICK_AXIS_MAX, joystickAxis(maxR, 0f, maxR, deadR).first)
        assertEquals(-JOYSTICK_AXIS_MAX, joystickAxis(-maxR, 0f, maxR, deadR).first)
    }

    @Test
    fun `斜推满=分量32767除根号2`() {
        val half = maxR / sqrt2()
        val (x, y) = joystickAxis(half, -half, maxR, deadR)
        // 浮点舍入 ±2 容差（理论值 32767/√2≈23170.1，Float 路径可能差 1）
        assertTrue("斜推满 x 分量应≈23170，实际 $x", abs(x - 23170) <= 2)
        assertTrue("斜推满 y 分量应≈23170，实际 $y", abs(y - 23170) <= 2)
    }

    @Test
    fun `超界钳制到s16域`() {
        // 推距超过最大半径（手指越过组件边缘）：模长钳 1.0
        val (x, y) = joystickAxis(0f, -(maxR * 1.5f), maxR, deadR)
        assertEquals(JOYSTICK_AXIS_MAX, y)
        assertEquals(0, x)
    }

    @Test
    fun `非法半径防御回零`() {
        assertEquals(0 to 0, joystickAxis(10f, -10f, 0f, 0f))
        assertEquals(0 to 0, joystickAxis(10f, -10f, maxR, maxR)) // 死区≥最大半径
        assertEquals(0 to 0, joystickAxis(10f, -10f, maxR, maxR + 1f))
    }

    @Test
    fun `推半程轴值约为重映射期望`() {
        // 推 0.5×maxR：normalized=(0.5−0.25)/0.75=1/3 → y=32767/3≈10922
        val (x, y) = joystickAxis(0f, -(maxR * 0.5f), maxR, deadR)
        assertEquals(0, x)
        assertTrue("y 应在 10922±50，实际 $y", abs(y - 10922) <= 50)
    }

    private fun sqrt2(): Float = kotlin.math.sqrt(2f)
}
