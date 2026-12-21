package com.fennectools.feature.audio

/**
 * 0.33.0 手机麦克风输入（协议 v1.10 MIC_*，docs/protocol.md §4）UI 状态与纯计算。
 * 会话级开关不持久化；断线由 :app 控制器回落 IDLE。编码参数默认 48kHz mono AAC-LC 48kbps。
 */

/** 麦克风阶段：IDLE 未开启 → REQUESTING 编码器启动/等待 CFG → ACTIVE 流送中 → FAILED 失败。 */
enum class MicPhase {
    IDLE,
    REQUESTING,
    ACTIVE,
    FAILED,
}

/** 麦克风编码参数展示快照（MIC_CFG 载荷）。 */
data class MicCfgInfo(
    val codec: Int,
    val sampleRate: Int,
    val channels: Int,
    val bitrateKbps: Int,
    val ascBytes: Int,
)

/** 麦克风区块整体 UI 状态（:app 控制器经 mainHandler 更新，Compose State 托管）。 */
data class MicUiState(
    val phase: MicPhase = MicPhase.IDLE,
    val message: String? = null,
    val cfg: MicCfgInfo? = null,
    val framesSent: Int = 0,
    val bytesSent: Long = 0,
    val frameRate: Int = 0,
    val bufferedMs: Int = 0,
    val underrunCount: Int = 0,
    val droppedFrames: Int = 0,
    /** 输入电平百分比（0..100，sqrt 缩放；仅本机采集侧，不上协议）。 */
    val levelPercent: Int = 0,
)

/** 麦克风纯计算（JVM 可测）：帧时长/码率/电平/AAC ASC 推导（与 PC `AacEncoder.BuildAsc` 同规则）。 */
object MicStreamMath {
    const val SAMPLES_PER_FRAME = 1024

    /** AAC-LC 标准采样率表（频率索引 0–12；ASC 推导用）。 */
    private val ASC_FREQUENCY_TABLE = intArrayOf(
        96000, 88200, 64000, 48000, 44100, 32000, 24000, 22050, 16000, 12000, 11025, 8000, 7350,
    )

    /** 一帧理论时长 ms（48kHz≈21ms）。 */
    fun frameDurationMs(sampleRate: Int): Int {
        if (sampleRate <= 0) return 0
        return (SAMPLES_PER_FRAME * 1000L / sampleRate).toInt()
    }

    /** 理论帧率（帧/s；48kHz≈46）。 */
    fun framesPerSecond(sampleRate: Int): Int {
        if (sampleRate <= 0) return 0
        return sampleRate / SAMPLES_PER_FRAME
    }

    /** 码率 → 字节/s（48kbps≈6000B/s）。 */
    fun bytesPerSecond(bitrateKbps: Int): Int = if (bitrateKbps <= 0) 0 else bitrateKbps * 1000 / 8

    /**
     * AAC-LC AudioSpecificConfig：5bit AOT(2) + 4bit 频率索引 + 4bit 声道数 = 16bit（2 字节）。
     * 编码器未给出 csd-0 时的兜底（与 PC 端 BuildAsc 一致；48k mono=0x11 0x88）。
     */
    fun buildAsc(sampleRate: Int, channels: Int): ByteArray {
        val freqIndex = ASC_FREQUENCY_TABLE.indexOf(sampleRate)
        require(freqIndex >= 0) { "采样率 $sampleRate 不在 AAC 标准频率表内（ASC 无法推导）" }
        require(channels in 1..2) { "声道数 $channels 不支持（1..2）" }
        val asc = (2 shl 11) or (freqIndex shl 7) or (channels shl 3)
        return byteArrayOf((asc shr 8).toByte(), (asc and 0xFF).toByte())
    }

    /** 输入电平百分比：RMS/32768 开方 ×100（16bit PCM；n≤0 返回 0）。 */
    fun levelPercent(pcm: ShortArray, count: Int): Int {
        if (count <= 0) return 0
        var sum = 0.0
        val n = minOf(count, pcm.size)
        for (i in 0 until n) {
            val v = pcm[i].toDouble()
            sum += v * v
        }
        val rms = kotlin.math.sqrt(sum / n)
        val ratio = (rms / 32768.0).coerceIn(0.0, 1.0)
        return (kotlin.math.sqrt(ratio) * 100).toInt().coerceIn(0, 100)
    }
}