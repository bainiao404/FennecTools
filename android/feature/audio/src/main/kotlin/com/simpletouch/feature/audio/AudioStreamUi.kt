package com.simpletouch.feature.audio

/**
 * 0.26.0 音频镜像（协议 v1.7 AUDIO_*，docs/protocol.md §4）UI 状态类型与纯计算。
 * 会话级开关不持久化（每次连接默认关闭）；断线由 :app 控制器回落 IDLE。
 */

/** 音频页阶段：IDLE 未开启 → REQUESTING 请求中 → ACTIVE 流送中 → SUSPENDED 挂起(文件互传) → FAILED 失败。 */
enum class AudioPhase {
    IDLE,
    REQUESTING,
    ACTIVE,
    SUSPENDED,
    FAILED,
}

/** 音频流参数展示快照（AUDIO_CFG 载荷）。 */
data class AudioCfgInfo(val codec: Int, val sampleRate: Int, val channels: Int, val bitrateKbps: Int)

/** 音频页整体 UI 状态（:app 控制器经 mainHandler 更新，Compose State 托管）。 */
data class AudioUiState(
    val phase: AudioPhase = AudioPhase.IDLE,
    val message: String? = null,
    val cfg: AudioCfgInfo? = null,
    val framesReceived: Int = 0,
    val frameRate: Int = 0,
    val bufferedMs: Int = 0,
    val underrunCount: Int = 0,
    val droppedFrames: Int = 0,
)

/**
 * 音频缓冲纯计算（JVM 可测）：AAC 一帧=1024 样本的会话参数推导。
 * 预滚=4 帧约 93ms（44.1kHz）；队列容量 16 帧约 371ms（超限丢弃计数，绝不无界堆积——M4 ANR 教训）。
 */
object AudioStreamMath {
    const val QUEUE_CAPACITY = 16
    const val PREROLL_FRAMES = 4
    const val SAMPLES_PER_FRAME = 1024

    /** 预滚样本数（开始播放前至少累积的解码 PCM 样本数）。 */
    fun prerollSamples(): Int = PREROLL_FRAMES * SAMPLES_PER_FRAME

    /** 缓冲毫秒估算：队列 AAC 帧数 + AudioTrack 待播 PCM 帧数 → ms（负值归 0，溢出钳 Int.MAX）。 */
    fun bufferedMs(queueFrames: Int, pendingTrackFrames: Long, sampleRate: Int): Int {
        if (sampleRate <= 0) return 0
        val totalFrames = queueFrames.toLong() * SAMPLES_PER_FRAME + pendingTrackFrames.coerceAtLeast(0)
        val ms = totalFrames * 1000 / sampleRate
        return if (ms > Int.MAX_VALUE) Int.MAX_VALUE else ms.toInt()
    }

    /** 一帧理论时长 ms（一帧=1024 样本；44100Hz≈23ms）。 */
    fun frameDurationMs(sampleRate: Int): Int {
        if (sampleRate <= 0) return 0
        return (SAMPLES_PER_FRAME * 1000L / sampleRate).toInt()
    }
}
