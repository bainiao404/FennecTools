package com.fennectools.core.sync

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertIs
import kotlin.test.assertNull
import kotlin.test.assertTrue

class SyncEngineTest {

    private fun file(path: String, mtime: Long = 100, sha: String? = "sha-$path") =
        SyncInventoryEntry(path, false, size = 10, mtimeMs = mtime, sha256 = sha)

    private fun base(path: String) = SyncBaselineEntry(
        path = path,
        isDir = false,
        pcSize = 10,
        pcMtimeMs = 100,
        pcSha256 = "sha-$path",
        phoneSize = 10,
        phoneMtimeMs = 100,
        phoneSha256 = "sha-$path",
    )

    private fun beginInManifest(session: Int = 7): SyncEngine {
        val engine = SyncEngine()
        engine.begin(session)
        engine.onBeginAck(session, SyncBeginResult.OK)
        return engine
    }

    private fun manifest(session: Int, entries: List<SyncInventoryEntry>, fin: Boolean = true) =
        SyncManifestPage(session, entries, truncated = false, caseCollision = false, fin = fin)

    @Test
    fun beginAckTransitionsOnlyForCurrentSession() {
        val engine = SyncEngine()
        engine.begin(7)
        assertEquals(SyncPhase.BEGIN, engine.phase)
        assertIs<SyncBeginOutcome.Ignored>(engine.onBeginAck(8, SyncBeginResult.OK))
        assertEquals(SyncPhase.BEGIN, engine.phase)
        assertIs<SyncBeginOutcome.Manifest>(engine.onBeginAck(7, SyncBeginResult.OK))
        assertEquals(SyncPhase.MANIFEST, engine.phase)
    }

    @Test
    fun beginAckFailuresBecomeFailedPhase() {
        val engine = SyncEngine()
        engine.begin(7)
        val busy = engine.onBeginAck(7, SyncBeginResult.BUSY)
        assertEquals("PC 会话忙", (busy as SyncBeginOutcome.Failed).error)
        assertEquals(SyncPhase.FAILED, engine.phase)

        engine.begin(8)
        val denied = engine.onBeginAck(8, SyncBeginResult.DENIED)
        assertEquals("PC 未开放写入", (denied as SyncBeginOutcome.Failed).error)
    }

    @Test
    fun manifestAccumulatesPagesUntilFin() {
        val engine = beginInManifest()
        assertIs<SyncManifestOutcome.Pending>(
            engine.onManifest(manifest(7, listOf(file("a.txt")), fin = false)),
        )
        val ready = engine.onManifest(manifest(7, listOf(file("b.txt")), fin = true))
        assertIs<SyncManifestOutcome.Ready>(ready)
        assertEquals(listOf("a.txt", "b.txt"), (ready as SyncManifestOutcome.Ready).entries.map { it.path })
    }

    @Test
    fun staleManifestIsIgnored() {
        val engine = beginInManifest(7)
        assertIs<SyncManifestOutcome.Ignored>(
            engine.onManifest(manifest(8, listOf(file("stale.txt")))),
        )
    }

    @Test
    fun truncatedManifestAborts() {
        val engine = beginInManifest()
        val page = SyncManifestPage(
            7, listOf(file("a.txt")), truncated = true, caseCollision = false, fin = true,
        )
        val outcome = engine.onManifest(page)
        assertEquals("PC 目录超限", (outcome as SyncManifestOutcome.Aborted).error)
        assertEquals(SyncPhase.FAILED, engine.phase)
    }

    @Test
    fun planRequestsHashesThenReplansAndExecutes() {
        val engine = beginInManifest()
        val pc = file("pending.txt", mtime = 200, sha = null)
        val phone = file("pending.txt", mtime = 100, sha = "phone-sha")
        engine.onManifest(manifest(7, listOf(pc)))

        val first = engine.plan(
            phone = listOf(phone),
            baseline = emptyList(),
            deleteGuard = false,
            deleteThreshold = 0,
        )
        assertIs<SyncPlanDecision.RequestHashes>(first)
        assertEquals(1, engine.pendingHashCount)
        assertEquals(SyncPhase.HASH, engine.phase)

        assertIs<SyncHashOutcome.Ignored>(engine.onHashes(8, listOf(SyncHashItem("pending.txt", "pc"))))
        assertIs<SyncHashOutcome.ReadyToReplan>(
            engine.onHashes(7, listOf(SyncHashItem("pending.txt", "pc-sha"))),
        )
        assertEquals(SyncPhase.PLANNING, engine.phase)

        val second = engine.replan(listOf(phone), emptyList())
        assertIs<SyncPlanDecision.Execute>(second)
        assertEquals(SyncPhase.TRANSFERRING, engine.phase)
        assertIs<SyncOperation.PullFile>((second as SyncPlanDecision.Execute).plan.operations.single())
    }

    @Test
    fun planExecutesImmediatelyWhenNoHashNeeded() {
        val engine = beginInManifest()
        engine.onManifest(manifest(7, listOf(file("pc-only.txt"))))
        val decision = engine.plan(
            phone = emptyList(),
            baseline = emptyList(),
            deleteGuard = false,
            deleteThreshold = 0,
        )
        assertIs<SyncPlanDecision.Execute>(decision)
        assertIs<SyncOperation.PullFile>((decision as SyncPlanDecision.Execute).plan.operations.single())
    }

    @Test
    fun deleteGuardWaitsThenConfirmReturnsPlan() {
        val engine = beginInManifest()
        engine.onManifest(manifest(7, emptyList()))
        val decision = engine.plan(
            phone = listOf(file("old.txt")),
            baseline = listOf(base("old.txt")),
            deleteGuard = true,
            deleteThreshold = 1,
        )
        assertEquals(1, (decision as SyncPlanDecision.AwaitDeleteConfirm).deleteCount)
        assertEquals(SyncPhase.WAITING_CONFIRM, engine.phase)

        val plan = engine.confirmDeletes()
        assertTrue(plan != null && plan.operations.single() is SyncOperation.DeletePhone)
        assertEquals(SyncPhase.TRANSFERRING, engine.phase)
        assertNull(engine.confirmDeletes())
    }

    @Test
    fun skipDeletesRemovesDeleteOpsAndBaselineDeletes() {
        val engine = beginInManifest()
        engine.onManifest(manifest(7, emptyList()))
        engine.plan(
            phone = listOf(file("old.txt")),
            baseline = listOf(base("old.txt")),
            deleteGuard = true,
            deleteThreshold = 1,
        )
        val plan = engine.skipDeletes()
        assertTrue(plan != null)
        assertTrue(plan!!.operations.isEmpty())
        assertTrue(plan.baselineDeletes.isEmpty())
        assertEquals(SyncPhase.TRANSFERRING, engine.phase)
    }

    @Test
    fun resetClearsSessionAndHashes() {
        val engine = beginInManifest()
        engine.onManifest(manifest(7, listOf(file("a.txt", sha = null))))
        engine.plan(listOf(file("a.txt", sha = "phone")), emptyList(), deleteGuard = false, deleteThreshold = 0)
        engine.reset()
        assertEquals(SyncPhase.IDLE, engine.phase)
        assertEquals(0, engine.sessionId)
        assertEquals(0, engine.pendingHashCount)
    }
}