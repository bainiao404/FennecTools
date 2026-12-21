package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import com.fennectools.core.protocol.FtMessage
import com.fennectools.core.transport.LinkConnection
import com.fennectools.core.transport.LinkKind
import java.util.concurrent.CopyOnWriteArrayList
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** S1：单一发送出口的直写/保序/失败语义。 */
class SessionFrameSenderTest {

    private class FakeLink(
        private val fail: Boolean = false,
        private val latch: CountDownLatch? = null,
    ) : LinkConnection {
        val sent = CopyOnWriteArrayList<FtMessage>()
        override val kind: LinkKind = LinkKind.BLUETOOTH
        override val peerLabel: String = "fake"

        override fun send(message: FtMessage) {
            if (fail) throw IllegalStateException("boom")
            sent.add(message)
            latch?.countDown()
        }

        override fun close() = Unit
    }

    @Test
    fun noLinkReturnsFalse() {
        val sender = SessionFrameSender(link = { null }, log = {})
        assertFalse(sender.send(FtMessage.Ping(1)))
    }

    @Test
    fun directSendIsSynchronous() {
        val link = FakeLink()
        val sender = SessionFrameSender(link = { link }, log = {})
        assertTrue(sender.send(FtMessage.Ping(7)))
        assertEquals(1, link.sent.size)
    }

    @Test
    fun orderedQueuePreservesOrder() {
        val latch = CountDownLatch(50)
        val link = FakeLink(latch = latch)
        val sender = SessionFrameSender(link = { link }, log = {})
        repeat(50) { index ->
            assertTrue(sender.send(FtMessage.Ping(index.toLong()), SessionFrameSender.Queue.SYNC))
        }
        assertTrue("ordered queue timeout", latch.await(3, TimeUnit.SECONDS))
        assertEquals((0L until 50L).toList(), link.sent.map { (it as FtMessage.Ping).timestamp })
    }

    @Test
    fun sendFailureReturnsFalseForDirect() {
        val sender = SessionFrameSender(link = { FakeLink(fail = true) }, log = {})
        assertFalse(sender.send(FtMessage.Ping(1)))
    }
}