package com.fennectools.core.transport

import com.fennectools.core.protocol.Capabilities
import com.fennectools.core.protocol.InputEvent
import com.fennectools.core.protocol.FtMessage
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import kotlin.test.Test
import kotlin.test.assertTrue

/** S1/P1-7：输入队列有界，消费者阻塞时不再无界堆积。 */
class LinkInputChannelTest {

    private class BlockingLink : LinkConnection {
        val entered = CountDownLatch(1)
        val release = CountDownLatch(1)

        override val kind: LinkKind = LinkKind.BLUETOOTH
        override val peerLabel: String = "blocking"

        override fun send(message: FtMessage) {
            entered.countDown()
            release.await(2, TimeUnit.SECONDS)
        }

        override fun close() {
            release.countDown()
        }
    }

    @Test
    fun queueIsBoundedWhenConsumerBlocked() {
        val link = BlockingLink()
        val channel = LinkInputChannel(
            link,
            Capabilities(textInject = false, clipboard = false, macros = false, consumer = false),
        )
        try {
            // 先投递一个事件让消费者进入阻塞发送。
            channel.send(InputEvent.PointerScroll(1, 1))
            assertTrue(link.entered.await(2, TimeUnit.SECONDS), "消费者未进入阻塞发送")
            repeat(INPUT_QUEUE_CAPACITY + 64) {
                channel.send(InputEvent.PointerScroll(1, 1))
            }
            assertTrue(
                channel.droppedEventCount > 0,
                "队列满应丢弃并计数，实际 dropped=${channel.droppedEventCount}",
            )
        } finally {
            link.release.countDown()
            channel.close()
        }
    }
}