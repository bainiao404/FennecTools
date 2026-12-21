package com.fennectools.core.bluetooth

import android.annotation.SuppressLint
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothServerSocket
import android.bluetooth.BluetoothSocket
import com.fennectools.core.protocol.FrameCodec
import com.fennectools.core.protocol.FrameReader
import com.fennectools.core.protocol.ProtocolConsts
import com.fennectools.core.protocol.FtMessage
import com.fennectools.core.transport.LinkConnection
import com.fennectools.core.transport.LinkKind
import com.fennectools.core.transport.LinkListener
import java.io.IOException
import java.io.InputStream
import java.util.UUID
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicInteger

/**
 * Android 侧 RFCOMM Server（0.37.0 P1 起实现通用 [LinkListener] 抽象）：
 * - `listenUsingRfcommWithServiceRecord` 建安全 SDP 服务（要求先系统配对）
 * - M4 多会话循环：accept → 会话（阻塞至断开）→ 继续 accept；serverSocket 全程保持打开，
 *   SDP 记录持续注册，PC 断线重连时可直接重新发现服务（M0 单会话限制的正式解）
 * - 每个 accept 创建独立 [RfcommLink]（自带 txSeq/写锁/close），上层通过 [LinkConnection] 发送
 * - API 31+ 需已授予 BLUETOOTH_CONNECT（由 App 层负责；本模块不持 Context 无法自行检查）
 */
@SuppressLint("MissingPermission")
class RfcommServer(
    private val adapter: BluetoothAdapter,
    private val listener: LinkListener,
) {
    private var serverSocket: BluetoothServerSocket? = null
    @Volatile
    private var activeLink: RfcommLink? = null

    @Volatile
    private var running = false

    private val executor = Executors.newSingleThreadExecutor { r ->
        Thread(r, "simpletouch-bt").apply { isDaemon = false }
    }

    fun start() {
        if (running) return
        running = true
        executor.execute { acceptLoop() }
    }

    private fun acceptLoop() {
        try {
            val server = adapter.listenUsingRfcommWithServiceRecord(
                ProtocolConsts.RFCOMM_SERVICE_NAME,
                UUID.fromString(ProtocolConsts.RFCOMM_SERVICE_UUID),
            )
            serverSocket = server
            while (running) {
                val client = try {
                    server.accept() // 阻塞等待 PC 连接
                } catch (e: IOException) {
                    // close() 会解除 accept 阻塞（用户停止）；蓝牙开关/适配器异常同样走这里——
                    // running 仍在时必须上报，否则上层停留在「监听中」假象
                    if (running) listener.onTransportFailed(LinkKind.BLUETOOTH, e)
                    break
                }
                val link = RfcommLink(client)
                if (!listener.onLinkEstablished(link)) {
                    link.close()
                    continue
                }
                runSession(link)
            }
        } catch (e: IOException) {
            if (running) listener.onTransportFailed(LinkKind.BLUETOOTH, e)
        } finally {
            try { serverSocket?.close() } catch (_: IOException) { /* 已关闭 */ }
        }
    }

    /** 单个会话：读循环阻塞至断开；结束后清理并回到 accept。会话之间严格串行。 */
    private fun runSession(link: RfcommLink) {
        activeLink = link
        try {
            val reader = FrameReader(link.input)
            while (running) {
                val frame = reader.readFrame() ?: break
                listener.onFrame(link, frame.seq, frame.message)
            }
            listener.onLinkClosed(link, null)
        } catch (e: Exception) {
            listener.onLinkClosed(link, e)
        } finally {
            link.close()
            if (activeLink === link) activeLink = null
        }
    }

    fun close() {
        running = false
        try { activeLink?.close() } catch (_: IOException) { /* 已关闭 */ }
        try { serverSocket?.close() } catch (_: IOException) { /* 已关闭 */ }
        executor.shutdown()
    }

    /** 一条 RFCOMM 会话链路（字节流 + 独立 seq/写锁）。 */
    private class RfcommLink(private val socket: BluetoothSocket) : LinkConnection {
        override val kind = LinkKind.BLUETOOTH
        override val peerLabel: String = socket.remoteDevice.name ?: socket.remoteDevice.address

        private val txSeq = AtomicInteger(0)

        @Volatile
        private var closed = false

        val input: InputStream get() = socket.inputStream

        override fun send(message: FtMessage) {
            if (closed) throw IOException("链路已关闭")
            val seq = txSeq.incrementAndGet() and 0xFF
            val frame = FrameCodec.encode(message, seq)
            synchronized(this) {
                socket.outputStream.write(frame)
                socket.outputStream.flush()
            }
        }

        override fun close() {
            closed = true
            try { socket.close() } catch (_: IOException) { /* 已关闭 */ }
        }
    }
}