package com.fennectools.feature.workspace

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * 方案库状态机单测（纯 JVM，0.18.0 自 app SettingsStore 迁入后补测试盲区——
 * 保存/放弃/另存为/新建/删除在旧实现零覆盖）。Compose 状态在 JVM 可直接驱动。
 */
class SchemeLibraryTest {

    private fun scheme(id: Long, name: String = "方案$id") = LayoutScheme(
        id = id, name = name, orientation = SchemeOrientation.LANDSCAPE,
        pages = listOf(CanvasPage(touchpad = LayoutRect(0f, 0.55f, 1f, 0.45f))),
    )

    private fun library(vararg schemes: LayoutScheme, activeId: Long = DefaultSchemes.DEFAULT_SCHEME_ID) =
        SchemeLibrary(schemes.toList(), activeId)

    // ---------- selectScheme ----------

    @Test
    fun `selectScheme 切换激活方案_不存在或编辑态忽略`() {
        val lib = library(scheme(1), scheme(2), activeId = 1)
        assertTrue(lib.selectScheme(2))
        assertEquals(2, lib.activeSchemeId)
        assertFalse(lib.selectScheme(999))
        assertEquals(2, lib.activeSchemeId)
        lib.startEdit()
        assertFalse("编辑态禁止切换", lib.selectScheme(1))
        assertEquals(2, lib.activeSchemeId)
    }

    // ---------- 编辑态生命周期 ----------

    @Test
    fun `startEdit_updateDraft_saveDraft 草稿写回并激活`() {
        val lib = library(scheme(1), scheme(2), activeId = 1)
        lib.startEdit()
        assertEquals(1L, lib.draftScheme?.id)
        lib.updateDraft(scheme(1).copy(name = "改名"))
        assertEquals("改名", lib.draftScheme?.name)
        lib.saveDraft()
        assertNull("保存后退出编辑态", lib.draftScheme)
        assertEquals("改名", lib.schemes.first { it.id == 1L }.name)
        assertEquals(1L, lib.activeSchemeId)
    }

    @Test
    fun `discardDraft 丢弃草稿不动方案库`() {
        val lib = library(scheme(1))
        lib.startEdit()
        lib.updateDraft(scheme(1).copy(name = "改名"))
        lib.discardDraft()
        assertNull(lib.draftScheme)
        assertEquals("方案1", lib.schemes[0].name)
    }

    @Test
    fun `updateDraft 在非编辑态无操作`() {
        val lib = library(scheme(1))
        lib.updateDraft(scheme(1).copy(name = "改名"))
        assertNull(lib.draftScheme)
    }

    @Test
    fun `saveDraftAsNew 复制为新方案并激活_上限拒绝`() {
        val lib = library(scheme(1))
        lib.startEdit()
        assertTrue(lib.saveDraftAsNew("副本"))
        assertNull(lib.draftScheme)
        assertEquals(2, lib.schemes.size)
        assertEquals("副本", lib.activeScheme.name)
        // 填满到上限后拒绝
        repeat(WorkspaceGeometry.MAX_SCHEMES - 2) { i ->
            lib.startEdit()
            assertTrue(lib.saveDraftAsNew("s$i"))
        }
        lib.startEdit()
        assertFalse("方案数达上限", lib.saveDraftAsNew("溢出"))
        assertEquals(WorkspaceGeometry.MAX_SCHEMES, lib.schemes.size)
    }

    // ---------- 新建/重命名/删除 ----------

    @Test
    fun `addScheme 追加并激活_上限拒绝`() {
        val lib = library(scheme(1))
        // addScheme 统一重分配 id（时间戳防冲突，同旧 SettingsStore 行为）——断言名称与激活
        assertTrue(lib.addScheme(scheme(0, "新方案")))
        assertEquals("新方案", lib.activeScheme.name)
        assertEquals(2, lib.schemes.size)
        repeat(WorkspaceGeometry.MAX_SCHEMES - 2) { lib.addScheme(scheme(100L + it)) }
        assertFalse("方案数达上限", lib.addScheme(scheme(999)))
    }

    @Test
    fun `renameScheme 只改目标`() {
        val lib = library(scheme(1), scheme(2))
        lib.renameScheme(2, "新名")
        assertEquals("方案1", lib.schemes[0].name)
        assertEquals("新名", lib.schemes[1].name)
    }

    @Test
    fun `deleteScheme 默认方案与最后一个方案保护`() {
        val lib = library(scheme(1))
        assertFalse("「默认」不可删", lib.deleteScheme(1))
        assertEquals(1, lib.schemes.size)
        val lib2 = library(scheme(1), scheme(2), activeId = 2)
        assertTrue(lib2.deleteScheme(2))
        assertEquals(1, lib2.schemes.size)
        // 删除激活方案后回落「默认」
        assertEquals(DefaultSchemes.DEFAULT_SCHEME_ID, lib2.activeSchemeId)
        assertFalse("仅剩 1 个不可删", lib2.deleteScheme(1))
    }

    // ---------- persist 回调 ----------

    @Test
    fun `写路径触发 onPersist_读路径不触发`() {
        var persisted = 0
        val lib = SchemeLibrary(listOf(scheme(1)), 1, onPersist = { persisted++ })
        lib.selectScheme(1) // 无实际变化也触发（与旧 SettingsStore 行为一致：select 即 persist）
        assertTrue(persisted > 0)
        val before = persisted
        lib.startEdit()
        lib.updateDraft(scheme(1).copy(name = "x")) // 草稿更新不落盘（仅内存预览）
        assertEquals(before, persisted)
        lib.saveDraft()
        assertEquals(before + 1, persisted)
    }

    // ---------- activeScheme 兜底 ----------

    @Test
    fun `activeScheme 编辑态优先_激活缺失兜底首方案`() {
        val lib = library(scheme(1), scheme(2), activeId = 2)
        assertEquals(2, lib.activeScheme.id)
        lib.startEdit()
        assertEquals("编辑态返回草稿", lib.draftScheme?.id, lib.activeScheme.id)
        lib.discardDraft()
        // replaceState 后 activeId 无匹配 → 兜底首方案
        lib.replaceState(listOf(scheme(9)), 777)
        assertEquals(9, lib.activeScheme.id)
        assertEquals(DefaultSchemes.DEFAULT_SCHEME_ID, lib.activeSchemeId)
    }
}
