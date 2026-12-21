package com.fennectools.core.protocol

import java.nio.ByteBuffer
import java.nio.ByteOrder

// AUDIO_* / MIC_* 音频与麦克风消息族。

internal fun encodeAudioCfg(m: FtMessage.AudioCfg): ByteArray {
    check(m.codec == ProtocolConsts.Audio.CODEC_AAC_LC) {
        "AUDIO_CFG codec ${m.codec} 未收录（当前仅 AAC-LC=1）"
    }
    check(m.asc.size in 1..ProtocolConsts.Audio.MAX_ASC_BYTES) {
        "AUDIO_CFG asc ${m.asc.size} 字节越界（1..${ProtocolConsts.Audio.MAX_ASC_BYTES}）"
    }
    check(m.sampleRate > 0) { "AUDIO_CFG sampleRate 必须为正" }
    check(m.channels in 1..2) { "AUDIO_CFG channels ${m.channels} 越界（1..2）" }
    return ByteBuffer.allocate(9 + m.asc.size).order(ByteOrder.LITTLE_ENDIAN)
        .put(m.codec.toByte())
        .putInt(m.sampleRate)
        .put(m.channels.toByte())
        .putShort(m.bitrateKbps.toShort())
        .put(m.asc.size.toByte())
        .put(m.asc)
        .array()
}
internal fun decodeAudioCfg(p: ByteArray): FtMessage {
    requireMin(p, 10) // codec + sampleRate + channels + bitrateKbps + ascLen + asc≥1B
    val codec = p[0].toInt() and 0xFF
    if (codec != ProtocolConsts.Audio.CODEC_AAC_LC) {
        throw ProtocolException("AUDIO_CFG codec $codec 未收录（当前仅 AAC-LC=1）")
    }
    val ascLen = p[8].toInt() and 0xFF
    if (ascLen !in 1..ProtocolConsts.Audio.MAX_ASC_BYTES) {
        throw ProtocolException("AUDIO_CFG ascLen $ascLen 越界（1..${ProtocolConsts.Audio.MAX_ASC_BYTES}）")
    }
    requireLen(p, 9 + ascLen)
    val channels = p[5].toInt() and 0xFF
    if (channels !in 1..2) throw ProtocolException("AUDIO_CFG channels $channels 越界（1..2）")
    return FtMessage.AudioCfg(
        codec = codec,
        sampleRate = ByteBuffer.wrap(p, 1, 4).order(ByteOrder.LITTLE_ENDIAN).int,
        channels = channels,
        bitrateKbps = ByteBuffer.wrap(p, 6, 2).order(ByteOrder.LITTLE_ENDIAN).short.toInt() and 0xFFFF,
        asc = p.copyOfRange(9, 9 + ascLen),
    )
}
/** AUDIO_DATA 编码：[flags=0][data ≤4095B]；空数据帧无意义（连续流靠发送节奏维持）。 */
internal fun encodeAudioData(m: FtMessage.AudioData): ByteArray {
    check(m.data.size in 1..ProtocolConsts.Audio.MAX_DATA_BYTES) {
        "AUDIO_DATA 数据 ${m.data.size} 字节越界（1..${ProtocolConsts.Audio.MAX_DATA_BYTES}）"
    }
    val payload = ByteArray(1 + m.data.size)
    payload[0] = 0x00 // flags 保留位恒 0
    m.data.copyInto(payload, 1)
    return payload
}
internal fun encodeMicCfg(m: FtMessage.MicCfg): ByteArray {
    check(m.codec == ProtocolConsts.Mic.CODEC_AAC_LC) {
        "MIC_CFG codec ${m.codec} 未收录（当前仅 AAC-LC=1）"
    }
    check(m.asc.size in 1..ProtocolConsts.Mic.MAX_ASC_BYTES) {
        "MIC_CFG asc ${m.asc.size} 字节越界（1..${ProtocolConsts.Mic.MAX_ASC_BYTES}）"
    }
    check(m.sampleRate > 0) { "MIC_CFG sampleRate 必须为正" }
    check(m.channels in 1..2) { "MIC_CFG channels ${m.channels} 越界（1..2）" }
    return ByteBuffer.allocate(9 + m.asc.size).order(ByteOrder.LITTLE_ENDIAN)
        .put(m.codec.toByte())
        .putInt(m.sampleRate)
        .put(m.channels.toByte())
        .putShort(m.bitrateKbps.toShort())
        .put(m.asc.size.toByte())
        .put(m.asc)
        .array()
}
internal fun decodeMicCfg(p: ByteArray): FtMessage.MicCfg {
    requireMin(p, 10)
    val codec = p[0].toInt() and 0xFF
    if (codec != ProtocolConsts.Mic.CODEC_AAC_LC) {
        throw ProtocolException("MIC_CFG codec $codec 未收录（当前仅 AAC-LC=1）")
    }
    val ascLen = p[8].toInt() and 0xFF
    if (ascLen !in 1..ProtocolConsts.Mic.MAX_ASC_BYTES) {
        throw ProtocolException("MIC_CFG ascLen $ascLen 越界（1..${ProtocolConsts.Mic.MAX_ASC_BYTES}）")
    }
    requireLen(p, 9 + ascLen)
    val channels = p[5].toInt() and 0xFF
    if (channels !in 1..2) throw ProtocolException("MIC_CFG channels $channels 越界（1..2）")
    val sampleRate = ByteBuffer.wrap(p, 1, 4).order(ByteOrder.LITTLE_ENDIAN).int
    if (sampleRate <= 0) throw ProtocolException("MIC_CFG sampleRate 必须为正")
    return FtMessage.MicCfg(
        codec = codec,
        sampleRate = sampleRate,
        channels = channels,
        bitrateKbps = ByteBuffer.wrap(p, 6, 2).order(ByteOrder.LITTLE_ENDIAN).short.toInt() and 0xFFFF,
        asc = p.copyOfRange(9, 9 + ascLen),
    )
}
/** MIC_DATA 编码：[flags=0][data ≤4095B]；空数据帧无意义。 */
internal fun encodeMicData(m: FtMessage.MicData): ByteArray {
    check(m.data.size in 1..ProtocolConsts.Mic.MAX_DATA_BYTES) {
        "MIC_DATA 数据 ${m.data.size} 字节越界（1..${ProtocolConsts.Mic.MAX_DATA_BYTES}）"
    }
    val payload = ByteArray(1 + m.data.size)
    payload[0] = 0x00
    m.data.copyInto(payload, 1)
    return payload
}
