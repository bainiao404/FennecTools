package com.simpletouch.app

import android.content.Context
import android.media.AudioAttributes
import android.media.AudioFocusRequest
import android.media.AudioFormat
import android.media.AudioManager
import android.media.AudioTrack
import android.media.MediaCodec
import android.media.MediaFormat
import android.os.Handler
import android.os.SystemClock
import androidx.compose.runtime.mutableStateOf
import com.simpletouch.feature.audio.AudioCfgInfo
import com.simpletouch.feature.audio.AudioPhase
import com.simpletouch.feature.audio.AudioStreamMath
import com.simpletouch.feature.audio.AudioUiState
import com.simpletouch.protocol.ProtocolConsts
import com.simpletouch.protocol.StMessage
import java.util.concurrent.LinkedBlockingDeque
import java.util.concurrent.atomic.AtomicInteger

/**
 * 0.26.0 音频镜像控制器（协议 v1.7 AUDIO_*，docs/protocol.md §4）。
 *
 * 线程模型（与 RfcommServer/FileTransferController 的 Executors+阻塞写惯例一致，不引入协程）：
 * - AUDIO_* 帧由 SessionController.onFrame 委托到 [handleFrame]（BT 读循环线程）；
 * - AUDIO_DATA 直喂有界 LinkedBlockingDeque（满则丢弃计数，**绝不无界堆积**——M4 ANR 教训）；
 * - 启停请求（[request]）与播放管线（解码+播放循环）共用单线程 "simpletouch-audio" 执行器，
 *   播放循环以 @Volatile [pipelineRunning] 逐次退出，保证队列任务串行可见；
 * - AudioTrack 用 WRITE_NON_BLOCKING 分片写入（阻塞写会在预滚未 play 时死锁循环），
 *   欠载=待播帧数耗尽的上升沿计数；UI 状态一律经 mainHandler 更新。
 *
 * 播放：MediaCodec 同步模式（AAC-LC，csd-0=ASC）→ AudioTrack（USAGE_MEDIA 媒体音量流，
 * 低延迟模式+小缓冲优先——容量≠延迟，稳态延迟由液位决定）；
 * 预滚 3 帧（约 64ms）后 play；**延迟治理（0.26.1）**：入料液位闸门（待播超液位目标 3 帧
 * ≈64ms 暂停喂解码器，超限帧滞留队列）+ 积压裁剪（总积压超上限 5 帧≈107ms 丢队列最旧，
 * 钉住上限防液位漂移）；每秒回发 AUDIO_STAT（缓冲/欠载/丢弃，仅诊断）。
 * 音频焦点：开流 AUDIOFOCUS_GAIN；被永久抢占时自动发 REQ off 停止（不自恢复）。
 * 会话级开关不持久化；断线 [onDisconnected] 全量复位。
 */
class AudioStreamController(
    private val context: Context,
    private val mainHandler: Handler,
    private val log: (String) -> Unit,
    /** 经 SessionController 的当前 RfcommServer 发送；返回 false=链路不可用。 */
    private val send: (StMessage) -> Boolean,
) {

    companion object {
        private const val UNDERRUN_QUIET_LOOPS = 20 // 预滚完成后连续 20 轮无输出（约 100ms+）记一次欠载
        private const val LOOP_IDLE_SLEEP_MS = 5L
        private const val STAT_INTERVAL_MS = 1_000L
    }

    /** 音频页 UI 状态（AudioStreamScreen 消费）。 */
    val ui = mutableStateOf(AudioUiState())

    private val executor = java.util.concurrent.Executors.newSingleThreadExecutor { Thread(it, "simpletouch-audio") }

    /** AAC 帧队列：BT 读线程尾插/首出，解码器输入忙时首插放回（保持帧序）。 */
    private val deque = LinkedBlockingDeque<ByteArray>(AudioStreamMath.QUEUE_CAPACITY)

    // ---- 计数（BT 线程写 / 播放线程与主线程读）----
    private val received = AtomicInteger(0)
    private val dropped = AtomicInteger(0)
    private val underruns = AtomicInteger(0)
    private val frameRateCounter = AtomicInteger(0)

    // ---- 播放管线状态（仅 simpletouch-audio 线程访问；pipelineRunning 跨线程 volatile）----
    @Volatile private var pipelineRunning = false
    private var codec: MediaCodec? = null
    private var track: AudioTrack? = null
    private var focusRequest: AudioFocusRequest? = null
    private var trackSampleRate = 0
    private var trackChannels = 0
    private var writtenFrames = 0L
    private var prerollDone = false
    private var pendingWrite: ByteArray? = null
    private var pendingWriteOffset = 0
    private var quietLoops = 0
    private var inUnderrun = false
    private var lastTrimLogAt = 0L // 仅音频线程访问（裁剪日志限频）

    private fun setUi(update: (AudioUiState) -> AudioUiState) {
        mainHandler.post { ui.value = update(ui.value) }
    }

    // ---- 帧入口（BT 读线程）----

    fun handleFrame(message: StMessage) {
        when (message) {
            is StMessage.AudioCfg -> onCfg(message)
            is StMessage.AudioData -> onData(message)
            is StMessage.AudioStop -> onStop(message)
            else -> Unit
        }
    }

    private fun onData(m: StMessage.AudioData) {
        received.incrementAndGet()
        frameRateCounter.incrementAndGet()
        if (!deque.offerLast(m.data)) {
            dropped.incrementAndGet()
            // 丢弃即时同步 UI（正常统计走 1s STAT 节拍；丢弃是罕见事件，计数可见性优先）
            val d = dropped.get()
            val r = received.get()
            setUi { it.copy(droppedFrames = d, framesReceived = r) }
        }
    }

    private fun onCfg(m: StMessage.AudioCfg) {
        val info = AudioCfgInfo(m.codec, m.sampleRate, m.channels, m.bitrateKbps)
        log("AUDIO_CFG codec=${m.codec} sr=${m.sampleRate} ch=${m.channels} kbps=${m.bitrateKbps} asc=${m.asc.size}B")
        received.set(0)
        dropped.set(0)
        underruns.set(0)
        frameRateCounter.set(0)
        deque.clear()
        executor.execute {
            if (startPipeline(m)) {
                pipelineRunning = true
                setUi {
                    it.copy(
                        phase = AudioPhase.ACTIVE, message = null, cfg = info,
                        framesReceived = 0, frameRate = 0, bufferedMs = 0, underrunCount = 0, droppedFrames = 0,
                    )
                }
                playbackLoop(m.sampleRate, m.channels)
            } else {
                setUi { it.copy(phase = AudioPhase.FAILED, message = "解码器初始化失败（设备不支持该音频格式）") }
            }
        }
    }

    private fun onStop(m: StMessage.AudioStop) {
        pipelineRunning = false
        executor.execute { teardownQuiet() }
        when (m.reason) {
            ProtocolConsts.Audio.StopReason.SUSPENDED -> {
                log("AUDIO_STOP 挂起（PC 文件互传互斥）")
                setUi { it.copy(phase = AudioPhase.SUSPENDED, message = "PC 正在传输文件，音频已暂停；互传结束后自动恢复") }
            }
            ProtocolConsts.Audio.StopReason.FAILED -> {
                log("AUDIO_STOP 失败（PC 端启动/采集异常）")
                setUi { it.copy(phase = AudioPhase.FAILED, message = "PC 端音频启动失败（无音频端点或采集异常）") }
            }
            else -> {
                log("AUDIO_STOP 正常停止")
                setUi { it.copy(phase = AudioPhase.IDLE, message = null, cfg = null) }
            }
        }
    }

    // ---- 启停请求（UI 线程入口）----

    fun request(on: Boolean) {
        // ★先置位（volatile）再入队：播放循环独占单线程 executor，若把 pipelineRunning=false
        //   放在 executor 任务里会永远排队（循环只有在看到 false 后才退出）——UI「停止音频输出」
        //   无响应的真 bug（0.32.0 P3 冒烟抓出；PC 侧 STOP/断线路径原本就在调用线程置位，故不受影响）。
        pipelineRunning = false
        executor.execute {
            if (on) {
                setUi { it.copy(phase = AudioPhase.REQUESTING, message = null) }
            } else {
                teardownQuiet()
                setUi { it.copy(phase = AudioPhase.IDLE, message = null, cfg = null) }
            }
            val ok = send(StMessage.AudioReq(on))
            log("AUDIO_REQ on=$on 发送${if (ok) "成功" else "失败"}")
            if (!ok && on) setUi { it.copy(phase = AudioPhase.FAILED, message = "链路不可用（未连接或发送失败）") }
        }
    }

    /** 断线/停止监听时由 SessionController 调用：全量复位回落 IDLE。 */
    fun onDisconnected() {
        pipelineRunning = false
        executor.execute { teardownQuiet() }
        setUi { it.copy(phase = AudioPhase.IDLE, message = null, cfg = null) }
    }

    // ---- 播放管线（simpletouch-audio 线程）----

    private fun startPipeline(m: StMessage.AudioCfg): Boolean {
        teardownQuiet()
        return try {
            val fmt = MediaFormat.createAudioFormat(MediaFormat.MIMETYPE_AUDIO_AAC, m.sampleRate, m.channels)
            fmt.setInteger(MediaFormat.KEY_MAX_INPUT_SIZE, ProtocolConsts.Audio.MAX_DATA_BYTES)
            fmt.setByteBuffer("csd-0", java.nio.ByteBuffer.wrap(m.asc))
            codec = MediaCodec.createDecoderByType(MediaFormat.MIMETYPE_AUDIO_AAC).apply {
                configure(fmt, null, null, 0)
                start()
            }
            requestFocus()
            writtenFrames = 0
            prerollDone = false
            pendingWrite = null
            quietLoops = 0
            inUnderrun = false
            lastTrimLogAt = 0
            trackSampleRate = 0
            trackChannels = 0
            true
        } catch (e: Exception) {
            log("解码器初始化失败: ${e.message}")
            teardownQuiet()
            false
        }
    }

    private fun requestFocus() {
        val am = context.getSystemService(Context.AUDIO_SERVICE) as AudioManager
        val req = AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
            .setAudioAttributes(
                AudioAttributes.Builder()
                    .setUsage(AudioAttributes.USAGE_MEDIA)
                    .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC)
                    .build(),
            )
            .setOnAudioFocusChangeListener { change ->
                if (change == AudioManager.AUDIOFOCUS_LOSS) {
                    // 永久丢失（本地播放器抢占）：自动停镜像（不自恢复，用户重开）
                    log("音频焦点被系统永久抢占，自动停止镜像")
                    request(false)
                    setUi { it.copy(phase = AudioPhase.IDLE, message = "音频焦点被系统抢占，已自动停止") }
                }
            }
            .build()
        focusRequest = req
        val result = am.requestAudioFocus(req)
        if (result != AudioManager.AUDIOFOCUS_REQUEST_GRANTED) log("音频焦点请求未授予（result=$result），继续播放")
    }

    private fun playbackLoop(cfgSampleRate: Int, cfgChannels: Int) {
        val inInfo = MediaCodec.BufferInfo()
        val outInfo = MediaCodec.BufferInfo()
        var lastStatAt = 0L
        try {
            while (pipelineRunning) {
                val activeCodec = codec ?: break

                // 0) 延迟治理·积压裁剪（0.26.1，预滚完成后生效）：总积压（track 待播+队列）超上限
                //    丢队列最旧整帧，液位钉在目标附近防随机游走漂移；丢弃的正是「迟到的过去」。
                if (prerollDone) {
                    val trim = AudioStreamMath.backlogTrimCount(pendingFrames(), deque.size)
                    if (trim > 0) {
                        repeat(trim) { deque.pollFirst() }
                        dropped.addAndGet(trim)
                        val now = SystemClock.elapsedRealtime()
                        if (now - lastTrimLogAt >= 1_000) { // 限频 1s：坏链路下逐帧裁剪会刷屏
                            lastTrimLogAt = now
                            log("积压裁剪：累计丢 ${dropped.get()} 帧（总积压超 ${AudioStreamMath.TRIM_TARGET_FRAMES} 帧上限）")
                        }
                    }
                }

                // 0') pendingWrite 续写（WRITE_NON_BLOCKING 部分写恢复：缓冲满时保持暂存，释放后续写；
                //    无此路径部分写一旦发生管线即永久卡死——E2E 实测 drop 47/s 恒增抓出）
                val pw = pendingWrite
                val tResume = track
                if (pw != null && tResume != null) {
                    val n = tResume.write(pw, pendingWriteOffset, pw.size - pendingWriteOffset, AudioTrack.WRITE_NON_BLOCKING)
                    if (n > 0) {
                        writtenFrames += (n / (2 * maxOf(trackChannels, 1)))
                        pendingWriteOffset += n
                        if (pendingWriteOffset >= pw.size) {
                            pendingWrite = null
                            pendingWriteOffset = 0
                        }
                    }
                    if (!prerollDone && writtenFrames >= AudioStreamMath.prerollSamples()) {
                        tResume.play()
                        prerollDone = true
                        log("音频播放开始（预滚 ${AudioStreamMath.prerollSamples()} 样本）")
                    }
                }

                // 1) 队列 → 解码器输入（解码器忙则放回队首，保帧序；有未写完数据时暂停入队=背压；
                //    液位闸门：预滚完成后待播超液位目标暂停入料，超限帧滞留队列交给 0) 裁剪——
                //    液位困死 track 的路径不存在；预滚积累期豁免（否则预滚永远凑不满死锁））
                if (pendingWrite == null && deque.isNotEmpty() &&
                    (!prerollDone || pendingFrames() <= AudioStreamMath.LEVEL_TARGET_FRAMES * AudioStreamMath.SAMPLES_PER_FRAME)
                ) {
                    val data = deque.pollFirst()
                    if (data != null) {
                        val inIdx = activeCodec.dequeueInputBuffer(0)
                        if (inIdx >= 0) {
                            val ib = activeCodec.getInputBuffer(inIdx)
                            if (ib != null && ib.capacity() >= data.size) {
                                ib.clear()
                                ib.put(data)
                                activeCodec.queueInputBuffer(inIdx, 0, data.size, 0, 0)
                            } else {
                                dropped.incrementAndGet() // 输入缓冲异常偏小，丢帧兜底
                            }
                        } else {
                            deque.offerFirst(data)
                        }
                    }
                }

                // 2) 解码器输出 → AudioTrack（WRITE_NON_BLOCKING 分片，防预滚未 play 时死锁）
                if (pendingWrite == null) {
                    val outIdx = activeCodec.dequeueOutputBuffer(outInfo, 0)
                    when {
                        outIdx >= 0 -> {
                            quietLoops = 0
                            inUnderrun = false
                            val ob = activeCodec.getOutputBuffer(outIdx)
                            if (ob != null && outInfo.size > 0) {
                                val pcm = ByteArray(outInfo.size)
                                ob.position(outInfo.offset)
                                ob.get(pcm)
                                ensureTrack(cfgSampleRate, cfgChannels, activeCodec.outputFormat)
                                val t = track
                                if (t != null) {
                                    val n = t.write(pcm, 0, pcm.size, AudioTrack.WRITE_NON_BLOCKING)
                                    writtenFrames += (n / (2 * maxOf(trackChannels, 1))) // 只计实际写入（部分写进 pendingWrite）
                                    if (n < pcm.size) {
                                        pendingWrite = pcm
                                        pendingWriteOffset = n
                                    }
                                    if (!prerollDone && writtenFrames >= AudioStreamMath.prerollSamples()) {
                                        t.play()
                                        prerollDone = true
                                        log("音频播放开始（预滚 ${AudioStreamMath.prerollSamples()} 样本）")
                                    }
                                }
                            }
                            activeCodec.releaseOutputBuffer(outIdx, false)
                        }
                        outIdx == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED -> quietLoops = 0
                        else -> quietLoops++
                    }
                }

                // 3) 欠载检测：预滚完成后连续多轮无任何输出（队列+解码器+播放全枯竭）记一次
                if (prerollDone && quietLoops >= UNDERRUN_QUIET_LOOPS && !inUnderrun) {
                    underruns.incrementAndGet()
                    inUnderrun = true
                }

                // 4) 每秒 STAT + UI 统计
                val now = SystemClock.elapsedRealtime()
                if (prerollDone && now - lastStatAt >= STAT_INTERVAL_MS) {
                    val interval = if (lastStatAt == 0L) STAT_INTERVAL_MS else now - lastStatAt
                    lastStatAt = now
                    val pending = pendingFrames()
                    val buffered = AudioStreamMath.bufferedMs(deque.size, pending, trackSampleRate.takeIf { it > 0 } ?: cfgSampleRate)
                    val rate = (frameRateCounter.getAndSet(0) * 1000 / interval).toInt()
                    val r = received.get()
                    val d = dropped.get()
                    val u = underruns.get()
                    val b = buffered
                    send(StMessage.AudioStat(buffered, u, d))
                    setUi { it.copy(framesReceived = r, frameRate = rate, bufferedMs = b, underrunCount = u, droppedFrames = d) }
                }

                // 5) 节奏：有待写数据/队列/输出时全速，否则小睡防空转
                val idle = pendingWrite == null && deque.isEmpty() && quietLoops > 0
                if (idle) Thread.sleep(LOOP_IDLE_SLEEP_MS)
            }
        } catch (e: Exception) {
            log("音频播放循环异常: ${e.message}")
            // 播放中途崩溃必须上浮 FAILED（停留 ACTIVE=死管线假活，E2E 负例抓出）
            setUi { it.copy(phase = AudioPhase.FAILED, message = "音频播放异常，已停止（${e.message ?: "未知错误"}）") }
        } finally {
            teardownQuiet()
        }
    }

    /**
     * 首次输出/格式变化时按**解码器输出格式**（权威）建 AudioTrack。
     * 0.26.1 延迟优化：先请求小缓冲（预滚 3 帧≈64ms）+ PERFORMANCE_MODE_LOW_LATENCY 争 fast-track
     * （低延迟模式仅在小缓冲下被系统接受）；系统拒绝/钳制时回退 minBuf 大容量——**容量≠延迟**
     * （延迟模型见 AudioStreamMath KDoc）：稳态液位由入料闸门+积压裁剪钉住，容量只是抖动余量。
     */
    private fun ensureTrack(cfgSampleRate: Int, cfgChannels: Int, outputFormat: MediaFormat) {
        val sr = outputFormat.getInteger(MediaFormat.KEY_SAMPLE_RATE)
        val ch = outputFormat.getInteger(MediaFormat.KEY_CHANNEL_COUNT)
        if (track != null && sr == trackSampleRate && ch == trackChannels) return
        track?.release()
        val channelMask = if (ch == 1) AudioFormat.CHANNEL_OUT_MONO else AudioFormat.CHANNEL_OUT_STEREO
        val prerollBytes = AudioStreamMath.prerollSamples() * 2 * ch
        var t = buildTrack(sr, channelMask, prerollBytes)
        if (t == null || t.state != AudioTrack.STATE_INITIALIZED) {
            t?.release()
            val minBuf = AudioTrack.getMinBufferSize(sr, channelMask, AudioFormat.ENCODING_PCM_16BIT)
            t = buildTrack(sr, channelMask, maxOf(minBuf, prerollBytes))
            checkNotNull(t) { "AudioTrack 创建失败（minBuf=$minBuf）" }
        }
        track = t
        trackSampleRate = sr
        trackChannels = ch
        log("AudioTrack 就绪：${sr}Hz ${ch}ch capacity=${t.bufferCapacityInFrames}帧（请求 $prerollBytes 字节；" +
            "配置 ${cfgSampleRate}Hz/${cfgChannels}ch）")
    }

    /** AudioTrack 构建单次尝试（Builder 失败抛异常→null，交调用方回退）。 */
    private fun buildTrack(sampleRate: Int, channelMask: Int, bufferBytes: Int): AudioTrack? = try {
        AudioTrack.Builder()
            .setAudioAttributes(
                AudioAttributes.Builder()
                    .setUsage(AudioAttributes.USAGE_MEDIA)
                    .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC)
                    .build(),
            )
            .setAudioFormat(
                AudioFormat.Builder()
                    .setSampleRate(sampleRate)
                    .setChannelMask(channelMask)
                    .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                    .build(),
            )
            .setBufferSizeInBytes(bufferBytes)
            .setTransferMode(AudioTrack.MODE_STREAM)
            .setPerformanceMode(AudioTrack.PERFORMANCE_MODE_LOW_LATENCY)
            .build()
    } catch (e: Exception) {
        log("AudioTrack 创建失败（buffer=$bufferBytes）：${e.message}")
        null
    }

    /** AudioTrack 待播帧数（已写入 - 已播出）；track 未就绪按 0。 */
    private fun pendingFrames(): Long {
        val t = track ?: return 0
        return (writtenFrames - t.playbackHeadPosition).coerceAtLeast(0)
    }

    private fun teardownQuiet() {
        pipelineRunning = false
        try { codec?.stop() } catch (_: Exception) {}
        try { codec?.release() } catch (_: Exception) {}
        codec = null
        try { track?.pause() } catch (_: Exception) {}
        try { track?.flush() } catch (_: Exception) {}
        try { track?.release() } catch (_: Exception) {}
        track = null
        focusRequest?.let {
            try {
                (context.getSystemService(Context.AUDIO_SERVICE) as AudioManager).abandonAudioFocusRequest(it)
            } catch (_: Exception) {}
        }
        focusRequest = null
        deque.clear()
        pendingWrite = null
        pendingWriteOffset = 0
        prerollDone = false
        inUnderrun = false
        quietLoops = 0
    }
}
