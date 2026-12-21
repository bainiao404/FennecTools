package com.fennectools.feature.workspace

import com.fennectools.core.protocol.HotkeyStep
import com.fennectools.core.protocol.InputEvent
import com.fennectools.core.protocol.ProtocolConsts
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * 自定义键鼠标动作目录单测（0.45.0，纯 JVM）：本地保留 VK 值域/标签/事件映射，
 * 以及键位目录与标签的接入（鼠标步骤不进入 HOTKEY_KEYS）。
 */
class CustomMouseKeysTest {

    @Test
    fun `目录标签与分组`() {
        assertEquals("左键", CustomMouseKeys.label(CustomMouseKeys.LEFT))
        assertEquals("右键", CustomMouseKeys.label(CustomMouseKeys.RIGHT))
        assertEquals("中键", CustomMouseKeys.label(CustomMouseKeys.MIDDLE))
        assertEquals("滚轮上", CustomMouseKeys.label(CustomMouseKeys.WHEEL_UP))
        assertEquals("滚轮下", CustomMouseKeys.label(CustomMouseKeys.WHEEL_DOWN))
        assertEquals(
            listOf(CustomMouseKeys.GROUP_BUTTONS, CustomMouseKeys.GROUP_WHEEL),
            CustomMouseKeys.GROUPED.map { it.first },
        )
        assertEquals(
            listOf("左键", "右键", "中键"),
            CustomMouseKeys.GROUPED[0].second.map { it.label },
        )
        assertEquals(
            listOf("滚轮上", "滚轮下"),
            CustomMouseKeys.GROUPED[1].second.map { it.label },
        )
    }

    @Test
    fun `保留 VK 值域边界`() {
        assertTrue(CustomMouseKeys.isMouseVk(0xE0))
        assertTrue(CustomMouseKeys.isMouseVk(0xE4))
        assertFalse(CustomMouseKeys.isMouseVk(0xDF))
        assertFalse(CustomMouseKeys.isMouseVk(0xE5))
        assertFalse(CustomMouseKeys.isMouseVk(0x41))
        assertNull(CustomMouseKeys.events(0x41))
    }

    @Test
    fun `左中右键映射为 down-up 事件对`() {
        assertEquals(
            listOf(
                InputEvent.PointerButton(ProtocolConsts.MouseButton.LEFT, down = true),
                InputEvent.PointerButton(ProtocolConsts.MouseButton.LEFT, down = false),
            ),
            CustomMouseKeys.events(CustomMouseKeys.LEFT),
        )
        assertEquals(
            listOf(
                InputEvent.PointerButton(ProtocolConsts.MouseButton.RIGHT, down = true),
                InputEvent.PointerButton(ProtocolConsts.MouseButton.RIGHT, down = false),
            ),
            CustomMouseKeys.events(CustomMouseKeys.RIGHT),
        )
        assertEquals(
            listOf(
                InputEvent.PointerButton(ProtocolConsts.MouseButton.MIDDLE, down = true),
                InputEvent.PointerButton(ProtocolConsts.MouseButton.MIDDLE, down = false),
            ),
            CustomMouseKeys.events(CustomMouseKeys.MIDDLE),
        )
    }

    @Test
    fun `滚轮映射为一格滚动`() {
        assertEquals(listOf(InputEvent.PointerScroll(0, 1)), CustomMouseKeys.events(CustomMouseKeys.WHEEL_UP))
        assertEquals(listOf(InputEvent.PointerScroll(0, -1)), CustomMouseKeys.events(CustomMouseKeys.WHEEL_DOWN))
    }

    @Test
    fun `键位目录末尾包含鼠标按键与滚轮组`() {
        val groups = HotkeyKeyCatalog.GROUPS
        assertEquals(CustomMouseKeys.GROUP_BUTTONS, groups[groups.size - 2].title)
        assertEquals(CustomMouseKeys.GROUP_WHEEL, groups[groups.size - 1].title)
        assertEquals(
            CustomMouseKeys.ALL.map { it.vk },
            groups.takeLast(2).flatMap { group -> group.keys.map { it.vk } },
        )
        assertEquals("左键", HotkeyKeyCatalog.vkToLabel(CustomMouseKeys.LEFT))
        assertEquals("滚轮下", HotkeyKeyCatalog.vkToLabel(CustomMouseKeys.WHEEL_DOWN))
    }

    @Test
    fun `鼠标步骤标签忽略修饰键`() {
        assertEquals(
            "左键",
            HotkeyKeyCatalog.stepLabel(HotkeyStep(ProtocolConsts.KeyMods.CTRL, CustomMouseKeys.LEFT)),
        )
        assertEquals(
            "Ctrl+A → 滚轮上",
            HotkeyKeyCatalog.comboLabel(
                listOf(
                    HotkeyStep(ProtocolConsts.KeyMods.CTRL, 0x41),
                    HotkeyStep(0, CustomMouseKeys.WHEEL_UP),
                ),
            ),
        )
    }
}