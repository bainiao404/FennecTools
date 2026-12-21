package com.fennectools.core.protocol

import java.nio.ByteBuffer
import java.nio.ByteOrder

// CLIPBOARD_* 旧剪贴板与 v3 双表消息族。

internal fun encodeClipboardImage(m: FtMessage.ClipboardImage): ByteArray {
    check(m.total in 1..ProtocolConsts.ClipboardImage.MAX_TOTAL_BYTES) {
        "CLIPBOARD_IMAGE total ${m.total} 越界（1..${ProtocolConsts.ClipboardImage.MAX_TOTAL_BYTES}）"
    }
    check(m.data.size <= ProtocolConsts.ClipboardImage.MAX_CHUNK_DATA_BYTES) {
        "CLIPBOARD_IMAGE 数据块 ${m.data.size} 字节超上限 ${ProtocolConsts.ClipboardImage.MAX_CHUNK_DATA_BYTES}"
    }
    return ByteBuffer.allocate(9 + m.data.size).order(ByteOrder.LITTLE_ENDIAN)
        .putInt(m.id)
        .putInt(m.total)
        .put(if (m.fin) 0x01 else 0x00)
        .put(m.data)
        .array()
}
internal fun encodeClipboardPaste(m: FtMessage.ClipboardPaste): ByteArray {
    check(m.id > 0) { "CLIPBOARD_PASTE id ${m.id} 非法（必须 >0）" }
    check(ProtocolConsts.ClipboardPaste.isValidKind(m.kind)) {
        "CLIPBOARD_PASTE kind ${m.kind} 越界（1..2）"
    }
    val maxTotal = ProtocolConsts.ClipboardPaste.maxTotalFor(m.kind)
    check(m.total in 1..maxTotal) {
        "CLIPBOARD_PASTE total ${m.total} 越界（1..$maxTotal，kind=${m.kind}）"
    }
    check(m.data.size <= ProtocolConsts.ClipboardPaste.MAX_CHUNK_DATA_BYTES) {
        "CLIPBOARD_PASTE 数据块 ${m.data.size} 字节超上限 ${ProtocolConsts.ClipboardPaste.MAX_CHUNK_DATA_BYTES}"
    }
    return ByteBuffer.allocate(10 + m.data.size).order(ByteOrder.LITTLE_ENDIAN)
        .putInt(m.id)
        .put(m.kind.toByte())
        .putInt(m.total)
        .put(if (m.fin) 0x01 else 0x00)
        .put(m.data)
        .array()
}
internal fun encodeClipboardTableSnapshot(m: FtMessage.ClipboardTableSnapshot): ByteArray {
    val ct = ProtocolConsts.ClipboardTable
    check(ct.isValidTable(m.table)) { "CLIPBOARD_TABLE_SNAPSHOT table ${m.table} 越界（0..1）" }
    check(m.total in 0..ct.MAX_ENTRIES) { "CLIPBOARD_TABLE_SNAPSHOT total ${m.total} 越界（0..100）" }
    check(m.entries.size <= ct.MAX_ENTRIES_PER_SNAPSHOT) {
        "CLIPBOARD_TABLE_SNAPSHOT 单页 ${m.entries.size} 条超上限 ${ct.MAX_ENTRIES_PER_SNAPSHOT}"
    }
    check(m.flags == 0) { "CLIPBOARD_TABLE_SNAPSHOT flags 保留位被置位" }
    if (m.total == 0) {
        check(m.start == 0 && m.entries.isEmpty()) { "CLIPBOARD_TABLE_SNAPSHOT 空表必须 start=0 且无条目" }
    } else {
        check(m.start in 0 until m.total) { "CLIPBOARD_TABLE_SNAPSHOT start ${m.start} 越界（0..${m.total - 1}）" }
        check(m.entries.isNotEmpty()) { "CLIPBOARD_TABLE_SNAPSHOT 非空表页不能为空" }
        check(m.start + m.entries.size <= m.total) { "CLIPBOARD_TABLE_SNAPSHOT 页超出 total" }
    }
    val out = java.io.ByteArrayOutputStream()
    out.write(m.table)
    out.write(u64(m.revision))
    writeU16(out, m.start)
    writeU16(out, m.total)
    out.write(m.flags)
    for (e in m.entries) writeClipboardEntry(out, e, withId = true)
    return out.toByteArray()
}
internal fun encodeClipboardTableDelta(m: FtMessage.ClipboardTableDelta): ByteArray {
    val ct = ProtocolConsts.ClipboardTable
    check(ct.isValidTable(m.table)) { "CLIPBOARD_TABLE_DELTA table ${m.table} 越界（0..1）" }
    check(ProtocolConsts.ClipboardTable.DeltaAction.isValid(m.action)) { "CLIPBOARD_TABLE_DELTA action ${m.action} 越界（1..8）" }
    val hasMeta = ProtocolConsts.ClipboardTable.DeltaAction.hasMetadata(m.action)
    if (hasMeta) {
        val entry = m.entry
        check(entry != null && m.id > 0 && entry.id == m.id) {
            "CLIPBOARD_TABLE_DELTA 元数据动作需要 id>0 且 entry.id 一致"
        }
    } else if (m.action == ProtocolConsts.ClipboardTable.DeltaAction.REMOVE) {
        check(m.id > 0) { "CLIPBOARD_TABLE_DELTA REMOVE id 必须 >0" }
    } else {
        check(m.id == 0L) { "CLIPBOARD_TABLE_DELTA CLEAR/TRIM/RESET id 必须为 0" }
    }
    val out = java.io.ByteArrayOutputStream()
    out.write(m.table)
    out.write(u64(m.revision))
    out.write(m.action)
    out.write(u64(m.id))
    if (hasMeta) writeClipboardEntry(out, m.entry!!, withId = false)
    return out.toByteArray()
}
internal fun encodeClipboardTableItemRequest(m: FtMessage.ClipboardTableItemRequest): ByteArray {
    val ct = ProtocolConsts.ClipboardTable
    check(m.reqId > 0) { "CLIPBOARD_TABLE_ITEM_REQ reqId 必须 >0" }
    check(ct.isValidTable(m.table)) { "CLIPBOARD_TABLE_ITEM_REQ table ${m.table} 越界（0..1）" }
    check(m.id > 0) { "CLIPBOARD_TABLE_ITEM_REQ id 必须 >0" }
    check(ct.isValidKind(m.kind)) { "CLIPBOARD_TABLE_ITEM_REQ kind ${m.kind} 越界（1..2）" }
    check(m.flags == 0) { "CLIPBOARD_TABLE_ITEM_REQ flags 保留位被置位" }
    check(m.sha256.size == 32) { "CLIPBOARD_TABLE_ITEM_REQ sha256 必须 32 字节" }
    return u32(m.reqId) + byteArrayOf(m.table.toByte()) + u64(m.id) +
        byteArrayOf(m.kind.toByte()) + m.sha256 + byteArrayOf(m.flags.toByte())
}
internal fun encodeClipboardTableItem(m: FtMessage.ClipboardTableItem): ByteArray {
    val ct = ProtocolConsts.ClipboardTable
    check(m.reqId > 0) { "CLIPBOARD_TABLE_ITEM reqId 必须 >0" }
    check(ct.isValidTable(m.table)) { "CLIPBOARD_TABLE_ITEM table ${m.table} 越界（0..1）" }
    check(m.id > 0) { "CLIPBOARD_TABLE_ITEM id 必须 >0" }
    check(ct.isValidKind(m.kind)) { "CLIPBOARD_TABLE_ITEM kind ${m.kind} 越界（1..2）" }
    check(m.data.size <= ct.ITEM_CHUNK_DATA_BYTES) {
        "CLIPBOARD_TABLE_ITEM 数据块 ${m.data.size} 超上限 ${ct.ITEM_CHUNK_DATA_BYTES}"
    }
    check(m.sha256.size == 32) { "CLIPBOARD_TABLE_ITEM sha256 必须 32 字节" }
    var flags = 0
    if (m.fin) flags = flags or ct.ITEM_FLAG_FIN
    if (m.error) flags = flags or ct.ITEM_FLAG_ERROR
    if (m.error) {
        check(m.fin && m.total == 0 && m.data.isEmpty()) {
            "CLIPBOARD_TABLE_ITEM ERROR 必须 FIN 且 total=0、无数据"
        }
        check(m.sha256.all { it.toInt() == 0 }) { "CLIPBOARD_TABLE_ITEM ERROR hash 必须全 0" }
    } else {
        val maxTotal = ct.maxTotalFor(m.kind)
        check(m.total in 1..maxTotal) { "CLIPBOARD_TABLE_ITEM total ${m.total} 越界（1..$maxTotal）" }
        check(m.data.isNotEmpty()) { "CLIPBOARD_TABLE_ITEM 非 ERROR 数据不能为空" }
        check(m.data.size <= m.total) { "CLIPBOARD_TABLE_ITEM 数据块超过 total" }
    }
    return u32(m.reqId) + byteArrayOf(m.table.toByte()) + u64(m.id) +
        byteArrayOf(m.kind.toByte()) + u32(m.total) + m.sha256 +
        byteArrayOf(flags.toByte()) + m.data
}
internal fun encodeClipboardApplyContent(m: FtMessage.ClipboardApplyContent): ByteArray {
    val ct = ProtocolConsts.ClipboardTable
    check(m.reqId > 0) { "CLIPBOARD_APPLY_CONTENT reqId 必须 >0" }
    check(ct.isValidKind(m.kind)) { "CLIPBOARD_APPLY_CONTENT kind ${m.kind} 越界（1..2）" }
    val maxTotal = ct.maxTotalFor(m.kind)
    check(m.total in 1..maxTotal) { "CLIPBOARD_APPLY_CONTENT total ${m.total} 越界（1..$maxTotal）" }
    check(m.data.size <= ct.APPLY_CHUNK_DATA_BYTES) {
        "CLIPBOARD_APPLY_CONTENT 数据块 ${m.data.size} 超上限 ${ct.APPLY_CHUNK_DATA_BYTES}"
    }
    return u32(m.reqId) + byteArrayOf(m.kind.toByte()) + u32(m.total) +
        byteArrayOf((if (m.fin) ct.ITEM_FLAG_FIN else 0).toByte()) + m.data
}
internal fun encodeClipboardTableImport(m: FtMessage.ClipboardTableImport): ByteArray {
    val ct = ProtocolConsts.ClipboardTable
    check(m.reqId > 0) { "CLIPBOARD_TABLE_IMPORT reqId 必须 >0" }
    check(ct.isValidKind(m.kind)) { "CLIPBOARD_TABLE_IMPORT kind ${m.kind} 越界（1..2）" }
    val maxTotal = ct.maxTotalFor(m.kind)
    check(m.total in 1..maxTotal) { "CLIPBOARD_TABLE_IMPORT total ${m.total} 越界（1..$maxTotal）" }
    check(m.data.size <= ct.IMPORT_CHUNK_DATA_BYTES) {
        "CLIPBOARD_TABLE_IMPORT 数据块 ${m.data.size} 超上限 ${ct.IMPORT_CHUNK_DATA_BYTES}"
    }
    check(m.sha256.size == 32) { "CLIPBOARD_TABLE_IMPORT sha256 必须 32 字节" }
    return u32(m.reqId) + byteArrayOf(m.kind.toByte()) + u64(m.createdAtMs) +
        u32(m.total) + m.sha256 +
        byteArrayOf((if (m.fin) ct.IMPORT_FLAG_FIN else 0).toByte()) + m.data
}
internal fun writeClipboardEntry(
    out: java.io.ByteArrayOutputStream,
    e: FtMessage.ClipboardTableEntry,
    withId: Boolean,
) {
    val ct = ProtocolConsts.ClipboardTable
    check(e.id > 0) { "CLIPBOARD_TABLE entry id 必须 >0" }
    check(ct.isValidKind(e.kind)) { "CLIPBOARD_TABLE entry kind ${e.kind} 越界（1..2）" }
    check(e.flags and ct.ENTRY_FLAG_PINNED.inv() == 0) { "CLIPBOARD_TABLE entry flags 保留位被置位" }
    val maxTotal = ct.maxTotalFor(e.kind)
    check(e.sizeBytes in 0..maxTotal) { "CLIPBOARD_TABLE entry size ${e.sizeBytes} 越界（0..$maxTotal）" }
    check(e.sha256.size == 32) { "CLIPBOARD_TABLE entry sha256 必须 32 字节" }
    val preview = e.preview.toByteArray(Charsets.UTF_8)
    check(preview.size <= ct.MAX_PREVIEW_BYTES) {
        "CLIPBOARD_TABLE entry preview ${preview.size} 字节超上限 ${ct.MAX_PREVIEW_BYTES}"
    }
    if (withId) out.write(u64(e.id))
    out.write(e.kind)
    out.write(e.flags)
    out.write(u64(e.createdAtMs))
    out.write(u32(e.sizeBytes))
    writeU16(out, e.width)
    writeU16(out, e.height)
    out.write(e.sha256, 0, 32)
    writeU16(out, preview.size)
    out.write(preview, 0, preview.size)
}
internal fun readClipboardEntry(
    p: ByteArray,
    start: Int,
    withId: Boolean,
    what: String,
): Pair<FtMessage.ClipboardTableEntry, Int> {
    val ct = ProtocolConsts.ClipboardTable
    var i = start
    if (withId) {
        if (p.size - i < 8) throw ProtocolException("$what id 截断")
        i += 8
    }
    if (p.size - i < 52) throw ProtocolException("$what 元数据截断")
    val id = if (withId) readU64(p, start) else 0L
    if (withId && id <= 0) throw ProtocolException("$what id 必须 >0")
    val kind = p[i].toInt() and 0xFF
    i += 1
    if (!ct.isValidKind(kind)) throw ProtocolException("$what kind $kind 越界（1..2）")
    val flags = p[i].toInt() and 0xFF
    i += 1
    if (flags and ct.ENTRY_FLAG_PINNED.inv() != 0) {
        throw ProtocolException("$what flags 保留位被置位")
    }
    val createdAtMs = readU64(p, i)
    i += 8
    val sizeBytes = readU32(p, i)
    i += 4
    if (sizeBytes < 0 || sizeBytes > ct.maxTotalFor(kind)) {
        throw ProtocolException("$what size $sizeBytes 越界")
    }
    val width = readU16(p, i)
    i += 2
    val height = readU16(p, i)
    i += 2
    val sha256 = p.copyOfRange(i, i + 32)
    i += 32
    val previewLen = readU16(p, i)
    i += 2
    if (previewLen > ct.MAX_PREVIEW_BYTES) throw ProtocolException("$what preview 超上限")
    if (p.size - i < previewLen) throw ProtocolException("$what preview 截断")
    val preview = String(p, i, previewLen, Charsets.UTF_8)
    i += previewLen
    return FtMessage.ClipboardTableEntry(
        id = id,
        kind = kind,
        flags = flags,
        createdAtMs = createdAtMs,
        sizeBytes = sizeBytes,
        width = width,
        height = height,
        sha256 = sha256,
        preview = preview,
    ) to i
}
internal fun decodeClipboardTableSnapshot(p: ByteArray): FtMessage {
    val ct = ProtocolConsts.ClipboardTable
    requireMin(p, ct.SNAPSHOT_HEADER_BYTES)
    val table = p[0].toInt() and 0xFF
    if (!ct.isValidTable(table)) throw ProtocolException("CLIPBOARD_TABLE_SNAPSHOT table $table 越界（0..1）")
    val revision = readU64(p, 1)
    val start = readU16(p, 9)
    val total = readU16(p, 11)
    val flags = p[13].toInt() and 0xFF
    if (flags != 0) throw ProtocolException("CLIPBOARD_TABLE_SNAPSHOT flags 保留位被置位")
    if (total > ct.MAX_ENTRIES) throw ProtocolException("CLIPBOARD_TABLE_SNAPSHOT total $total 超上限 100")
    if (total == 0) {
        if (start != 0 || p.size != ct.SNAPSHOT_HEADER_BYTES) {
            throw ProtocolException("CLIPBOARD_TABLE_SNAPSHOT 空表载荷非法")
        }
        return FtMessage.ClipboardTableSnapshot(table, revision, start, total, flags, emptyList())
    }
    if (start >= total) throw ProtocolException("CLIPBOARD_TABLE_SNAPSHOT start $start 越界")
    val entries = ArrayList<FtMessage.ClipboardTableEntry>()
    var i = ct.SNAPSHOT_HEADER_BYTES
    while (i < p.size) {
        if (entries.size == ct.MAX_ENTRIES_PER_SNAPSHOT) {
            throw ProtocolException("CLIPBOARD_TABLE_SNAPSHOT 单页超上限 16")
        }
        val (entry, next) = readClipboardEntry(p, i, withId = true, what = "CLIPBOARD_TABLE_SNAPSHOT")
        if (entries.any { it.id == entry.id }) {
            throw ProtocolException("CLIPBOARD_TABLE_SNAPSHOT 重复 id ${entry.id}")
        }
        entries.add(entry)
        i = next
    }
    if (entries.isEmpty()) throw ProtocolException("CLIPBOARD_TABLE_SNAPSHOT 非空表页不能为空")
    if (start + entries.size > total) throw ProtocolException("CLIPBOARD_TABLE_SNAPSHOT 页超出 total")
    return FtMessage.ClipboardTableSnapshot(table, revision, start, total, flags, entries)
}
internal fun decodeClipboardTableDelta(p: ByteArray): FtMessage {
    val ct = ProtocolConsts.ClipboardTable
    requireMin(p, ct.DELTA_HEADER_BYTES)
    val table = p[0].toInt() and 0xFF
    if (!ct.isValidTable(table)) throw ProtocolException("CLIPBOARD_TABLE_DELTA table $table 越界（0..1）")
    val revision = readU64(p, 1)
    val action = p[9].toInt() and 0xFF
    if (!ProtocolConsts.ClipboardTable.DeltaAction.isValid(action)) {
        throw ProtocolException("CLIPBOARD_TABLE_DELTA action $action 越界（1..8）")
    }
    val id = readU64(p, 10)
    if (ProtocolConsts.ClipboardTable.DeltaAction.hasMetadata(action)) {
        if (id <= 0) throw ProtocolException("CLIPBOARD_TABLE_DELTA 元数据动作 id 必须 >0")
        val (entry, next) = readClipboardEntry(p, 18, withId = false, what = "CLIPBOARD_TABLE_DELTA")
        if (next != p.size) throw ProtocolException("CLIPBOARD_TABLE_DELTA 尾部多余 ${p.size - next} 字节")
        return FtMessage.ClipboardTableDelta(
            table, revision, action, id,
            entry.copy(id = id),
        )
    }
    if (action == ProtocolConsts.ClipboardTable.DeltaAction.REMOVE) {
        if (id <= 0) throw ProtocolException("CLIPBOARD_TABLE_DELTA REMOVE id 必须 >0")
    } else if (id != 0L) {
        throw ProtocolException("CLIPBOARD_TABLE_DELTA CLEAR/TRIM/RESET id 必须为 0")
    }
    if (p.size != ct.DELTA_HEADER_BYTES) {
        throw ProtocolException("CLIPBOARD_TABLE_DELTA 尾部多余 ${p.size - ct.DELTA_HEADER_BYTES} 字节")
    }
    return FtMessage.ClipboardTableDelta(table, revision, action, id, null)
}
internal fun decodeClipboardTableItemRequest(p: ByteArray): FtMessage {
    val ct = ProtocolConsts.ClipboardTable
    requireLen(p, 47)
    val reqId = readU32(p, 0)
    val table = p[4].toInt() and 0xFF
    val id = readU64(p, 5)
    val kind = p[13].toInt() and 0xFF
    val sha256 = p.copyOfRange(14, 46)
    val flags = p[46].toInt() and 0xFF
    if (reqId <= 0) throw ProtocolException("CLIPBOARD_TABLE_ITEM_REQ reqId 必须 >0")
    if (!ct.isValidTable(table)) throw ProtocolException("CLIPBOARD_TABLE_ITEM_REQ table $table 越界（0..1）")
    if (id <= 0) throw ProtocolException("CLIPBOARD_TABLE_ITEM_REQ id 必须 >0")
    if (!ct.isValidKind(kind)) throw ProtocolException("CLIPBOARD_TABLE_ITEM_REQ kind $kind 越界（1..2）")
    if (flags != 0) throw ProtocolException("CLIPBOARD_TABLE_ITEM_REQ flags 保留位被置位")
    return FtMessage.ClipboardTableItemRequest(reqId, table, id, kind, sha256, flags)
}
internal fun decodeClipboardTableItem(p: ByteArray): FtMessage {
    val ct = ProtocolConsts.ClipboardTable
    requireMin(p, ct.ITEM_HEADER_BYTES)
    val reqId = readU32(p, 0)
    val table = p[4].toInt() and 0xFF
    val id = readU64(p, 5)
    val kind = p[13].toInt() and 0xFF
    val total = readU32(p, 14)
    val sha256 = p.copyOfRange(18, 50)
    val flags = p[50].toInt() and 0xFF
    if (reqId <= 0) throw ProtocolException("CLIPBOARD_TABLE_ITEM reqId 必须 >0")
    if (!ct.isValidTable(table)) throw ProtocolException("CLIPBOARD_TABLE_ITEM table $table 越界（0..1）")
    if (id <= 0) throw ProtocolException("CLIPBOARD_TABLE_ITEM id 必须 >0")
    if (!ct.isValidKind(kind)) throw ProtocolException("CLIPBOARD_TABLE_ITEM kind $kind 越界（1..2）")
    if (flags and (ct.ITEM_FLAG_FIN or ct.ITEM_FLAG_ERROR).inv() != 0) {
        throw ProtocolException("CLIPBOARD_TABLE_ITEM flags 保留位被置位")
    }
    val fin = flags and ct.ITEM_FLAG_FIN != 0
    val error = flags and ct.ITEM_FLAG_ERROR != 0
    if (error) {
        if (!fin || total != 0 || p.size != ct.ITEM_HEADER_BYTES) {
            throw ProtocolException("CLIPBOARD_TABLE_ITEM ERROR 载荷非法")
        }
        if (!sha256.all { it.toInt() == 0 }) {
            throw ProtocolException("CLIPBOARD_TABLE_ITEM ERROR hash 必须全 0")
        }
        return FtMessage.ClipboardTableItem(reqId, table, id, kind, total, sha256, fin, true, ByteArray(0))
    }
    if (total <= 0 || total > ct.maxTotalFor(kind)) {
        throw ProtocolException("CLIPBOARD_TABLE_ITEM total $total 越界")
    }
    if (p.size == ct.ITEM_HEADER_BYTES) throw ProtocolException("CLIPBOARD_TABLE_ITEM 数据为空")
    if (p.size - ct.ITEM_HEADER_BYTES > ct.ITEM_CHUNK_DATA_BYTES) {
        throw ProtocolException("CLIPBOARD_TABLE_ITEM 数据块超上限")
    }
    if (p.size - ct.ITEM_HEADER_BYTES > total) {
        throw ProtocolException("CLIPBOARD_TABLE_ITEM 数据块超过 total")
    }
    return FtMessage.ClipboardTableItem(
        reqId, table, id, kind, total, sha256, fin, false,
        p.copyOfRange(ct.ITEM_HEADER_BYTES, p.size),
    )
}
internal fun decodeClipboardApplyContent(p: ByteArray): FtMessage {
    val ct = ProtocolConsts.ClipboardTable
    requireMin(p, ct.APPLY_HEADER_BYTES)
    val reqId = readU32(p, 0)
    val kind = p[4].toInt() and 0xFF
    val total = readU32(p, 5)
    val flags = p[9].toInt() and 0xFF
    if (reqId <= 0) throw ProtocolException("CLIPBOARD_APPLY_CONTENT reqId 必须 >0")
    if (!ct.isValidKind(kind)) throw ProtocolException("CLIPBOARD_APPLY_CONTENT kind $kind 越界（1..2）")
    if (total <= 0 || total > ct.maxTotalFor(kind)) {
        throw ProtocolException("CLIPBOARD_APPLY_CONTENT total $total 越界")
    }
    if (flags and ct.ITEM_FLAG_FIN.inv() != 0) {
        throw ProtocolException("CLIPBOARD_APPLY_CONTENT flags 保留位被置位")
    }
    val data = p.copyOfRange(ct.APPLY_HEADER_BYTES, p.size)
    if (data.size > ct.APPLY_CHUNK_DATA_BYTES) {
        throw ProtocolException("CLIPBOARD_APPLY_CONTENT 数据块超上限")
    }
    return FtMessage.ClipboardApplyContent(reqId, kind, total, flags and ct.ITEM_FLAG_FIN != 0, data)
}
internal fun decodeClipboardTableImport(p: ByteArray): FtMessage {
    val ct = ProtocolConsts.ClipboardTable
    requireMin(p, ct.IMPORT_HEADER_BYTES)
    val reqId = readU32(p, 0)
    val kind = p[4].toInt() and 0xFF
    val createdAtMs = readU64(p, 5)
    val total = readU32(p, 13)
    val sha256 = p.copyOfRange(17, 49)
    val flags = p[49].toInt() and 0xFF
    if (reqId <= 0) throw ProtocolException("CLIPBOARD_TABLE_IMPORT reqId 必须 >0")
    if (!ct.isValidKind(kind)) throw ProtocolException("CLIPBOARD_TABLE_IMPORT kind $kind 越界（1..2）")
    if (total <= 0 || total > ct.maxTotalFor(kind)) {
        throw ProtocolException("CLIPBOARD_TABLE_IMPORT total $total 越界")
    }
    if (flags and ct.IMPORT_FLAG_FIN.inv() != 0) {
        throw ProtocolException("CLIPBOARD_TABLE_IMPORT flags 保留位被置位")
    }
    val data = p.copyOfRange(ct.IMPORT_HEADER_BYTES, p.size)
    if (data.size > ct.IMPORT_CHUNK_DATA_BYTES) {
        throw ProtocolException("CLIPBOARD_TABLE_IMPORT 数据块超上限")
    }
    return FtMessage.ClipboardTableImport(
        reqId, kind, createdAtMs, total, sha256, flags and ct.IMPORT_FLAG_FIN != 0, data,
    )
}
