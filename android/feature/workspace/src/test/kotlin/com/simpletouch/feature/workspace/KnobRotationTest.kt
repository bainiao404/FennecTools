package com.simpletouch.feature.workspace

import kotlin.math.PI
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * 旋钮旋转纯逻辑单测（纯 JVM，0.12.0）：角度差 wrap、按灵敏度步进触发、余量向 0 回收。
 *
 * 「抬手重置当前段弧度」是手势层语义（acc 为手势局部状态，up 即丢弃），
 * 由 androidTest 双手势用例覆盖；本文件覆盖可纯函数化的数学行为。
 */
class KnobRotationTest {

    private val step = degreesToRadians(15f)
    private fun deg(d: Float) = degreesToRadians(d)

    // ---------- wrapAngleDelta ----------

    @Test
    fun `wrap 小角度直通`() {
        assertEquals(0.1f, wrapAngleDelta(0.1f), 1e-6f)
        assertEquals(-0.1f, wrapAngleDelta(-0.1f), 1e-6f)
    }

    @Test
    fun `wrap 跨正负180度边界取短弧`() {
        // +179° → -179°：指针继续顺时针真实差 +2°，而非倒退 358°
        assertEquals(deg(2f), wrapAngleDelta(deg(-179f) - deg(179f)), 1e-4f)
        // -179° → +179°：逆时针真实差 -2°
        assertEquals(deg(-2f), wrapAngleDelta(deg(179f) - deg(-179f)), 1e-4f)
    }

    @Test
    fun `wrap 大于360度的差先取模再收窄`() {
        // +370° 等价 +10°
        assertEquals(deg(10f), wrapAngleDelta(deg(370f)), 1e-4f)
        // 720° 整圈等价 0
        assertEquals(0f, wrapAngleDelta(deg(720f)), 1e-4f)
    }

    // ---------- knobStep ----------

    @Test
    fun `逐事件累积_过阈值触发一格`() {
        // 6 次移动事件、每次恰好 15° → 6 格，余量收敛在阈值内
        var acc = 0f
        var triggers = 0
        repeat(6) {
            val r = knobStep(acc, step, step)
            acc = r.acc
            triggers += r.triggers
        }
        assertEquals(6, triggers)
        assertTrue("余量不应超出阈值", acc < step)
    }

    @Test
    fun `单事件巨幅旋转一次算清多格`() {
        // 单次 move 事件扫过 100°：15°/格 → 6 格 + 10° 余量
        val r = knobStep(0f, deg(100f), step)
        assertEquals(6, r.triggers)
        assertEquals(deg(10f), r.acc, 1e-3f)
    }

    @Test
    fun `反向旋转清账_净触发归零`() {
        // 顺时针 100°（6 格）后再逆时针 100°：净 0 格、余量回 0 附近
        val r1 = knobStep(0f, deg(100f), step)
        val r2 = knobStep(r1.acc, deg(-100f), step)
        assertEquals(0, r1.triggers + r2.triggers)
        assertEquals(0f, r2.acc, 1e-3f)
    }

    @Test
    fun `浮点余量跨事件保留_不足一格不触发`() {
        // 20°（1 格 + 5° 余量）再 12°：余量累计 17° 过第二格，剩 2° 带入下段
        val r1 = knobStep(0f, deg(20f), step)
        assertEquals(1, r1.triggers)
        val r2 = knobStep(r1.acc, deg(12f), step)
        assertEquals(1, r2.triggers)
        assertEquals(deg(2f), r2.acc, 1e-3f)
    }

    @Test
    fun `余量恒向0回收_反复巨幅输入不发散`() {
        // 0.4.1 双指滚动死循环教训：任何输入序列下 acc 必须收敛在 (-step, step)
        var acc = 0f
        val deltas = listOf(deg(359f), deg(-359f), deg(2f * PI.toFloat()), deg(0.5f), deg(-200f))
        repeat(200) { i ->
            val r = knobStep(acc, deltas[i % deltas.size], step)
            acc = r.acc
            assertTrue("acc=$acc 必须收敛在阈值内", acc > -step && acc < step)
        }
    }

    @Test
    fun `零阈值外的极小抖动不触发`() {
        // 中心附近抖动（每事件 1°）在 15° 灵敏度下永远不触发
        var acc = 0f
        var triggers = 0
        repeat(14) {
            val r = knobStep(acc, deg(1f), step)
            acc = r.acc
            triggers += r.triggers
        }
        assertEquals(0, triggers)
    }

    // ---------- KnobConfig ----------

    @Test
    fun `KnobConfig_normalized 钳制灵敏度到合法域`() {
        assertEquals(KnobConfig.STEP_MAX_DEGREES, KnobConfig(stepDegrees = 200).normalized().stepDegrees)
        assertEquals(KnobConfig.STEP_MIN_DEGREES, KnobConfig(stepDegrees = 1).normalized().stepDegrees)
        assertEquals(30, KnobConfig(stepDegrees = 30).normalized().stepDegrees)
    }

    @Test
    fun `KnobConfig_DEFAULT 预绑定音量加减`() {
        assertEquals(
            KnobBinding(ButtonKind.PRESET, 0x0001L),
            KnobConfig.DEFAULT.cw,
        )
        assertEquals(
            KnobBinding(ButtonKind.PRESET, 0x0002L),
            KnobConfig.DEFAULT.ccw,
        )
    }
}
