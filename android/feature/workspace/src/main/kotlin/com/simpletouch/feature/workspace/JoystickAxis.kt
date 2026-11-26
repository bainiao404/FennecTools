package com.simpletouch.feature.workspace

import kotlin.math.sqrt

/**
 * 摇杆轴值计算（0.23.0 轴模式）：纯 Kotlin 无 Android 依赖，JVM 单测覆盖（JoystickAxisTest）。
 *
 * 死区**连续重映射**（模长 ≤ 死区 → (0,0)；否则 (模长−死区)/(最大半径−死区) 钳 0..1——
 * 避免死区边缘从 0 跳变到数千），方向向量按比例缩放 × 32767 后按分量取整钳 s16；
 * 屏幕坐标 y 向下故取负（上推=y 正，对齐 XInput sThumbLY 语义）。
 * 斜推满 = 各分量 32767/√2 ≈ 23170（XInput 圆形行程下线性分量映射的天然结果）。
 *
 * 调用方（JoystickWidget 轴手势）逐 down/move 事件计算并发送，抬手/回中恒 (0,0)；
 * 通道层（LinkInputChannel 轴槽位）16ms 合并限频，此处不限速。
 */
fun joystickAxis(dx: Float, dy: Float, maxRadius: Float, deadZoneRadius: Float): Pair<Int, Int> {
    if (maxRadius <= 0f || deadZoneRadius >= maxRadius) return 0 to 0
    val magnitude = sqrt(dx * dx + dy * dy)
    if (magnitude <= deadZoneRadius) return 0 to 0
    val normalized = ((magnitude - deadZoneRadius) / (maxRadius - deadZoneRadius)).coerceIn(0f, 1f)
    val scale = normalized * JOYSTICK_AXIS_MAX / magnitude
    return ((dx * scale).toInt().coerceIn(AXIS_MIN, JOYSTICK_AXIS_MAX)) to
        ((-dy * scale).toInt().coerceIn(AXIS_MIN, JOYSTICK_AXIS_MAX))
}

/** XInput 左摇杆轴正向满值（sThumbLX/LY 同语义；负向由分量取负自然产生，钳到 -32768）。 */
const val JOYSTICK_AXIS_MAX = 32767

/** XInput 轴负向极限（s16 下界，仅防御钳制用；正常重映射不会到达）。 */
private const val AXIS_MIN = -32768
