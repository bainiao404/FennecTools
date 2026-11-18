package com.simpletouch.feature.workspace

import org.junit.Assert.assertEquals
import org.junit.Test

/**
 * 滚轮组件配置单测（纯 JVM，0.13.0）：normalized 钳制/朝向回退、出厂默认预绑定。
 *
 * 触发分格数学复用 [knobStep]（单位无关，KnobRotationTest 已覆盖其行为），
 * 轴向语义（上/左为正、抬手丢弃余量）由 androidTest 手势用例覆盖。
 */
class WheelConfigTest {

    // ---------- WheelConfig.normalized ----------

    @Test
    fun `WheelConfig_normalized 钳制灵敏度到合法域`() {
        assertEquals(WheelConfig.STEP_MAX_DP, WheelConfig(stepDp = 200).normalized().stepDp)
        assertEquals(WheelConfig.STEP_MIN_DP, WheelConfig(stepDp = 1).normalized().stepDp)
        assertEquals(48, WheelConfig(stepDp = 48).normalized().stepDp)
    }

    @Test
    fun `WheelConfig_normalized 朝向非法回退纵向`() {
        assertEquals(WheelOrientation.VERTICAL, WheelConfig(orientation = "diagonal").normalized().orientation)
        assertEquals(WheelOrientation.VERTICAL, WheelConfig(orientation = "").normalized().orientation)
        assertEquals(
            WheelOrientation.HORIZONTAL,
            WheelConfig(orientation = WheelOrientation.HORIZONTAL).normalized().orientation,
        )
    }

    // ---------- WheelConfig.DEFAULT ----------

    @Test
    fun `WheelConfig_DEFAULT 预绑定音量加减`() {
        assertEquals(WheelConfig.DEFAULT_STEP_DP, WheelConfig.DEFAULT.stepDp)
        assertEquals(WheelOrientation.VERTICAL, WheelConfig.DEFAULT.orientation)
        assertEquals(
            KnobBinding(ButtonKind.PRESET, 0x0001L),
            WheelConfig.DEFAULT.positive,
        )
        assertEquals(
            KnobBinding(ButtonKind.PRESET, 0x0002L),
            WheelConfig.DEFAULT.negative,
        )
    }
}
