package com.fennectools.core.protocol

import java.nio.ByteBuffer
import java.nio.ByteOrder

// LAN_INFO 消息族与点分 IPv4 辅助。

internal fun encodeLanInfo(m: FtMessage.LanInfo): ByteArray {
    val allowed = ProtocolConsts.Lan.FLAG_LISTENING or ProtocolConsts.Lan.FLAG_PAIRING_ENABLED
    check(m.flags and allowed.inv() == 0) {
        "LAN_INFO flags 保留位非 0: 0x${m.flags.toString(16)}"
    }
    val listening = m.flags and ProtocolConsts.Lan.FLAG_LISTENING != 0
    if (listening) {
        check(m.port in 1..0xFFFF) { "LAN_INFO 监听中 port ${m.port} 越界（1..65535）" }
        check(m.addresses.size in 1..ProtocolConsts.Lan.MAX_ADDRESSES) {
            "LAN_INFO 地址数 ${m.addresses.size} 越界（监听中 1..${ProtocolConsts.Lan.MAX_ADDRESSES}）"
        }
    } else {
        check(m.port == 0 && m.addresses.isEmpty()) {
            "LAN_INFO 未监听时 port 必须为 0 且地址为空"
        }
    }
    val pcId = hexTo16(m.pcId, "LAN_INFO pcId")
    val name = m.name.toByteArray(Charsets.UTF_8)
    check(name.size <= ProtocolConsts.Lan.MAX_NAME_BYTES) {
        "LAN_INFO 名称 ${name.size} 字节超上限 ${ProtocolConsts.Lan.MAX_NAME_BYTES}"
    }
    val addrs = m.addresses.map { ipv4ToBytes(it, "LAN_INFO address") }
    val out = ByteArray(21 + name.size + 4 * addrs.size)
    out[0] = m.flags.toByte()
    out[1] = (m.port and 0xFF).toByte()
    out[2] = ((m.port shr 8) and 0xFF).toByte()
    pcId.copyInto(out, 3)
    out[19] = name.size.toByte()
    name.copyInto(out, 20)
    out[20 + name.size] = addrs.size.toByte()
    addrs.forEachIndexed { i, addr -> addr.copyInto(out, 21 + name.size + i * 4) }
    return out
}
internal fun decodeLanInfo(p: ByteArray): FtMessage.LanInfo {
    requireMin(p, 21)
    val flags = p[0].toInt() and 0xFF
    val allowed = ProtocolConsts.Lan.FLAG_LISTENING or ProtocolConsts.Lan.FLAG_PAIRING_ENABLED
    if (flags and allowed.inv() != 0) {
        throw ProtocolException("LAN_INFO flags 保留位非 0: 0x${flags.toString(16)}")
    }
    val port = readU16(p, 1)
    val nameLen = p[19].toInt() and 0xFF
    if (nameLen > ProtocolConsts.Lan.MAX_NAME_BYTES) {
        throw ProtocolException("LAN_INFO nameLen $nameLen 超上限 ${ProtocolConsts.Lan.MAX_NAME_BYTES}")
    }
    if (p.size < 21 + nameLen) throw ProtocolException("LAN_INFO 载荷在 addrCount 前截断")
    val count = p[20 + nameLen].toInt() and 0xFF
    if (count > ProtocolConsts.Lan.MAX_ADDRESSES) {
        throw ProtocolException("LAN_INFO addrCount $count 超上限 ${ProtocolConsts.Lan.MAX_ADDRESSES}")
    }
    if (p.size != 21 + nameLen + count * 4) {
        throw ProtocolException("LAN_INFO 载荷长度 ${p.size} ≠ 期望 ${21 + nameLen + count * 4}")
    }
    val listening = flags and ProtocolConsts.Lan.FLAG_LISTENING != 0
    if (listening) {
        if (port == 0) throw ProtocolException("LAN_INFO 监听中 port 不能为 0")
        if (count == 0) throw ProtocolException("LAN_INFO 监听中至少需要 1 个地址")
    } else if (port != 0 || count != 0) {
        throw ProtocolException("LAN_INFO 未监听时 port 必须为 0 且地址为空")
    }
    val addresses = List(count) { bytesToIpv4(p, 21 + nameLen + it * 4) }
    return FtMessage.LanInfo(
        flags = flags,
        port = port,
        pcId = bytesToHex(p.copyOfRange(3, 3 + ProtocolConsts.Lan.PC_ID_BYTES)),
        name = String(p, 20, nameLen, Charsets.UTF_8),
        addresses = addresses,
    )
}
/** 严格解析点分 IPv4（4 段 0..255）；产出 4B。 */
internal fun ipv4ToBytes(value: String, what: String): ByteArray {
    val parts = value.split('.')
    require(parts.size == 4) { "$what 不是点分 IPv4: $value" }
    return ByteArray(4) { i ->
        val part = parts[i]
        require(part.isNotEmpty() && part.length <= 3 && part.all { it in '0'..'9' }) {
            "$what 不是点分 IPv4: $value"
        }
        val n = part.toInt()
        require(n in 0..255) { "$what 不是点分 IPv4: $value" }
        n.toByte()
    }
}
internal fun bytesToIpv4(p: ByteArray, offset: Int): String =
    "${p[offset].toInt() and 0xFF}.${p[offset + 1].toInt() and 0xFF}." +
        "${p[offset + 2].toInt() and 0xFF}.${p[offset + 3].toInt() and 0xFF}"
