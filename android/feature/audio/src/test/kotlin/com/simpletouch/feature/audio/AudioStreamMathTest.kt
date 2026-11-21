package com.simpletouch.feature.audio

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/** AudioStreamMath 纯计算（0.26.0）：预滚/缓冲估算/帧时长的边界行为。 */
class AudioStreamMathTest {

    @Test
    fun `预滚样本数恒为4帧×1024`() {
        assertEquals(4 * 1024, AudioStreamMath.prerollSamples())
    }

    @Test
    fun `帧时长_44100Hz约23ms_48000Hz约21ms`() {
        assertEquals(23, AudioStreamMath.frameDurationMs(44100))
        assertEquals(21, AudioStreamMath.frameDurationMs(48000))
        assertEquals(0, AudioStreamMath.frameDurationMs(0)) // 非法采样率不抛异常回 0
    }

    @Test
    fun `缓冲估算_队列帧数加待播帧数换算毫秒`() {
        // 4 帧队列（4096 样本）@44100 → 4096000/44100 = 92ms（整除截断）
        assertEquals(92, AudioStreamMath.bufferedMs(queueFrames = 4, pendingTrackFrames = 0, sampleRate = 44100))
        // 队列 4 帧 + 待播 1000 帧 → 5096*1000/44100 = 115ms
        assertEquals(115, AudioStreamMath.bufferedMs(4, 1000, 44100))
    }

    @Test
    fun `缓冲估算_负待播钳为0_非法采样率回0_溢出钳Int最大值`() {
        assertEquals(92, AudioStreamMath.bufferedMs(4, -500, 44100))
        assertEquals(0, AudioStreamMath.bufferedMs(4, 0, 0))
        assertEquals(Int.MAX_VALUE, AudioStreamMath.bufferedMs(Int.MAX_VALUE / 1024, Long.MAX_VALUE / 2, 1))
        assertTrue(AudioStreamMath.bufferedMs(0, 0, 44100) >= 0)
    }
}
