package com.fennectools.feature.audio

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/** AudioStreamMath 纯计算（0.26.0/0.26.1）：预滚/缓冲估算/帧时长/积压裁剪的边界行为。 */
class AudioStreamMathTest {

    @Test
    fun `预滚样本数恒为3帧×1024`() {
        assertEquals(3 * 1024, AudioStreamMath.prerollSamples())
    }

    @Test
    fun `积压裁剪_稳态不触发`() {
        // 稳态：液位 3 帧（闸门）+ 队列瞬时 2 帧 = 目标 5 帧 → 不裁
        assertEquals(0, AudioStreamMath.backlogTrimCount(pendingTrackSamples = 3072, queueFrames = 2))
        // 队列空恒不裁（液位由入料闸门钉住）
        assertEquals(0, AudioStreamMath.backlogTrimCount(pendingTrackSamples = 10_000, queueFrames = 0))
    }

    @Test
    fun `积压裁剪_突发超限丢最旧整帧_最多丢空队列`() {
        // 突发 10 帧：总积压 3072+10240-5120=8192 → 丢 8 帧（≤队列 10）
        assertEquals(8, AudioStreamMath.backlogTrimCount(pendingTrackSamples = 3072, queueFrames = 10))
        // 队列 4 帧：3072+4096-5120=2048 → 丢 2 帧（钳到队列 4）
        assertEquals(2, AudioStreamMath.backlogTrimCount(pendingTrackSamples = 3072, queueFrames = 4))
        // 恰好不超：3072+2048-5120=0 → 0
        assertEquals(0, AudioStreamMath.backlogTrimCount(pendingTrackSamples = 3072, queueFrames = 2))
    }

    @Test
    fun `积压裁剪_负待播按实值计_目标帧数可调`() {
        // head 领先的负液位按实值参与（不 coerce）：目标 4 帧 → -100+5120-4096=924 → 丢 1 帧
        assertEquals(1, AudioStreamMath.backlogTrimCount(pendingTrackSamples = -100, queueFrames = 5, targetFrames = 4))
        // 自定义目标 2 帧：2048+1024-2048=1024 → 丢 1
        assertEquals(1, AudioStreamMath.backlogTrimCount(pendingTrackSamples = 2048, queueFrames = 1, targetFrames = 2))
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
