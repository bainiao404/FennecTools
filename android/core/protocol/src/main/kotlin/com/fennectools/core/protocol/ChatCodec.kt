package com.fennectools.core.protocol

import java.nio.ByteBuffer
import java.nio.ByteOrder

// MSG_* 消息中心消息族。

internal fun encodeMsgText(m: FtMessage.MsgText): ByteArray {
    check(m.id > 0) { "MSG_TEXT id 必须为正" }
    check(m.total in 1..ProtocolConsts.Message.MAX_TEXT_BYTES) {
        "MSG_TEXT total ${m.total} 越界（1..${ProtocolConsts.Message.MAX_TEXT_BYTES}）"
    }
    check(m.data.size <= ProtocolConsts.Message.MAX_TEXT_CHUNK_BYTES) {
        "MSG_TEXT 数据块 ${m.data.size} 字节超上限 ${ProtocolConsts.Message.MAX_TEXT_CHUNK_BYTES}"
    }
    check(m.data.size <= m.total) { "MSG_TEXT 数据块 ${m.data.size} 超过 total ${m.total}" }
    return ByteBuffer.allocate(21 + m.data.size).order(ByteOrder.LITTLE_ENDIAN)
        .putLong(m.id)
        .putLong(m.sentAtMs)
        .putInt(m.total)
        .put(if (m.fin) ProtocolConsts.Message.FLAG_FIN.toByte() else 0)
        .put(m.data)
        .array()
}
internal fun decodeMsgText(p: ByteArray): FtMessage {
    requireMin(p, 21)
    val bb = ByteBuffer.wrap(p).order(ByteOrder.LITTLE_ENDIAN)
    val id = bb.long
    if (id <= 0) throw ProtocolException("MSG_TEXT id 必须为正")
    val sentAt = bb.long
    val total = bb.int
    if (total !in 1..ProtocolConsts.Message.MAX_TEXT_BYTES) {
        throw ProtocolException("MSG_TEXT total $total 越界（1..16384）")
    }
    val flags = bb.get().toInt() and 0xFF
    val data = p.copyOfRange(21, p.size)
    if (data.size > ProtocolConsts.Message.MAX_TEXT_CHUNK_BYTES || data.size > total) {
        throw ProtocolException("MSG_TEXT 数据块 ${data.size} 非法（total=$total）")
    }
    return FtMessage.MsgText(
        id = id,
        sentAtMs = sentAt,
        total = total,
        fin = flags and ProtocolConsts.Message.FLAG_FIN != 0,
        data = data,
    )
}
/** MSG_DELIVERED 编码：[count][id:u64 × count]；count 1..32，id 非 0。 */
internal fun encodeMsgDelivered(m: FtMessage.MsgDelivered): ByteArray {
    check(m.ids.size in 1..ProtocolConsts.Message.MAX_DELIVERED_PER_FRAME) {
        "MSG_DELIVERED 数量 ${m.ids.size} 越界（1..32）"
    }
    val p = ByteBuffer.allocate(1 + m.ids.size * 8).order(ByteOrder.LITTLE_ENDIAN)
        .put(m.ids.size.toByte())
    for (id in m.ids) {
        check(id > 0) { "MSG_DELIVERED id 必须为正" }
        p.putLong(id)
    }
    return p.array()
}
internal fun decodeMsgDelivered(p: ByteArray): FtMessage {
    requireMin(p, 1)
    val count = p[0].toInt() and 0xFF
    if (count !in 1..ProtocolConsts.Message.MAX_DELIVERED_PER_FRAME) {
        throw ProtocolException("MSG_DELIVERED 数量 $count 越界（1..32）")
    }
    requireLen(p, 1 + count * 8)
    val bb = ByteBuffer.wrap(p, 1, count * 8).order(ByteOrder.LITTLE_ENDIAN)
    val ids = ArrayList<Long>(count)
    repeat(count) {
        val id = bb.long
        if (id <= 0) throw ProtocolException("MSG_DELIVERED id 必须为正")
        ids.add(id)
    }
    return FtMessage.MsgDelivered(ids)
}
internal fun encodeMsgFileOffer(m: FtMessage.MsgFileOffer): ByteArray {
    val name = m.name.toByteArray(Charsets.UTF_8)
    val caption = m.caption.toByteArray(Charsets.UTF_8)
    check(name.size in 1..ProtocolConsts.Attachment.MAX_NAME_BYTES) {
        "MSG_FILE_OFFER 文件名 ${name.size} 字节越界（1..255）"
    }
    check(caption.size <= ProtocolConsts.Attachment.MAX_CAPTION_BYTES) {
        "MSG_FILE_OFFER 说明 ${caption.size} 字节超上限 255"
    }
    check(m.purpose == ProtocolConsts.Attachment.PURPOSE_CHAT ||
        m.purpose == ProtocolConsts.Attachment.PURPOSE_FOLDER_DOWNLOAD) {
        "MSG_FILE_OFFER purpose ${m.purpose} 未收录（0/1）"
    }
    check(m.sha256.size == ProtocolConsts.Attachment.SHA256_BYTES) {
        "MSG_FILE_OFFER sha256 必须 32 字节"
    }
    check(m.size >= 0) { "MSG_FILE_OFFER size 不能为负" }
    return ByteBuffer.allocate(63 + name.size + caption.size)
        .order(ByteOrder.LITTLE_ENDIAN)
        .putLong(m.messageId)
        .putInt(m.tid)
        .putLong(m.sentAtMs)
        .put(m.purpose.toByte())
        .put(name.size.toByte())
        .put(name)
        .putLong(m.size)
        .put(m.sha256)
        .put(caption.size.toByte())
        .put(caption)
        .array()
}
internal fun decodeMsgFileOffer(p: ByteArray): FtMessage {
    // 固定头 22B + 至少 1B name + size 8 + sha 32 + captionLen 1
    requireMin(p, 63)
    val bb = ByteBuffer.wrap(p).order(ByteOrder.LITTLE_ENDIAN)
    val messageId = bb.long
    val tid = bb.int
    val sentAt = bb.long
    val purpose = bb.get().toInt() and 0xFF
    if (purpose != ProtocolConsts.Attachment.PURPOSE_CHAT &&
        purpose != ProtocolConsts.Attachment.PURPOSE_FOLDER_DOWNLOAD
    ) {
        throw ProtocolException("MSG_FILE_OFFER purpose $purpose 越界（0/1）")
    }
    val nameLen = bb.get().toInt() and 0xFF
    if (nameLen == 0) throw ProtocolException("MSG_FILE_OFFER nameLen 为 0")
    requireMin(p, 63 + nameLen)
    val name = String(p, 22, nameLen, Charsets.UTF_8)
    val size = ByteBuffer.wrap(p, 22 + nameLen, 8).order(ByteOrder.LITTLE_ENDIAN).long
    if (size < 0) throw ProtocolException("MSG_FILE_OFFER size 超出 int64")
    val shaOffset = 22 + nameLen + 8
    val sha = p.copyOfRange(shaOffset, shaOffset + ProtocolConsts.Attachment.SHA256_BYTES)
    val captionOffset = shaOffset + ProtocolConsts.Attachment.SHA256_BYTES
    val captionLen = p[captionOffset].toInt() and 0xFF
    requireLen(p, captionOffset + 1 + captionLen)
    val caption = String(p, captionOffset + 1, captionLen, Charsets.UTF_8)
    return FtMessage.MsgFileOffer(
        messageId = messageId,
        tid = tid,
        sentAtMs = sentAt,
        purpose = purpose,
        name = name,
        size = size,
        sha256 = sha,
        caption = caption,
    )
}
internal fun encodeMsgFileAccept(m: FtMessage.MsgFileAccept): ByteArray {
    check(m.result in 0..ProtocolConsts.Attachment.AcceptResult.BUSY) {
        "MSG_FILE_ACCEPT result ${m.result} 越界（0..2）"
    }
    return ByteBuffer.allocate(5).order(ByteOrder.LITTLE_ENDIAN)
        .putInt(m.tid)
        .put(m.result.toByte())
        .array()
}
/** MSG_FILE_DATA 编码：[tid:u32][data ≤4092B]；空数据块无意义。 */
internal fun encodeMsgFileData(m: FtMessage.MsgFileData): ByteArray {
    check(m.data.size in 1..ProtocolConsts.Attachment.MAX_CHUNK_DATA_BYTES) {
        "MSG_FILE_DATA 数据块 ${m.data.size} 字节越界（1..4092）"
    }
    val payload = ByteArray(4 + m.data.size)
    ByteBuffer.wrap(payload).order(ByteOrder.LITTLE_ENDIAN).putInt(m.tid)
    m.data.copyInto(payload, 4)
    return payload
}
internal fun encodeMsgFileCancel(m: FtMessage.MsgFileCancel): ByteArray {
    check(m.reason in 0..ProtocolConsts.Attachment.CancelReason.TIMEOUT) {
        "MSG_FILE_CANCEL reason ${m.reason} 越界（0..3）"
    }
    return ByteBuffer.allocate(5).order(ByteOrder.LITTLE_ENDIAN)
        .putInt(m.tid)
        .put(m.reason.toByte())
        .array()
}
internal fun encodeMsgFileResult(m: FtMessage.MsgFileResult): ByteArray {
    check(m.result in 0..ProtocolConsts.Attachment.ResultCode.SIZE_MISMATCH) {
        "MSG_FILE_RESULT result ${m.result} 越界（0..4）"
    }
    return ByteBuffer.allocate(5).order(ByteOrder.LITTLE_ENDIAN)
        .putInt(m.tid)
        .put(m.result.toByte())
        .array()
}
