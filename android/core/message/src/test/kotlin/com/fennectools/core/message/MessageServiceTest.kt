package com.fennectools.core.message

import com.fennectools.core.protocol.FrameCodec
import com.fennectools.core.protocol.ProtocolConsts
import com.fennectools.core.protocol.FtMessage
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith
import kotlin.test.assertIs
import kotlin.test.assertNull
import kotlin.test.assertTrue

class MessageServiceTest {
    private companion object {
        const val NOW = 1_700_000_000_000L
    }

    private fun service(repo: MemoryMessageRepository) =
        MessageService(repo, now = { NOW })

    private fun frame(id: Long, data: ByteArray, total: Int, fin: Boolean) =
        FtMessage.MsgText(id = id, sentAtMs = NOW, total = total, fin = fin, data = data)

    @Test
    fun 单帧FIN文本入库为未读() {
        val repo = MemoryMessageRepository()
        val service = service(repo)
        val data = "你好".toByteArray()
        val result = service.acceptTextFrame("bt:AA", "Pad", frame(7, data, data.size, true))
        val complete = assertIs<TextIngest.Complete>(result)
        assertEquals(7, complete.id)
        assertEquals("你好", complete.text)

        val stored = repo.message("bt:AA", 7)
        assertEquals(MessageDirection.IN, stored?.direction)
        assertEquals(MessageKind.TEXT, stored?.kind)
        assertEquals(DeliveryState.DELIVERED, stored?.delivery)
        assertEquals(TransferState.NONE, stored?.transfer)
        assertEquals(false, stored?.seen)
        assertEquals(1, repo.conversation("bt:AA")?.unreadCount)
        assertEquals("Pad", repo.conversation("bt:AA")?.peerName)
    }

    @Test
    fun 重复id静默丢弃() {
        val repo = MemoryMessageRepository()
        val service = service(repo)
        val data = "hi".toByteArray()
        assertIs<TextIngest.Complete>(
            service.acceptTextFrame("p", "P", frame(9, data, data.size, true)),
        )
        assertIs<TextIngest.Duplicate>(
            service.acceptTextFrame("p", "P", frame(9, data, data.size, true)),
        )
        assertEquals(1, repo.messages("p", 0, 10).size)
        assertEquals(1, repo.conversation("p")?.unreadCount)
    }

    @Test
    fun 分片FIN后才入库() {
        val repo = MemoryMessageRepository()
        val service = service(repo)
        val you = "你".toByteArray()
        val hao = "好".toByteArray()
        val total = you.size + hao.size
        assertIs<TextIngest.Incomplete>(
            service.acceptTextFrame("p", "P", frame(1, you, total, false)),
        )
        assertTrue(repo.messages("p", 0, 10).isEmpty())
        val complete = assertIs<TextIngest.Complete>(
            service.acceptTextFrame("p", "P", frame(1, hao, total, true)),
        )
        assertEquals("你好", complete.text)
    }

    @Test
    fun 交错新id替换旧分片() {
        val repo = MemoryMessageRepository()
        val service = service(repo)
        assertIs<TextIngest.Incomplete>(
            service.acceptTextFrame("p", "P", frame(1, "abc".toByteArray(), 6, false)),
        )
        val data = "xyz".toByteArray()
        val complete = assertIs<TextIngest.Complete>(
            service.acceptTextFrame("p", "P", frame(2, data, data.size, true)),
        )
        assertEquals(2, complete.id)
        assertEquals(1, repo.messages("p", 0, 10).size)
    }

    @Test
    fun 非法UTF8短FIN与元数据不一致被拒() {
        val repo = MemoryMessageRepository()
        val service = service(repo)
        val invalid = byteArrayOf(0xC3.toByte(), 0x28)
        assertIs<TextIngest.Rejected>(
            service.acceptTextFrame("p", "P", frame(1, invalid, invalid.size, true)),
        )

        val two = "ab".toByteArray()
        assertIs<TextIngest.Rejected>(
            service.acceptTextFrame("p", "P", frame(2, two, 4, true)),
        )
        assertIs<TextIngest.Incomplete>(
            service.acceptTextFrame("p", "P", frame(3, two, 4, false)),
        )
        assertIs<TextIngest.Rejected>(
            service.acceptTextFrame("p", "P", frame(3, two, 5, true)),
        )
        assertTrue(repo.messages("p", 0, 10).isEmpty())
    }

    @Test
    fun 出站文本按码点分片并跟踪送达() {
        val repo = MemoryMessageRepository()
        val service = service(repo)
        val text = "你".repeat(5000) // 15000 字节
        val outgoing = service.createText("p", "P", text)
        assertTrue(outgoing.frames.size > 1)
        assertEquals(text.toByteArray().size, outgoing.frames.first().total)
        var total = 0
        outgoing.frames.forEachIndexed { index, frame ->
            assertEquals(outgoing.id, frame.id)
            assertTrue(frame.data.size <= ProtocolConsts.Message.MAX_TEXT_CHUNK_BYTES)
            assertEquals(index == outgoing.frames.lastIndex, frame.fin)
            total += frame.data.size
        }
        assertEquals(text.toByteArray().size, total)

        val stored = repo.message("p", outgoing.id)
        assertEquals(MessageDirection.OUT, stored?.direction)
        assertEquals(DeliveryState.SENT, stored?.delivery)

        service.onDelivered("p", listOf(outgoing.id))
        assertEquals(DeliveryState.DELIVERED, repo.message("p", outgoing.id)?.delivery)

        service.markSent("p", outgoing.id, false)
        assertEquals(DeliveryState.FAILED, repo.message("p", outgoing.id)?.delivery)
    }

    @Test
    fun 送达回执忽略入站与未知id() {
        val repo = MemoryMessageRepository()
        val service = service(repo)
        val data = "hi".toByteArray()
        assertIs<TextIngest.Complete>(
            service.acceptTextFrame("p", "P", frame(11, data, data.size, true)),
        )
        service.onDelivered("p", listOf(11, 12, 0))
        assertEquals(DeliveryState.DELIVERED, repo.message("p", 11)?.delivery)
        assertNull(repo.message("p", 12))
    }

    @Test
    fun 空文本与超限文本被拒() {
        val repo = MemoryMessageRepository()
        val service = service(repo)
        assertFailsWith<MessageException> { service.createText("p", "P", "") }
        assertFailsWith<MessageException> {
            service.createText("p", "P", "你".repeat(6000))
        }
    }

    @Test
    fun id单调且非零() {
        val repo = MemoryMessageRepository()
        val service = service(repo)
        val first = service.allocateId()
        val second = service.allocateId()
        assertTrue(first != 0L)
        assertTrue(second > first)
        assertTrue((first and 0xFFFF) != 0L)
    }

    @Test
    fun 编解码回环送达分片文本并回执() {
        val senderRepo = MemoryMessageRepository()
        val receiverRepo = MemoryMessageRepository()
        val sender = service(senderRepo)
        val receiver = service(receiverRepo)
        val text = "你".repeat(5000)
        val outgoing = sender.createText("bt:BB", "Phone", text)

        var delivered: TextIngest.Complete? = null
        var seq = 0
        for (frame in outgoing.frames) {
            val encoded = FrameCodec.encode(frame, ++seq)
            val decoded = FrameCodec.decode(encoded).message
            val result = receiver.acceptTextFrame("bt:BB", "Phone", decoded as FtMessage.MsgText)
            if (result is TextIngest.Complete) delivered = result
        }
        assertEquals(outgoing.id, delivered?.id)
        assertEquals(text, delivered?.text)
        assertEquals(1, receiverRepo.messages("bt:BB", 0, 10).size)

        val ack = FrameCodec.encode(FtMessage.MsgDelivered(listOf(outgoing.id)), ++seq)
        val ackMessage = FrameCodec.decode(ack).message as FtMessage.MsgDelivered
        sender.onDelivered("bt:BB", ackMessage.ids)
        assertEquals(DeliveryState.DELIVERED, senderRepo.message("bt:BB", outgoing.id)?.delivery)
    }
}