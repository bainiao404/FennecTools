package com.fennectools.core.net

import com.fennectools.core.protocol.FrameCodec
import com.fennectools.core.protocol.FrameReader
import com.fennectools.core.protocol.ProtocolConsts
import com.fennectools.core.protocol.FtMessage
import com.fennectools.core.transport.LinkConnection
import com.fennectools.core.transport.LinkKind
import com.fennectools.core.transport.LinkListener
import java.io.IOException
import java.io.OutputStream
import java.net.InetSocketAddress
import java.net.Socket
import java.util.concurrent.atomic.AtomicInteger

/**
 * 局域网 TCP 客户端（v1.12/0.37.0）：连接 PC:47821 → 认证前导 → 交给上层
 * （[LinkListener.onLinkEstablished]）→ 后台读线程按帧回调 onFrame。
 * 一次性连接器；重试/配对簿/自动连接在 :app 的 LanController（P3）。
 */
class LanClient(private val listener: LinkListener) {

    /**
     * 仅认证（配对专用）：连接→认证前导→立即关闭，返回认证结果（含新令牌）。
     * 用于首次配对/令牌校验，不建立业务会话（P5 起由 connect 建立）。
     */
    fun authenticate(
        address: String,
        port: Int,
        credentials: LanCredentials,
        deviceIdHex: String,
        deviceName: String,
        expectedPcId: String?,
        connectTimeoutMs: Int = 2000,
        authTimeoutMs: Int = 5000,
    ): LanClientAuthResult {
        val (socket, auth) = openAndAuth(
            address, port, credentials, deviceIdHex, deviceName, expectedPcId,
            connectTimeoutMs, authTimeoutMs,
        )
        try { socket.close() } catch (_: IOException) { /* 已关闭 */ }
        return auth
    }

    /**
     * 连接并认证。阻塞调用，须在后台线程执行。
     * @throws LanAuthException 认证被拒（code 对应协议 §1.1）
     * @throws IOException 连接失败/超时/流异常
     */
    fun connect(
        address: String,
        port: Int,
        credentials: LanCredentials,
        deviceIdHex: String,
        deviceName: String,
        expectedPcId: String?,
        connectTimeoutMs: Int = 2000,
        authTimeoutMs: Int = 5000,
    ): LanLink {
        val (socket, auth) = openAndAuth(
            address, port, credentials, deviceIdHex, deviceName, expectedPcId,
            connectTimeoutMs, authTimeoutMs,
        )
        try {
            socket.soTimeout = 0
            val link = LanLink(socket, auth, "$address:$port")
            if (!listener.onLinkEstablished(link)) {
                link.close()
                throw IOException("上层拒绝局域网链路")
            }
            link.startReading(listener)
            return link
        } catch (e: Exception) {
            try { socket.close() } catch (_: IOException) { /* 已关闭 */ }
            throw e
        }
    }

    private fun openAndAuth(
        address: String,
        port: Int,
        credentials: LanCredentials,
        deviceIdHex: String,
        deviceName: String,
        expectedPcId: String?,
        connectTimeoutMs: Int,
        authTimeoutMs: Int,
    ): Pair<Socket, LanClientAuthResult> {
        val deviceId = LanAuth.hexToBytes(deviceIdHex, "deviceId")
        require(deviceId.size == ProtocolConsts.Lan.DEVICE_ID_BYTES) {
            "deviceId 必须 ${ProtocolConsts.Lan.DEVICE_ID_BYTES} 字节"
        }

        val socket = Socket()
        try {
            socket.tcpNoDelay = true
            socket.keepAlive = true
            socket.connect(InetSocketAddress(address, port), connectTimeoutMs)
            socket.soTimeout = authTimeoutMs
            val auth = LanAuth.clientHandshake(
                input = socket.getInputStream(),
                output = socket.getOutputStream(),
                credentials = credentials,
                deviceId = deviceId,
                deviceName = deviceName,
                expectedPcId = expectedPcId,
            )
            return socket to auth
        } catch (e: Exception) {
            try { socket.close() } catch (_: IOException) { /* 已关闭 */ }
            throw e
        }
    }
}

/** 已认证的局域网链路（帧流 + 独立 seq/写锁 + 后台读线程）。 */
class LanLink internal constructor(
    private val socket: Socket,
    val auth: LanClientAuthResult,
    endpoint: String,
) : LinkConnection {

    override val kind = LinkKind.LAN
    override val peerLabel: String = "${auth.pcName} ($endpoint)"

    private val output: OutputStream = socket.getOutputStream()
    private val txSeq = AtomicInteger(0)

    @Volatile
    private var closed = false

    internal fun startReading(listener: LinkListener) {
        Thread({ readLoop(listener) }, "simpletouch-lan-read").apply { isDaemon = true }.start()
    }

    private fun readLoop(listener: LinkListener) {
        try {
            val reader = FrameReader(socket.getInputStream())
            while (!closed) {
                val frame = reader.readFrame() ?: break
                listener.onFrame(this, frame.seq, frame.message)
            }
            listener.onLinkClosed(this, null)
        } catch (e: Exception) {
            if (!closed) listener.onLinkClosed(this, e)
        } finally {
            close()
        }
    }

    override fun send(message: FtMessage) {
        if (closed) throw IOException("链路已关闭")
        val seq = txSeq.incrementAndGet() and 0xFF
        val frame = FrameCodec.encode(message, seq)
        synchronized(this) {
            output.write(frame)
            output.flush()
        }
    }

    override fun close() {
        closed = true
        try { socket.close() } catch (_: IOException) { /* 已关闭 */ }
    }
}