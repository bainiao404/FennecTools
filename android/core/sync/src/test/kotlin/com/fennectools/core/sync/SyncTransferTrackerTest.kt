package com.fennectools.core.sync

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

class SyncTransferTrackerTest {

    private fun plan(vararg ops: SyncOperation) = SyncPlan(
        operations = ops.toList(),
        conflicts = emptyList(),
        baselineUpserts = emptyList(),
        baselineDeletes = emptyList(),
        stats = SyncStats(),
        pendingPcHashPaths = emptyList(),
    )

    @Test
    fun startOrdersQueueAndTracksProgress() {
        val tracker = SyncTransferTracker<String, String>()
        tracker.start(
            plan(
                SyncOperation.DeletePhone("a/b"),
                SyncOperation.PullFile("x.txt", 1, 2),
                SyncOperation.CreatePhoneDir("dir"),
            ),
        )
        assertEquals(3, tracker.total)
        assertEquals("dir", (tracker.next() as SyncOperation.CreatePhoneDir).path)
        assertEquals("x.txt", (tracker.next() as SyncOperation.PullFile).path)
        assertEquals(2, tracker.done)
        assertEquals("a/b", (tracker.next() as SyncOperation.DeletePhone).path)
        assertNull(tracker.next())
        assertEquals(3, tracker.done)
        tracker.markFailed()
        assertEquals(1, tracker.failed)
    }

    @Test
    fun pullLifecycleTracksBytesAndClears() {
        val tracker = SyncTransferTracker<String, String>()
        tracker.beginPull(7, "a.txt", 10, "sha", "io")
        assertEquals(0, tracker.pull?.written)
        assertNull(tracker.addPullBytes(8, 5))
        assertNotNull(tracker.addPullBytes(7, 5))
        assertEquals(5, tracker.pull?.written)
        val finished = tracker.finishPull(7)
        assertEquals("a.txt", finished?.path)
        assertEquals("io", finished?.payload)
        assertNull(tracker.pull)
        assertNull(tracker.finishPull(7))
    }

    @Test
    fun pushLifecycleTracksBytesAndClears() {
        val tracker = SyncTransferTracker<String, String>()
        tracker.beginPush(9, "b.txt", 10, 100, "sha", "input")
        assertNull(tracker.addPushSent(8, 1))
        assertNotNull(tracker.addPushSent(9, 6))
        assertEquals(6, tracker.push?.sent)
        val finished = tracker.finishPush(9)
        assertEquals("b.txt", finished?.path)
        assertNull(tracker.push)
        assertNull(tracker.finishPush(9))
    }

    @Test
    fun clearActiveKeepsStatsForCancelledRun() {
        val tracker = SyncTransferTracker<String, String>()
        tracker.start(plan(SyncOperation.PullFile("a", 1, 1), SyncOperation.PullFile("b", 1, 1)))
        tracker.next()
        tracker.markFailed()
        tracker.beginPull(1, "a", 1, "sha", "io")
        tracker.clearActive()
        assertEquals(1, tracker.done)
        assertEquals(1, tracker.failed)
        assertNull(tracker.pull)
        assertNull(tracker.next())
    }

    @Test
    fun resetClearsEverything() {
        val tracker = SyncTransferTracker<String, String>()
        tracker.start(plan(SyncOperation.PullFile("a", 1, 1)))
        tracker.next()
        tracker.markFailed()
        tracker.reset()
        assertEquals(0, tracker.total)
        assertEquals(0, tracker.done)
        assertEquals(0, tracker.failed)
        assertTrue(tracker.next() == null)
    }
}