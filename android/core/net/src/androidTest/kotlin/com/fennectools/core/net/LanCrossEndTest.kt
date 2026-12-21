package com.fennectools.core.net

import android.os.Bundle
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.fennectools.core.protocol.FtMessage
import com.fennectools.core.transport.LinkConnection
import com.fennectools.core.transport.LinkKind
import com.fennectools.core.transport.LinkListener
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Assume.assumeTrue
import org.junit.Test
import org.junit.runner.RunWith
import java.util.concurrent.CountDownLatch
import java.util.concurrent.LinkedBlockingQueue
import java.util.concurrent.TimeUnit

/**
 * 跨端 E2E（P2 门禁）：真机 LanClient ↔ PC `pc/tools/lan_probe`（.NET LanServer）。
 *
 * 运行方式：
 * ```
 * dotnet run --project pc/tools/lan_probe
 * adb reverse tcp:47821 tcp:47821
 * adb shell am instrument -w \
 *   -e class com.fennectools.core.net.LanCrossEndTest \
 *   -e lanHost 127.0.0.1 -e lanPort 47821 -e lanCode AB12CD34 \
 *   com.fennectools.core.net.test/androidx.test.runner.AndroidJUnitRunner
 * ```
 * 未提供参数时 skip（常规 androidTest 全量回归不受影响）。
 */
@RunWith(AndroidJUnit4::class)
class LanCrossEndTest {

    private class RecordingListener : LinkListener {
        val established = CountDownLatch(1)
        val frames = LinkedBlockingQueue<FtMessage>()
        val closed = CountDownLatch(1)

        override fun onLinkEstablished(link: LinkConnection): Boolean {
            established.countDown()
            return true
        }

        override fun onFrame(link: LinkConnection, seq: Int, message: FtMessage) {
            frames.put(message)
        }

        override fun onLinkClosed(link: LinkConnection, error: Exception?) {
            closed.countDown()
        }

        override fun onTransportFailed(kind: LinkKind, error: Exception) = Unit
    }

    @Test
    fun 配对_令牌重连_帧流() {
        val args: Bundle = InstrumentationRegistry.getArguments()
        val host = args.getString("lanHost")
        val port = args.getString("lanPort")?.toIntOrNull()
        val code = args.getString("lanCode")
        assumeTrue(
            "需要 -e lanHost / -e lanPort / -e lanCode（配合 pc/tools/lan_probe + adb reverse）",
            host != null && port != null && code != null,
        )

        val deviceId = "ffeeddccbbaa99887766554433221100"
        val deviceName = "Xiaomi Pad 5 Pro"

        val listener1 = RecordingListener()
        val link1 = LanClient(listener1).connect(
            host!!, port!!,
            LanCredentials(pairingCode = code),
            deviceId, deviceName, expectedPcId = null,
        )
        assertTrue(link1.auth.tokenIssued)
        assertTrue(listener1.established.await(3, TimeUnit.SECONDS))
        val pong1 = listener1.frames.poll(3, TimeUnit.SECONDS)
        assertTrue(pong1 is FtMessage.Pong)
        link1.send(FtMessage.Ping(456L))
        link1.close()

        val listener2 = RecordingListener()
        val link2 = LanClient(listener2).connect(
            host, port,
            LanCredentials(token = link1.auth.token),
            deviceId, deviceName, expectedPcId = link1.auth.pcId,
        )
        assertFalse(link2.auth.tokenIssued)
        assertTrue(listener2.established.await(3, TimeUnit.SECONDS))
        val pong2 = listener2.frames.poll(3, TimeUnit.SECONDS)
        assertTrue(pong2 is FtMessage.Pong)
        link2.send(FtMessage.Ping(789L))
        link2.close()
    }
}