package com.simpletouch.app

import android.Manifest
import android.content.Context
import android.content.pm.PackageManager
import android.media.AudioFormat
import android.media.AudioRecord
import android.media.MediaCodec
import android.media.MediaCodecInfo
import android.media.MediaFormat
import android.media.MediaRecorder
import android.os.Handler
import android.os.SystemClock
import androidx.compose.runtime.mutableStateOf
import androidx.core.content.ContextCompat
import com.simpletouch.feature.audio.MicCfgInfo
import com.simpletouch.feature.audio.MicPhase
import com.simpletouch.feature.audio.MicStreamMath
import com.simpletouch.feature.audio.MicUiState
import com.simpletouch.protocol.ProtocolConsts
import com.simpletouch.protocol.StMessage
import java.util.concurrent.Executors

/**
 * 0.33.0 手机麦克风输入控制器（协议 v1.10 MIC_*，docs/protocol.md §4）。
 *
 * 线程模型（与 AudioStreamController/FileTransferController 惯例一致，不引入协程）：
 * - 单线程 "simpletouch-mic" 跑完整采集→编码→发送管线：AudioRecord.read(10ms) →
 *   MediaCodec AAC-LC 编码 → 逐帧**阻塞** `send`（LinkConnection.send 阻塞写=天然背压）；
 * - MIC_STAT/MIC_STOP 在 BT 读线程只做状态翻转（不阻塞读循环），UI 经 mainHandler 更新；
 * - 停止由 `running=false` 驱动（read 分块 10ms，最迟 10ms 退出）；finally 发 MIC_REQ(0)、
 *   释放 AudioRecord/MediaCodec 并按失败原因回落 UI。
 *
 * 编码参数：48000Hz mono AAC-LC 48kbps（D2 决策）；csd-0 由编码器给出（取不到时
 * [MicStreamMath.buildAsc] 兜底）；MIC_CFG 必须在首帧 MIC_DATA 之前发出。
 * 会话级开关不持久化；断线/重连回落 IDLE；不申请音频焦点（录音不需要）。
 */
class MicStreamController(
    private val context: Context,
    private val mainHandler: Handler,
    private val log: (String) -> Unit,
    /** 经 SessionController 的当前 RfcommServer 发送；返回 false=链路不可用。 */
    private val send: (StMessage) -> Boolean,
) {
    companion object {
        private const val SAMPLE_RATE = 48000
        private const val CHANNELS = 1
        private const val BITRATE_KBPS = 48
        private const val READ_CHUNK_SAMPLES = 480 // 10ms @48k
        private const val ENCODER_CFG_TIMEOUT_MS = 5_000L
        private const val UI_REFRESH_MS = 200L
        private const val STAT_INTERVAL_MS = 1_000L
    }

    /** 麦克风区块 UI 状态（音频页双区块之一消费）。 */
    val ui = mutableStateOf(MicUiState())

    private val executor = Executors.newSingleThreadExecutor { Thread(it, "simpletouch-mic") }

    @Volatile private var running = false
    @Volatile private var generation = 0
    @Volatile private var forceIdle = false
    @Volatile private var stopReason: Int? = null

    private fun updateUi(transform: (MicUiState) -> MicUiState) {
        mainHandler.post { ui.value = transform(ui.value) }
    }

    // ---- 帧入口（BT 读线程）----

    fun handleFrame(message: StMessage) {
        when (message) {
            is StMessage.MicStat -> updateUi {
                it.copy(
                    bufferedMs = message.bufferedMs,
                    underrunCount = message.underrunCount,
                    droppedFrames = message.droppedFrames,
                )
            }
            is StMessage.MicStop -> {
                log("MIC_STOP reason=${message.reason}")
                stopReason = message.reason
                running = false
            }
            else -> Unit
        }
    }

    // ---- 启停请求（UI 线程入口）----

    fun request(on: Boolean) {
        if (on) {
            if (running) return
            generation++
            val gen = generation
            running = true
            forceIdle = false
            stopReason = null
            ui.value = MicUiState(phase = MicPhase.REQUESTING)
            executor.execute { streamLoop(gen) }
        } else {
            running = false
            generation++
            forceIdle = true
            ui.value = ui.value.copy(
                phase = MicPhase.IDLE, message = null, cfg = null, levelPercent = 0,
            )
        }
    }

    /** 断线/停止监听时由 SessionController 调用：全量复位。 */
    fun onDisconnected() {
        running = false
        generation++
        forceIdle = true
        ui.value = MicUiState()
    }

    // ---- 采集→编码→发送管线（simpletouch-mic 线程）----

    private fun streamLoop(myGen: Int) {
        var record: AudioRecord? = null
        var codec: MediaCodec? = null
        var sentOn = false
        var cfgSent = false
        var lastFailure: String? = null
        var framesSent = 0
        var bytesSent = 0L
        var framesThisSecond = 0
        var lastStatAt = SystemClock.elapsedRealtime()
        var lastUiAt = 0L
        var cfgDeadline = SystemClock.elapsedRealtime() + ENCODER_CFG_TIMEOUT_MS

        try {
            if (ContextCompat.checkSelfPermission(context, Manifest.permission.RECORD_AUDIO)
                != PackageManager.PERMISSION_GRANTED
            ) {
                throw SecurityException("未授予麦克风权限")
            }
            val minBuf = AudioRecord.getMinBufferSize(
                SAMPLE_RATE, AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT,
            )
            check(minBuf > 0) { "AudioRecord minBuf=$minBuf（设备不支持 48k mono PCM16）" }
            val bufferBytes = maxOf(minBuf, READ_CHUNK_SAMPLES * 2 * 4) // ≈40ms
            record = AudioRecord(
                MediaRecorder.AudioSource.MIC,
                SAMPLE_RATE,
                AudioFormat.CHANNEL_IN_MONO,
                AudioFormat.ENCODING_PCM_16BIT,
                bufferBytes,
            )
            check(record.state == AudioRecord.STATE_INITIALIZED) { "AudioRecord 初始化失败" }
            record.startRecording()

            codec = MediaCodec.createEncoderByType(MediaFormat.MIMETYPE_AUDIO_AAC).apply {
                val format = MediaFormat.createAudioFormat(
                    MediaFormat.MIMETYPE_AUDIO_AAC, SAMPLE_RATE, CHANNELS,
                )
                format.setInteger(MediaFormat.KEY_BIT_RATE, BITRATE_KBPS * 1000)
                format.setInteger(
                    MediaFormat.KEY_AAC_PROFILE,
                    MediaCodecInfo.CodecProfileLevel.AACObjectLC,
                )
                format.setInteger(MediaFormat.KEY_MAX_INPUT_SIZE, 16 * 1024)
                configure(format, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE)
                start()
            }

            // 编码器就绪后再请求 PC 开启：失败/无权限路径不会让 PC 空等
            if (!running || myGen != generation) return
            if (!send(StMessage.MicReq(true))) throw IllegalStateException("链路不可用（发送 MIC_REQ 失败）")
            sentOn = true
            android.util.Log.i("SimpleTouchMic", "采集启动 ${SAMPLE_RATE}Hz ${CHANNELS}ch")
            log("MIC 采集启动: ${SAMPLE_RATE}Hz ${CHANNELS}ch AAC-LC ${BITRATE_KBPS}kbps")

            val pcm = ShortArray(READ_CHUNK_SAMPLES)
            val outInfo = MediaCodec.BufferInfo()
            var hint = MicCfgInfo(ProtocolConsts.Mic.CODEC_AAC_LC, SAMPLE_RATE, CHANNELS, BITRATE_KBPS, 2)

            while (running && myGen == generation) {
                val n = record.read(pcm, 0, pcm.size)
                if (n <= 0) {
                    if (n == AudioRecord.ERROR_DEAD_OBJECT) throw IllegalStateException("AudioRecord 失效（设备被占用/拔出）")
                    continue
                }

                // PCM → 编码器输入（10ms 块；编码器按 1024 样本攒帧）
                val inIdx = codec.dequeueInputBuffer(0)
                if (inIdx >= 0) {
                    val input = codec.getInputBuffer(inIdx)
                    if (input != null) {
                        input.clear()
                        val shorts = input.asShortBuffer()
                        val count = minOf(n, shorts.remaining())
                        shorts.put(pcm, 0, count)
                        codec.queueInputBuffer(inIdx, 0, count * 2, 0, 0)
                    } else {
                        codec.queueInputBuffer(inIdx, 0, 0, 0, 0)
                    }
                }

                // 排空编码器输出
                var asc: ByteArray? = null
                while (true) {
                    when (val outIdx = codec.dequeueOutputBuffer(outInfo, 0)) {
                        MediaCodec.INFO_OUTPUT_FORMAT_CHANGED -> {
                            asc = readCsd(codec.outputFormat)
                            if (asc != null) csdCache = asc
                        }
                        MediaCodec.INFO_TRY_AGAIN_LATER -> break
                        else -> {
                            if (outIdx >= 0) {
                                val outBuf = codec.getOutputBuffer(outIdx)
                                if (outBuf != null && outInfo.size > 0) {
                                    outBuf.position(outInfo.offset)
                                    outBuf.limit(outInfo.offset + outInfo.size)
                                    val data = ByteArray(outInfo.size)
                                    outBuf.get(data)
                                    if (outInfo.flags and MediaCodec.BUFFER_FLAG_CODEC_CONFIG != 0) {
                                        asc = data
                                    } else {
                                        val ascBytes = asc ?: csdCache
                                            ?: MicStreamMath.buildAsc(SAMPLE_RATE, CHANNELS)
                                        if (!cfgSent) {
                                            if (!send(
                                                    StMessage.MicCfg(
                                                        ProtocolConsts.Mic.CODEC_AAC_LC,
                                                        SAMPLE_RATE, CHANNELS, BITRATE_KBPS, ascBytes,
                                                    ),
                                                )
                                            ) {
                                                throw IllegalStateException("链路不可用（发送 MIC_CFG 失败）")
                                            }
                                            cfgSent = true
                                            csdCache = ascBytes
                                            hint = hint.copy(ascBytes = ascBytes.size)
                                            val cfg = hint
                                            updateUi {
                                                it.copy(phase = MicPhase.ACTIVE, cfg = cfg, message = null)
                                            }
                                            log("MIC_CFG codec=AAC-LC sr=$SAMPLE_RATE ch=$CHANNELS kbps=$BITRATE_KBPS asc=${ascBytes.size}B")
                                        }
                                        if (!send(StMessage.MicData(data))) {
                                            throw IllegalStateException("链路不可用（发送 MIC_DATA 失败）")
                                        }
                                        framesSent++
                                        framesThisSecond++
                                        bytesSent += data.size
                                    }
                                }
                                codec.releaseOutputBuffer(outIdx, false)
                            } else {
                                break
                            }
                        }
                    }
                }

                val now = SystemClock.elapsedRealtime()
                if (!cfgSent && now > cfgDeadline) {
                    throw IllegalStateException("编码器未在 ${ENCODER_CFG_TIMEOUT_MS / 1000}s 内产出音频帧")
                }
                if (now - lastStatAt >= STAT_INTERVAL_MS) {
                    val elapsed = now - lastStatAt
                    lastStatAt = now
                    val rate = (framesThisSecond * 1000L / elapsed).toInt()
                    framesThisSecond = 0
                    val f = framesSent
                    val b = bytesSent
                    updateUi { it.copy(framesSent = f, bytesSent = b, frameRate = rate) }
                }
                if (now - lastUiAt >= UI_REFRESH_MS) {
                    lastUiAt = now
                    val level = MicStreamMath.levelPercent(pcm, n)
                    val f = framesSent
                    val b = bytesSent
                    updateUi { it.copy(framesSent = f, bytesSent = b, levelPercent = level) }
                }
            }
            log("MIC 采集停止: 共发送 $framesSent 帧 / $bytesSent 字节")
        } catch (e: Exception) {
            lastFailure = e.message ?: e.javaClass.simpleName
            android.util.Log.w("SimpleTouchMic", "采集异常: $lastFailure", e)
            log("MIC 采集异常: $lastFailure")
        } finally {
            // 先通知 PC 停止（幂等；PC 已停时忽略），再释放本地资源
            if (sentOn) {
                send(StMessage.MicReq(false))
            }
            try { codec?.stop() } catch (_: Exception) {}
            try { codec?.release() } catch (_: Exception) {}
            try { record?.stop() } catch (_: Exception) {}
            try { record?.release() } catch (_: Exception) {}
            if (myGen == generation) {
                running = false
                val reason = stopReason
                when {
                    forceIdle -> updateUi { MicUiState() }
                    reason != null -> updateUi {
                        it.copy(phase = MicPhase.FAILED, message = stopMessage(reason), levelPercent = 0)
                    }
                    lastFailure != null -> updateUi {
                        it.copy(phase = MicPhase.FAILED, message = lastFailure, levelPercent = 0)
                    }
                    else -> updateUi { it.copy(phase = MicPhase.IDLE, message = null, cfg = null, levelPercent = 0) }
                }
            }
        }
    }

    @Volatile private var csdCache: ByteArray? = null

    private fun readCsd(format: MediaFormat): ByteArray? = try {
        format.getByteBuffer("csd-0")?.let { bb ->
            val bytes = ByteArray(bb.remaining())
            bb.get(bytes)
            bytes
        }
    } catch (_: Exception) {
        null
    }

    private fun stopMessage(reason: Int): String = when (reason) {
        ProtocolConsts.Mic.StopReason.FAILED ->
            "PC 端麦克风启动失败（未检测到虚拟声卡或 AAC 解码器）"
        ProtocolConsts.Mic.StopReason.CONFLICT ->
            "端点冲突：PC 正把系统声音写入同一虚拟声卡（回环风险）。请切换音频模式或改用另一张虚拟声卡"
        else -> "PC 端已停止麦克风接收"
    }
}