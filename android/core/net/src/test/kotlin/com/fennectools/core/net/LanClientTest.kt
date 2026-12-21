package com.fennectools.core.net

import com.fennectools.core.protocol.FrameCodec
import com.fennectools.core.protocol.FrameReader
import com.fennectools.core.protocol.ProtocolConsts
import com.fennectools.core.protocol.FtMessage
import com.fennectools.core.transport.LinkConnection
import com.fennectools.core.transport.LinkKind
import com.fennectools.core.transport.LinkListener
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.Closeable
import java.io.InputStream
import java.io.OutputStream
import java.net.InetAddress
import java.net.ServerSocket
import java.net.Socket
import java.security.MessageDigest
import java.security.SecureRandom
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.CountDownLatch
import java.util.concurrent.LinkedBlockingQueue
import java.util.concurrent.TimeUnit

private const val PC_ID_HEX = "00112233445566778899aabbccddeeff"
private const val PC_NAME = "DESKTOP-X"
private const val DEVICE_ID_HEX = "ffeeddccbbaa99887766554433221100"
private const val DEVICE_NAME = "Xiaomi Pad 5 Pro"
private const val CODE = "AB12CD34"
private val PC_ID = LanAuth.hexToBytes(PC_ID_HEX, "pcId")
private val INFO_MAGIC = ProtocolConsts.Lan.INFO_MAGIC.toByteArray(Charsets.US_ASCII)
private val ERROR_MAGIC = ProtocolConsts.Lan.ERROR_MAGIC.toByteArray(Charsets.US_ASCII)

/**
 * 局域网客户端 loopback：自建最小 Server（与 PC 端协议同构）验证
 * 配对 → 令牌重连 → 帧流；错误配对码 code 1。
 */
class LanClientTest {

    private class RecordingListener : LinkListener {
        val established = CountDownLatch(1)
        val closed = CountDownLatch(1)
        val frames = LinkedBlockingQueue<FtMessage>()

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

    private class TestServer(private val code: String?) : Closeable {
        val book = ConcurrentHashMap<String, ByteArray>()
        val serverResults = LinkedBlockingQueue<ServerAuth>()
        val serverFrames = LinkedBlockingQueue<FtMessage>()

        private val server = ServerSocket(0, 4, InetAddress.getByName("127.0.0.1"))
        val port: Int = server.localPort
        private val accepted = LinkedBlockingQueue<Socket>()

        init {
            Thread({
                while (!server.isClosed) {
                    try {
                        accepted.put(server.accept())
                    } catch (_: Exception) {
                        break
                    }
                }
            }, "test-lan-accept").apply { isDaemon = true }.start()
        }

        /** 服务一次连接：认证 → 回 Pong(123) → 读一帧。 */
        fun serveOnce() {
            Thread({
                val socket = accepted.poll(3, TimeUnit.SECONDS) ?: return@Thread
                try {
                    val auth = serverHandshake(socket, code, book)
                    if (auth != null) {
                        serverResults.put(auth)
                        socket.getOutputStream().write(FrameCodec.encode(FtMessage.Pong(123L), 1))
                        socket.getOutputStream().flush()
                        val frame = FrameReader(socket.getInputStream()).readFrame()
                        if (frame != null) serverFrames.put(frame.message)
                    }
                } catch (_: Exception) {
                    // 对端关闭/错误码路径
                } finally {
                    try { socket.close() } catch (_: Exception) { }
                }
            }, "test-lan-serve").apply { isDaemon = true }.start()
        }

        override fun close() {
            try { server.close() } catch (_: Exception) { }
        }
    }

    @Test
    fun 配对_令牌重连_帧流() {
        TestServer(CODE).use { server ->
            val listener1 = RecordingListener()
            server.serveOnce()
            val link1 = LanClient(listener1).connect(
                "127.0.0.1", server.port,
                LanCredentials(pairingCode = CODE),
                DEVICE_ID_HEX, DEVICE_NAME, expectedPcId = null,
            )
            assertTrue(link1.auth.tokenIssued)
            assertNotNull(link1.auth.token)
            assertEquals(32, link1.auth.token!!.size)
            assertTrue(listener1.established.await(3, TimeUnit.SECONDS))

            val pong = listener1.frames.poll(3, TimeUnit.SECONDS)
            assertTrue(pong is FtMessage.Pong)
            assertEquals(123L, (pong as FtMessage.Pong).timestamp)

            link1.send(FtMessage.Ping(456L))
            val serverPing = server.serverFrames.poll(3, TimeUnit.SECONDS)
            assertTrue(serverPing is FtMessage.Ping)
            assertEquals(456L, (serverPing as FtMessage.Ping).timestamp)
            link1.close()

            // 令牌重连：不再下发新令牌，pcId 与配对结果一致
            val listener2 = RecordingListener()
            server.serveOnce()
            val link2 = LanClient(listener2).connect(
                "127.0.0.1", server.port,
                LanCredentials(token = link1.auth.token),
                DEVICE_ID_HEX, DEVICE_NAME, expectedPcId = link1.auth.pcId,
            )
            assertFalse(link2.auth.tokenIssued)
            assertEquals(link1.auth.pcId, link2.auth.pcId)
            assertTrue(listener2.established.await(3, TimeUnit.SECONDS))
            val pong2 = listener2.frames.poll(3, TimeUnit.SECONDS)
            assertTrue(pong2 is FtMessage.Pong)
            link2.send(FtMessage.Ping(789L))
            val serverPing2 = server.serverFrames.poll(3, TimeUnit.SECONDS)
            assertEquals(789L, (serverPing2 as FtMessage.Ping).timestamp)
            link2.close()
        }
    }

    @Test
    fun 错误配对码_抛code1() {
        TestServer(CODE).use { server ->
            server.serveOnce()
            val ex = assertThrows(LanAuthException::class.java) {
                LanClient(RecordingListener()).connect(
                    "127.0.0.1", server.port,
                    LanCredentials(pairingCode = "WRONG123"),
                    DEVICE_ID_HEX, DEVICE_NAME, expectedPcId = null,
                )
            }
            assertEquals(ProtocolConsts.Lan.AuthError.AUTH_FAILED, ex.code)
        }
    }
}

private data class ServerAuth(val deviceIdHex: String, val token: ByteArray?)

// ---------- 最小服务端实现（测试用；与 PC LanAuth 同构） ----------

private fun serverHandshake(
    socket: Socket,
    code: String?,
    book: MutableMap<String, ByteArray>,
): ServerAuth? {
    val input = socket.getInputStream()
    val output = socket.getOutputStream()
    val nonceS = ByteArray(16).also { SecureRandom().nextBytes(it) }
    val nameBytes = PC_NAME.toByteArray(Charsets.UTF_8)
    write(output, concat(
        INFO_MAGIC,
        byteArrayOf(1, if (code.isNullOrEmpty()) 0 else ProtocolConsts.Lan.FLAG_PAIRING_ENABLED.toByte()),
        PC_ID,
        nonceS,
        byteArrayOf(nameBytes.size.toByte()),
        nameBytes,
    ))

    val magic = readExactly(input, 4)
    if (!magic.contentEquals(INFO_MAGIC)) return fail(output, 5)
    val mode = readExactly(input, 1)[0].toInt() and 0xFF
    val nonceC = readExactly(input, 16)
    val deviceId = readExactly(input, 16)
    readName(input)
    val proof = readExactly(input, 32)
    val deviceIdHex = LanAuth.bytesToHex(deviceId)

    if (mode == ProtocolConsts.Lan.MODE_TOKEN) {
        val token = book[deviceIdHex] ?: return fail(output, 1)
        val expected = LanAuth.hmacProof(token, "FT-AUTH-C", nonceS, nonceC, deviceId)
        if (!MessageDigest.isEqual(expected, proof)) return fail(output, 1)
        val proofS = LanAuth.hmacProof(token, "FT-AUTH-S", nonceS, nonceC, deviceId)
        write(output, concat(INFO_MAGIC, byteArrayOf(0), proofS))
        return ServerAuth(deviceIdHex, null)
    }

    if (mode == ProtocolConsts.Lan.MODE_PAIRING) {
        if (code.isNullOrEmpty()) return fail(output, 2)
        val pairKey = LanAuth.pairKey(code, nonceS, nonceC)
        val expected = LanAuth.hmacProof(pairKey, "FT-PAIR-C", nonceS, nonceC, deviceId)
        if (!MessageDigest.isEqual(expected, proof)) return fail(output, 1)
        val token = ByteArray(32).also { SecureRandom().nextBytes(it) }
        val proofS = LanAuth.hmacProof(pairKey, "FT-PAIR-S", nonceS, nonceC, deviceId)
        val tokenKey = LanAuth.tokenKey(pairKey, nonceS, nonceC)
        val gcmNonce = ByteArray(12).also { SecureRandom().nextBytes(it) }
        val wrapped = LanAuth.wrapToken(tokenKey, gcmNonce, PC_ID, deviceId, nonceS, nonceC, token)
        write(output, concat(INFO_MAGIC, byteArrayOf(1), proofS, gcmNonce, wrapped))
        book[deviceIdHex] = token
        return ServerAuth(deviceIdHex, token)
    }

    return fail(output, 5)
}

private fun fail(output: OutputStream, code: Int): ServerAuth? {
    write(output, concat(ERROR_MAGIC, byteArrayOf(code.toByte())))
    return null
}

private fun readExactly(input: InputStream, count: Int): ByteArray {
    val buffer = ByteArray(count)
    var total = 0
    while (total < count) {
        val n = input.read(buffer, total, count - total)
        if (n < 0) throw java.io.EOFException("认证前导流提前结束")
        total += n
    }
    return buffer
}

private fun readName(input: InputStream) {
    val len = readExactly(input, 1)[0].toInt() and 0xFF
    if (len > ProtocolConsts.Lan.MAX_NAME_BYTES) throw IllegalArgumentException("name len")
    readExactly(input, len)
}

private fun write(output: OutputStream, bytes: ByteArray) {
    output.write(bytes)
    output.flush()
}

private fun concat(vararg parts: ByteArray): ByteArray {
    val out = ByteArray(parts.sumOf { it.size })
    var offset = 0
    for (part in parts) {
        part.copyInto(out, offset)
        offset += part.size
    }
    return out
}
