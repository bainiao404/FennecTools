package com.fennectools.core.sync

import kotlin.test.Test
import kotlin.test.assertEquals

class SyncPhaseTest {

    @Test
    fun stallTimeoutsFollowPhase() {
        assertEquals(10_000L, SyncPhase.BEGIN.stallTimeoutMs)
        assertEquals(30_000L, SyncPhase.MANIFEST.stallTimeoutMs)
        assertEquals(120_000L, SyncPhase.TRANSFERRING.stallTimeoutMs)
        assertEquals(120_000L, SyncPhase.WAITING_CONFIRM.stallTimeoutMs)
    }

    @Test
    fun headlineIsUserFacingAndStable() {
        assertEquals("等待 PC 清单", SyncPhase.BEGIN.headline)
        assertEquals("同步中", SyncPhase.TRANSFERRING.headline)
        assertEquals("等待删除确认", SyncPhase.WAITING_CONFIRM.headline)
    }

    @Test
    fun fromTokenFallsBackToIdle() {
        assertEquals(SyncPhase.HASH, SyncPhase.fromToken("HASH"))
        assertEquals(SyncPhase.IDLE, SyncPhase.fromToken("UNKNOWN"))
    }
}