package com.fennectools.core.protocol

import java.nio.ByteBuffer
import java.nio.ByteOrder

// FOLDER_* 共享文件浏览消息族。

internal fun encodeFolderSync(m: FtMessage.FolderSync): ByteArray {
    check(m.roots.size <= ProtocolConsts.Folder.MAX_ROOTS) {
        "FOLDER_SYNC 条目数 ${m.roots.size} 越界（≤${ProtocolConsts.Folder.MAX_ROOTS}）"
    }
    val out = java.io.ByteArrayOutputStream()
    out.write(m.roots.size)
    for (root in m.roots) {
        val name = root.name.toByteArray(Charsets.UTF_8)
        val path = root.path.toByteArray(Charsets.UTF_8)
        check(name.size <= ProtocolConsts.Folder.ROOT_NAME_MAX_BYTES) {
            "FOLDER_SYNC 名称 ${name.size} 字节超上限 ${ProtocolConsts.Folder.ROOT_NAME_MAX_BYTES}"
        }
        check(path.size <= ProtocolConsts.Folder.ROOT_PATH_MAX_BYTES) {
            "FOLDER_SYNC 路径 ${path.size} 字节超上限 ${ProtocolConsts.Folder.ROOT_PATH_MAX_BYTES}"
        }
        check(root.itemCount in 0..0xFFFF) { "FOLDER_SYNC itemCount ${root.itemCount} 越界（0..65535）" }
        val id = hexTo16(root.id, "FOLDER_SYNC rootId")
        out.write(id, 0, id.size)
        var flags = 0
        if (root.available) flags = flags or ProtocolConsts.Folder.ROOT_FLAG_AVAILABLE
        if (root.writable) flags = flags or ProtocolConsts.Folder.ROOT_FLAG_WRITABLE
        if (root.syncReady) flags = flags or ProtocolConsts.Folder.ROOT_FLAG_SYNC_READY
        out.write(flags)
        out.write(name.size)
        out.write(name, 0, name.size)
        writeU16(out, path.size)
        out.write(path, 0, path.size)
        writeU16(out, root.itemCount)
    }
    return out.toByteArray()
}
internal fun decodeFolderSync(p: ByteArray): FtMessage.FolderSync {
    requireMin(p, 1)
    val count = p[0].toInt() and 0xFF
    if (count > ProtocolConsts.Folder.MAX_ROOTS) {
        throw ProtocolException("FOLDER_SYNC 条目数 $count 越界（≤${ProtocolConsts.Folder.MAX_ROOTS}）")
    }
    val roots = ArrayList<FtMessage.FolderRoot>(count)
    var i = 1
    for (n in 0 until count) {
        if (p.size - i < ProtocolConsts.Folder.ROOT_ID_BYTES + 2) {
            throw ProtocolException("FOLDER_SYNC 条目 $n 截断（id/flags/nameLen）")
        }
        val id = bytesToHex(p.copyOfRange(i, i + ProtocolConsts.Folder.ROOT_ID_BYTES))
        i += ProtocolConsts.Folder.ROOT_ID_BYTES
        val flags = p[i].toInt() and 0xFF
        i += 1
        if (flags and 0xF8 != 0) throw ProtocolException("FOLDER_SYNC 条目 $n flags 保留位非 0: 0x${flags.toString(16)}")
        val nameLen = p[i].toInt() and 0xFF
        i += 1
        if (nameLen > ProtocolConsts.Folder.ROOT_NAME_MAX_BYTES) {
            throw ProtocolException(
                "FOLDER_SYNC 条目 $n nameLen $nameLen 超上限 ${ProtocolConsts.Folder.ROOT_NAME_MAX_BYTES}"
            )
        }
        if (p.size - i < nameLen) throw ProtocolException("FOLDER_SYNC 条目 $n name 截断")
        val name = String(p, i, nameLen, Charsets.UTF_8)
        i += nameLen
        if (p.size - i < 2) throw ProtocolException("FOLDER_SYNC 条目 $n 缺少 pathLen")
        val pathLen = readU16(p, i)
        i += 2
        if (pathLen > ProtocolConsts.Folder.ROOT_PATH_MAX_BYTES) {
            throw ProtocolException(
                "FOLDER_SYNC 条目 $n pathLen $pathLen 超上限 ${ProtocolConsts.Folder.ROOT_PATH_MAX_BYTES}"
            )
        }
        if (p.size - i < pathLen) throw ProtocolException("FOLDER_SYNC 条目 $n path 截断")
        val path = String(p, i, pathLen, Charsets.UTF_8)
        i += pathLen
        if (p.size - i < 2) throw ProtocolException("FOLDER_SYNC 条目 $n 缺少 itemCount")
        val itemCount = readU16(p, i)
        i += 2
        roots.add(
            FtMessage.FolderRoot(
                id = id,
                available = flags and ProtocolConsts.Folder.ROOT_FLAG_AVAILABLE != 0,
                name = name,
                path = path,
                itemCount = itemCount,
                writable = flags and ProtocolConsts.Folder.ROOT_FLAG_WRITABLE != 0,
                syncReady = flags and ProtocolConsts.Folder.ROOT_FLAG_SYNC_READY != 0,
            )
        )
    }
    if (i != p.size) throw ProtocolException("FOLDER_SYNC 载荷尾部多余 ${p.size - i} 字节")
    return FtMessage.FolderSync(roots)
}
internal fun encodeFolderListRequest(m: FtMessage.FolderListRequest): ByteArray {
    val path = encodeRelPath(m.path, "FOLDER_LIST_REQ")
    return u16(m.reqId) + hexTo16(m.rootId, "FOLDER_LIST_REQ rootId") +
        u16(m.startIndex) + u16(path.size) + path
}
internal fun decodeFolderListRequest(p: ByteArray): FtMessage.FolderListRequest {
    val fixedLen = 2 + ProtocolConsts.Folder.ROOT_ID_BYTES + 2 + 2
    if (p.size < fixedLen) throw ProtocolException("FOLDER_LIST_REQ 载荷过短")
    val pathLen = readU16(p, 2 + ProtocolConsts.Folder.ROOT_ID_BYTES + 2)
    if (pathLen > ProtocolConsts.Folder.MAX_REL_PATH_BYTES) {
        throw ProtocolException(
            "FOLDER_LIST_REQ pathLen $pathLen 超上限 ${ProtocolConsts.Folder.MAX_REL_PATH_BYTES}"
        )
    }
    if (p.size != fixedLen + pathLen) {
        throw ProtocolException("FOLDER_LIST_REQ 载荷长度 ${p.size} ≠ 期望 ${fixedLen + pathLen}")
    }
    return FtMessage.FolderListRequest(
        reqId = readU16(p, 0),
        rootId = bytesToHex(p.copyOfRange(2, 2 + ProtocolConsts.Folder.ROOT_ID_BYTES)),
        startIndex = readU16(p, 2 + ProtocolConsts.Folder.ROOT_ID_BYTES),
        path = String(p, fixedLen, pathLen, Charsets.UTF_8),
    )
}
internal fun encodeFolderList(m: FtMessage.FolderList): ByteArray {
    check(m.entries.size <= ProtocolConsts.Folder.MAX_ENTRIES_PER_FRAME) {
        "FOLDER_LIST 条目数 ${m.entries.size} 超上限 ${ProtocolConsts.Folder.MAX_ENTRIES_PER_FRAME}"
    }
    check(ProtocolConsts.Folder.ListResult.isValid(m.result)) {
        "FOLDER_LIST result ${m.result} 越界（0..4）"
    }
    check(m.flags and ProtocolConsts.Folder.LIST_FLAG_TRUNCATED.inv() == 0) {
        "FOLDER_LIST flags 保留位非 0: 0x${m.flags.toString(16)}"
    }
    check(m.total in 0..ProtocolConsts.Folder.MAX_ENTRIES) {
        "FOLDER_LIST total ${m.total} 超上限 ${ProtocolConsts.Folder.MAX_ENTRIES}"
    }
    val out = java.io.ByteArrayOutputStream()
    val rootId = hexTo16(m.rootId, "FOLDER_LIST rootId")
    out.write(u16(m.reqId), 0, 2)
    out.write(rootId, 0, rootId.size)
    out.write(u16(m.startIndex), 0, 2)
    out.write(u16(m.total), 0, 2)
    out.write(u16(m.entries.size), 0, 2)
    out.write(m.result)
    out.write(m.flags)
    for (entry in m.entries) {
        val name = entry.name.toByteArray(Charsets.UTF_8)
        check(name.size in 1..ProtocolConsts.Folder.ENTRY_NAME_MAX_BYTES) {
            "FOLDER_LIST 名称 ${name.size} 字节越界（1..${ProtocolConsts.Folder.ENTRY_NAME_MAX_BYTES}）"
        }
        val allowed = ProtocolConsts.Folder.ENTRY_FLAG_DIR or ProtocolConsts.Folder.ENTRY_FLAG_THUMB or
            ProtocolConsts.Folder.ENTRY_FLAG_PREVIEW_IMAGE or ProtocolConsts.Folder.ENTRY_FLAG_PREVIEW_TEXT
        check(entry.flags and allowed.inv() == 0) {
            "FOLDER_LIST 条目 flags 保留位非 0: 0x${entry.flags.toString(16)}"
        }
        out.write(name.size)
        out.write(name, 0, name.size)
        out.write(entry.flags)
        out.write(u64(entry.size), 0, 8)
        out.write(u32(entry.mtimeSec.toInt()), 0, 4)
        val thumb = hexTo16(entry.thumbId, "FOLDER_LIST thumbId")
        out.write(thumb, 0, thumb.size)
    }
    val payload = out.toByteArray()
    check(payload.size <= ProtocolConsts.MAX_PAYLOAD) {
        "FOLDER_LIST payload ${payload.size} 超上限 ${ProtocolConsts.MAX_PAYLOAD}"
    }
    return payload
}
internal fun decodeFolderList(p: ByteArray): FtMessage.FolderList {
    val headerLen = 2 + ProtocolConsts.Folder.ROOT_ID_BYTES + 2 + 2 + 2 + 1 + 1
    if (p.size < headerLen) throw ProtocolException("FOLDER_LIST 载荷过短")
    val count = readU16(p, 2 + ProtocolConsts.Folder.ROOT_ID_BYTES + 2 + 2)
    if (count > ProtocolConsts.Folder.MAX_ENTRIES_PER_FRAME) {
        throw ProtocolException("FOLDER_LIST 条目数 $count 超上限 ${ProtocolConsts.Folder.MAX_ENTRIES_PER_FRAME}")
    }
    val result = p[headerLen - 2].toInt() and 0xFF
    val flags = p[headerLen - 1].toInt() and 0xFF
    if (!ProtocolConsts.Folder.ListResult.isValid(result)) {
        throw ProtocolException("FOLDER_LIST result $result 越界（0..4）")
    }
    if (flags and ProtocolConsts.Folder.LIST_FLAG_TRUNCATED.inv() != 0) {
        throw ProtocolException("FOLDER_LIST flags 保留位非 0: 0x${flags.toString(16)}")
    }
    val total = readU16(p, 2 + ProtocolConsts.Folder.ROOT_ID_BYTES + 2)
    if (total > ProtocolConsts.Folder.MAX_ENTRIES) {
        throw ProtocolException("FOLDER_LIST total $total 超上限 ${ProtocolConsts.Folder.MAX_ENTRIES}")
    }
    val entries = ArrayList<FtMessage.FolderEntry>(count)
    var i = headerLen
    val allowed = ProtocolConsts.Folder.ENTRY_FLAG_DIR or ProtocolConsts.Folder.ENTRY_FLAG_THUMB or
        ProtocolConsts.Folder.ENTRY_FLAG_PREVIEW_IMAGE or ProtocolConsts.Folder.ENTRY_FLAG_PREVIEW_TEXT
    for (n in 0 until count) {
        if (p.size - i < 1) throw ProtocolException("FOLDER_LIST 条目 $n 缺少 nameLen")
        val nameLen = p[i].toInt() and 0xFF
        i += 1
        if (nameLen !in 1..ProtocolConsts.Folder.ENTRY_NAME_MAX_BYTES) {
            throw ProtocolException(
                "FOLDER_LIST 条目 $n nameLen $nameLen 越界（1..${ProtocolConsts.Folder.ENTRY_NAME_MAX_BYTES}）"
            )
        }
        val fixedEntry = 1 + 8 + 4 + ProtocolConsts.Folder.THUMB_ID_BYTES
        if (p.size - i < nameLen + fixedEntry) throw ProtocolException("FOLDER_LIST 条目 $n 截断")
        val name = String(p, i, nameLen, Charsets.UTF_8)
        i += nameLen
        val entryFlags = p[i].toInt() and 0xFF
        i += 1
        if (entryFlags and allowed.inv() != 0) {
            throw ProtocolException(
                "FOLDER_LIST 条目 $n flags 保留位非 0: 0x${entryFlags.toString(16)}"
            )
        }
        val size = readU64(p, i)
        i += 8
        val mtime = readU32(p, i)
        i += 4
        val thumbId = bytesToHex(p.copyOfRange(i, i + ProtocolConsts.Folder.THUMB_ID_BYTES))
        i += ProtocolConsts.Folder.THUMB_ID_BYTES
        entries.add(FtMessage.FolderEntry(name, entryFlags, size, mtime.toLong() and 0xFFFFFFFFL, thumbId))
    }
    if (i != p.size) throw ProtocolException("FOLDER_LIST 载荷尾部多余 ${p.size - i} 字节")
    return FtMessage.FolderList(
        reqId = readU16(p, 0),
        rootId = bytesToHex(p.copyOfRange(2, 2 + ProtocolConsts.Folder.ROOT_ID_BYTES)),
        startIndex = readU16(p, 2 + ProtocolConsts.Folder.ROOT_ID_BYTES),
        total = total,
        result = result,
        flags = flags,
        entries = entries,
    )
}
internal fun encodeFolderAction(m: FtMessage.FolderAction): ByteArray {
    check(ProtocolConsts.Folder.Action.isValidRequest(m.action)) {
        "FOLDER_ACTION action ${m.action} 越界（1..4）"
    }
    val path = encodeRelPath(m.path, "FOLDER_ACTION")
    return u16(m.reqId) + hexTo16(m.rootId, "FOLDER_ACTION rootId") +
        byteArrayOf(m.action.toByte()) + u16(path.size) + path
}
internal fun decodeFolderAction(p: ByteArray): FtMessage.FolderAction {
    val fixedLen = 2 + ProtocolConsts.Folder.ROOT_ID_BYTES + 1 + 2
    if (p.size < fixedLen) throw ProtocolException("FOLDER_ACTION 载荷过短")
    val action = p[2 + ProtocolConsts.Folder.ROOT_ID_BYTES].toInt() and 0xFF
    if (!ProtocolConsts.Folder.Action.isValidRequest(action)) {
        throw ProtocolException("FOLDER_ACTION action $action 越界（1..4）")
    }
    val pathLen = readU16(p, 2 + ProtocolConsts.Folder.ROOT_ID_BYTES + 1)
    if (pathLen > ProtocolConsts.Folder.MAX_REL_PATH_BYTES) {
        throw ProtocolException("FOLDER_ACTION pathLen $pathLen 超上限 ${ProtocolConsts.Folder.MAX_REL_PATH_BYTES}")
    }
    if (p.size != fixedLen + pathLen) {
        throw ProtocolException("FOLDER_ACTION 载荷长度 ${p.size} ≠ 期望 ${fixedLen + pathLen}")
    }
    return FtMessage.FolderAction(
        reqId = readU16(p, 0),
        rootId = bytesToHex(p.copyOfRange(2, 2 + ProtocolConsts.Folder.ROOT_ID_BYTES)),
        action = action,
        path = String(p, fixedLen, pathLen, Charsets.UTF_8),
    )
}
internal fun encodeFolderResult(m: FtMessage.FolderResult): ByteArray {
    check(ProtocolConsts.Folder.Action.isValidResultAction(m.action)) {
        "FOLDER_RESULT action ${m.action} 越界（1..5）"
    }
    check(ProtocolConsts.Folder.Result.isValid(m.result)) {
        "FOLDER_RESULT result ${m.result} 越界（0..6）"
    }
    return u16(m.reqId) + byteArrayOf(m.action.toByte(), m.result.toByte())
}
internal fun decodeFolderResult(p: ByteArray): FtMessage.FolderResult {
    requireLen(p, 4)
    val action = p[2].toInt() and 0xFF
    val result = p[3].toInt() and 0xFF
    if (!ProtocolConsts.Folder.Action.isValidResultAction(action)) {
        throw ProtocolException("FOLDER_RESULT action $action 越界（1..5）")
    }
    if (!ProtocolConsts.Folder.Result.isValid(result)) {
        throw ProtocolException("FOLDER_RESULT result $result 越界（0..6）")
    }
    return FtMessage.FolderResult(readU16(p, 0), action, result)
}
internal fun encodeFolderThumb(m: FtMessage.FolderThumb): ByteArray {
    check(m.data.size in 1..ProtocolConsts.Folder.THUMB_CHUNK_DATA_BYTES) {
        "FOLDER_THUMB 数据块 ${m.data.size} 字节越界（1..${ProtocolConsts.Folder.THUMB_CHUNK_DATA_BYTES}）"
    }
    return hexTo16(m.thumbId, "FOLDER_THUMB thumbId") +
        byteArrayOf(if (m.fin) 0x01 else 0x00) + m.data
}
internal fun decodeFolderThumb(p: ByteArray): FtMessage.FolderThumb {
    requireMin(p, ProtocolConsts.Folder.THUMB_ID_BYTES + 1)
    val flags = p[ProtocolConsts.Folder.THUMB_ID_BYTES].toInt() and 0xFF
    if (flags and 0x01.inv() != 0) {
        throw ProtocolException("FOLDER_THUMB flags 保留位非 0: 0x${flags.toString(16)}")
    }
    return FtMessage.FolderThumb(
        thumbId = bytesToHex(p.copyOfRange(0, ProtocolConsts.Folder.THUMB_ID_BYTES)),
        fin = flags and 0x01 != 0,
        data = p.copyOfRange(ProtocolConsts.Folder.THUMB_ID_BYTES + 1, p.size),
    )
}
internal fun encodeFolderPreviewRequest(m: FtMessage.FolderPreviewRequest): ByteArray {
    check(ProtocolConsts.Folder.PreviewKind.isValid(m.kind)) {
        "FOLDER_PREVIEW_REQ kind ${m.kind} 越界（1..2）"
    }
    val path = encodeRelPath(m.path, "FOLDER_PREVIEW_REQ")
    return u16(m.reqId) + hexTo16(m.rootId, "FOLDER_PREVIEW_REQ rootId") +
        byteArrayOf(m.kind.toByte()) + u16(path.size) + path
}
internal fun decodeFolderPreviewRequest(p: ByteArray): FtMessage.FolderPreviewRequest {
    val fixedLen = 2 + ProtocolConsts.Folder.ROOT_ID_BYTES + 1 + 2
    if (p.size < fixedLen) throw ProtocolException("FOLDER_PREVIEW_REQ 载荷过短")
    val kind = p[2 + ProtocolConsts.Folder.ROOT_ID_BYTES].toInt() and 0xFF
    if (!ProtocolConsts.Folder.PreviewKind.isValid(kind)) {
        throw ProtocolException("FOLDER_PREVIEW_REQ kind $kind 越界（1..2）")
    }
    val pathLen = readU16(p, 2 + ProtocolConsts.Folder.ROOT_ID_BYTES + 1)
    if (pathLen > ProtocolConsts.Folder.MAX_REL_PATH_BYTES) {
        throw ProtocolException(
            "FOLDER_PREVIEW_REQ pathLen $pathLen 超上限 ${ProtocolConsts.Folder.MAX_REL_PATH_BYTES}"
        )
    }
    if (p.size != fixedLen + pathLen) {
        throw ProtocolException("FOLDER_PREVIEW_REQ 载荷长度 ${p.size} ≠ 期望 ${fixedLen + pathLen}")
    }
    return FtMessage.FolderPreviewRequest(
        reqId = readU16(p, 0),
        rootId = bytesToHex(p.copyOfRange(2, 2 + ProtocolConsts.Folder.ROOT_ID_BYTES)),
        kind = kind,
        path = String(p, fixedLen, pathLen, Charsets.UTF_8),
    )
}
internal fun encodeFolderPreview(m: FtMessage.FolderPreview): ByteArray {
    check(ProtocolConsts.Folder.PreviewKind.isValid(m.kind)) {
        "FOLDER_PREVIEW kind ${m.kind} 越界（1..2）"
    }
    val maxTotal = ProtocolConsts.Folder.PreviewKind.maxTotalFor(m.kind)
    check(m.total in 1..maxTotal) {
        "FOLDER_PREVIEW total ${m.total} 越界（1..$maxTotal）"
    }
    check(m.data.size in 1..ProtocolConsts.Folder.PREVIEW_CHUNK_DATA_BYTES) {
        "FOLDER_PREVIEW 数据块 ${m.data.size} 字节越界（1..${ProtocolConsts.Folder.PREVIEW_CHUNK_DATA_BYTES}）"
    }
    check(m.data.size <= m.total) { "FOLDER_PREVIEW 数据块 ${m.data.size} > total ${m.total}" }
    val flags = (if (m.fin) ProtocolConsts.Folder.PREVIEW_FLAG_FIN else 0) or
        (if (m.truncated) ProtocolConsts.Folder.PREVIEW_FLAG_TRUNCATED else 0)
    return u16(m.reqId) + byteArrayOf(m.kind.toByte()) + u32(m.total) +
        byteArrayOf(flags.toByte()) + m.data
}
internal fun decodeFolderPreview(p: ByteArray): FtMessage.FolderPreview {
    requireMin(p, 8)
    val kind = p[2].toInt() and 0xFF
    if (!ProtocolConsts.Folder.PreviewKind.isValid(kind)) {
        throw ProtocolException("FOLDER_PREVIEW kind $kind 越界（1..2）")
    }
    val total = readU32(p, 3)
    val maxTotal = ProtocolConsts.Folder.PreviewKind.maxTotalFor(kind)
    if (total !in 1..maxTotal) {
        throw ProtocolException("FOLDER_PREVIEW total $total 越界（1..$maxTotal）")
    }
    val flags = p[7].toInt() and 0xFF
    val allowed = ProtocolConsts.Folder.PREVIEW_FLAG_FIN or ProtocolConsts.Folder.PREVIEW_FLAG_TRUNCATED
    if (flags and allowed.inv() != 0) {
        throw ProtocolException("FOLDER_PREVIEW flags 保留位非 0: 0x${flags.toString(16)}")
    }
    val data = p.copyOfRange(8, p.size)
    if (data.size !in 1..ProtocolConsts.Folder.PREVIEW_CHUNK_DATA_BYTES) {
        throw ProtocolException(
            "FOLDER_PREVIEW 数据块 ${data.size} 字节越界（1..${ProtocolConsts.Folder.PREVIEW_CHUNK_DATA_BYTES}）"
        )
    }
    if (data.size > total) throw ProtocolException("FOLDER_PREVIEW 数据块 ${data.size} > total $total")
    return FtMessage.FolderPreview(
        reqId = readU16(p, 0),
        kind = kind,
        total = total,
        fin = flags and ProtocolConsts.Folder.PREVIEW_FLAG_FIN != 0,
        truncated = flags and ProtocolConsts.Folder.PREVIEW_FLAG_TRUNCATED != 0,
        data = data,
    )
}
internal fun encodeRelPath(path: String, what: String): ByteArray {
    val bytes = path.toByteArray(Charsets.UTF_8)
    check(bytes.size <= ProtocolConsts.Folder.MAX_REL_PATH_BYTES) {
        "$what 相对路径 ${bytes.size} 字节超上限 ${ProtocolConsts.Folder.MAX_REL_PATH_BYTES}"
    }
    return bytes
}
