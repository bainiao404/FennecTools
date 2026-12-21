package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import com.fennectools.core.protocol.FtMessage
import com.fennectools.core.transport.LinkConnection
import com.fennectools.core.transport.LinkKind
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** S1：帧路由注册/分发语义。 */
class SessionFrameRouterTest {

    private class FakeLink : LinkConnection {
        override val kind: LinkKind = LinkKind.LAN
        override val peerLabel: String = "fake"
        override fun send(message: FtMessage) = Unit
        override fun close() = Unit
    }

    private val link = FakeLink()

    @Test
    fun dispatchesRegisteredType() {
        val router = SessionFrameRouter()
        var received: FtMessage? = null
        router.on(FtMessage.Ping::class) { _, message -> received = message }
        assertTrue(router.dispatch(link, FtMessage.Ping(42)))
        assertEquals(FtMessage.Ping(42), received)
    }

    @Test
    fun unknownTypeReturnsFalse() {
        val router = SessionFrameRouter()
        router.on(FtMessage.Ping::class) { _, _ -> }
        assertFalse(router.dispatch(link, FtMessage.Ready))
    }

    @Test
    fun multipleTypesShareHandler() {
        val router = SessionFrameRouter()
        var count = 0
        router.on(FtMessage.MsgText::class, FtMessage.MsgTyping::class) { _, _ -> count++ }
        assertTrue(router.dispatch(link, FtMessage.MsgTyping(true)))
        assertTrue(router.dispatch(link, FtMessage.MsgText(1, 2, 1, true, "hi".toByteArray())))
        assertEquals(2, count)
    }

    @Test
    fun firstMatchingRouteWins() {
        val router = SessionFrameRouter()
        var first = 0
        var second = 0
        router.on(FtMessage.Ping::class) { _, _ -> first++ }
        router.on(FtMessage.Ping::class) { _, _ -> second++ }
        assertTrue(router.dispatch(link, FtMessage.Ping(1)))
        assertEquals(1, first)
        assertEquals(0, second)
    }
}