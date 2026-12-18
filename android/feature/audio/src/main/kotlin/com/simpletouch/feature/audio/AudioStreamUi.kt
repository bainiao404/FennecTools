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
 * 预滚=3 帧约 64ms（48kHz）；队列容量 16 帧约 371ms（超限丢弃计数，绝不无界堆积——M4 ANR 教训）。
 *
 * 0.26.1 延迟模型：AudioTrack **缓冲容量≠延迟**——稳态延迟由「预滚液位 + 液位闸门 + 积压裁剪」
 * 决定（容量只是抖动余量，系统钳到 minBuf 也不影响）。两个机制配合把液位钉在目标附近：
 * ①解码器入料液位闸门（控制器侧）：待播液位超 [LEVEL_TARGET_FRAMES] 暂停喂解码器，超限帧
 *   滞留队列——液位被困死在 track 内的路径不存在；
 * ②积压裁剪（控制器侧）：总积压（track 待播 + 队列）超 [TRIM_TARGET_FRAMES] 即丢队列最旧帧
 *   ——钉住上限防随机游走漂移（0.26.0 液位被容量托着恒满 171ms，长会话只会更高）。
 *
 * ★目标值的物理依据（0.26.1 真机 E2E 实测，Xiaomi Pad 5 Pro + Realtek BT）：手机 WiFi **关闭**
 * 时链路到达干净，自然液位带 42–128ms 零欠载零 drop——液位目标 3 帧（64ms）≈观测最坏间隙的
 * 1.5 倍；裁剪上限 5 帧容忍 ±1–2 帧队列瞬时抖动不误裁。手机 WiFi 开启（尤其 2.4GHz）时 BT
 * 到达呈 300ms–1s 级间隙，**任何固定缓冲都扛不住**（0.26.0 的 512ms 缓冲同样断续，0.26.1
 * 各档目标实测均欠载频发）——那是射频环境问题非缓冲问题，诊断见开发期验收归档 _dev/docs/audio-acceptance.md §6。
 * 链路升级（L2CAP CoC 等）后调低本组值即可进一步降延迟。
 */
object AudioStreamMath {
    const val QUEUE_CAPACITY = 16

    /** 预滚帧数：初始液位=启动缓冲，须 ≤ [LEVEL_TARGET_FRAMES]（否则闸门与预滚自相矛盾）。 */
    const val PREROLL_FRAMES = 3

    /** 液位目标（AAC 帧数，闸门用）：3 帧≈64ms（48kHz）稳态 track 待播液位。 */
    const val LEVEL_TARGET_FRAMES = 3

    /** 积压上限（AAC 帧数，裁剪用）：5 帧≈107ms=液位目标+2 帧队列抖动容忍。 */
    const val TRIM_TARGET_FRAMES = 5

    const val SAMPLES_PER_FRAME = 1024

    /** 预滚样本数（开始播放前至少累积的解码 PCM 样本数）。 */
    fun prerollSamples(): Int = PREROLL_FRAMES * SAMPLES_PER_FRAME

    /**
     * 积压裁剪应从队列丢弃的最旧 AAC 帧数：总积压（track 待播 + 队列）超目标时按整帧向上取整，
     * 最多丢空队列（已写入 track 的液位由入料闸门钉住，不在此域内）。
     */
    fun backlogTrimCount(pendingTrackSamples: Long, queueFrames: Int, targetFrames: Int = TRIM_TARGET_FRAMES): Int {
        if (queueFrames <= 0) return 0
        val excess = pendingTrackSamples +
            queueFrames.toLong() * SAMPLES_PER_FRAME -
            targetFrames.toLong() * SAMPLES_PER_FRAME
        if (excess <= 0) return 0
        val frames = ((excess + SAMPLES_PER_FRAME - 1) / SAMPLES_PER_FRAME).coerceAtMost(queueFrames.toLong())
        return frames.toInt()
    }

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
