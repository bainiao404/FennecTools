package com.fennectools.app

import android.media.MediaCodec
import android.media.MediaFormat
import android.os.Handler
import android.os.Looper
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.fennectools.feature.audio.AudioPhase
import com.fennectools.feature.audio.AudioStreamController
import com.fennectools.feature.audio.AudioUiState
import com.fennectools.core.protocol.ProtocolConsts
import com.fennectools.core.protocol.FtMessage
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.math.PI
import kotlin.math.sin

/**
 * 0.26.0 AudioStreamController 真机用例：
 * ① AAC 往返——设备端 MediaCodec **编码器**现场合成 AAC-LC 流（csd 取编码器输出格式，同真实 PC CFG 路径），
 *    喂入 CFG+DATA → 断言管线进入 ACTIVE、1s STAT 节拍后统计走动（播放链路真跑）；
 * ② AUDIO_STOP 三种 reason 的阶段映射（正常/失败/挂起）；
 * ③ 队列溢出丢弃计数（无 CFG 不建管线 → 容量 16，喂 24 丢 8）；
 * ④ 断线复位回落 IDLE。
 */
@RunWith(AndroidJUnit4::class)
class AudioStreamControllerTest {

    private val instrumentation = InstrumentationRegistry.getInstrumentation()

    private fun newController(sendFn: (FtMessage) -> Boolean = { true }): AudioStreamController =
        AudioStreamController(
            instrumentation.targetContext,
            Handler(Looper.getMainLooper()),
            log = {},
            send = sendFn,
        )

    /** 轮询等待 UI 状态满足谓词（Compose State 快照任意线程可读）。 */
    private fun awaitUi(
        controller: AudioStreamController,
        timeoutMs: Long,
        predicate: (AudioUiState) -> Boolean,
    ): Boolean {
        val deadline = System.currentTimeMillis() + timeoutMs
        while (System.currentTimeMillis() < deadline) {
            if (predicate(controller.ui.value)) return true
            Thread.sleep(50)
        }
        return false
    }

    /**
     * 设备端 AAC-LC 编码器合成 1s 440Hz 正弦 →（AAC 帧列表, ASC）。
     * 输出帧=裸 AAC（无 ADTS），csd-0 与 PC 端 MF 编码器产 ASC 同语义（MediaCodec csd-0 直接可用）。
     */
    private fun encodeSineToAac(
        sampleRate: Int,
        channels: Int,
        bitrateKbps: Int,
        seconds: Int = 1,
    ): Pair<List<ByteArray>, ByteArray> {
        val fmt = MediaFormat.createAudioFormat(MediaFormat.MIMETYPE_AUDIO_AAC, sampleRate, channels)
        fmt.setInteger(MediaFormat.KEY_BIT_RATE, bitrateKbps * 1000)
        fmt.setInteger(MediaFormat.KEY_MAX_INPUT_SIZE, 65536)
        val enc = MediaCodec.createEncoderByType(MediaFormat.MIMETYPE_AUDIO_AAC)
        enc.configure(fmt, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE)
        enc.start()
        val frames = ArrayList<ByteArray>()
        var asc = ByteArray(0)
        val info = MediaCodec.BufferInfo()
        val totalSampleFrames = seconds * sampleRate
        var fed = 0
        var eosSent = false
        var eosDone = false
        while (!eosDone) {
            if (!eosSent) {
                val inIdx = enc.dequeueInputBuffer(10_000)
                if (inIdx >= 0) {
                    val ib = enc.getInputBuffer(inIdx)!!
                    ib.clear()
                    ib.order(ByteOrder.LITTLE_ENDIAN)
                    val bytesPerFrame = channels * 2
                    val canFrames = ib.capacity() / bytesPerFrame
                    val toFeed = minOf(4096, canFrames, totalSampleFrames - fed)
                    if (toFeed > 0) {
                        repeat(toFeed * channels) {
                            val sampleIndex = fed + it / channels
                            val v = (0.5 * Short.MAX_VALUE * sin(2.0 * PI * 440.0 * sampleIndex / sampleRate)).toInt().toShort()
                            ib.putShort(v)
                        }
                        fed += toFeed
                        enc.queueInputBuffer(inIdx, 0, toFeed * bytesPerFrame, 0, 0)
                    } else {
                        enc.queueInputBuffer(inIdx, 0, 0, 0, MediaCodec.BUFFER_FLAG_END_OF_STREAM)
                        eosSent = true
                    }
                }
            }
            val outIdx = enc.dequeueOutputBuffer(info, 10_000)
            when {
                outIdx >= 0 -> {
                    if (info.size > 0 && info.flags and MediaCodec.BUFFER_FLAG_CODEC_CONFIG == 0) {
                        val ob = enc.getOutputBuffer(outIdx)!!
                        frames.add(ByteArray(info.size).also {
                            ob.position(info.offset)
                            ob.get(it)
                        })
                    }
                    enc.releaseOutputBuffer(outIdx, false)
                    if (info.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM != 0) eosDone = true
                }
                outIdx == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED -> {
                    val csd = enc.outputFormat.getByteBuffer("csd-0")
                        ?: error("编码器输出格式缺 csd-0")
                    asc = ByteArray(csd.remaining()).also { csd.get(it) }
                }
            }
        }
        enc.stop()
        enc.release()
        assertTrue("编码器未产出 AAC 帧", frames.isNotEmpty())
        assertTrue("编码器未产出 ASC", asc.isNotEmpty())
        return frames to asc
    }

    @Test
    fun cfg加data进入Active且统计走动() {
        val (aacFrames, asc) = encodeSineToAac(44100, 2, 128)
        val controller = newController()
        try {
            controller.handleFrame(FtMessage.AudioCfg(1, 44100, 2, 128, asc))
            assertTrue("管线未进入 ACTIVE", awaitUi(controller, 5_000) { it.phase == AudioPhase.ACTIVE && it.cfg != null })

            aacFrames.forEach { controller.handleFrame(FtMessage.AudioData(it)) }

            // 1s STAT 节拍后统计走动：全部帧已入队、缓冲估算为正
            assertTrue(
                "framesReceived 未在 8s 内到达 ${aacFrames.size}",
                awaitUi(controller, 8_000) { it.framesReceived == aacFrames.size },
            )
            assertTrue("缓冲估算应为正", awaitUi(controller, 3_000) { it.bufferedMs > 0 })

            controller.handleFrame(FtMessage.AudioStop(ProtocolConsts.Audio.StopReason.NORMAL))
            assertTrue("未回落 IDLE", awaitUi(controller, 3_000) { it.phase == AudioPhase.IDLE })
        } finally {
            controller.onDisconnected()
        }
    }

    @Test
    fun stop_失败映射Failed() {
        val controller = newController()
        try {
            controller.handleFrame(FtMessage.AudioStop(ProtocolConsts.Audio.StopReason.FAILED))
            assertTrue(awaitUi(controller, 2_000) { it.phase == AudioPhase.FAILED && it.message != null })
        } finally {
            controller.onDisconnected()
        }
    }

    @Test
    fun stop_挂起映射Suspended且断线复位Idle() {
        val controller = newController()
        try {
            controller.handleFrame(FtMessage.AudioStop(ProtocolConsts.Audio.StopReason.SUSPENDED))
            assertTrue(awaitUi(controller, 2_000) { it.phase == AudioPhase.SUSPENDED && it.message != null })
            controller.onDisconnected()
            assertTrue(awaitUi(controller, 2_000) { it.phase == AudioPhase.IDLE })
        } finally {
            controller.onDisconnected()
        }
    }

    @Test
    fun 队列溢出丢弃计数_容量16喂24丢8() {
        val controller = newController()
        try {
            // 无 CFG 不建管线：24 帧直接入队 → 容量 16，后 8 帧丢弃并即时同步 UI
            repeat(24) { controller.handleFrame(FtMessage.AudioData(ByteArray(64))) }
            assertTrue(
                awaitUi(controller, 2_000) { it.droppedFrames == 8 && it.framesReceived == 24 },
            )
        } finally {
            controller.onDisconnected()
        }
    }

    @Test
    fun 无效cfg编解码值域防护_设备端解码器拒绝即Failed() {
        // sampleRate=0：MediaFormat 层必抛 IllegalArgumentException → startPipeline 失败 → 管线 FAILED
        // （确定性负例；零 ASC 在部分设备 configure 不拒、仅解码期静默无输出，断言不了 FAILED）
        val controller = newController()
        try {
            controller.handleFrame(FtMessage.AudioCfg(1, 0, 2, 128, ByteArray(2)))
            assertTrue(
                "非法 CFG 应使管线 FAILED",
                awaitUi(controller, 5_000) { it.phase == AudioPhase.FAILED },
            )
        } finally {
            controller.onDisconnected()
        }
    }

    @Test
    fun 等待辅助_超时返回False() {
        val controller = newController()
        try {
            assertEquals(false, awaitUi(controller, 100) { it.phase == AudioPhase.ACTIVE })
        } finally {
            controller.onDisconnected()
        }
    }
}
