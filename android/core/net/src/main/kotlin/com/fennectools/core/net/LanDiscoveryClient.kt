package com.fennectools.core.net

import android.content.Context
import android.net.ConnectivityManager
import android.net.Network
import android.net.NetworkCapabilities
import java.io.IOException
import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.Inet4Address
import java.net.InetAddress
import java.net.InetSocketAddress
import java.net.SocketTimeoutException

/**
 * Android UDP 主动发现客户端（协议 v1.12 §1.2）：
 * 对每个 WiFi/以太网 Network 的 IPv4 子网广播地址 + 255.255.255.255 发查询，
 * 约 [timeoutMs] 收集应答；按 pcId 去重（源 IP 即 PC 可达地址）。
 * 阻塞调用，须在后台线程执行；[Context] 仅用于枚举 Network。
 */
class LanDiscoveryClient(private val context: Context) {

    @Suppress("DEPRECATION") // allNetworks：API 31 起标记 deprecated，但仍用于枚举 WiFi/以太网
    fun discover(
        deviceIdHex: String,
        deviceName: String,
        timeoutMs: Int = 1200,
    ): List<LanDiscoveredPc> {
        val query = LanDiscovery.encodeQuery(deviceIdHex, deviceName)
        val manager = context.getSystemService(Context.CONNECTIVITY_SERVICE) as ConnectivityManager
        val sessions = mutableListOf<Session>()

        try {
            for (network in manager.allNetworks) {
                val caps = manager.getNetworkCapabilities(network) ?: continue
                if (!caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) &&
                    !caps.hasTransport(NetworkCapabilities.TRANSPORT_ETHERNET)
                ) {
                    continue
                }
                val props = manager.getLinkProperties(network) ?: continue
                val targets = LinkedHashSet<InetAddress>()
                for (linkAddress in props.linkAddresses) {
                    val address = linkAddress.address
                    if (address !is Inet4Address || address.isLoopbackAddress) continue
                    LanDiscovery.directedBroadcast(address.hostAddress ?: continue, linkAddress.prefixLength)
                        ?.let { target -> runCatching { targets.add(InetAddress.getByName(target)) } }
                }
                if (targets.isEmpty()) continue
                runCatching { targets.add(InetAddress.getByName("255.255.255.255")) }

                val socket = DatagramSocket(null)
                try {
                    socket.reuseAddress = true
                    socket.broadcast = true
                    socket.bind(InetSocketAddress(0))
                    network.bindSocket(socket)
                } catch (e: Exception) {
                    socket.close()
                    continue
                }
                for (target in targets) {
                    try {
                        socket.send(DatagramPacket(query, query.size, target, LanDiscoveryPort))
                    } catch (_: IOException) {
                        // 单个广播地址不可达（VPN/权限）不影响其余目标
                    }
                }
                sessions.add(Session(socket))
            }

            if (sessions.isEmpty()) return emptyList()
            return collect(sessions, timeoutMs.coerceIn(200, 5000))
        } finally {
            sessions.forEach { runCatching { it.socket.close() } }
        }
    }

    private fun collect(sessions: List<Session>, timeoutMs: Int): List<LanDiscoveredPc> {
        val results = LinkedHashMap<String, LanDiscoveredPc>()
        val deadline = System.nanoTime() / 1_000_000 + timeoutMs
        val buffer = ByteArray(512)

        while (true) {
            val remaining = deadline - System.nanoTime() / 1_000_000
            if (remaining <= 0) break
            for (session in sessions) {
                val slice = minOf(remaining, 80L).toInt().coerceAtLeast(1)
                session.socket.soTimeout = slice
                val packet = DatagramPacket(buffer, buffer.size)
                try {
                    session.socket.receive(packet)
                } catch (_: SocketTimeoutException) {
                    continue
                } catch (_: IOException) {
                    continue
                }
                val address = packet.address
                if (address !is Inet4Address) continue
                val reply = LanDiscovery.decodeReply(packet.data.copyOf(packet.length)) ?: continue
                results.putIfAbsent(
                    reply.pcId,
                    LanDiscoveredPc(
                        pcId = reply.pcId,
                        name = reply.name,
                        address = address.hostAddress ?: continue,
                        port = reply.port,
                        flags = reply.flags,
                    ),
                )
            }
        }
        return LanDiscovery.dedupeAndSort(results.values.toList())
    }

    private class Session(val socket: DatagramSocket)

    private companion object {
        val LanDiscoveryPort: Int = com.fennectools.core.protocol.ProtocolConsts.Lan.DISCOVERY_PORT
    }
}