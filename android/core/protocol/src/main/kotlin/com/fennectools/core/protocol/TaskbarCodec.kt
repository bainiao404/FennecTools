package com.fennectools.core.protocol

import java.nio.ByteBuffer
import java.nio.ByteOrder

// TASKBAR_* 任务栏镜像消息族。

internal fun encodeTaskbarSync(m: FtMessage.TaskbarSync): ByteArray {
    check(m.items.size <= ProtocolConsts.Taskbar.MAX_ITEMS) {
        "TASKBAR_SYNC 条目数 ${m.items.size} 越界（≤${ProtocolConsts.Taskbar.MAX_ITEMS}）"
    }
    val out = java.io.ByteArrayOutputStream()
    out.write(m.items.size)
    for (item in m.items) {
        val title = item.title.toByteArray(Charsets.UTF_8)
        check(title.size <= ProtocolConsts.Taskbar.TITLE_MAX_BYTES) {
            "TASKBAR_SYNC 标题 ${title.size} 字节超上限 ${ProtocolConsts.Taskbar.TITLE_MAX_BYTES}"
        }
        check(ProtocolConsts.Taskbar.isValidState(item.state)) {
            "TASKBAR_SYNC state ${item.state} 越界（0..3）"
        }
        out.write(long8(item.id), 0, 8)
        out.write(item.state)
        out.write(hexTo16(item.iconId, "TASKBAR_SYNC iconId"), 0, ProtocolConsts.Taskbar.ICON_ID_BYTES)
        out.write(title.size)
        out.write(title, 0, title.size)
    }
    return out.toByteArray()
}
internal fun decodeTaskbarSync(p: ByteArray): FtMessage {
    requireMin(p, 1)
    val count = p[0].toInt() and 0xFF
    if (count > ProtocolConsts.Taskbar.MAX_ITEMS) {
        throw ProtocolException("TASKBAR_SYNC 条目数 $count 越界（≤${ProtocolConsts.Taskbar.MAX_ITEMS}）")
    }
    val items = ArrayList<FtMessage.TaskbarApp>(count)
    var i = 1
    for (n in 0 until count) {
        val fixed = 8 + 1 + ProtocolConsts.Taskbar.ICON_ID_BYTES + 1
        if (p.size - i < fixed) throw ProtocolException("TASKBAR_SYNC 条目 $n 截断")
        val id = ByteBuffer.wrap(p, i, 8).order(ByteOrder.LITTLE_ENDIAN).long
        i += 8
        val state = p[i].toInt() and 0xFF
        i += 1
        if (!ProtocolConsts.Taskbar.isValidState(state)) {
            throw ProtocolException("TASKBAR_SYNC state $state 越界（0..3）")
        }
        val iconId = bytesToHex(p.copyOfRange(i, i + ProtocolConsts.Taskbar.ICON_ID_BYTES))
        i += ProtocolConsts.Taskbar.ICON_ID_BYTES
        val titleLen = p[i].toInt() and 0xFF
        i += 1
        if (p.size - i < titleLen) throw ProtocolException("TASKBAR_SYNC 条目 $n 标题截断")
        val title = String(p, i, titleLen, Charsets.UTF_8)
        i += titleLen
        items.add(FtMessage.TaskbarApp(id, state, iconId, title))
    }
    if (i != p.size) throw ProtocolException("TASKBAR_SYNC 载荷尾部多余 ${p.size - i} 字节")
    return FtMessage.TaskbarSync(items)
}
