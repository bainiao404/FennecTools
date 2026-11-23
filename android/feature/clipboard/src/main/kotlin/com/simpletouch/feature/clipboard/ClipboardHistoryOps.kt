package com.simpletouch.feature.clipboard

/**
 * 剪贴板历史纯逻辑（0.30.0；无 Android 依赖，JVM 可测）。
 *
 * 规则：
 * 1. **相邻去重**：新条目与最新一条内容相同 → 不重复入库（PC 端同一内容多次复制不应刷屏）
 * 2. **数量上限**：最多 [MAX_ITEMS] 条，超出从尾部（最旧）淘汰
 * 3. **返回淘汰项**：调用方据此删除对应图片文件（文本无文件，忽略即可）
 */
object ClipboardHistoryOps {

    /** 历史条数上限（手机端内存 + 落盘一致）。 */
    const val MAX_ITEMS = 50

    /** 图片文件占用上限（超出按最旧淘汰；文本不占磁盘）。 */
    const val MAX_IMAGE_BYTES = 16L * 1024 * 1024

    /**
     * 插入一条新条目。
     *
     * @param items 现有条目（最新在前）
     * @param item 新条目
     * @return 插入后的列表与被淘汰的条目（调用方负责清理其图片文件）
     */
    fun insert(items: List<ClipboardItem>, item: ClipboardItem): InsertResult {
        if (items.isNotEmpty() && isSameContent(items.first(), item)) {
            return InsertResult(items, emptyList(), deduped = true)
        }
        val merged = ArrayList<ClipboardItem>(items.size + 1)
        merged.add(item)
        merged.addAll(items)

        val evicted = mutableListOf<ClipboardItem>()
        // ① 数量裁剪
        while (merged.size > MAX_ITEMS) {
            evicted.add(merged.removeAt(merged.size - 1))
        }
        // ② 图片体积裁剪（最旧优先；至少保留 1 条，避免一张大图把列表清空）
        var imageBytes = merged.sumOf { if (it.kind == ClipboardItem.Kind.IMAGE) it.byteSize.toLong() else 0L }
        while (imageBytes > MAX_IMAGE_BYTES && merged.size > 1) {
            val victim = merged.removeAt(merged.size - 1)
            if (victim.kind == ClipboardItem.Kind.IMAGE) imageBytes -= victim.byteSize
            evicted.add(victim)
        }
        return InsertResult(merged, evicted, deduped = false)
    }

    /** 删除指定条目，返回删除后的列表与被删条目（无匹配返回原列表 + null）。 */
    fun remove(items: List<ClipboardItem>, id: Long): Pair<List<ClipboardItem>, ClipboardItem?> {
        val index = items.indexOfFirst { it.id == id }
        if (index < 0) return items to null
        val removed = items[index]
        return (items.toMutableList().apply { removeAt(index) }) to removed
    }

    /**
     * 清空：返回需要删除文件的条目（图片）。文本条目无文件。
     */
    fun imagesOf(items: List<ClipboardItem>): List<ClipboardItem> =
        items.filter { it.kind == ClipboardItem.Kind.IMAGE && it.imagePath != null }

    /** 下一次可用 id（取现有最大值 +1；空列表=1）。 */
    fun nextId(items: List<ClipboardItem>): Long =
        (items.maxOfOrNull { it.id } ?: 0L) + 1L

    private fun isSameContent(a: ClipboardItem, b: ClipboardItem): Boolean {
        if (a.kind != b.kind) return false
        return when (a.kind) {
            ClipboardItem.Kind.TEXT -> a.text == b.text
            ClipboardItem.Kind.IMAGE -> {
                // 图片按尺寸 + 字节数判定（不发哈希，避免额外内存/CPU；同尺寸同字节数=同一张图的高置信近似）
                a.width == b.width && a.height == b.height && a.byteSize == b.byteSize
            }
        }
    }

    /**
     * @param items 新列表
     * @param evicted 需清理图片文件的被淘汰条目
     * @param deduped true=内容与最新一条相同，未入库（[items] 原样返回）
     */
    data class InsertResult(
        val items: List<ClipboardItem>,
        val evicted: List<ClipboardItem>,
        val deduped: Boolean,
    )
}