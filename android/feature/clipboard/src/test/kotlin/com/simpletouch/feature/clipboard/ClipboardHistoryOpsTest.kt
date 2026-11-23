package com.simpletouch.feature.clipboard

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** 剪贴板历史纯逻辑（0.30.0）：相邻去重、数量裁剪、图片体积淘汰、删除/清空/nextId。 */
class ClipboardHistoryOpsTest {

    private fun text(id: Long, s: String, at: Long = id) =
        ClipboardItem(id = id, kind = ClipboardItem.Kind.TEXT, text = s, receivedAtMs = at)

    private fun image(id: Long, w: Int = 100, h: Int = 80, bytes: Int = 10_000, path: String? = "/tmp/$id.png") =
        ClipboardItem(
            id = id, kind = ClipboardItem.Kind.IMAGE, imagePath = path,
            width = w, height = h, byteSize = bytes, receivedAtMs = id,
        )

    @Test
    fun 插入_最新在前() {
        val first = ClipboardHistoryOps.insert(emptyList(), text(1, "a"))
        val second = ClipboardHistoryOps.insert(first.items, text(2, "b"))
        assertEquals(listOf(2L, 1L), second.items.map { it.id })
        assertFalse(second.deduped)
    }

    @Test
    fun 相邻去重_相同文本不重复入库() {
        val base = ClipboardHistoryOps.insert(emptyList(), text(1, "same")).items
        val dup = ClipboardHistoryOps.insert(base, text(2, "same"))
        assertTrue(dup.deduped)
        assertEquals(base, dup.items) // 原样返回
        assertTrue(dup.evicted.isEmpty())
    }

    @Test
    fun 相邻去重_非相邻同内容仍入库() {
        var items = ClipboardHistoryOps.insert(emptyList(), text(1, "A")).items
        items = ClipboardHistoryOps.insert(items, text(2, "B")).items
        val again = ClipboardHistoryOps.insert(items, text(3, "A"))
        assertFalse(again.deduped)
        assertEquals(listOf(3L, 2L, 1L), again.items.map { it.id })
    }

    @Test
    fun 相邻去重_同尺寸同字节数的图片视为同一张() {
        val base = ClipboardHistoryOps.insert(emptyList(), image(1)).items
        val dup = ClipboardHistoryOps.insert(base, image(2))
        assertTrue(dup.deduped)
        // 尺寸或字节数不同 → 不同图
        assertFalse(ClipboardHistoryOps.insert(base, image(3, w = 101)).deduped)
        assertFalse(ClipboardHistoryOps.insert(base, image(4, bytes = 10_001)).deduped)
    }

    @Test
    fun 文本与图片不互相去重() {
        val base = ClipboardHistoryOps.insert(emptyList(), text(1, "x")).items
        assertFalse(ClipboardHistoryOps.insert(base, image(2)).deduped)
    }

    @Test
    fun 数量上限_超出淘汰最旧且返回淘汰项() {
        var items = emptyList<ClipboardItem>()
        repeat(ClipboardHistoryOps.MAX_ITEMS) { i ->
            items = ClipboardHistoryOps.insert(items, text(i + 1L, "t$i")).items
        }
        assertEquals(ClipboardHistoryOps.MAX_ITEMS, items.size)

        val result = ClipboardHistoryOps.insert(items, text(999, "overflow"))
        assertEquals(ClipboardHistoryOps.MAX_ITEMS, result.items.size)
        assertEquals(999L, result.items.first().id)
        assertEquals(1, result.evicted.size)
        assertEquals(1L, result.evicted.first().id) // 最旧
        assertFalse(result.items.any { it.id == 1L })
    }

    @Test
    fun 图片体积超限_按最旧淘汰图片() {
        // 每张约 6MB 图片，上限 16MB → 3 张（18MB）超限，最旧的应被淘汰；
        // 字节数各自不同，避免被相邻去重规则拦下（同尺寸同字节数视为同一张图）
        val big = { id: Long -> image(id, bytes = 6 * 1024 * 1024 + id.toInt()) }
        var items = ClipboardHistoryOps.insert(emptyList(), big(1)).items
        items = ClipboardHistoryOps.insert(items, big(2)).items
        items = ClipboardHistoryOps.insert(items, big(3)).items // ≈18MB → 淘汰 id=1
        assertFalse(items.any { it.id == 1L })
        val totalBytes = items.sumOf { it.byteSize.toLong() }
        assertTrue(totalBytes <= ClipboardHistoryOps.MAX_IMAGE_BYTES)
    }

    @Test
    fun 图片体积超限_至少保留一条() {
        val huge = image(1, bytes = 40 * 1024 * 1024) // 单张就超上限
        val items = ClipboardHistoryOps.insert(emptyList(), huge).items
        assertEquals(1, items.size) // 至少保留最新一条，不清空列表
    }

    @Test
    fun 删除单条_返回被删条目() {
        var items = ClipboardHistoryOps.insert(emptyList(), text(1, "a")).items
        items = ClipboardHistoryOps.insert(items, image(2)).items
        val (after, removed) = ClipboardHistoryOps.remove(items, 2)
        assertEquals(listOf(1L), after.map { it.id })
        assertEquals(2L, removed?.id)
        // 不存在的 id：原列表不变
        val (same, none) = ClipboardHistoryOps.remove(after, 42)
        assertEquals(after, same)
        assertEquals(null, none)
    }

    @Test
    fun 清空_imagesOf只返回图片条目() {
        var items = ClipboardHistoryOps.insert(emptyList(), text(1, "a")).items
        items = ClipboardHistoryOps.insert(items, image(2, bytes = 11_000)).items
        items = ClipboardHistoryOps.insert(items, image(3, bytes = 12_000)).items
        val images = ClipboardHistoryOps.imagesOf(items)
        assertEquals(listOf(3L, 2L), images.map { it.id })
        assertTrue(images.all { it.imagePath != null })
    }

    @Test
    fun nextId_取最大值加一() {
        assertEquals(1L, ClipboardHistoryOps.nextId(emptyList()))
        val items = listOf(text(7, "a"), image(3), text(11, "c"))
        assertEquals(12L, ClipboardHistoryOps.nextId(items))
    }

    @Test
    fun 文本预览_折叠换行并截断() {
        val item = text(1, "line1\nline2\tend")
        assertEquals("line1 line2 end", item.preview())
        val long = text(2, "x".repeat(300))
        assertEquals(200, long.preview().length)
        assertTrue(long.preview().endsWith("…"))
    }

    @Test
    fun 接收进度_fraction_未知总量返回null() {
        assertEquals(0.5f, ClipboardReceiving(50, 100).fraction)
        assertEquals(null, ClipboardReceiving(50, 0).fraction)
        assertEquals(1f, ClipboardReceiving(200, 100).fraction) // 越界钳制
    }
}