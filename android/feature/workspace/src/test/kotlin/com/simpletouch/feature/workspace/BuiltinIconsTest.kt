package com.simpletouch.feature.workspace

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/** 内置图标目录单测（纯 JVM）：标识协议/目录完整性/查找容错（0.16.0）。 */
class BuiltinIconsTest {

    @Test
    fun `目录条目 id 唯一且非空`() {
        val ids = BuiltinIcons.ALL.map { it.name }
        assertEquals(ids.size, ids.distinct().size)
        assertTrue(ids.all { it.isNotBlank() })
    }

    @Test
    fun `目录条目中文标签非空且唯一`() {
        val labels = BuiltinIcons.ALL.map { it.label }
        assertEquals(labels.size, labels.distinct().size)
        assertTrue(labels.all { it.isNotBlank() })
    }

    @Test
    fun `IDS 与 ALL 一一对应且带 builtin 前缀`() {
        assertEquals(BuiltinIcons.ALL.size, BuiltinIcons.IDS.size)
        BuiltinIcons.ALL.forEachIndexed { i, def ->
            assertEquals(BUILTIN_ICON_PREFIX + def.name, BuiltinIcons.IDS[i])
        }
    }

    @Test
    fun `byId 全量往返且覆盖预置键语义`() {
        BuiltinIcons.IDS.forEach { id ->
            assertEquals(id, BUILTIN_ICON_PREFIX + BuiltinIcons.byId(id)!!.name)
        }
        // 对齐 11 个预置快捷键语义的关键款：音量/媒体/刷新/关闭/桌面
        assertNotNull(BuiltinIcons.byId("builtin:volume_up"))
        assertNotNull(BuiltinIcons.byId("builtin:volume_down"))
        assertNotNull(BuiltinIcons.byId("builtin:volume_off"))
        assertNotNull(BuiltinIcons.byId("builtin:play"))
        assertNotNull(BuiltinIcons.byId("builtin:prev"))
        assertNotNull(BuiltinIcons.byId("builtin:next"))
        assertNotNull(BuiltinIcons.byId("builtin:refresh"))
        assertNotNull(BuiltinIcons.byId("builtin:close"))
        assertNotNull(BuiltinIcons.byId("builtin:desktop"))
    }

    @Test
    fun `byId 容错未知名与非 builtin 域`() {
        assertNull(BuiltinIcons.byId("builtin:nonexistent"))
        assertNull(BuiltinIcons.byId("file:icon.png"))
        assertNull(BuiltinIcons.byId(""))
    }
}
