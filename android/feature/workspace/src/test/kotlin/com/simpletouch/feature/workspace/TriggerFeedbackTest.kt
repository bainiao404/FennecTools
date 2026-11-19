package com.simpletouch.feature.workspace

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * 触发反馈值对象单测（纯 JVM，0.18.0）：ResourceRef 类型化标识的解析/序列化、
 * TriggerFeedback 归一化——替代旧三处 `(String?, Float?)` 双参回调的同构语义。
 */
class TriggerFeedbackTest {

    // ---------- ResourceRef.parse / toTag ----------

    @Test
    fun `builtin 标识往返`() {
        val ref = ResourceRef.parse("builtin:ding")
        assertEquals(ResourceRef.Builtin("ding"), ref)
        assertEquals("builtin:ding", ref!!.toTag())
    }

    @Test
    fun `file 标识往返`() {
        val ref = ResourceRef.parse("file:我的音效.mp3")
        assertEquals(ResourceRef.File("我的音效.mp3"), ref)
        assertEquals("file:我的音效.mp3", ref!!.toTag())
    }

    @Test
    fun `畸形标识解析为 null`() {
        assertNull(ResourceRef.parse(null))
        assertNull(ResourceRef.parse(""))
        assertNull(ResourceRef.parse("   "))
        assertNull(ResourceRef.parse("builtin:"))     // 缺段
        assertNull(ResourceRef.parse("file:"))        // 缺段
        assertNull(ResourceRef.parse("weird:x"))      // 未知前缀
        assertNull(ResourceRef.parse("null"))         // v3 JSONObject.NULL 的 optString 产物
    }

    @Test
    fun `两通道标识语法同构_语义由使用方目录区分`() {
        // 同一 ResourceRef 类型承载音效/图标/震动三通道（0.18.0 收敛三处前缀常量重复）
        assertEquals(ResourceRef.Builtin("ding"), ResourceRef.parse("builtin:ding"))
        assertEquals(ResourceRef.Builtin("tick"), ResourceRef.parse("builtin:tick"))
        assertEquals(ResourceRef.Builtin("volume_up"), ResourceRef.parse("builtin:volume_up"))
    }

    // ---------- TriggerFeedback ----------

    @Test
    fun `默认反馈两通道均空`() {
        val empty = TriggerFeedback()
        assertTrue(empty.isEmpty)
        assertNull(empty.sound)
        assertNull(empty.soundGain)
        assertNull(empty.vibration)
        assertNull(empty.vibeGain)
    }

    @Test
    fun `单通道配置不判空`() {
        assertTrue(!TriggerFeedback(sound = ResourceRef.Builtin("ding")).isEmpty)
        assertTrue(!TriggerFeedback(vibration = ResourceRef.Builtin("tick")).isEmpty)
    }

    @Test
    fun `normalized 钳制增益到0到1_null保留`() {
        val f = TriggerFeedback(soundGain = 1.5f, vibeGain = -0.2f).normalized()
        assertEquals(1f, f.soundGain!!, 1e-4f)
        assertEquals(0f, f.vibeGain!!, 1e-4f)
        val g = TriggerFeedback(soundGain = 0.7f, vibeGain = 0.3f).normalized()
        assertEquals(0.7f, g.soundGain!!, 1e-4f)
        assertEquals(0.3f, g.vibeGain!!, 1e-4f)
        assertNull(TriggerFeedback().normalized().soundGain)
    }

    @Test
    fun `两通道独立_改一不动二`() {
        val base = TriggerFeedback(
            sound = ResourceRef.Builtin("ding"),
            soundGain = 0.5f,
            vibration = ResourceRef.Builtin("tick"),
            vibeGain = 0.6f,
        )
        val soundOnly = base.copy(vibration = null, vibeGain = null)
        assertEquals(ResourceRef.Builtin("ding"), soundOnly.sound)
        assertEquals(0.5f, soundOnly.soundGain!!, 1e-4f)
        assertNull(soundOnly.vibration)
        assertFalse(soundOnly.isEmpty)
    }
}
