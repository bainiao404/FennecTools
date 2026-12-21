package com.fennectools.feature.workspace

import com.fennectools.core.protocol.ProtocolConsts
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * 任务栏堆叠分组单测（纯 JVM，0.25.0）：iconId 归并保持首现位置与组内快照原序（PC z 序）、
 * 开关关闭=平铺、聚合状态（前台/全最小化/后台）与纯固定项组语义。
 */
class TaskbarStackingTest {

    private val iconA = "a".repeat(32)
    private val iconB = "b".repeat(32)

    private fun item(id: Long, state: Int, iconId: String, title: String = "窗 $id") =
        TaskbarItem(id = id, state = state, iconId = iconId, title = title)

    private fun pinned(id: Long, iconId: String) =
        item(id, ProtocolConsts.Taskbar.ItemState.PINNED_NOT_RUNNING, iconId)

    // ---------- groupTaskbarItems 归并 ----------

    @Test
    fun `同 iconId 多窗口合并为一组且组员保持快照原序`() {
        val items = listOf(
            item(1, ProtocolConsts.Taskbar.ItemState.NORMAL, iconA),
            item(2, ProtocolConsts.Taskbar.ItemState.NORMAL, iconB),
            item(3, ProtocolConsts.Taskbar.ItemState.MINIMIZED, iconA),
            item(4, ProtocolConsts.Taskbar.ItemState.NORMAL, iconA),
        )
        val groups = groupTaskbarItems(items, stackEnabled = true)
        assertEquals(2, groups.size)
        assertEquals(listOf(1L, 3L, 4L), groups[0].members.map { it.id })
        assertEquals(listOf(2L), groups[1].members.map { it.id })
        assertTrue(groups[0].stacked)
        assertFalse(groups[1].stacked)
    }

    @Test
    fun `分组位置取首现成员且组间顺序按首现位置`() {
        // 窗口 A 在位次 0（如固定项槽位合并窗口），后续同应用窗口散落其后
        val items = listOf(
            item(1, ProtocolConsts.Taskbar.ItemState.NORMAL, iconB),
            item(2, ProtocolConsts.Taskbar.ItemState.NORMAL, iconA),
            item(3, ProtocolConsts.Taskbar.ItemState.NORMAL, iconA),
        )
        val groups = groupTaskbarItems(items, stackEnabled = true)
        assertEquals(iconB, groups[0].iconId)
        assertEquals(iconA, groups[1].iconId)
    }

    @Test
    fun `开关关闭时每条目独立一组等于平铺`() {
        val items = listOf(
            item(1, ProtocolConsts.Taskbar.ItemState.NORMAL, iconA),
            item(2, ProtocolConsts.Taskbar.ItemState.NORMAL, iconA),
        )
        val groups = groupTaskbarItems(items, stackEnabled = false)
        assertEquals(2, groups.size)
        assertTrue(groups.all { !it.stacked })
    }

    @Test
    fun `空快照分组为空`() {
        assertTrue(groupTaskbarItems(emptyList(), stackEnabled = true).isEmpty())
    }

    // ---------- 聚合状态 ----------

    @Test
    fun `组内任一前台聚合为前台`() {
        val group = TaskbarGroup(
            iconA,
            listOf(
                item(1, ProtocolConsts.Taskbar.ItemState.NORMAL, iconA),
                item(2, ProtocolConsts.Taskbar.ItemState.FOREGROUND, iconA),
            ),
        )
        assertEquals(ProtocolConsts.Taskbar.ItemState.FOREGROUND, group.aggregateState)
        assertTrue(group.hasWindow)
    }

    @Test
    fun `组内全最小化聚合为最小化`() {
        val group = TaskbarGroup(
            iconA,
            listOf(
                item(1, ProtocolConsts.Taskbar.ItemState.MINIMIZED, iconA),
                item(2, ProtocolConsts.Taskbar.ItemState.MINIMIZED, iconA),
            ),
        )
        assertEquals(ProtocolConsts.Taskbar.ItemState.MINIMIZED, group.aggregateState)
    }

    @Test
    fun `后台与最小化混合聚合为后台`() {
        val group = TaskbarGroup(
            iconA,
            listOf(
                item(1, ProtocolConsts.Taskbar.ItemState.NORMAL, iconA),
                item(2, ProtocolConsts.Taskbar.ItemState.MINIMIZED, iconA),
            ),
        )
        assertEquals(ProtocolConsts.Taskbar.ItemState.NORMAL, group.aggregateState)
    }

    @Test
    fun `纯固定项组无窗口语义`() {
        val group = TaskbarGroup(iconA, listOf(pinned(1, iconA)))
        assertFalse(group.hasWindow)
        assertFalse(group.stacked)
        assertEquals(ProtocolConsts.Taskbar.ItemState.NORMAL, group.aggregateState)
    }
}
