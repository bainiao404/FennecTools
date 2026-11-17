package com.simpletouch.feature.workspace

import kotlin.math.PI

/**
 * 旋钮旋转纯逻辑（0.12.0）：角度差 wrap、按灵敏度步进触发。纯 Kotlin 无 Android 依赖，
 * JVM 单测覆盖（KnobRotationTest）。
 *
 * 触发循环**必须「向 0 回收」**（任务继承.md #22 双指滚动死循环教训：两分支算术方向写反
 * =主线程死循环塞爆队列）——[knobStep] 保证返回后 acc 恒收敛在 (-step, step) 区间。
 */

private const val PI_F = PI.toFloat()
private const val TWO_PI_F = (2.0 * PI).toFloat()

/**
 * 把角度差 wrap 到 (-π, π]：处理跨 ±180° 边界（如指针从 +179° 转到 -179°，
 * 真实差为 +2° 而非 -358°）。
 */
fun wrapAngleDelta(delta: Float): Float {
    var d = delta % TWO_PI_F
    if (d > PI_F) d -= TWO_PI_F
    if (d <= -PI_F) d += TWO_PI_F
    return d
}

/** [knobStep] 的结果：[acc]=更新后的段内累积弧度；[triggers]=本次触发格数（带符号：正=顺时针，负=逆时针）。 */
data class KnobStepResult(val acc: Float, val triggers: Int)

/**
 * 喂入一段旋转：[delta] 为本事件的角度差（应先经 [wrapAngleDelta]），累积过 [stepRad]
 * 灵敏度阈值即触发——每次触发后余量向 0 回收（多格连发一次算清，浮点余量保留到下段）。
 * 调用方手抬起时直接丢弃 acc（手势局部状态），即「抬手重置当前段弧度」。
 */
fun knobStep(acc: Float, delta: Float, stepRad: Float): KnobStepResult {
    var a = acc + delta
    var triggers = 0
    while (a >= stepRad) {
        triggers++
        a -= stepRad
    }
    while (a <= -stepRad) {
        triggers--
        a += stepRad
    }
    return KnobStepResult(a, triggers)
}

/** 弧度↔角度换算（手势层与视觉层共用，保证触发与指针同一把尺）。 */
fun degreesToRadians(degrees: Float): Float = degrees * PI_F / 180f
