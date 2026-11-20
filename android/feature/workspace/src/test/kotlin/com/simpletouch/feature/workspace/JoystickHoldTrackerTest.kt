package com.simpletouch.feature.workspace

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * 摇杆按住键跨组件计数单测（纯 JVM，0.14.0）：差分顺序（抬起先于按下）、
 * 重复目标零差分、多组件共享同键的计数语义（只在 0↔1 跳变产出注入）。
 * 0.22.0：身份泛化为 [HeldBinding]（数据类相等），单键/手柄键混排共享计数。
 */
class JoystickHoldTrackerTest {

    @Test
    fun `首次按下产出down差分_重复目标零差分`() {
        val tracker = JoystickHoldTracker()
        val (ups1, downs1) = tracker.update(1L, setOf(HeldBinding.Key(0x1A), HeldBinding.Key(0x07)))
        assertEquals(emptyList<HeldBinding>(), ups1)
        assertEquals(listOf(HeldBinding.Key(0x1A), HeldBinding.Key(0x07)), downs1)
        // 同一目标集重复上报（每个 move 事件都会报）：零差分零发送
        val (ups2, downs2) = tracker.update(1L, setOf(HeldBinding.Key(0x1A), HeldBinding.Key(0x07)))
        assertEquals(emptyList<HeldBinding>(), ups2)
        assertEquals(emptyList<HeldBinding>(), downs2)
    }

    @Test
    fun `方位切换_旧键抬起先于新键按下`() {
        val tracker = JoystickHoldTracker()
        tracker.update(1L, setOf(HeldBinding.Key(0x1A), HeldBinding.Key(0x07))) // NE = W+D
        val (ups, downs) = tracker.update(1L, setOf(HeldBinding.Key(0x16)))    // 切到 S
        assertEquals(listOf(HeldBinding.Key(0x1A), HeldBinding.Key(0x07)), ups)
        assertEquals(listOf(HeldBinding.Key(0x16)), downs)
    }

    @Test
    fun `回中释放全部按住键`() {
        val tracker = JoystickHoldTracker()
        tracker.update(1L, setOf(HeldBinding.Key(0x1A), HeldBinding.Key(0x07)))
        val (ups, downs) = tracker.update(1L, emptySet())
        assertEquals(listOf(HeldBinding.Key(0x1A), HeldBinding.Key(0x07)), ups)
        assertEquals(emptyList<HeldBinding>(), downs)
        assertFalse(tracker.hasHeldKeys)
    }

    @Test
    fun `多组件共享同键_计数归零才注入抬起`() {
        val tracker = JoystickHoldTracker()
        tracker.update(1L, setOf(HeldBinding.Key(0x1A)))
        tracker.update(2L, setOf(HeldBinding.Key(0x1A))) // 第二个摇杆也按住 W：计数 2，无新注入
        // 第一个松开：W 仍被第二个按住——不注入 up
        val (ups1, downs1) = tracker.update(1L, emptySet())
        assertEquals(emptyList<HeldBinding>(), ups1)
        assertEquals(emptyList<HeldBinding>(), downs1)
        assertTrue(tracker.hasHeldKeys)
        // 第二个也松开：计数归零——注入 up（release 只返回需抬起的列表）
        val ups2 = tracker.release(2L)
        assertEquals(listOf(HeldBinding.Key(0x1A)), ups2)
        assertFalse(tracker.hasHeldKeys)
    }

    @Test
    fun `多组件共享同键_计数归零才注入按下`() {
        val tracker = JoystickHoldTracker()
        tracker.update(1L, setOf(HeldBinding.Key(0x1A)))
        tracker.update(1L, emptySet()) // 释放
        val (ups, downs) = tracker.update(2L, setOf(HeldBinding.Key(0x1A))) // 第二个重新按住：计数 0→1
        assertEquals(emptyList<HeldBinding>(), ups)
        assertEquals(listOf(HeldBinding.Key(0x1A)), downs)
    }

    @Test
    fun `release_未知组件与重复release均为空`() {
        val tracker = JoystickHoldTracker()
        assertEquals(emptyList<HeldBinding>(), tracker.release(99L))
        tracker.update(1L, setOf(HeldBinding.Key(0x1A)))
        assertEquals(listOf(HeldBinding.Key(0x1A)), tracker.release(1L))
        assertEquals(emptyList<HeldBinding>(), tracker.release(1L)) // 幂等
    }

    @Test
    fun `单键与手柄键混排_同身份去重与跨域共享计数`() {
        val tracker = JoystickHoldTracker()
        // 手柄键与单键是不同身份：同目标集两个绑定都按下
        val (d1, d2) = tracker.update(1L, setOf(HeldBinding.Gamepad(0x01), HeldBinding.Key(0x1A)))
        assertTrue(d1.isEmpty())
        assertEquals(listOf(HeldBinding.Gamepad(0x01), HeldBinding.Key(0x1A)), d2)
        // 组件 2 也按住同一手柄键（计数 1→2 不注入）；组件 1 目标集收缩=同时松开 W：仅 W 注入 up
        tracker.update(2L, setOf(HeldBinding.Gamepad(0x01)))
        val (ups, downs) = tracker.update(1L, setOf(HeldBinding.Gamepad(0x01)))
        assertEquals(listOf(HeldBinding.Key(0x1A)), ups)
        assertTrue(downs.isEmpty())
        // 组件 2 松手：A 仍被组件 1 按住（计数 2→1）——不注入 up
        assertEquals(emptyList<HeldBinding>(), tracker.release(2L))
        // 组件 1 也松手：计数归零——注入 up
        assertEquals(listOf(HeldBinding.Gamepad(0x01)), tracker.release(1L))
        assertFalse(tracker.hasHeldKeys)
    }
}
