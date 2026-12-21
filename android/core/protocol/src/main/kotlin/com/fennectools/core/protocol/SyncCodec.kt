package com.fennectools.core.protocol

import java.nio.ByteBuffer
import java.nio.ByteOrder

// SYNC_* 文件同步消息族。

internal fun syncRootIdBytes(rootId: String, what: String): ByteArray {
    check(rootId.length == ProtocolConsts.Sync.ROOT_ID_BYTES * 2) {
        "$what rootId 必须是 ${ProtocolConsts.Sync.ROOT_ID_BYTES * 2} 位 hex，实际 ${rootId.length} 位"
    }
    return hexTo16(rootId, what)
}
internal fun encodeSyncPath(path: String, what: String): ByteArray {
    val bytes = path.toByteArray(Charsets.UTF_8)
    check(bytes.isNotEmpty()) { "$what path 不能为空" }
    check(bytes.size <= ProtocolConsts.Sync.MAX_PATH_BYTES) {
        "$what path ${bytes.size} 字节超上限 ${ProtocolConsts.Sync.MAX_PATH_BYTES}"
    }
    check(bytes.none { it == 0.toByte() }) { "$what path 含 NUL" }
    check(!path.startsWith("/") && !path.startsWith("\\")) { "$what path 必须是相对路径: $path" }
    val segments = path.split('/', '\\')
    check(segments.size <= ProtocolConsts.Sync.MAX_PATH_DEPTH) {
        "$what path 深度超上限 ${ProtocolConsts.Sync.MAX_PATH_DEPTH}"
    }
    check(segments.none { it.isEmpty() || it == "." || it == ".." }) {
        "$what path 含空/./.. 段: $path"
    }
    return bytes
}
internal fun decodeSyncPath(p: ByteArray, offset: Int, pathLen: Int, what: String): String {
    if (pathLen !in 1..ProtocolConsts.Sync.MAX_PATH_BYTES) {
        throw ProtocolException("$what pathLen $pathLen 越界（1..${ProtocolConsts.Sync.MAX_PATH_BYTES}）")
    }
    if (p.size - offset < pathLen) throw ProtocolException("$what path 截断")
    val path = String(p, offset, pathLen, Charsets.UTF_8)
    if (path.contains('\u0000')) throw ProtocolException("$what path 含 NUL")
    if (path.startsWith("/") || path.startsWith("\\")) {
        throw ProtocolException("$what path 必须是相对路径: $path")
    }
    val segments = path.split('/', '\\')
    if (segments.size > ProtocolConsts.Sync.MAX_PATH_DEPTH) {
        throw ProtocolException("$what path 深度超上限 ${ProtocolConsts.Sync.MAX_PATH_DEPTH}")
    }
    if (segments.any { it.isEmpty() || it == "." || it == ".." }) {
        throw ProtocolException("$what path 含空/./.. 段: $path")
    }
    return path
}
internal fun encodeSyncChanged(m: FtMessage.SyncChanged): ByteArray {
    check(m.generation in 0..0xFFFFFFFFL) { "SYNC_CHANGED generation ${m.generation} 越界（u32）" }
    return syncRootIdBytes(m.rootId, "SYNC_CHANGED") + u32(m.generation.toInt())
}
internal fun decodeSyncChanged(p: ByteArray): FtMessage.SyncChanged {
    requireLen(p, ProtocolConsts.Sync.ROOT_ID_BYTES + 4)
    return FtMessage.SyncChanged(
        rootId = bytesToHex(p.copyOfRange(0, ProtocolConsts.Sync.ROOT_ID_BYTES)),
        generation = readU32(p, ProtocolConsts.Sync.ROOT_ID_BYTES).toLong() and 0xFFFFFFFFL,
    )
}
internal fun encodeSyncBegin(m: FtMessage.SyncBegin): ByteArray {
    check(m.flags == 0) { "SYNC_BEGIN flags V1 必须为 0" }
    return u32(m.sessionId) + syncRootIdBytes(m.rootId, "SYNC_BEGIN") + byteArrayOf(m.flags.toByte())
}
internal fun decodeSyncBegin(p: ByteArray): FtMessage.SyncBegin {
    requireLen(p, 4 + ProtocolConsts.Sync.ROOT_ID_BYTES + 1)
    val flags = p[4 + ProtocolConsts.Sync.ROOT_ID_BYTES].toInt() and 0xFF
    if (flags != 0) throw ProtocolException("SYNC_BEGIN flags V1 必须为 0: 0x${flags.toString(16)}")
    return FtMessage.SyncBegin(
        sessionId = readU32(p, 0),
        rootId = bytesToHex(p.copyOfRange(4, 4 + ProtocolConsts.Sync.ROOT_ID_BYTES)),
        flags = flags,
    )
}
internal fun encodeSyncBeginAck(m: FtMessage.SyncBeginAck): ByteArray {
    check(ProtocolConsts.Sync.BeginResult.isValid(m.result)) {
        "SYNC_BEGIN_ACK result ${m.result} 越界（0..4）"
    }
    check(m.generation in 0..0xFFFFFFFFL) { "SYNC_BEGIN_ACK generation ${m.generation} 越界（u32）" }
    return u32(m.sessionId) + syncRootIdBytes(m.rootId, "SYNC_BEGIN_ACK") +
        byteArrayOf(m.result.toByte()) + u32(m.generation.toInt())
}
internal fun decodeSyncBeginAck(p: ByteArray): FtMessage.SyncBeginAck {
    requireLen(p, 4 + ProtocolConsts.Sync.ROOT_ID_BYTES + 1 + 4)
    val result = p[4 + ProtocolConsts.Sync.ROOT_ID_BYTES].toInt() and 0xFF
    if (!ProtocolConsts.Sync.BeginResult.isValid(result)) {
        throw ProtocolException("SYNC_BEGIN_ACK result $result 越界（0..4）")
    }
    return FtMessage.SyncBeginAck(
        sessionId = readU32(p, 0),
        rootId = bytesToHex(p.copyOfRange(4, 4 + ProtocolConsts.Sync.ROOT_ID_BYTES)),
        result = result,
        generation = readU32(p, 4 + ProtocolConsts.Sync.ROOT_ID_BYTES + 1).toLong() and 0xFFFFFFFFL,
    )
}
internal fun encodeSyncManifest(m: FtMessage.SyncManifest): ByteArray {
    check(m.entries.size <= ProtocolConsts.Sync.MAX_ENTRIES) {
        "SYNC_MANIFEST 条目数 ${m.entries.size} 超上限 ${ProtocolConsts.Sync.MAX_ENTRIES}"
    }
    check(m.total in 0..ProtocolConsts.Sync.MAX_ENTRIES) {
        "SYNC_MANIFEST total ${m.total} 越界（0..${ProtocolConsts.Sync.MAX_ENTRIES}）"
    }
    check(m.seq in 0..0xFFFF) { "SYNC_MANIFEST seq ${m.seq} 越界（u16）" }
    check(m.generation in 0..0xFFFFFFFFL) { "SYNC_MANIFEST generation ${m.generation} 越界（u32）" }
    var flags = 0
    if (m.fin) flags = flags or ProtocolConsts.Sync.MANIFEST_FLAG_FIN
    if (m.truncated) flags = flags or ProtocolConsts.Sync.MANIFEST_FLAG_TRUNCATED
    if (m.caseCollision) flags = flags or ProtocolConsts.Sync.MANIFEST_FLAG_CASE_COLLISION
    val out = java.io.ByteArrayOutputStream()
    out.write(u32(m.sessionId), 0, 4)
    out.write(u32(m.generation.toInt()), 0, 4)
    writeU16(out, m.seq)
    writeU16(out, m.total)
    out.write(flags)
    writeU16(out, m.entries.size)
    for (entry in m.entries) {
        val path = encodeSyncPath(entry.path, "SYNC_MANIFEST")
        check(entry.size >= 0) { "SYNC_MANIFEST size ${entry.size} 不能为负" }
        check(entry.mtimeMs >= 0) { "SYNC_MANIFEST mtime ${entry.mtimeMs} 不能为负" }
        writeU16(out, path.size)
        out.write(path, 0, path.size)
        out.write(if (entry.isDir) ProtocolConsts.Sync.ENTRY_FLAG_DIR else 0)
        out.write(u64(entry.size), 0, 8)
        out.write(u64(entry.mtimeMs), 0, 8)
    }
    val payload = out.toByteArray()
    check(payload.size <= ProtocolConsts.MAX_PAYLOAD) {
        "SYNC_MANIFEST payload ${payload.size} 超上限 ${ProtocolConsts.MAX_PAYLOAD}"
    }
    return payload
}
internal fun decodeSyncManifest(p: ByteArray): FtMessage.SyncManifest {
    requireMin(p, ProtocolConsts.Sync.MANIFEST_HEADER_BYTES)
    val sessionId = readU32(p, 0)
    val generation = readU32(p, 4).toLong() and 0xFFFFFFFFL
    val seq = readU16(p, 8)
    val total = readU16(p, 10)
    if (total > ProtocolConsts.Sync.MAX_ENTRIES) {
        throw ProtocolException("SYNC_MANIFEST total $total 超上限 ${ProtocolConsts.Sync.MAX_ENTRIES}")
    }
    val flags = p[12].toInt() and 0xFF
    if (flags and 0xF8 != 0) throw ProtocolException("SYNC_MANIFEST flags 保留位非 0: 0x${flags.toString(16)}")
    val count = readU16(p, 13)
    if (count > ProtocolConsts.Sync.MAX_ENTRIES) {
        throw ProtocolException("SYNC_MANIFEST count $count 超上限 ${ProtocolConsts.Sync.MAX_ENTRIES}")
    }
    var i = ProtocolConsts.Sync.MANIFEST_HEADER_BYTES
    val entries = ArrayList<FtMessage.SyncManifestEntry>(count)
    repeat(count) { n ->
        if (p.size - i < 2) throw ProtocolException("SYNC_MANIFEST 条目 $n 缺少 pathLen")
        val pathLen = readU16(p, i)
        i += 2
        val path = decodeSyncPath(p, i, pathLen, "SYNC_MANIFEST")
        i += pathLen
        if (p.size - i < 1 + 8 + 8) throw ProtocolException("SYNC_MANIFEST 条目 $n 截断")
        val entryFlags = p[i].toInt() and 0xFF
        i += 1
        if (entryFlags and ProtocolConsts.Sync.ENTRY_FLAG_DIR.inv() != 0) {
            throw ProtocolException("SYNC_MANIFEST 条目 $n flags 保留位非 0")
        }
        val size = readU64(p, i)
        i += 8
        val mtime = readU64(p, i)
        i += 8
        if (size < 0 || mtime < 0) throw ProtocolException("SYNC_MANIFEST 条目 $n size/mtime 为负")
        entries.add(
            FtMessage.SyncManifestEntry(
                path = path,
                isDir = entryFlags and ProtocolConsts.Sync.ENTRY_FLAG_DIR != 0,
                size = size,
                mtimeMs = mtime,
            )
        )
    }
    if (i != p.size) throw ProtocolException("SYNC_MANIFEST 载荷尾部多余 ${p.size - i} 字节")
    return FtMessage.SyncManifest(
        sessionId = sessionId,
        generation = generation,
        seq = seq,
        total = total,
        fin = flags and ProtocolConsts.Sync.MANIFEST_FLAG_FIN != 0,
        truncated = flags and ProtocolConsts.Sync.MANIFEST_FLAG_TRUNCATED != 0,
        caseCollision = flags and ProtocolConsts.Sync.MANIFEST_FLAG_CASE_COLLISION != 0,
        entries = entries,
    )
}
internal fun encodeSyncPaths(sessionId: Int, reqId: Int, paths: List<String>, what: String): ByteArray {
    check(reqId in 0..0xFFFF) { "$what reqId $reqId 越界（u16）" }
    check(paths.isNotEmpty()) { "$what paths 不能为空" }
    check(paths.size <= 0xFFFF) { "$what paths 数量 ${paths.size} 超上限 65535" }
    val out = java.io.ByteArrayOutputStream()
    out.write(u32(sessionId), 0, 4)
    writeU16(out, reqId)
    writeU16(out, paths.size)
    for (path in paths) {
        val bytes = encodeSyncPath(path, what)
        writeU16(out, bytes.size)
        out.write(bytes, 0, bytes.size)
    }
    val payload = out.toByteArray()
    check(payload.size <= ProtocolConsts.MAX_PAYLOAD) {
        "$what payload ${payload.size} 超上限 ${ProtocolConsts.MAX_PAYLOAD}"
    }
    return payload
}
internal fun decodeSyncPaths(p: ByteArray, what: String): FtMessage {
    requireMin(p, 8)
    val sessionId = readU32(p, 0)
    val reqId = readU16(p, 4)
    val count = readU16(p, 6)
    if (count == 0) throw ProtocolException("$what count 不能为 0")
    var i = 8
    val paths = ArrayList<String>(count)
    repeat(count) { n ->
        if (p.size - i < 2) throw ProtocolException("$what 条目 $n 缺少 pathLen")
        val pathLen = readU16(p, i)
        i += 2
        val path = decodeSyncPath(p, i, pathLen, what)
        i += pathLen
        paths.add(path)
    }
    if (i != p.size) throw ProtocolException("$what 载荷尾部多余 ${p.size - i} 字节")
    return when (what) {
        "SYNC_HASH_REQ" -> FtMessage.SyncHashRequest(sessionId, reqId, paths)
        "SYNC_MKDIR" -> FtMessage.SyncMkdir(sessionId, reqId, paths)
        "SYNC_DELETE" -> FtMessage.SyncDelete(sessionId, reqId, paths)
        else -> throw ProtocolException("$what 未知路径帧")
    }
}
internal fun encodeSyncHash(m: FtMessage.SyncHash): ByteArray {
    check(m.items.size <= 0xFFFF) { "SYNC_HASH 条目数 ${m.items.size} 超上限 65535" }
    val out = java.io.ByteArrayOutputStream()
    out.write(u32(m.sessionId), 0, 4)
    writeU16(out, m.reqId)
    writeU16(out, m.items.size)
    for (item in m.items) {
        val path = encodeSyncPath(item.path, "SYNC_HASH")
        check(item.sha256.size == ProtocolConsts.Sync.SHA256_BYTES) {
            "SYNC_HASH SHA 长度 ${item.sha256.size} ≠ ${ProtocolConsts.Sync.SHA256_BYTES}"
        }
        writeU16(out, path.size)
        out.write(path, 0, path.size)
        out.write(item.sha256, 0, item.sha256.size)
    }
    val payload = out.toByteArray()
    check(payload.size <= ProtocolConsts.MAX_PAYLOAD) {
        "SYNC_HASH payload ${payload.size} 超上限 ${ProtocolConsts.MAX_PAYLOAD}"
    }
    return payload
}
internal fun decodeSyncHash(p: ByteArray): FtMessage.SyncHash {
    requireMin(p, 8)
    val sessionId = readU32(p, 0)
    val reqId = readU16(p, 4)
    val count = readU16(p, 6)
    var i = 8
    val items = ArrayList<FtMessage.SyncHashItem>(count)
    repeat(count) { n ->
        if (p.size - i < 2) throw ProtocolException("SYNC_HASH 条目 $n 缺少 pathLen")
        val pathLen = readU16(p, i)
        i += 2
        val path = decodeSyncPath(p, i, pathLen, "SYNC_HASH")
        i += pathLen
        if (p.size - i < ProtocolConsts.Sync.SHA256_BYTES) {
            throw ProtocolException("SYNC_HASH 条目 $n SHA 截断")
        }
        val sha = p.copyOfRange(i, i + ProtocolConsts.Sync.SHA256_BYTES)
        i += ProtocolConsts.Sync.SHA256_BYTES
        items.add(FtMessage.SyncHashItem(path, sha))
    }
    if (i != p.size) throw ProtocolException("SYNC_HASH 载荷尾部多余 ${p.size - i} 字节")
    return FtMessage.SyncHash(sessionId, reqId, items)
}
internal fun encodeSyncOpResult(m: FtMessage.SyncOpResult): ByteArray {
    check(ProtocolConsts.Sync.Op.isValid(m.op)) { "SYNC_OP_RESULT op ${m.op} 越界（1..2）" }
    check(ProtocolConsts.Sync.OpResult.isValid(m.result)) {
        "SYNC_OP_RESULT result ${m.result} 越界（0..3）"
    }
    check(m.failed in 0..0xFFFF) { "SYNC_OP_RESULT failed ${m.failed} 越界（u16）" }
    return u32(m.sessionId) + u16(m.reqId) +
        byteArrayOf(m.op.toByte(), m.result.toByte()) + u16(m.failed)
}
internal fun decodeSyncOpResult(p: ByteArray): FtMessage.SyncOpResult {
    requireLen(p, 10)
    val op = p[6].toInt() and 0xFF
    val result = p[7].toInt() and 0xFF
    if (!ProtocolConsts.Sync.Op.isValid(op)) throw ProtocolException("SYNC_OP_RESULT op $op 越界（1..2）")
    if (!ProtocolConsts.Sync.OpResult.isValid(result)) {
        throw ProtocolException("SYNC_OP_RESULT result $result 越界（0..3）")
    }
    return FtMessage.SyncOpResult(
        sessionId = readU32(p, 0),
        reqId = readU16(p, 4),
        op = op,
        result = result,
        failed = readU16(p, 8),
    )
}
internal fun encodeSyncPullRequest(m: FtMessage.SyncPullRequest): ByteArray {
    check(m.expectedSize >= 0) { "SYNC_PULL_REQ expectedSize 不能为负" }
    check(m.expectedMtimeMs >= 0) { "SYNC_PULL_REQ expectedMtime 不能为负" }
    val path = encodeSyncPath(m.path, "SYNC_PULL_REQ")
    return u32(m.sessionId) + u32(m.xferId) + u16(path.size) + path +
        u64(m.expectedSize) + u64(m.expectedMtimeMs)
}
internal fun decodeSyncPullRequest(p: ByteArray): FtMessage.SyncPullRequest {
    requireMin(p, 4 + 4 + 2 + 1 + 8 + 8)
    val pathLen = readU16(p, 8)
    val path = decodeSyncPath(p, 10, pathLen, "SYNC_PULL_REQ")
    val tail = 10 + pathLen
    requireLen(p, tail + 16)
    return FtMessage.SyncPullRequest(
        sessionId = readU32(p, 0),
        xferId = readU32(p, 4),
        path = path,
        expectedSize = readU64(p, tail),
        expectedMtimeMs = readU64(p, tail + 8),
    )
}
internal fun encodeSyncPullBegin(m: FtMessage.SyncPullBegin): ByteArray {
    check(m.size >= 0 && m.mtimeMs >= 0 && m.offset >= 0) { "SYNC_PULL_BEGIN 元数据不能为负" }
    check(m.sha256.size == ProtocolConsts.Sync.SHA256_BYTES) { "SYNC_PULL_BEGIN SHA 长度非法" }
    val path = encodeSyncPath(m.path, "SYNC_PULL_BEGIN")
    return u32(m.sessionId) + u32(m.xferId) + u16(path.size) + path +
        u64(m.size) + u64(m.mtimeMs) + m.sha256 + u64(m.offset)
}
internal fun decodeSyncPullBegin(p: ByteArray): FtMessage.SyncPullBegin {
    requireMin(p, 4 + 4 + 2 + 1 + 8 + 8 + ProtocolConsts.Sync.SHA256_BYTES + 8)
    val pathLen = readU16(p, 8)
    val path = decodeSyncPath(p, 10, pathLen, "SYNC_PULL_BEGIN")
    var i = 10 + pathLen
    requireLen(p, i + 8 + 8 + ProtocolConsts.Sync.SHA256_BYTES + 8)
    val size = readU64(p, i)
    i += 8
    val mtime = readU64(p, i)
    i += 8
    val sha = p.copyOfRange(i, i + ProtocolConsts.Sync.SHA256_BYTES)
    i += ProtocolConsts.Sync.SHA256_BYTES
    val offset = readU64(p, i)
    if (size < 0 || mtime < 0 || offset < 0) throw ProtocolException("SYNC_PULL_BEGIN 元数据为负")
    return FtMessage.SyncPullBegin(readU32(p, 0), readU32(p, 4), path, size, mtime, sha, offset)
}
internal fun encodeSyncPushBegin(m: FtMessage.SyncPushBegin): ByteArray {
    check(m.size >= 0 && m.mtimeMs >= 0) { "SYNC_PUSH_BEGIN 元数据不能为负" }
    check(m.sha256.size == ProtocolConsts.Sync.SHA256_BYTES) { "SYNC_PUSH_BEGIN SHA 长度非法" }
    check(m.flags and ProtocolConsts.Sync.PUSH_FLAG_OVERWRITE.inv() == 0) {
        "SYNC_PUSH_BEGIN flags 保留位非 0: 0x${m.flags.toString(16)}"
    }
    val path = encodeSyncPath(m.path, "SYNC_PUSH_BEGIN")
    return u32(m.sessionId) + u32(m.xferId) + u16(path.size) + path +
        u64(m.size) + u64(m.mtimeMs) + m.sha256 + byteArrayOf(m.flags.toByte())
}
internal fun decodeSyncPushBegin(p: ByteArray): FtMessage.SyncPushBegin {
    requireMin(p, 4 + 4 + 2 + 1 + 8 + 8 + ProtocolConsts.Sync.SHA256_BYTES + 1)
    val pathLen = readU16(p, 8)
    val path = decodeSyncPath(p, 10, pathLen, "SYNC_PUSH_BEGIN")
    var i = 10 + pathLen
    requireLen(p, i + 8 + 8 + ProtocolConsts.Sync.SHA256_BYTES + 1)
    val size = readU64(p, i)
    i += 8
    val mtime = readU64(p, i)
    i += 8
    val sha = p.copyOfRange(i, i + ProtocolConsts.Sync.SHA256_BYTES)
    i += ProtocolConsts.Sync.SHA256_BYTES
    val flags = p[i].toInt() and 0xFF
    if (flags and ProtocolConsts.Sync.PUSH_FLAG_OVERWRITE.inv() != 0) {
        throw ProtocolException("SYNC_PUSH_BEGIN flags 保留位非 0")
    }
    if (size < 0 || mtime < 0) throw ProtocolException("SYNC_PUSH_BEGIN 元数据为负")
    return FtMessage.SyncPushBegin(readU32(p, 0), readU32(p, 4), path, size, mtime, sha, flags)
}
internal fun encodeSyncFileData(m: FtMessage.SyncFileData): ByteArray {
    check(m.offset >= 0) { "SYNC_FILE_DATA offset 不能为负" }
    check(m.data.size <= ProtocolConsts.Sync.MAX_FILE_CHUNK_BYTES) {
        "SYNC_FILE_DATA 数据块 ${m.data.size} 超上限 ${ProtocolConsts.Sync.MAX_FILE_CHUNK_BYTES}"
    }
    return u32(m.sessionId) + u32(m.xferId) + u64(m.offset) +
        byteArrayOf(if (m.fin) ProtocolConsts.Sync.FILE_DATA_FLAG_FIN.toByte() else 0) + m.data
}
internal fun decodeSyncFileData(p: ByteArray): FtMessage.SyncFileData {
    requireMin(p, ProtocolConsts.Sync.FILE_DATA_HEADER_BYTES)
    val data = p.copyOfRange(ProtocolConsts.Sync.FILE_DATA_HEADER_BYTES, p.size)
    if (data.size > ProtocolConsts.Sync.MAX_FILE_CHUNK_BYTES) {
        throw ProtocolException("SYNC_FILE_DATA 数据块 ${data.size} 超上限")
    }
    val flags = p[16].toInt() and 0xFF
    if (flags and 0xFE != 0) throw ProtocolException("SYNC_FILE_DATA flags 保留位非 0")
    val offset = readU64(p, 8)
    if (offset < 0) throw ProtocolException("SYNC_FILE_DATA offset 为负")
    return FtMessage.SyncFileData(
        sessionId = readU32(p, 0),
        xferId = readU32(p, 4),
        offset = offset,
        fin = flags and ProtocolConsts.Sync.FILE_DATA_FLAG_FIN != 0,
        data = data,
    )
}
internal fun encodeSyncFileResult(m: FtMessage.SyncFileResult): ByteArray {
    check(ProtocolConsts.Sync.FileResult.isValid(m.result)) {
        "SYNC_FILE_RESULT result ${m.result} 越界（0..6）"
    }
    val detail = m.detail.toByteArray(Charsets.UTF_8)
    check(detail.size <= 255) { "SYNC_FILE_RESULT detail ${detail.size} 字节超上限 255" }
    return u32(m.sessionId) + u32(m.xferId) + byteArrayOf(m.result.toByte(), detail.size.toByte()) + detail
}
internal fun decodeSyncFileResult(p: ByteArray): FtMessage.SyncFileResult {
    requireMin(p, 10)
    val result = p[8].toInt() and 0xFF
    if (!ProtocolConsts.Sync.FileResult.isValid(result)) {
        throw ProtocolException("SYNC_FILE_RESULT result $result 越界（0..6）")
    }
    val detailLen = p[9].toInt() and 0xFF
    requireLen(p, 10 + detailLen)
    return FtMessage.SyncFileResult(
        sessionId = readU32(p, 0),
        xferId = readU32(p, 4),
        result = result,
        detail = String(p, 10, detailLen, Charsets.UTF_8),
    )
}
internal fun encodeSyncEnd(m: FtMessage.SyncEnd): ByteArray {
    check(ProtocolConsts.Sync.EndResult.isValid(m.result)) { "SYNC_END result ${m.result} 越界（0..3）" }
    listOf(m.added, m.updated, m.deleted, m.conflicts, m.failed).forEach { value ->
        check(value in 0..0xFFFFFFFFL) { "SYNC_END 统计 $value 越界（u32）" }
    }
    return u32(m.sessionId) + byteArrayOf(m.result.toByte()) +
        u32(m.added.toInt()) + u32(m.updated.toInt()) + u32(m.deleted.toInt()) +
        u32(m.conflicts.toInt()) + u32(m.failed.toInt())
}
internal fun decodeSyncEnd(p: ByteArray): FtMessage.SyncEnd {
    requireLen(p, 25)
    val result = p[4].toInt() and 0xFF
    if (!ProtocolConsts.Sync.EndResult.isValid(result)) {
        throw ProtocolException("SYNC_END result $result 越界（0..3）")
    }
    return FtMessage.SyncEnd(
        sessionId = readU32(p, 0),
        result = result,
        added = readU32(p, 5).toLong() and 0xFFFFFFFFL,
        updated = readU32(p, 9).toLong() and 0xFFFFFFFFL,
        deleted = readU32(p, 13).toLong() and 0xFFFFFFFFL,
        conflicts = readU32(p, 17).toLong() and 0xFFFFFFFFL,
        failed = readU32(p, 21).toLong() and 0xFFFFFFFFL,
    )
}
