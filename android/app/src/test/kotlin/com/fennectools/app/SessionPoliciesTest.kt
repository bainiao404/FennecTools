package com.fennectools.app

import org.junit.Assert.assertEquals
import org.junit.Test

class SessionPoliciesTest {

    @Test
    fun relistenBackoffStartsAtTwoSecondsAndCapsAtFifteen() {
        assertEquals(2_000L, RelistenPolicy.delayMs(1))
        assertEquals(4_000L, RelistenPolicy.delayMs(2))
        assertEquals(10_000L, RelistenPolicy.delayMs(5))
        assertEquals(15_000L, RelistenPolicy.delayMs(8))
        assertEquals(15_000L, RelistenPolicy.delayMs(99))
    }

    @Test
    fun lanPriorityDefersBluetoothUntilWindowEnds() {
        assertEquals(
            BluetoothAccept.DEFERRED_BY_LAN,
            LanPriorityPolicy.evaluate(nowMs = 100, lanDeferUntilMs = 200, hasActiveLink = false),
        )
        assertEquals(
            BluetoothAccept.ACCEPT,
            LanPriorityPolicy.evaluate(nowMs = 200, lanDeferUntilMs = 200, hasActiveLink = false),
        )
    }

    @Test
    fun activeLinkAlwaysWins() {
        assertEquals(
            BluetoothAccept.BUSY,
            LanPriorityPolicy.evaluate(nowMs = 999, lanDeferUntilMs = 0, hasActiveLink = true),
        )
    }
}