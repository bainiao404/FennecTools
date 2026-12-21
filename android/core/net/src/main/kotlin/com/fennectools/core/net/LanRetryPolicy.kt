package com.fennectools.core.net

/**
 * 手机局域网自动连接/重试窗口（协议方案 P5/D3）：
 * - 启动只等待局域网约 6 s，失败后接受 PC 的蓝牙连接；
 * - 局域网断线同方式重试约 15 s（2/4/8 s 三次），失败后允许蓝牙兜底；
 * - 蓝牙兜底成功后不再自动切回（手动切换除外）。
 */
object LanRetryPolicy {
    const val START_WINDOW_MS = 6_000L
    const val RECONNECT_WINDOW_MS = 15_000L

    /** 启动首次尝试后的重试延迟（首次立即；两次重试落在 6 s 窗口内）。 */
    val STARTUP_RETRY_DELAYS_MS = listOf(2_000L, 4_000L)

    /** 局域网断线后的同方式重试延迟（三次，合计 14 s）。 */
    val RECONNECT_RETRY_DELAYS_MS = listOf(2_000L, 4_000L, 8_000L)

    fun retryDelays(startup: Boolean): List<Long> =
        if (startup) STARTUP_RETRY_DELAYS_MS else RECONNECT_RETRY_DELAYS_MS

    fun deferUntil(nowMs: Long, startup: Boolean): Long =
        nowMs + if (startup) START_WINDOW_MS else RECONNECT_WINDOW_MS
}