package com.simpletouch.feature.workspace

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * 摇杆按住键跨组件计数单测（纯 JVM，0.14.0）：差分顺序（抬起先于按下）、
 * 重复目标零差分、多组件共享同键的计数语义（只在 0↔1 跳变产出注入）。
 */
class JoystickHoldTrackerTest {

    @Test
    fun `首次按下产出down差分_重复目标零差分`() {
        val tracker = JoystickHoldTracker()
        val (ups1, downs1) = tracker.update(1L, setOf(0x1A, 0x07))
        assertEquals(emptyList<Int>(), ups1)
        assertEquals(listOf(0x1A, 0x07), downs1)
        // 同一目标集重复上报（每个 move 事件都会报）：零差分零发送
        val (ups2, downs2) = tracker.update(1L, setOf(0x1A, 0x07))
        assertEquals(emptyList<Int>(), ups2)
        assertEquals(emptyList<Int>(), downs2)
    }

    @Test
    fun `方位切换_旧键抬起先于新键按下`() {
        val tracker = JoystickHoldTracker()
        tracker.update(1L, setOf(0x1A, 0x07)) // NE = W+D
        val (ups, downs) = tracker.update(1L, setOf(0x16))    // 切到 S
        assertEquals(listOf(0x1A, 0x07), ups)
        assertEquals(listOf(0x16), downs)
    }

    @Test
    fun `回中释放全部按住键`() {
        val tracker = JoystickHoldTracker()
        tracker.update(1L, setOf(0x1A, 0x07))
        val (ups, downs) = tracker.update(1L, emptySet())
        assertEquals(listOf(0x1A, 0x07), ups)
        assertEquals(emptyList<Int>(), downs)
        assertFalse(tracker.hasHeldKeys)
    }

    @Test
    fun `多组件共享同键_计数归零才注入抬起`() {
        val tracker = JoystickHoldTracker()
        tracker.update(1L, setOf(0x1A))
        tracker.update(2L, setOf(0x1A)) // 第二个摇杆也按住 W：计数 2，无新注入
        // 第一个松开：W 仍被第二个按住——不注入 up
        val (ups1, downs1) = tracker.update(1L, emptySet())
        assertEquals(emptyList<Int>(), ups1)
        assertEquals(emptyList<Int>(), downs1)
        assertTrue(tracker.hasHeldKeys)
        // 第二个也松开：计数归零——注入 up（release 只返回需抬起的列表）
        val ups2 = tracker.release(2L)
        assertEquals(listOf(0x1A), ups2)
        assertFalse(tracker.hasHeldKeys)
    }

    @Test
    fun `多组件共享同键_计数归零才注入按下`() {
        val tracker = JoystickHoldTracker()
        tracker.update(1L, setOf(0x1A))
        tracker.update(1L, emptySet()) // 释放
        val (ups, downs) = tracker.update(2L, setOf(0x1A)) // 第二个重新按住：计数 0→1
        assertEquals(emptyList<Int>(), ups)
        assertEquals(listOf(0x1A), downs)
    }

    @Test
    fun `release_未知组件与重复release均为空`() {
        val tracker = JoystickHoldTracker()
        assertEquals(emptyList<Int>(), tracker.release(99L))
        tracker.update(1L, setOf(0x1A))
        assertEquals(listOf(0x1A), tracker.release(1L))
        assertEquals(emptyList<Int>(), tracker.release(1L)) // 幂等
    }
}
