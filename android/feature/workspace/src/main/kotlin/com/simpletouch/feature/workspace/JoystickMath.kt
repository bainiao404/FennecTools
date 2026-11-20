package com.simpletouch.feature.workspace

import kotlin.math.atan2
import kotlin.math.roundToInt
import kotlin.math.sqrt

/**
 * 方向摇杆方位判定（0.14.0）：纯 Kotlin 无 Android 依赖，JVM 单测覆盖（JoystickMathTest）。
 *
 * 判定两级滞回防振荡（摇杆悬停在边界时避免 down/up 高频抖动）：
 * - 死区半径滞回：从中心推入需越过 [joystickZone] 的 deadZoneRadius，退回中心需小于其
 *   [EXIT_DEAD_ZONE_FACTOR] 倍
 * - 扇区边界角滞回：换扇区需越过分界线 [SWITCH_MARGIN_DEGREES]° 以上（停留原扇区）
 *
 * 坐标系=屏幕坐标（y 向下）：N=上(dy<0)、E=右(dx>0)、S=下、W=左；方位=以 N 为 0° 的
 * 顺时针方位角，8 扇区每格 45°、中心对齐 N/NE/…/NW。
 */
enum class JoystickZone { CENTER, N, NE, E, SE, S, SW, W, NW }

/** 每扇区圆心角（度）。 */
private const val SECTOR_DEGREES = 45f

/** 扇区半径（圆心到分界线）。 */
private const val HALF_SECTOR_DEGREES = SECTOR_DEGREES / 2f

/** 换扇区需越过边界线的角度余量（度）。 */
const val JOYSTICK_SWITCH_MARGIN_DEGREES = 3f

/** 退出死区（回中）的半径系数：deadZoneRadius × 该值 以下视为回中。 */
const val JOYSTICK_EXIT_DEAD_ZONE_FACTOR = 0.7f

/**
 * 由相对组件中心的偏移量判定当前方位（带滞回）：
 * [prev]=上一判定结果（滞回基准），[deadZoneRadius]=死区半径（像素）。
 */
fun joystickZone(prev: JoystickZone, dx: Float, dy: Float, deadZoneRadius: Float): JoystickZone {
    val radius = sqrt(dx * dx + dy * dy)
    // 死区滞回：中心态需推过死区才离开；方向态需退近到死区 0.7 倍才回中
    if (prev == JoystickZone.CENTER) {
        if (radius < deadZoneRadius) return JoystickZone.CENTER
    } else if (radius < deadZoneRadius * JOYSTICK_EXIT_DEAD_ZONE_FACTOR) {
        return JoystickZone.CENTER
    }
    val bearing = bearingDegrees(dx, dy)
    val candidateIndex = nearestSectorIndex(bearing)
    val candidate = zoneFromIndex(candidateIndex)
    if (prev == JoystickZone.CENTER || candidate == prev) return candidate
    // 角滞回：新扇区须越过边界线余量以上才切换，否则停留原扇区
    val intoCandidate = wrappedDelta(bearing, candidateIndex * SECTOR_DEGREES)
    return if (kotlin.math.abs(intoCandidate) <= HALF_SECTOR_DEGREES - JOYSTICK_SWITCH_MARGIN_DEGREES) {
        candidate
    } else {
        prev
    }
}

/** 以 N 为 0° 的顺时针方位角（度，0..360）：屏幕坐标 y 向下，故取 atan2(dx, -dy)。 */
private fun bearingDegrees(dx: Float, dy: Float): Float {
    val deg = Math.toDegrees(atan2(dx, -dy).toDouble())
    return ((deg % 360f + 360f) % 360f).toFloat()
}

/** 方位角最近的 8 扇区索引（0=N、1=NE、…、7=NW，扇区中心对齐各方位正方向）。 */
private fun nearestSectorIndex(bearing: Float): Int =
    ((bearing / SECTOR_DEGREES).roundToInt() % 8 + 8) % 8

/** 扇区索引 → 方位枚举。 */
private fun zoneFromIndex(index: Int): JoystickZone = when (index) {
    0 -> JoystickZone.N
    1 -> JoystickZone.NE
    2 -> JoystickZone.E
    3 -> JoystickZone.SE
    4 -> JoystickZone.S
    5 -> JoystickZone.SW
    6 -> JoystickZone.W
    else -> JoystickZone.NW
}

/** 角度差 wrap 到 [-180, 180)。 */
private fun wrappedDelta(a: Float, b: Float): Float {
    val d = (a - b) % 360f
    return when {
        d >= 180f -> d - 360f
        d < -180f -> d + 360f
        else -> d
    }
}

/**
 * 方位 → 需按住的绑定列表（按住式核心映射，0.22.0 改产 [HeldBinding]）：4 向各取
 * [JoystickConfig] 对应槽，斜向=相邻两向组合（先纵后横，顺序稳定使 PC 端注入次序
 * 确定）；CENTER=中心绑定。无效绑定（值域校验不过）视为未绑定、同键去重
 * （[HeldBinding] 数据类相等，单键/手柄键天然可混排去重）。
 */
fun holdBindingsFor(zone: JoystickZone, config: JoystickConfig): List<HeldBinding> {
    val up = config.up?.takeIf { it.isValid() }
    val down = config.down?.takeIf { it.isValid() }
    val left = config.left?.takeIf { it.isValid() }
    val right = config.right?.takeIf { it.isValid() }
    val vertical: HeldBinding? = when (zone) {
        JoystickZone.N, JoystickZone.NE, JoystickZone.NW -> up
        JoystickZone.S, JoystickZone.SE, JoystickZone.SW -> down
        else -> null
    }
    val horizontal: HeldBinding? = when (zone) {
        JoystickZone.E, JoystickZone.NE, JoystickZone.SE -> right
        JoystickZone.W, JoystickZone.NW, JoystickZone.SW -> left
        else -> null
    }
    return when (zone) {
        JoystickZone.CENTER -> listOfNotNull(config.center?.takeIf { it.isValid() })
        else -> listOfNotNull(vertical, horizontal).distinct()
    }
}
