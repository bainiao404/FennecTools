package com.simpletouch.feature.workspace

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * 方向摇杆方位判定单测（纯 JVM，0.14.0）：8 扇区方位角判定、死区/扇区双滞回、
 * 按住键集的斜向展开（先纵后横）与无效 usage 过滤。
 *
 * 手势层语义（down 即判定、抬手释放）由 androidTest 覆盖；此处只测纯函数。
 */
class JoystickMathTest {

    private val deadZone = 100f

    // ---------- joystickZone：8 扇区判定 ----------

    @Test
    fun `正方向判定_推上方为N推右方为E`() {
        // 半径 200（远超死区 100），屏幕坐标 y 向下：上=dy<0
        assertEquals(JoystickZone.N, joystickZone(JoystickZone.CENTER, 0f, -200f, deadZone))
        assertEquals(JoystickZone.E, joystickZone(JoystickZone.CENTER, 200f, 0f, deadZone))
        assertEquals(JoystickZone.S, joystickZone(JoystickZone.CENTER, 0f, 200f, deadZone))
        assertEquals(JoystickZone.W, joystickZone(JoystickZone.CENTER, -200f, 0f, deadZone))
    }

    @Test
    fun `斜向判定_45度方位各归其扇区`() {
        val r = 141.4f // 200/√2
        assertEquals(JoystickZone.NE, joystickZone(JoystickZone.CENTER, r, -r, deadZone))
        assertEquals(JoystickZone.SE, joystickZone(JoystickZone.CENTER, r, r, deadZone))
        assertEquals(JoystickZone.SW, joystickZone(JoystickZone.CENTER, -r, r, deadZone))
        assertEquals(JoystickZone.NW, joystickZone(JoystickZone.CENTER, -r, -r, deadZone))
    }

    @Test
    fun `扇区中心附近的偏斜角度仍归该扇区`() {
        // N 中心 0°，±20° 内都应归 N（边界 22.5°）
        assertEquals(JoystickZone.N, joystickZone(JoystickZone.CENTER, 68f, -187f, deadZone))
        assertEquals(JoystickZone.E, joystickZone(JoystickZone.CENTER, 187f, -68f, deadZone))
    }

    // ---------- joystickZone：死区滞回 ----------

    @Test
    fun `死区内推入保持CENTER_越过死区才进入方向`() {
        assertEquals(JoystickZone.CENTER, joystickZone(JoystickZone.CENTER, 50f, 0f, deadZone))
        assertEquals(JoystickZone.E, joystickZone(JoystickZone.CENTER, 100f, 0f, deadZone))
    }

    @Test
    fun `回中滞回_方向态需退近到死区七成以下才回中`() {
        // 半径 80：在死区内但高于 0.7×100=70——方向态保持 E（防边界抖动）
        assertEquals(JoystickZone.E, joystickZone(JoystickZone.E, 80f, 0f, deadZone))
        // 半径 69：低于 70——回中
        assertEquals(JoystickZone.CENTER, joystickZone(JoystickZone.E, 69f, 0f, deadZone))
    }

    // ---------- joystickZone：扇区边界角滞回 ----------

    @Test
    fun `N与NE边界_新扇区未越过余量则停留原扇区`() {
        // 23°：最近扇区已是 NE，但仅越界 0.5°（< 余量 3°）——从 N 推来停留 N
        assertEquals(JoystickZone.N, joystickZone(JoystickZone.N, 78f, -182f, deadZone))
        // 35°：已越过边界 12.5°（> 余量）——切换到 NE
        assertEquals(JoystickZone.NE, joystickZone(JoystickZone.N, 115f, -164f, deadZone))
    }

    @Test
    fun `从NE退回N侧_同理需越过余量才切换`() {
        // 20°：最近扇区 N，但距 N 中心 20° > 19.5°（22.5−3）——从 NE 推来停留 NE
        assertEquals(JoystickZone.NE, joystickZone(JoystickZone.NE, 68f, -187f, deadZone))
        // 15°：距 N 中心 15° ≤ 19.5°——切换到 N
        assertEquals(JoystickZone.N, joystickZone(JoystickZone.NE, 52f, -193f, deadZone))
    }

    @Test
    fun `跨半圈大跳直接切到目标扇区`() {
        assertEquals(JoystickZone.S, joystickZone(JoystickZone.N, 0f, 200f, deadZone))
        assertEquals(JoystickZone.W, joystickZone(JoystickZone.N, -200f, 0f, deadZone))
    }

    // ---------- holdKeysFor：4 向展开与斜向组合 ----------

    /** 测试配置：W/A/S/D + 中心空格（全绑定）。 */
    private val full = JoystickConfig(
        up = 0x1A, down = 0x16, left = 0x04, right = 0x07, center = 0x2C,
    )

    @Test
    fun `四正方向各取对应单键`() {
        assertEquals(listOf(0x1A), holdKeysFor(JoystickZone.N, full))    // W
        assertEquals(listOf(0x16), holdKeysFor(JoystickZone.S, full))    // S
        assertEquals(listOf(0x04), holdKeysFor(JoystickZone.W, full))    // A
        assertEquals(listOf(0x07), holdKeysFor(JoystickZone.E, full))    // D
    }

    @Test
    fun `斜向组合相邻两键_顺序先纵后横`() {
        assertEquals(listOf(0x1A, 0x07), holdKeysFor(JoystickZone.NE, full)) // W+D
        assertEquals(listOf(0x1A, 0x04), holdKeysFor(JoystickZone.NW, full)) // W+A
        assertEquals(listOf(0x16, 0x07), holdKeysFor(JoystickZone.SE, full)) // S+D
        assertEquals(listOf(0x16, 0x04), holdKeysFor(JoystickZone.SW, full)) // S+A
    }

    @Test
    fun `中心绑定按住中心_未绑定则空集`() {
        assertEquals(listOf(0x2C), holdKeysFor(JoystickZone.CENTER, full))
        assertEquals(emptyList<Int>(), holdKeysFor(JoystickZone.CENTER, full.copy(center = null)))
    }

    @Test
    fun `未绑定方向为空集_不影响其他方向`() {
        val partial = full.copy(left = null)
        assertEquals(emptyList<Int>(), holdKeysFor(JoystickZone.W, partial))
        assertEquals(listOf(0x16, 0x04).filter { it != 0x04 }, holdKeysFor(JoystickZone.SW, partial)) // 仅 S
        assertEquals(listOf(0x1A), holdKeysFor(JoystickZone.N, partial))
    }

    @Test
    fun `无效usage视为未绑定`() {
        val invalid = full.copy(up = 0x99) // 不在 JoystickKeys 目录
        assertTrue(!JoystickKeys.isValid(0x99))
        assertEquals(emptyList<Int>(), holdKeysFor(JoystickZone.N, invalid))
        assertEquals(listOf(0x07), holdKeysFor(JoystickZone.NE, invalid)) // 仅 D
    }

    @Test
    fun `斜向两键同键时去重`() {
        val same = full.copy(right = 0x1A) // 右也绑 W
        assertEquals(listOf(0x1A), holdKeysFor(JoystickZone.NE, same))
    }

    // ---------- JoystickKeys 目录 ----------

    @Test
    fun `目录覆盖PC_HidToVk全集_标签可反查`() {
        assertEquals("W", JoystickKeys.labelOf(0x1A))
        assertEquals("↑", JoystickKeys.labelOf(0x52))
        assertEquals("空格", JoystickKeys.labelOf(0x2C))
        assertEquals(null, JoystickKeys.labelOf(0x99))
        // WASD 默认键必须在目录内（出厂可用）
        listOf(0x1A, 0x16, 0x04, 0x07).forEach { assertTrue(JoystickKeys.isValid(it)) }
    }
}
