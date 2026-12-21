package com.fennectools.core.audio

import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioTrack
import android.os.SystemClock
import kotlin.math.PI
import kotlin.math.sin

/**
 * 0.33.0 麦克风 E2E 自动化专用：手机扬声器播放 1 kHz 正弦（3 s），供 PC 侧
 * `--mic-record` 录 CABLE Output 后做 RMS/主频断言。仅由 `-e auto_mic_tone true`
 * 触发，不进入正常用户路径。
 */
object MicTonePlayer {
    private const val SAMPLE_RATE = 48000
    private const val CHUNK = 480 // 10ms

    @Volatile private var playing = false

    fun playAsync(durationMs: Int = 3000, freqHz: Double = 1000.0) {
        if (playing) return
        playing = true
        Thread({
            var track: AudioTrack? = null
            try {
                val minBuf = AudioTrack.getMinBufferSize(
                    SAMPLE_RATE, AudioFormat.CHANNEL_OUT_MONO, AudioFormat.ENCODING_PCM_16BIT,
                )
                track = AudioTrack.Builder()
                    .setAudioAttributes(
                        AudioAttributes.Builder()
                            .setUsage(AudioAttributes.USAGE_MEDIA)
                            .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                            .build(),
                    )
                    .setAudioFormat(
                        AudioFormat.Builder()
                            .setSampleRate(SAMPLE_RATE)
                            .setChannelMask(AudioFormat.CHANNEL_OUT_MONO)
                            .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                            .build(),
                    )
                    .setBufferSizeInBytes(maxOf(minBuf, CHUNK * 2 * 4))
                    .setTransferMode(AudioTrack.MODE_STREAM)
                    .build()
                track.play()
                android.util.Log.i("FennecToolsMic", "tone start 1kHz ${durationMs}ms ${SAMPLE_RATE}Hz")
                val pcm = ShortArray(CHUNK)
                val start = SystemClock.elapsedRealtime()
                var sampleCursor = 0L
                while (SystemClock.elapsedRealtime() - start < durationMs) {
                    for (i in pcm.indices) {
                        val t = (sampleCursor + i) / SAMPLE_RATE.toDouble()
                        pcm[i] = (sin(2 * PI * freqHz * t) * 0.6 * Short.MAX_VALUE).toInt().toShort()
                    }
                    track.write(pcm, 0, pcm.size)
                    sampleCursor += pcm.size
                }
            } catch (_: Exception) {
                // 自动化路径失败静默：PC 侧录音断言会发现无音频
            } finally {
                try { track?.stop() } catch (_: Exception) {}
                try { track?.release() } catch (_: Exception) {}
                playing = false
            }
        }, "simpletouch-mic-tone").start()
    }
}