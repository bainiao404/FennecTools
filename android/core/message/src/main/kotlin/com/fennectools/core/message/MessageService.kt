package com.fennectools.core.message

import com.fennectools.core.protocol.ProtocolConsts
import com.fennectools.core.protocol.FtMessage
import java.io.ByteArrayOutputStream
import java.nio.ByteBuffer
import java.nio.charset.CodingErrorAction
import java.nio.charset.StandardCharsets
import kotlin.math.min

/** MSG_TEXT 处理结果（分片未完成/重复/拒绝/完成）。 */
sealed interface TextIngest {
    data class Complete(val id: Long, val text: String) : TextIngest
    data object Incomplete : TextIngest
    data object Duplicate : TextIngest
    data class Rejected(val reason: String) : TextIngest
}

class MessageException(message: String) : IllegalArgumentException(message)

/**
 * 文本消息编排（协议 v2.0 MSG_TEXT / MSG_DELIVERED），对齐 PC MessageService。
 *
 * 线程模型：单线程调度器调用（Android 为 SessionController 的 BT 读线程 / ChatController
 * 串行入口）；方法加锁以防 UI 侧误调。入站分片按 peer 组装，FIN 后严格校验 UTF-8 并入库；
 * 出站文本先入库再返回帧，发送失败只把 delivery 置 FAILED。
 */
class MessageService(
    private val repository: MessageRepository,
    private val now: () -> Long = System::currentTimeMillis,
) {
    companion object {
        private const val MAX_RECENT_IDS = 1024
        private const val PARTIAL_TIMEOUT_MS = 30_000L
    }

    private data class Partial(
        val id: Long,
        val sentAtMs: Long,
        val total: Int,
        val data: ByteArrayOutputStream,
        var lastUpdateMs: Long,
    )

    data class OutgoingText(
        val id: Long,
        val sentAtMs: Long,
        val frames: List<FtMessage.MsgText>,
    )

    private val partials = HashMap<String, Partial>()
    private val recentIds = HashMap<String, LinkedHashSet<Long>>()

    @Synchronized
    fun acceptTextFrame(
        peerKey: String,
        peerName: String,
        frame: FtMessage.MsgText,
        nowMs: Long = now(),
    ): TextIngest {
        if (peerKey.isBlank()) return TextIngest.Rejected("会话缺少对端标识")
        repository.ensureConversation(peerKey, peerName.ifBlank { peerKey })

        if (frame.id <= 0) return TextIngest.Rejected("MSG_TEXT id 越界")
        if (frame.sentAtMs < 0) return TextIngest.Rejected("MSG_TEXT sentAt 越界")
        if (frame.total !in 1..ProtocolConsts.Message.MAX_TEXT_BYTES) {
            return TextIngest.Rejected("MSG_TEXT total 越界")
        }
        if (frame.data.size > ProtocolConsts.Message.MAX_TEXT_CHUNK_BYTES ||
            frame.data.size > frame.total
        ) {
            return TextIngest.Rejected("MSG_TEXT 数据块越界")
        }

        // 重放/重复 id 静默丢弃（已入库行为准）。
        if (isRecentlySeen(peerKey, frame.id) || repository.hasMessage(peerKey, frame.id)) {
            return TextIngest.Duplicate
        }

        var partial = partials[peerKey]
        if (partial != null && partial.id != frame.id) {
            partials.remove(peerKey) // 协议要求同 peer 分片连续
            partial = null
        }
        if (partial != null && nowMs - partial.lastUpdateMs > PARTIAL_TIMEOUT_MS) {
            partials.remove(peerKey)
            partial = null
        }
        if (partial == null) {
            partial = Partial(frame.id, frame.sentAtMs, frame.total, ByteArrayOutputStream(), nowMs)
            partials[peerKey] = partial
        } else {
            if (partial.sentAtMs != frame.sentAtMs || partial.total != frame.total) {
                partials.remove(peerKey)
                return TextIngest.Rejected("MSG_TEXT 分片元数据不一致")
            }
        }

        partial.lastUpdateMs = nowMs
        partial.data.write(frame.data)
        if (partial.data.size() > partial.total) {
            partials.remove(peerKey)
            return TextIngest.Rejected("MSG_TEXT 数据超过 total")
        }
        if (!frame.fin) return TextIngest.Incomplete
        if (partial.data.size() != partial.total) {
            partials.remove(peerKey)
            return TextIngest.Rejected("MSG_TEXT FIN 时字节数不足")
        }

        val bytes = partial.data.toByteArray()
        partials.remove(peerKey)

        val text = try {
            StandardCharsets.UTF_8.newDecoder()
                .onMalformedInput(CodingErrorAction.REPORT)
                .onUnmappableCharacter(CodingErrorAction.REPORT)
                .decode(ByteBuffer.wrap(bytes))
                .toString()
        } catch (e: Exception) {
            return TextIngest.Rejected("MSG_TEXT 内容不是合法 UTF-8")
        }
        if (text.contains('\u0000')) return TextIngest.Rejected("MSG_TEXT 内容含 NUL")

        val message = ChatMessage(
            id = frame.id,
            peerKey = peerKey,
            direction = MessageDirection.IN,
            kind = MessageKind.TEXT,
            sentAtMs = frame.sentAtMs,
            text = text,
            delivery = DeliveryState.DELIVERED,
            transfer = TransferState.NONE,
            seen = false,
        )
        if (repository.appendMessage(message) == 0L) return TextIngest.Duplicate
        rememberId(peerKey, frame.id)
        return TextIngest.Complete(frame.id, text)
    }

    /** 送达回执：仅更新本端发出的消息；未知/入站 id 忽略。 */
    @Synchronized
    fun onDelivered(peerKey: String, ids: List<Long>) {
        for (id in ids) {
            if (id <= 0) continue
            val message = repository.message(peerKey, id) ?: continue
            if (message.direction == MessageDirection.OUT) {
                repository.updateDelivery(peerKey, id, DeliveryState.DELIVERED)
            }
        }
    }

    /** 入库并生成发送帧；文本为空/超过 16 KiB 时抛 MessageException。 */
    @Synchronized
    @Throws(MessageException::class)
    fun createText(peerKey: String, peerName: String, text: String): OutgoingText {
        if (peerKey.isBlank()) throw MessageException("会话缺少对端标识")
        if (text.isEmpty()) throw MessageException("消息不能为空")
        val bytes = text.toByteArray(StandardCharsets.UTF_8)
        if (bytes.isEmpty() || bytes.size > ProtocolConsts.Message.MAX_TEXT_BYTES) {
            throw MessageException("消息超过 16 KiB 上限")
        }
        repository.ensureConversation(peerKey, peerName.ifBlank { peerKey })

        val sentAt = now()
        var id = 0L
        for (attempt in 0 until 4) {
            val candidate = allocateId()
            val message = ChatMessage(
                id = candidate,
                peerKey = peerKey,
                direction = MessageDirection.OUT,
                kind = MessageKind.TEXT,
                sentAtMs = sentAt,
                text = text,
                delivery = DeliveryState.SENT,
                transfer = TransferState.NONE,
                seen = true,
            )
            if (repository.appendMessage(message) != 0L) {
                id = candidate
                break
            }
        }
        if (id == 0L) throw MessageException("无法分配消息 id")
        rememberId(peerKey, id)

        val chunks = splitBytes(bytes, ProtocolConsts.Message.MAX_TEXT_CHUNK_BYTES)
        val frames = chunks.mapIndexed { index, chunk ->
            FtMessage.MsgText(
                id = id,
                sentAtMs = sentAt,
                total = bytes.size,
                fin = index == chunks.lastIndex,
                data = chunk,
            )
        }
        return OutgoingText(id, sentAt, frames)
    }

    /** 发送失败时把消息置 FAILED（成功保持 SENT，等 MSG_DELIVERED）。 */
    @Synchronized
    fun markSent(peerKey: String, id: Long, ok: Boolean) {
        if (ok) return
        val message = repository.message(peerKey, id) ?: return
        if (message.direction != MessageDirection.OUT) return
        repository.updateDelivery(peerKey, id, DeliveryState.FAILED)
    }

    /** (unix_ms << 16) | counter；单调且非 0。文件消息也用它分配 id。 */
    @Synchronized
    fun allocateId(): Long {
        var ms = now()
        if (ms <= 0) ms = 1
        ++counter
        var id = (ms shl 16) or (counter and 0xFFFF).toLong()
        if (id <= lastId) id = lastId + 1
        if (id == 0L) id = 1
        lastId = id
        return id
    }

    @Synchronized
    fun resetPeer(peerKey: String) {
        partials.remove(peerKey)
        recentIds.remove(peerKey)
    }

    @Synchronized
    fun resetAll() {
        partials.clear()
        recentIds.clear()
    }

    private fun isRecentlySeen(peerKey: String, id: Long): Boolean =
        recentIds[peerKey]?.contains(id) == true

    private fun rememberId(peerKey: String, id: Long) {
        val set = recentIds.getOrPut(peerKey) { LinkedHashSet() }
        if (!set.add(id)) return
        while (set.size > MAX_RECENT_IDS) {
            val first = set.iterator()
            first.next()
            first.remove()
        }
    }

    private var counter = 0
    private var lastId = 0L

    /** 按 UTF-8 码点边界切分；输入来自 String，切点前不会落到续字节。 */
    private fun splitBytes(bytes: ByteArray, maxBytes: Int): List<ByteArray> {
        if (bytes.isEmpty()) return emptyList()
        val out = ArrayList<ByteArray>(bytes.size / maxBytes + 1)
        var start = 0
        while (start < bytes.size) {
            var end = min(start + maxBytes, bytes.size)
            if (end < bytes.size) {
                while (end > start && (bytes[end].toInt() and 0xC0) == 0x80) --end
                if (end == start) end = min(start + maxBytes, bytes.size)
            }
            out.add(bytes.copyOfRange(start, end))
            start = end
        }
        return out
    }
}