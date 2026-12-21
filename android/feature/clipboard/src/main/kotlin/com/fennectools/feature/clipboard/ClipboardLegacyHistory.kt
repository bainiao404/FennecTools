package com.fennectools.feature.clipboard

import android.content.Context
import com.fennectools.core.protocol.ProtocolConsts
import org.json.JSONObject
import java.io.File

/**
 * 旧 v1 安卓历史一次性迁移读取器。
 *
 * 旧历史全部来自 PC→手机推送，因此迁移目标固定为 PC 表（由 PC 分配新 id）。
 * 在首次 v3 握手后由 ClipboardTableSync 逐条发送 CLIPBOARD_TABLE_IMPORT；
 * 全部结果 OK 后把 clipboard-history.json 改名为 .migrated。失败时保留，下次连接重试。
 * 迁移不改动安卓表，也不删除系统剪贴板。
 */
object ClipboardLegacyHistory {
    private const val HISTORY_FILE = "clipboard-history.json"
    private const val HISTORY_VERSION = 1
    private const val IMAGE_DIR = "clipboard"

    data class Entry(val kind: Int, val createdAtMs: Long, val content: ByteArray)

    fun load(context: Context): List<Entry> {
        val file = File(context.filesDir, HISTORY_FILE)
        if (!file.exists()) return emptyList()
        val obj = runCatching { JSONObject(file.readText()) }.getOrNull() ?: return emptyList()
        if (obj.optInt("version", 0) != HISTORY_VERSION) return emptyList()
        val items = obj.optJSONArray("items") ?: return emptyList()
        val out = ArrayList<Entry>()
        for (i in 0 until items.length()) {
            val item = items.optJSONObject(i) ?: continue
            val createdAt = item.optLong("receivedAt", 0)
            val kindText = item.optString("kind", "text")
            if (kindText == "image") {
                val name = item.optString("imageName", "")
                if (name.isEmpty()) continue
                val image = File(File(context.filesDir, IMAGE_DIR), name)
                if (!image.exists() || image.length() > ClipboardTableStore.MAX_IMAGE_BYTES) continue
                val bytes = runCatching { image.readBytes() }.getOrNull() ?: continue
                if (bytes.isNotEmpty()) {
                    out.add(Entry(ProtocolConsts.ClipboardTable.KIND_IMAGE, createdAt, bytes))
                }
            } else {
                val text = item.optString("text", "")
                if (text.isEmpty()) continue
                val bytes = text.toByteArray(Charsets.UTF_8)
                if (bytes.size > ClipboardTableStore.MAX_TEXT_BYTES) continue
                out.add(Entry(ProtocolConsts.ClipboardTable.KIND_TEXT, createdAt, bytes))
            }
        }
        return out
    }

    fun markMigrated(context: Context) {
        val file = File(context.filesDir, HISTORY_FILE)
        if (!file.exists()) return
        val target = File(context.filesDir, "$HISTORY_FILE.migrated")
        if (target.exists()) target.delete()
        file.renameTo(target)
    }
}