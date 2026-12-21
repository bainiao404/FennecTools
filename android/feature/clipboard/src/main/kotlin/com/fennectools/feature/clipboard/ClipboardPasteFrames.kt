package com.fennectools.feature.clipboard

import com.fennectools.core.protocol.ProtocolConsts
import com.fennectools.core.protocol.FtMessage
import com.fennectools.core.protocol.TextFrameSplitter

/**
 * CLIPBOARD_PASTE 发送计划器（0.31.0，协议 v1.9；纯逻辑，无 Android 依赖，JVM 可测）。
 *
 * 负责把历史条目内容切成协议允许的分帧序列：
 * - 文本：UTF-8 码点边界分帧，单帧 data ≤ 4086B（`[id][kind][total]` 7B + flags 1B 头开销）
 * - 图片：PNG 原始字节按 4086B 分块
 * - 每帧重复携带完整 total；末帧 FIN
 */
object ClipboardPasteFrames {

    /** 一份待发送计划（`frames` 非空且按序发送）。 */
    data class Plan(
        val id: Int,
        val kind: Int,
        val total: Int,
        val frames: List<FtMessage.ClipboardPaste>,
    ) {
        val lastFin: Boolean get() = frames.last().fin
    }

    /**
     * 文本 → 分帧计划。
     * @return 空文本 / 超 512KB / id 非法时返回 null
     */
    fun planText(id: Int, text: String): Plan? {
        if (id <= 0 || text.isEmpty()) return null
        val bytes = text.toByteArray(Charsets.UTF_8)
        if (bytes.size > ProtocolConsts.ClipboardPaste.MAX_TEXT_BYTES) return null
        // reservedBytes=9：id 4B + kind 1B + total 4B；flags 1B 由 TextFrameSplitter 内部预留
        val chunks = TextFrameSplitter.split(
            text,
            maxPayload = ProtocolConsts.MAX_PAYLOAD,
            reservedBytes = 9,
        )
        return plan(id, ProtocolConsts.ClipboardPaste.KIND_TEXT, bytes.size, chunks)
    }

    /**
     * 图片 PNG → 分帧计划。
     * @return 空图 / 超 4MB / id 非法时返回 null
     */
    fun planImage(id: Int, png: ByteArray): Plan? {
        if (id <= 0 || png.isEmpty()) return null
        if (png.size > ProtocolConsts.ClipboardPaste.MAX_IMAGE_BYTES) return null
        val chunks = splitBytes(png, ProtocolConsts.ClipboardPaste.MAX_CHUNK_DATA_BYTES)
        return plan(id, ProtocolConsts.ClipboardPaste.KIND_IMAGE, png.size, chunks)
    }

    private fun plan(id: Int, kind: Int, total: Int, chunks: List<ByteArray>): Plan {
        val frames = chunks.mapIndexed { index, data ->
            FtMessage.ClipboardPaste(
                id = id,
                kind = kind,
                total = total,
                fin = index == chunks.lastIndex,
                data = data,
            )
        }
        return Plan(id = id, kind = kind, total = total, frames = frames)
    }

    private fun splitBytes(bytes: ByteArray, chunk: Int): List<ByteArray> {
        val out = ArrayList<ByteArray>((bytes.size + chunk - 1) / chunk)
        var offset = 0
        while (offset < bytes.size) {
            val end = minOf(offset + chunk, bytes.size)
            out.add(bytes.copyOfRange(offset, end))
            offset = end
        }
        return out
    }
}