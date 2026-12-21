package com.fennectools.feature.clipboard

import com.fennectools.core.protocol.ProtocolConsts
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.security.MessageDigest

/**
 * 协议 v3 双剪贴板表存储（PC 表 / 安卓表）。
 *
 * - 两张表完全独立：不合并、不跨表去重；安卓端只写安卓表，PC 表是镜像。
 * - 每表 100 条 / 128 MiB / 置顶 20 条；源表按 SHA-256 表内去重。
 * - 内容文件：`clipboard-tables/<android|pc>/{text,images}/<id>.*`；元数据 `table.json`。
 * - 元数据常驻内存，正文按需读盘，避免镜像完整缓存占满 Java 堆。
 */
class ClipboardTableStore(private val root: File) {

    companion object {
        const val MAX_ENTRIES = 100
        const val MAX_PINNED = 20
        const val MAX_PREVIEW_BYTES = 180
        const val MAX_TEXT_BYTES = 512 * 1024
        const val MAX_IMAGE_BYTES = 4 * 1024 * 1024
        const val MAX_TABLE_BYTES = 128L * 1024L * 1024L

        fun hashContent(content: ByteArray): ByteArray =
            MessageDigest.getInstance("SHA-256").digest(content)

        fun maxBytesFor(kind: Int): Int =
            if (kind == ProtocolConsts.ClipboardTable.KIND_TEXT) MAX_TEXT_BYTES else MAX_IMAGE_BYTES

        fun textPreview(utf8: ByteArray): String {
            var text = String(utf8, Charsets.UTF_8)
                .replace('\r', ' ')
                .replace('\n', ' ')
                .replace('\t', ' ')
                .trim()
            text = text.replace(Regex(" +"), " ")
            if (text.isEmpty()) return "文本"
            val out = StringBuilder()
            for (ch in text) {
                out.append(ch)
                if (out.toString().toByteArray(Charsets.UTF_8).size > MAX_PREVIEW_BYTES) {
                    out.deleteCharAt(out.length - 1)
                    break
                }
            }
            return out.toString()
        }

        fun imagePreview(sizeBytes: Int, width: Int, height: Int): String {
            val kb = (sizeBytes + 1023) / 1024
            return if (width > 0 && height > 0) "图片 $kb KB · ${width}×$height" else "图片 $kb KB"
        }

        fun isValidTable(table: Int): Boolean =
            table == ProtocolConsts.ClipboardTable.TABLE_PC ||
                table == ProtocolConsts.ClipboardTable.TABLE_ANDROID

        fun isValidKind(kind: Int): Boolean =
            kind == ProtocolConsts.ClipboardTable.KIND_TEXT ||
                kind == ProtocolConsts.ClipboardTable.KIND_IMAGE
    }

    data class Entry(
        val id: Long,
        val kind: Int,
        val pinned: Boolean,
        val createdAtMs: Long,
        val sizeBytes: Int,
        val width: Int,
        val height: Int,
        val sha256: ByteArray,
        val preview: String,
        var content: ByteArray? = null,
    )

    data class AddResult(
        val ok: Boolean,
        val id: Long = 0,
        val deduped: Boolean = false,
        val evicted: List<Long> = emptyList(),
        val error: String? = null,
    )

    private class TableState {
        var revision: Long = 0
        var nextId: Long = 1
        val entries = ArrayList<Entry>()
    }

    private val tables = arrayOf(TableState(), TableState())

    init {
        load()
    }

    fun revision(table: Int): Long = state(table).revision

    fun entries(table: Int): List<Entry> = state(table).entries

    fun find(table: Int, id: Long): Entry? = state(table).entries.firstOrNull { it.id == id }

    fun current(table: Int): Entry? =
        state(table).entries.maxWithOrNull(
            compareBy<Entry> { it.createdAtMs }.thenBy { it.id },
        )

    fun pinnedCount(table: Int): Int = state(table).entries.count { it.pinned }

    fun totalBytes(table: Int): Long = state(table).entries.sumOf { it.sizeBytes.toLong() }

    fun hasContent(table: Int, id: Long): Boolean {
        val entry = find(table, id) ?: return false
        return entry.content != null || contentFile(table, entry).exists()
    }

    fun addLocal(
        table: Int,
        kind: Int,
        content: ByteArray,
        width: Int,
        height: Int,
        createdAtMs: Long,
    ): AddResult {
        if (!isValidTable(table) || !isValidKind(kind) || content.isEmpty()) {
            return AddResult(false, error = "内容为空或类型非法")
        }
        if (content.size > maxBytesFor(kind)) return AddResult(false, error = "内容超过单条上限")
        val st = state(table)
        val digest = hashContent(content)
        val same = st.entries.firstOrNull { it.sha256.contentEquals(digest) }
        if (same != null) {
            val oldKind = same.kind
            val updated = same.copy(
                kind = kind,
                createdAtMs = createdAtMs,
                sizeBytes = content.size,
                width = width.coerceIn(0, 65535),
                height = height.coerceIn(0, 65535),
                sha256 = digest,
                preview = if (kind == ProtocolConsts.ClipboardTable.KIND_TEXT) {
                    textPreview(content)
                } else {
                    imagePreview(content.size, width, height)
                },
                content = content,
            )
            if (oldKind != kind) deleteContentFiles(table, same)
            st.entries.remove(same)
            st.entries.add(updated)
            st.revision++
            sort(st)
            writeContentFile(table, updated)
            saveMeta(table)
            return AddResult(true, updated.id, deduped = true)
        }
        val entry = Entry(
            id = st.nextId++,
            kind = kind,
            pinned = false,
            createdAtMs = createdAtMs,
            sizeBytes = content.size,
            width = width.coerceIn(0, 65535),
            height = height.coerceIn(0, 65535),
            sha256 = digest,
            preview = if (kind == ProtocolConsts.ClipboardTable.KIND_TEXT) {
                textPreview(content)
            } else {
                imagePreview(content.size, width, height)
            },
            content = content,
        )
        st.entries.add(entry)
        st.revision++
        sort(st)
        val evicted = trim(table, st)
        writeContentFile(table, entry)
        saveMeta(table)
        return AddResult(true, entry.id, evicted = evicted)
    }

    fun setPinned(table: Int, id: Long, pinned: Boolean): Boolean {
        val entry = find(table, id) ?: return false
        if (entry.pinned == pinned) return true
        if (pinned && pinnedCount(table) >= MAX_PINNED) return false
        val st = state(table)
        val index = st.entries.indexOf(entry)
        st.entries[index] = entry.copy(pinned = pinned)
        st.revision++
        sort(st)
        saveMeta(table)
        return true
    }

    fun remove(table: Int, id: Long): Boolean {
        val st = state(table)
        val entry = st.entries.firstOrNull { it.id == id } ?: return false
        st.entries.remove(entry)
        deleteContentFiles(table, entry)
        st.revision++
        saveMeta(table)
        return true
    }

    fun clear(table: Int) {
        val st = state(table)
        st.entries.forEach { deleteContentFiles(table, it) }
        st.entries.clear()
        st.revision++
        saveMeta(table)
    }

    /** 全量替换镜像表；相同 hash 的正文文件被复用。 */
    fun replaceMirror(table: Int, revision: Long, metadata: List<Entry>) {
        val st = state(table)
        val old = st.entries.toList()
        val next = ArrayList<Entry>(metadata.size)
        for (meta in metadata) {
            val copied = meta.copy(content = null)
            val source = old.firstOrNull { it.sha256.contentEquals(meta.sha256) && hasContent(table, it.id) }
            if (source != null) {
                if (source.id == meta.id) {
                    // Same file name; keep it.
                } else {
                    val from = contentFile(table, source)
                    if (from.exists()) {
                        val to = contentFile(table, copied)
                        to.parentFile?.mkdirs()
                        from.copyTo(to, overwrite = true)
                    }
                }
            }
            next.add(copied)
        }
        for (entry in old) {
            val keep = next.any { it.id == entry.id && it.sha256.contentEquals(entry.sha256) }
            if (!keep) deleteContentFiles(table, entry)
        }
        st.entries.clear()
        st.entries.addAll(next)
        st.revision = revision
        sort(st)
        saveMeta(table)
    }

    /**
     * 应用一条镜像 DELTA。action 用 ProtocolConsts.ClipboardTable.DeltaAction。
     * 返回 true 表示已应用；false 且 needSnapshot=true 时调用方应重拉快照。
     */
    fun applyMirrorDelta(
        table: Int,
        revision: Long,
        action: Int,
        id: Long,
        meta: Entry?,
        needSnapshot: ((Boolean) -> Unit)? = null,
    ): Boolean {
        if (!isValidTable(table)) return false
        val st = state(table)
        when (action) {
            ProtocolConsts.ClipboardTable.DeltaAction.ADD,
            ProtocolConsts.ClipboardTable.DeltaAction.UPDATE,
            ProtocolConsts.ClipboardTable.DeltaAction.PIN,
            ProtocolConsts.ClipboardTable.DeltaAction.UNPIN -> {
                if (meta == null || meta.id != id || id <= 0 || !isValidKind(meta.kind)) return false
                val index = st.entries.indexOfFirst { it.id == id }
                if (index < 0) {
                    val entry = meta.copy(content = null)
                    val source = st.entries.firstOrNull {
                        it.sha256.contentEquals(meta.sha256) && hasContent(table, it.id)
                    }
                    if (source != null) {
                        val from = contentFile(table, source)
                        if (from.exists()) {
                            val to = contentFile(table, entry)
                            to.parentFile?.mkdirs()
                            from.copyTo(to, overwrite = true)
                        }
                    }
                    st.entries.add(entry)
                } else {
                    val old = st.entries[index]
                    if (!old.sha256.contentEquals(meta.sha256)) deleteContentFiles(table, old)
                    val pinned = when (action) {
                        ProtocolConsts.ClipboardTable.DeltaAction.PIN -> true
                        ProtocolConsts.ClipboardTable.DeltaAction.UNPIN -> false
                        else -> meta.pinned
                    }
                    st.entries[index] = meta.copy(pinned = pinned, content = old.content)
                }
            }
            ProtocolConsts.ClipboardTable.DeltaAction.REMOVE -> {
                if (id <= 0) return false
                val entry = st.entries.firstOrNull { it.id == id }
                if (entry != null) {
                    st.entries.remove(entry)
                    deleteContentFiles(table, entry)
                }
            }
            ProtocolConsts.ClipboardTable.DeltaAction.CLEAR -> {
                st.entries.forEach { deleteContentFiles(table, it) }
                st.entries.clear()
            }
            ProtocolConsts.ClipboardTable.DeltaAction.TRIM,
            ProtocolConsts.ClipboardTable.DeltaAction.RESET -> {
                needSnapshot?.invoke(true)
                return true
            }
            else -> return false
        }
        st.revision = revision
        sort(st)
        saveMeta(table)
        return true
    }

    fun storeContent(table: Int, id: Long, content: ByteArray): Boolean {
        val entry = find(table, id) ?: return false
        if (content.isEmpty() || content.size > maxBytesFor(entry.kind)) return false
        if (!hashContent(content).contentEquals(entry.sha256)) return false
        val updated = entry.copy(
            content = content,
            sizeBytes = content.size,
            preview = if (entry.preview.isEmpty()) {
                if (entry.kind == ProtocolConsts.ClipboardTable.KIND_TEXT) {
                    textPreview(content)
                } else {
                    imagePreview(content.size, entry.width, entry.height)
                }
            } else {
                entry.preview
            },
        )
        val index = state(table).entries.indexOf(entry)
        state(table).entries[index] = updated
        writeContentFile(table, updated)
        saveMeta(table)
        return true
    }

    /** 按需读盘；镜像条目的正文不一定常驻内存。 */
    fun contentOf(table: Int, id: Long): ByteArray? {
        val entry = find(table, id) ?: return null
        entry.content?.let { return it }
        val file = contentFile(table, entry)
        if (!file.exists()) return null
        val bytes = runCatching { file.readBytes() }.getOrNull() ?: return null
        if (!hashContent(bytes).contentEquals(entry.sha256)) return null
        entry.content = bytes
        return bytes
    }

    fun contentFile(table: Int, entry: Entry): File {
        val dir = File(File(root, tableName(table)), if (entry.kind == ProtocolConsts.ClipboardTable.KIND_IMAGE) "images" else "text")
        return File(dir, "${entry.id}." + if (entry.kind == ProtocolConsts.ClipboardTable.KIND_IMAGE) "png" else "txt")
    }

    private fun state(table: Int): TableState = tables[table]

    private fun tableName(table: Int): String =
        if (table == ProtocolConsts.ClipboardTable.TABLE_ANDROID) "android" else "pc"

    private fun sort(st: TableState) {
        st.entries.sortWith(
            compareByDescending<Entry> { if (it.pinned) 1 else 0 }
                .thenByDescending { it.createdAtMs }
                .thenByDescending { it.id },
        )
    }

    private fun trim(table: Int, st: TableState): List<Long> {
        val evicted = ArrayList<Long>()
        while ((st.entries.size > MAX_ENTRIES || st.entries.sumOf { it.sizeBytes.toLong() } > MAX_TABLE_BYTES) &&
            st.entries.size > 1
        ) {
            val victim = st.entries.removeAt(st.entries.lastIndex)
            deleteContentFilesById(table, victim.id)
            evicted.add(victim.id)
        }
        return evicted
    }

    private fun deleteContentFilesById(table: Int, id: Long) {
        val dir = File(root, tableName(table))
        File(File(dir, "images"), "$id.png").delete()
        File(File(dir, "text"), "$id.txt").delete()
    }

    private fun deleteContentFiles(table: Int, entry: Entry) {
        deleteContentFilesById(table, entry.id)
    }

    private fun writeContentFile(table: Int, entry: Entry) {
        val content = entry.content ?: return
        val file = contentFile(table, entry)
        file.parentFile?.mkdirs()
        runCatching { file.writeBytes(content) }
    }

    private fun saveMeta(table: Int) {
        val st = state(table)
        val items = JSONArray()
        for (entry in st.entries) {
            items.put(
                JSONObject()
                    .put("id", entry.id)
                    .put("kind", entry.kind)
                    .put("pinned", entry.pinned)
                    .put("createdAtMs", entry.createdAtMs)
                    .put("sizeBytes", entry.sizeBytes)
                    .put("width", entry.width)
                    .put("height", entry.height)
                    .put("sha256", entry.sha256.toHex())
                    .put("preview", entry.preview),
            )
        }
        val rootObj = JSONObject()
            .put("version", 1)
            .put("table", tableName(table))
            .put("revision", st.revision)
            .put("nextId", st.nextId)
            .put("entries", items)
        val dir = File(root, tableName(table))
        dir.mkdirs()
        runCatching { File(dir, "table.json").writeText(rootObj.toString()) }
    }

    private fun load() {
        if (!root.exists() && !root.mkdirs()) return
        loadTable(ProtocolConsts.ClipboardTable.TABLE_PC)
        loadTable(ProtocolConsts.ClipboardTable.TABLE_ANDROID)
    }

    private fun loadTable(table: Int) {
        val st = state(table)
        val dir = File(root, tableName(table))
        dir.mkdirs()
        val file = File(dir, "table.json")
        if (!file.exists()) return
        val rootObj = runCatching { JSONObject(file.readText()) }.getOrNull()
        if (rootObj == null || rootObj.optInt("version", 0) != 1) {
            file.renameTo(File(dir, "table.json.bak"))
            return
        }
        st.revision = rootObj.optLong("revision", 0)
        st.nextId = maxOf(1, rootObj.optLong("nextId", 1))
        val items = rootObj.optJSONArray("entries") ?: JSONArray()
        for (i in 0 until items.length()) {
            val obj = items.optJSONObject(i) ?: continue
            val id = obj.optLong("id", 0)
            if (id <= 0) continue
            val kind = obj.optInt("kind", ProtocolConsts.ClipboardTable.KIND_TEXT)
            if (!isValidKind(kind)) continue
            val sha = obj.optString("sha256", "").hexToBytes() ?: continue
            if (sha.size != 32) continue
            val entry = Entry(
                id = id,
                kind = kind,
                pinned = obj.optBoolean("pinned", false),
                createdAtMs = obj.optLong("createdAtMs", 0),
                sizeBytes = obj.optInt("sizeBytes", 0),
                width = obj.optInt("width", 0),
                height = obj.optInt("height", 0),
                sha256 = sha,
                preview = obj.optString("preview", ""),
                content = null,
            )
            st.entries.add(entry)
            st.nextId = maxOf(st.nextId, id + 1)
            if (st.entries.size >= MAX_ENTRIES) break
        }
        sort(st)
        trim(table, st)
        saveMeta(table)
    }

    private fun ByteArray.toHex(): String {
        val sb = StringBuilder(size * 2)
        for (b in this) {
            sb.append("0123456789abcdef"[(b.toInt() shr 4) and 0x0F])
            sb.append("0123456789abcdef"[b.toInt() and 0x0F])
        }
        return sb.toString()
    }

    private fun String.hexToBytes(): ByteArray? {
        if (length != 64) return null
        return runCatching {
            ByteArray(32) { i -> substring(i * 2, i * 2 + 2).toInt(16).toByte() }
        }.getOrNull()
    }
}