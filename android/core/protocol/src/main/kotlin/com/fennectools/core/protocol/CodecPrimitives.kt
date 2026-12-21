package com.fennectools.core.protocol

import java.nio.ByteBuffer
import java.nio.ByteOrder

// 编解码基础写入/读取与 hex/长度校验辅助。

internal fun u16(value: Int): ByteArray =
    ByteBuffer.allocate(2).order(ByteOrder.LITTLE_ENDIAN).putShort(value.toShort()).array()

internal fun u32(value: Int): ByteArray =
    ByteBuffer.allocate(4).order(ByteOrder.LITTLE_ENDIAN).putInt(value).array()

internal fun u64(value: Long): ByteArray =
    ByteBuffer.allocate(8).order(ByteOrder.LITTLE_ENDIAN).putLong(value).array()

internal fun readU16(p: ByteArray, offset: Int): Int =
    ByteBuffer.wrap(p, offset, 2).order(ByteOrder.LITTLE_ENDIAN).short.toInt() and 0xFFFF

internal fun readU32(p: ByteArray, offset: Int): Int =
    ByteBuffer.wrap(p, offset, 4).order(ByteOrder.LITTLE_ENDIAN).int

internal fun readU64(p: ByteArray, offset: Int): Long =
    ByteBuffer.wrap(p, offset, 8).order(ByteOrder.LITTLE_ENDIAN).long

internal fun writeU16(out: java.io.ByteArrayOutputStream, value: Int) {
    out.write(value and 0xFF)
    out.write((value shr 8) and 0xFF)
}
internal fun fragment(fin: Boolean, data: ByteArray): ByteArray {
    val payload = ByteArray(1 + data.size)
    payload[0] = if (fin) 0x01 else 0x00
    data.copyInto(payload, 1)
    return payload
}
/** 16 字节 iconId ↔ 32 位小写 hex（双端缓存键统一小写）。 */
internal fun bytesToHex(bytes: ByteArray): String {
    val sb = StringBuilder(bytes.size * 2)
    for (b in bytes) {
        sb.append(HEX_CHARS[(b.toInt() shr 4) and 0x0F])
        sb.append(HEX_CHARS[b.toInt() and 0x0F])
    }
    return sb.toString()
}
internal fun hexTo16(hex: String, what: String): ByteArray {
    check(hex.length == ProtocolConsts.Taskbar.ICON_ID_BYTES * 2) {
        "$what 必须是 ${ProtocolConsts.Taskbar.ICON_ID_BYTES * 2} 位 hex，实际 ${hex.length} 位"
    }
    val out = ByteArray(ProtocolConsts.Taskbar.ICON_ID_BYTES)
    for (i in out.indices) {
        val hi = hexCharValue(hex[i * 2], what)
        val lo = hexCharValue(hex[i * 2 + 1], what)
        out[i] = ((hi shl 4) or lo).toByte()
    }
    return out
}
internal fun hexCharValue(c: Char, what: String): Int {
    val v = when (c) {
        in '0'..'9' -> c - '0'
        in 'a'..'f' -> c - 'a' + 10
        in 'A'..'F' -> c - 'A' + 10
        else -> throw IllegalArgumentException("$what 含非法 hex 字符 '$c'")
    }
    return v
}
internal fun short2(a: Short, b: Short? = null): ByteArray {
    val n = if (b == null) 2 else 4
    val bb = ByteBuffer.allocate(n).order(ByteOrder.LITTLE_ENDIAN)
    bb.putShort(a)
    b?.let { bb.putShort(it) }
    return bb.array()
}
internal fun long8(v: Long): ByteArray =
    ByteBuffer.allocate(8).order(ByteOrder.LITTLE_ENDIAN).putLong(v).array()

internal fun requireLen(p: ByteArray, expected: Int) {
    check(p.size == expected) { "载荷长度 ${p.size} ≠ 期望 $expected" }
}
internal fun requireLen(p: ByteArray, expected: Int, message: FtMessage): FtMessage {
    requireLen(p, expected)
    return message
}
internal fun requireMin(p: ByteArray, min: Int) {
    check(p.size >= min) { "载荷长度 ${p.size} < 最低 $min" }
}

private val HEX_CHARS = "0123456789abcdef".toCharArray()
