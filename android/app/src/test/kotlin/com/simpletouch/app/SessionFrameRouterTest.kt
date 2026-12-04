package com.simpletouch.app

import com.simpletouch.protocol.StMessage
import com.simpletouch.transport.LinkConnection
import com.simpletouch.transport.LinkKind
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** S1：帧路由注册/分发语义。 */
class SessionFrameRouterTest {

    private class FakeLink : LinkConnection {
        override val kind: LinkKind = LinkKind.LAN
        override val peerLabel: String = "fake"
        override fun send(message: StMessage) = Unit
        override fun close() = Unit
    }

    private val link = FakeLink()

    @Test
    fun dispatchesRegisteredType() {
        val router = SessionFrameRouter()
        var received: StMessage? = null
        router.on(StMessage.Ping::class) { _, message -> received = message }
        assertTrue(router.dispatch(link, StMessage.Ping(42)))
        assertEquals(StMessage.Ping(42), received)
    }

    @Test
    fun unknownTypeReturnsFalse() {
        val router = SessionFrameRouter()
        router.on(StMessage.Ping::class) { _, _ -> }
        assertFalse(router.dispatch(link, StMessage.Ready))
    }

    @Test
    fun multipleTypesShareHandler() {
        val router = SessionFrameRouter()
        var count = 0
        router.on(StMessage.MsgText::class, StMessage.MsgTyping::class) { _, _ -> count++ }
        assertTrue(router.dispatch(link, StMessage.MsgTyping(true)))
        assertTrue(router.dispatch(link, StMessage.MsgText(1, 2, 1, true, "hi".toByteArray())))
        assertEquals(2, count)
    }

    @Test
    fun firstMatchingRouteWins() {
        val router = SessionFrameRouter()
        var first = 0
        var second = 0
        router.on(StMessage.Ping::class) { _, _ -> first++ }
        router.on(StMessage.Ping::class) { _, _ -> second++ }
        assertTrue(router.dispatch(link, StMessage.Ping(1)))
        assertEquals(1, first)
        assertEquals(0, second)
    }
}