package com.fennectools.feature.workspace

import com.fennectools.core.protocol.ProtocolConsts
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/** 手柄按键目录单测（纯 JVM，0.21.0）：16 键与协议枚举一一对应、查表/分组/面键标记。 */
class GamepadButtonsTest {

    @Test
    fun `目录覆盖协议枚举全值域且无缺漏`() {
        val expected = (ProtocolConsts.GamepadButton.MIN..ProtocolConsts.GamepadButton.MAX).toList()
        assertEquals(expected, GamepadButtons.ALL.map { it.id })
        assertEquals(expected.size, GamepadButtons.ALL.map { it.id }.distinct().size)
    }

    @Test
    fun `byId 查表与无效值`() {
        assertEquals("A", GamepadButtons.byId(ProtocolConsts.GamepadButton.A.toLong())?.label)
        assertEquals("十字→", GamepadButtons.byId(ProtocolConsts.GamepadButton.DPAD_RIGHT.toLong())?.label)
        assertNull(GamepadButtons.byId(0L))
        assertNull(GamepadButtons.byId(0x11L))
    }

    @Test
    fun `分组覆盖全部键且无重复无空组`() {
        val grouped = GamepadButtons.GROUPED.flatMap { it.second }
        assertEquals(GamepadButtons.ALL.size, grouped.size)
        assertEquals(GamepadButtons.ALL.toSet(), grouped.toSet())
        GamepadButtons.GROUPED.forEach { (_, list) -> assertTrue(list.isNotEmpty()) }
    }

    @Test
    fun `ABXY 四面键标记恰四枚`() {
        val face = GamepadButtons.ALL.filter { it.isFaceKey }.map { it.id }.toSet()
        assertEquals(
            setOf(
                ProtocolConsts.GamepadButton.A,
                ProtocolConsts.GamepadButton.B,
                ProtocolConsts.GamepadButton.X,
                ProtocolConsts.GamepadButton.Y,
            ),
            face,
        )
    }
}
