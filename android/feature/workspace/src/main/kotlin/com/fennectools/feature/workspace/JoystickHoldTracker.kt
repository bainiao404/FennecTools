package com.fennectools.feature.workspace

/**
 * 摇杆按住键跨组件计数（0.14.0）：纯 Kotlin 无 Android 依赖，JVM 单测覆盖
 * （JoystickHoldTrackerTest）。
 *
 * 解决两个摇杆（或摇杆与未来按住型组件）共享同一单键时的 down/up 竞态：
 * A、B 都按住 W 时 PC 端 `_vksDown` 只收一次 down；A 先松开若直接发 up 会把 B
 * 仍在按住的 W 提前抬起。本计数器按 usage 维护「按住中的组件数」，仅在计数
 * 0↔1 跳变时产出注入差分，且**抬起先于按下**（方位切换时先释放旧键再按新键）。
 *
 * 调用约定：每个运行态摇杆组件在手势内方位变化时调 [update]、手势结束（含取消）
 * 调 [release]；返回值由调用方逐键转成 down/up 事件发送（KEY 0x20 或 GAMEPAD_BTN 0x25，
 * 0.22.0 起身份泛化为 [HeldBinding]，数据类相等即同键）。
 */
class JoystickHoldTracker {

    /** 各组件当前声明的按住键集（差分基准）。 */
    private val contributions = mutableMapOf<Long, Set<HeldBinding>>()

    /** 绑定 → 仍在按住该键的组件数。 */
    private val counts = mutableMapOf<HeldBinding, Int>()

    /** 全局仍有键处于按住态（诊断用）。 */
    val hasHeldKeys: Boolean get() = counts.any { it.value > 0 }

    /**
     * 更新某组件的目标按键集，返回需注入的差分：first=需抬起列表（先发）、
     * second=需按下列表。目标集未变化时返回空对（重复调用零开销）。
     */
    fun update(widgetId: Long, target: Set<HeldBinding>): Pair<List<HeldBinding>, List<HeldBinding>> {
        val prev = contributions[widgetId] ?: emptySet()
        if (prev == target) return emptyList<HeldBinding>() to emptyList()
        val ups = mutableListOf<HeldBinding>()
        val downs = mutableListOf<HeldBinding>()
        (prev - target).forEach { usage ->
            val remaining = (counts[usage] ?: 0) - 1
            if (remaining <= 0) {
                counts.remove(usage)
                ups += usage
            } else {
                counts[usage] = remaining
            }
        }
        (target - prev).forEach { usage ->
            val now = (counts[usage] ?: 0) + 1
            counts[usage] = now
            if (now == 1) downs += usage
        }
        contributions[widgetId] = target
        return ups to downs
    }

    /** 组件停止按住（手势结束/取消/组件销毁）：返回该组件此前按住、且无其他组件仍按住的键。 */
    fun release(widgetId: Long): List<HeldBinding> =
        update(widgetId, emptySet()).first
}
