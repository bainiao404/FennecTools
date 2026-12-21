package com.fennectools.core.net

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class LanRetryPolicyTest {

    @Test
    fun 启动窗口_6秒内两次重试() {
        assertEquals(6_000L, LanRetryPolicy.START_WINDOW_MS)
        assertEquals(6_000L, LanRetryPolicy.deferUntil(1_000L, startup = true) - 1_000L)
        val delays = LanRetryPolicy.retryDelays(startup = true)
        assertEquals(listOf(2_000L, 4_000L), delays)
        assertTrue(delays.all { it < LanRetryPolicy.START_WINDOW_MS })
    }

    @Test
    fun 断线窗口_15秒三次同方式重试() {
        assertEquals(15_000L, LanRetryPolicy.RECONNECT_WINDOW_MS)
        assertEquals(15_000L, LanRetryPolicy.deferUntil(0L, startup = false))
        assertEquals(listOf(2_000L, 4_000L, 8_000L), LanRetryPolicy.retryDelays(startup = false))
        assertTrue(LanRetryPolicy.RECONNECT_RETRY_DELAYS_MS.sum() < LanRetryPolicy.RECONNECT_WINDOW_MS)
    }
}