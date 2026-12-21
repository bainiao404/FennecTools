package com.fennectools.app

import android.content.Context
import android.os.Handler
import android.os.Looper
import androidx.room.Room
import androidx.test.core.app.ApplicationProvider
import androidx.test.ext.junit.runners.AndroidJUnit4
import com.fennectools.core.message.DeliveryState
import com.fennectools.core.message.MessageDirection
import com.fennectools.core.message.MessageKind
import com.fennectools.core.message.TransferState
import com.fennectools.core.attachments.AttachmentState
import com.fennectools.feature.messages.ChatController
import com.fennectools.core.protocol.ProtocolConsts
import com.fennectools.core.protocol.FtMessage
import com.fennectools.core.storage.ChatDatabase
import java.security.MessageDigest
import java.util.Collections
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class ChatControllerTest {
    private lateinit var database: ChatDatabase
    private lateinit var chat: ChatController
    private val sent = Collections.synchronizedList(mutableListOf<FtMessage>())

    @Before
    fun setUp() {
        val context: Context = ApplicationProvider.getApplicationContext()
        database = Room.inMemoryDatabaseBuilder(context, ChatDatabase::class.java)
            .allowMainThreadQueries()
            .build()
        chat = ChatController(
            context,
            send = { message -> sent.add(message); true },
            log = {},
            mainHandler = Handler(Looper.getMainLooper()),
            database = database,
        )
        chat.setPeer("bt:AA", "Pad")
        sent.clear()
    }

    @After
    fun tearDown() {
        database.close()
    }

    private fun textFrame(id: Long, text: String, fin: Boolean = true): FtMessage.MsgText {
        val data = text.toByteArray()
        return FtMessage.MsgText(
            id = id,
            sentAtMs = 1_700_000_000_000,
            total = data.size,
            fin = fin,
            data = data,
        )
    }

    @Test
    fun 收到文本入库并回送达回执() {
        chat.handleFrame(textFrame(7, "你好"))
        val stored = chat.store.message("bt:AA", 7)
        assertNotNull(stored)
        assertEquals(MessageDirection.IN, stored!!.direction)
        assertEquals(MessageKind.TEXT, stored.kind)
        assertEquals("你好", stored.text)
        assertEquals(DeliveryState.DELIVERED, stored.delivery)
        assertEquals(1, chat.store.conversation("bt:AA")?.unreadCount)

        val ack = sent.filterIsInstance<FtMessage.MsgDelivered>().single()
        assertEquals(listOf(7L), ack.ids)
    }

    @Test
    fun 重复文本不再回执() {
        chat.handleFrame(textFrame(7, "hi"))
        chat.handleFrame(textFrame(7, "hi"))
        assertEquals(1, sent.filterIsInstance<FtMessage.MsgDelivered>().size)
        assertEquals(1, chat.store.messages("bt:AA", 0, 10).size)
    }

    @Test
    fun 发送文本落库并发出协议帧() {
        val id = chat.sendText("bt:AA", "hello")
        assertNotNull(id)
        val frames = sent.filterIsInstance<FtMessage.MsgText>()
        assertEquals(1, frames.size)
        assertEquals(id, frames[0].id)
        assertEquals("hello", String(frames[0].data, Charsets.UTF_8))
        assertTrue(frames[0].fin)

        val stored = chat.store.message("bt:AA", id!!)
        assertNotNull(stored)
        assertEquals(MessageDirection.OUT, stored!!.direction)
        assertEquals(DeliveryState.SENT, stored.delivery)
    }

    @Test
    fun 发送长文本按码点分片() {
        val text = "你".repeat(5000)
        assertNotNull(chat.sendText("bt:AA", text))
        val frames = sent.filterIsInstance<FtMessage.MsgText>()
        assertTrue(frames.size > 1)
        var joined = ByteArray(0)
        frames.forEachIndexed { index, frame ->
            assertEquals(index == frames.lastIndex, frame.fin)
            joined += frame.data
        }
        assertEquals(text, String(joined, Charsets.UTF_8))
    }

    @Test
    fun 入站文本触发通知回调() {
        val latch = CountDownLatch(1)
        var notifiedPeer: String? = null
        chat.onMessageReceived = { peer, _, _ ->
            notifiedPeer = peer
            latch.countDown()
        }
        chat.handleFrame(textFrame(21, "notify me"))
        assertTrue(latch.await(5, TimeUnit.SECONDS))
        assertEquals("bt:AA", notifiedPeer)
        chat.onMessageReceived = null
    }

    @Test
    fun 会话列表与已读() {
        chat.handleFrame(textFrame(1, "one"))
        chat.handleFrame(textFrame(2, "two"))
        val conversation = chat.conversations().single()
        assertEquals("Pad", conversation.peerName)
        assertEquals(2, conversation.unreadCount)

        chat.markSeen("bt:AA")
        assertEquals(0, chat.conversations().single().unreadCount)
        assertTrue(chat.messages("bt:AA").all { it.seen })
    }

    @Test
    fun 接收聊天附件落库并在完成后回执() {
        val payload = "chat attachment payload".toByteArray()
        val sha = MessageDigest.getInstance("SHA-256").digest(payload)
        val receiving = CountDownLatch(1)
        val completed = CountDownLatch(1)
        chat.attachments.addListener { event ->
            if (event.messageId == 9L) {
                when (event.state) {
                    AttachmentState.RECEIVING -> receiving.countDown()
                    AttachmentState.COMPLETED -> completed.countDown()
                    else -> Unit
                }
            }
        }
        chat.attachments.handleFrame(
            FtMessage.MsgFileOffer(
                messageId = 9,
                tid = 3,
                sentAtMs = 1_700_000_000_000,
                purpose = ProtocolConsts.Attachment.PURPOSE_CHAT,
                name = "st_chat_test.txt",
                size = payload.size.toLong(),
                sha256 = sha,
                caption = "说明",
            ),
        )
        // offerPolicy 同步落库；ACCEPT/建接收文件在 io 线程。
        val pending = chat.store.message("bt:AA", 9)
        assertNotNull(pending)
        assertEquals(MessageKind.FILE, pending!!.kind)
        assertEquals(TransferState.RECEIVING, pending.transfer)

        assertTrue(receiving.await(5, TimeUnit.SECONDS))
        chat.attachments.handleFrame(FtMessage.MsgFileData(3, payload))
        assertTrue(completed.await(5, TimeUnit.SECONDS))

        var delivered = false
        for (i in 0 until 100) {
            if (sent.filterIsInstance<FtMessage.MsgDelivered>().any { it.ids == listOf(9L) }) {
                delivered = true
                break
            }
            Thread.sleep(10)
        }
        assertTrue(delivered)

        val stored = chat.store.message("bt:AA", 9)
        assertEquals(TransferState.COMPLETED, stored?.transfer)
        assertEquals(DeliveryState.DELIVERED, stored?.delivery)
        assertTrue(stored?.attachment?.localPath?.isNotBlank() == true)
        assertEquals("说明", stored?.attachment?.caption)

        val uri = android.net.Uri.parse(stored?.attachment?.localPath.orEmpty())
        if (uri.scheme == "content") {
            ApplicationProvider.getApplicationContext<Context>().contentResolver
                .delete(uri, null, null)
        }
    }
}