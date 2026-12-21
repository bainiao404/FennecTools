package com.fennectools.core.net

import com.fennectools.core.protocol.ProtocolConsts
import java.nio.ByteBuffer
import java.nio.charset.CodingErrorAction

/** UDP 主动发现查询（手机→广播，协议 v1.12 §1.2）。 */
data class LanDiscoveryQuery(val deviceId: String, val name: String)

/** UDP 主动发现应答（PC→单播）。 */
data class LanDiscoveryReply(val pcId: String, val port: Int, val flags: Int, val name: String) {
    val listening: Boolean get() = flags and ProtocolConsts.Lan.FLAG_LISTENING != 0
    val pairingEnabled: Boolean get() = flags and ProtocolConsts.Lan.FLAG_PAIRING_ENABLED != 0
    val clientKnown: Boolean get() = flags and ProtocolConsts.Lan.FLAG_CLIENT_KNOWN != 0
}

/** 合并后的发现结果（address = 应答源 IPv4）。 */
data class LanDiscoveredPc(
    val pcId: String,
    val name: String,
    val address: String,
    val port: Int,
    val flags: Int,
) {
    val listening: Boolean get() = flags and ProtocolConsts.Lan.FLAG_LISTENING != 0
    val pairingEnabled: Boolean get() = flags and ProtocolConsts.Lan.FLAG_PAIRING_ENABLED != 0
    val clientKnown: Boolean get() = flags and ProtocolConsts.Lan.FLAG_CLIENT_KNOWN != 0
}

/**
 * 局域网 UDP 主动发现编解码与纯计算（协议 v1.12 §1.2，端口 47820）：
 * 与 PC 共读 docs/protocol/lan-discovery-vectors.json；广播地址计算可 JVM 单测。
 */
object LanDiscovery {
    /** 周期发现间隔（D10：60 s）。 */
    const val PERIOD_MS = 60_000L

    private val MAGIC = ProtocolConsts.Lan.DISCOVERY_MAGIC.toByteArray(Charsets.US_ASCII)

    fun encodeQuery(deviceIdHex: String, name: String): ByteArray {
        val deviceId = hex16(deviceIdHex, "deviceId")
        val nameBytes = clampName(name)
        val out = ByteArray(4 + 1 + 1 + deviceId.size + 1 + nameBytes.size)
        MAGIC.copyInto(out, 0)
        out[4] = ProtocolConsts.Lan.DISCOVERY_VERSION.toByte()
        out[5] = ProtocolConsts.Lan.DiscoveryType.QUERY.toByte()
        deviceId.copyInto(out, 6)
        out[22] = nameBytes.size.toByte()
        nameBytes.copyInto(out, 23)
        return out
    }

    fun decodeQuery(bytes: ByteArray): LanDiscoveryQuery? {
        if (!checkHeader(bytes, ProtocolConsts.Lan.DiscoveryType.QUERY, 23)) return null
        val nameLen = bytes[22].toInt() and 0xFF
        if (nameLen > ProtocolConsts.Lan.MAX_NAME_BYTES || bytes.size != 23 + nameLen) return null
        val name = decodeName(bytes.copyOfRange(23, bytes.size)) ?: return null
        return LanDiscoveryQuery(LanAuth.bytesToHex(bytes.copyOfRange(6, 22)), name)
    }

    fun encodeReply(pcIdHex: String, port: Int, flags: Int, name: String): ByteArray {
        require(port in 1..65535) { "port 需为 1–65535" }
        require((flags and ProtocolConsts.Lan.DISCOVERY_FLAGS_MASK.inv()) == 0) { "flags 含保留位" }
        val pcId = hex16(pcIdHex, "pcId")
        val nameBytes = clampName(name)
        val out = ByteArray(4 + 1 + 1 + pcId.size + 2 + 1 + 1 + nameBytes.size)
        MAGIC.copyInto(out, 0)
        out[4] = ProtocolConsts.Lan.DISCOVERY_VERSION.toByte()
        out[5] = ProtocolConsts.Lan.DiscoveryType.REPLY.toByte()
        pcId.copyInto(out, 6)
        out[22] = (port and 0xFF).toByte()
        out[23] = (port shr 8 and 0xFF).toByte()
        out[24] = flags.toByte()
        out[25] = nameBytes.size.toByte()
        nameBytes.copyInto(out, 26)
        return out
    }

    fun decodeReply(bytes: ByteArray): LanDiscoveryReply? {
        if (!checkHeader(bytes, ProtocolConsts.Lan.DiscoveryType.REPLY, 26)) return null
        val nameLen = bytes[25].toInt() and 0xFF
        if (nameLen > ProtocolConsts.Lan.MAX_NAME_BYTES || bytes.size != 26 + nameLen) return null
        val flags = bytes[24].toInt() and 0xFF
        if (flags and ProtocolConsts.Lan.DISCOVERY_FLAGS_MASK.inv() != 0) return null
        val name = decodeName(bytes.copyOfRange(26, bytes.size)) ?: return null
        val port = (bytes[22].toInt() and 0xFF) or ((bytes[23].toInt() and 0xFF) shl 8)
        if (port == 0) return null
        return LanDiscoveryReply(LanAuth.bytesToHex(bytes.copyOfRange(6, 22)), port, flags, name)
    }

    /**
     * IPv4 子网定向广播地址；/31、/32 无广播返回 null。
     * 例：192.168.1.10/24 → 192.168.1.255。
     */
    fun directedBroadcast(ipv4: String, prefixLength: Int): String? {
        if (prefixLength !in 0..30) return null
        val address = parseIpv4(ipv4) ?: return null
        val mask = if (prefixLength == 0) 0 else -1 shl (32 - prefixLength)
        return formatIpv4(address or mask.inv())
    }

    /** 按 pcId 去重（保留首个应答）→ 监听优先、名称不区分大小写、pcId 稳定排序。 */
    fun dedupeAndSort(results: List<LanDiscoveredPc>): List<LanDiscoveredPc> {
        val byPcId = LinkedHashMap<String, LanDiscoveredPc>()
        results.forEach { result -> byPcId.putIfAbsent(result.pcId, result) }
        return byPcId.values.sortedWith(
            compareByDescending<LanDiscoveredPc> { it.listening }
                .thenBy { it.name.lowercase() }
                .thenBy { it.pcId },
        )
    }

    /** UTF-8 名称截断到 ≤64B（不切断码点）。 */
    fun clampName(name: String): ByteArray {
        val bytes = name.toByteArray(Charsets.UTF_8)
        if (bytes.size <= ProtocolConsts.Lan.MAX_NAME_BYTES) return bytes
        var length = ProtocolConsts.Lan.MAX_NAME_BYTES
        while (length > 0 && (bytes[length].toInt() and 0xC0) == 0x80) length--
        return bytes.copyOf(length)
    }

    private fun checkHeader(bytes: ByteArray, expectedType: Int, minLength: Int): Boolean {
        if (bytes.size < minLength) return false
        for (i in MAGIC.indices) if (bytes[i] != MAGIC[i]) return false
        if ((bytes[4].toInt() and 0xFF) != ProtocolConsts.Lan.DISCOVERY_VERSION) return false
        return (bytes[5].toInt() and 0xFF) == expectedType
    }

    private fun decodeName(bytes: ByteArray): String? {
        if (bytes.isEmpty()) return ""
        return try {
            Charsets.UTF_8.newDecoder()
                .onMalformedInput(CodingErrorAction.REPORT)
                .onUnmappableCharacter(CodingErrorAction.REPORT)
                .decode(ByteBuffer.wrap(bytes))
                .toString()
        } catch (_: Exception) {
            null
        }
    }

    private fun parseIpv4(value: String): Int? {
        val parts = value.split('.')
        if (parts.size != 4) return null
        var result = 0
        for (part in parts) {
            if (part.isEmpty() || part.length > 3 || part.any { it !in '0'..'9' }) return null
            val octet = part.toIntOrNull() ?: return null
            if (octet !in 0..255) return null
            result = (result shl 8) or octet
        }
        return result
    }

    private fun formatIpv4(value: Int): String =
        "${(value ushr 24) and 0xFF}.${(value ushr 16) and 0xFF}.${(value ushr 8) and 0xFF}.${value and 0xFF}"

    private fun hex16(value: String, field: String): ByteArray {
        val bytes = LanAuth.hexToBytes(value, field)
        require(bytes.size == ProtocolConsts.Lan.PC_ID_BYTES) { "$field 必须是 16 字节" }
        return bytes
    }
}