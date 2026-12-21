package com.fennectools.core.storage

import android.content.Context
import androidx.room.Room
import androidx.test.core.app.ApplicationProvider
import androidx.test.ext.junit.runners.AndroidJUnit4
import com.fennectools.core.message.AttachmentMeta
import com.fennectools.core.message.ChatMessage
import com.fennectools.core.message.DeliveryState
import com.fennectools.core.message.MessageDirection
import com.fennectools.core.message.MessageKind
import com.fennectools.core.message.TransferState
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class RoomMessageRepositoryTest {
    private lateinit var database: ChatDatabase
    private lateinit var repository: RoomMessageRepository

    @Before
    fun setUp() {
        val context: Context = ApplicationProvider.getApplicationContext()
        database = Room.inMemoryDatabaseBuilder(context, ChatDatabase::class.java)
            .allowMainThreadQueries()
            .build()
        repository = RoomMessageRepository(database)
    }

    @After
    fun tearDown() {
        database.close()
    }

    private fun text(
        id: Long,
        peer: String,
        direction: MessageDirection,
        text: String,
        sentAt: Long = 1_700_000_000_000,
        seen: Boolean = false,
    ) = ChatMessage(
        id = id,
        peerKey = peer,
        direction = direction,
        kind = MessageKind.TEXT,
        sentAtMs = sentAt,
        text = text,
        delivery = if (direction == MessageDirection.IN) DeliveryState.DELIVERED
        else DeliveryState.SENT,
        seen = seen,
    )

    private fun file(id: Long, peer: String, direction: MessageDirection) = ChatMessage(
        id = id,
        peerKey = peer,
        direction = direction,
        kind = MessageKind.FILE,
        sentAtMs = 1_700_000_000_500,
        delivery = DeliveryState.SENT,
        transfer = TransferState.QUEUED,
        seen = direction == MessageDirection.OUT,
        attachment = AttachmentMeta(
            name = "报告.txt",
            size = 1234,
            sha256 = ByteArray(32) { 0x11 },
            caption = "说明",
            purpose = 0,
        ),
    )

    @Test
    fun appendAndConversationCounters() {
        repository.ensureConversation("bt:AA", "Pad")
        assertEquals(1, repository.appendMessage(text(1, "bt:AA", MessageDirection.IN, "你好")))
        assertEquals(2, repository.appendMessage(text(2, "bt:AA", MessageDirection.OUT, "hi", 1_700_000_001_000)))
        assertEquals(0, repository.appendMessage(text(2, "bt:AA", MessageDirection.OUT, "dup")))

        val conversation = repository.conversation("bt:AA")
        assertNotNull(conversation)
        assertEquals("Pad", conversation!!.peerName)
        assertEquals(1, conversation.unreadCount)
        assertEquals(1_700_000_001_000, conversation.lastMessageAtMs)

        val newest = repository.messages("bt:AA", 0, 10)
        assertEquals(2, newest.size)
        assertEquals(2, newest[0].id)
        assertEquals("hi", newest[0].text)
        assertEquals(1, newest[1].id)
        assertEquals(MessageDirection.IN, newest[1].direction)
        assertFalse(newest[1].seen)

        val page = repository.messages("bt:AA", 2, 10)
        assertEquals(1, page.size)
        assertEquals(1, page[0].id)

        repository.markConversationSeen("bt:AA")
        assertEquals(0, repository.conversation("bt:AA")?.unreadCount)
        assertTrue(repository.message("bt:AA", 1)!!.seen)
    }

    @Test
    fun attachmentAndTransferState() {
        assertEquals(1, repository.appendMessage(file(9, "lan:PC", MessageDirection.IN)))
        val stored = repository.message("lan:PC", 9)
        assertNotNull(stored)
        assertEquals("报告.txt", stored!!.attachment?.name)
        assertEquals("说明", stored.attachment?.caption)
        assertEquals(0, repository.messageIdForTransfer("lan:PC", 0))

        val updated = stored.attachment!!.copy(
            transferId = 0x01020304,
            localPath = "content://downloads/report.txt",
            mime = "text/plain",
        )
        repository.updateAttachment("lan:PC", 9, updated)
        assertEquals(9, repository.messageIdForTransfer("lan:PC", 0x01020304))

        repository.updateTransfer("lan:PC", 9, TransferState.COMPLETED)
        repository.updateDelivery("lan:PC", 9, DeliveryState.DELIVERED)
        val after = repository.message("lan:PC", 9)
        assertEquals(TransferState.COMPLETED, after?.transfer)
        assertEquals(DeliveryState.DELIVERED, after?.delivery)
        assertEquals("content://downloads/report.txt", after?.attachment?.localPath)
    }

    @Test
    fun conversationsSortUnreadFirstThenNewest() {
        repository.ensureConversation("a", "A")
        repository.ensureConversation("b", "B")
        repository.ensureConversation("c", "C")
        repository.appendMessage(text(1, "a", MessageDirection.OUT, "a1", 1_700_000_003_000, seen = true))
        repository.appendMessage(text(2, "b", MessageDirection.IN, "b1", 1_700_000_001_000))
        repository.appendMessage(text(3, "b", MessageDirection.IN, "b2", 1_700_000_002_000))
        repository.appendMessage(text(4, "c", MessageDirection.IN, "c1", 1_700_000_004_000, seen = true))

        val conversations = repository.conversations()
        assertEquals(3, conversations.size)
        assertEquals("b", conversations[0].peerKey)
        assertEquals(2, conversations[0].unreadCount)
        assertEquals("c", conversations[1].peerKey)
        assertEquals("a", conversations[2].peerKey)
    }

    @Test
    fun peerScopedIdsAndUnknownParents() {
        repository.ensureConversation("p1", "P1")
        repository.ensureConversation("p2", "P2")
        assertEquals(1, repository.appendMessage(text(7, "p1", MessageDirection.IN, "one")))
        assertEquals(1, repository.appendMessage(text(7, "p2", MessageDirection.IN, "two")))
        assertEquals("one", repository.message("p1", 7)?.text)
        assertEquals("two", repository.message("p2", 7)?.text)

        repository.updateAttachment(
            "p1",
            999,
            AttachmentMeta(name = "ghost.bin", size = 1, sha256 = ByteArray(32) { 0x22 }),
        )
        assertNull(repository.message("p1", 999))
        assertEquals(0, repository.messageIdForTransfer("p1", 1))
    }
}