package com.fennectools.feature.audio

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Test

/** 0.33.0 麦克风纯计算（ASC 推导/帧时长/码率/电平）。 */
class MicStreamMathTest {

    @Test
    fun `ASC 48k mono = 11 88`() {
        assertArrayEquals(byteArrayOf(0x11, 0x88.toByte()), MicStreamMath.buildAsc(48000, 1))
    }

    @Test
    fun `ASC 44_1k stereo = 12 10`() {
        assertArrayEquals(byteArrayOf(0x12, 0x10), MicStreamMath.buildAsc(44100, 2))
    }

    @Test
    fun `ASC 16k mono`() {
        assertArrayEquals(byteArrayOf(0x14, 0x08), MicStreamMath.buildAsc(16000, 1))
    }

    @Test
    fun `ASC 非法采样率与声道抛异常`() {
        assertThrows(IllegalArgumentException::class.java) { MicStreamMath.buildAsc(12345, 1) }
        assertThrows(IllegalArgumentException::class.java) { MicStreamMath.buildAsc(48000, 3) }
    }

    @Test
    fun `帧时长与帧率`() {
        assertEquals(21, MicStreamMath.frameDurationMs(48000))
        assertEquals(46, MicStreamMath.framesPerSecond(48000))
        assertEquals(0, MicStreamMath.frameDurationMs(0))
        assertEquals(0, MicStreamMath.framesPerSecond(0))
    }

    @Test
    fun `码率换算字节每秒`() {
        assertEquals(6000, MicStreamMath.bytesPerSecond(48))
        assertEquals(0, MicStreamMath.bytesPerSecond(0))
    }

    @Test
    fun `输入电平百分比`() {
        assertEquals(0, MicStreamMath.levelPercent(ShortArray(480), 0))
        assertEquals(0, MicStreamMath.levelPercent(ShortArray(480), 480))
        // 满幅方波 RMS≈32767（略小于 32768）→ 99%
        assertEquals(99, MicStreamMath.levelPercent(ShortArray(480) { Short.MAX_VALUE }, 480))
        // 半幅 RMS≈16384 → sqrt(0.5)≈70%
        assertEquals(70, MicStreamMath.levelPercent(ShortArray(480) { (Short.MAX_VALUE / 2).toShort() }, 480))
    }

    @Test
    fun `UI 默认状态`() {
        val ui = MicUiState()
        assertEquals(MicPhase.IDLE, ui.phase)
        assertEquals(0, ui.framesSent)
        assertEquals(0, ui.levelPercent)
    }
}