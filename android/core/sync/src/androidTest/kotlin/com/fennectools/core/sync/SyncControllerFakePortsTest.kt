package com.fennectools.core.sync

import android.content.Context
import android.os.Handler
import android.os.Looper
import androidx.test.core.app.ApplicationProvider
import androidx.test.ext.junit.runners.AndroidJUnit4
import com.fennectools.core.protocol.ProtocolConsts
import com.fennectools.core.protocol.FtMessage
import com.fennectools.core.sync.SyncBaselineEntry
import com.fennectools.core.sync.SyncConflictRecord
import com.fennectools.core.sync.SyncConflictWinner
import com.fennectools.core.sync.SyncInventoryEntry
import com.fennectools.core.sync.SyncProfile
import com.fennectools.core.sync.SyncRepository
import com.fennectools.core.sync.SyncScanResult
import com.fennectools.core.transport.LinkKind
import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import java.io.InputStream
import java.io.OutputStream
import java.security.MessageDigest
import java.util.concurrent.CopyOnWriteArrayList
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith

/**
 * S2：用 fake repository + fake SAF 端口驱动真实 SyncController 的首次同步（PC→手机单文件）。
 * 覆盖 manifest → plan → pull → 落盘 → baseline → SyncEnd 全链路。
 */
@RunWith(AndroidJUnit4::class)
class SyncControllerFakePortsTest {

    private class FakeTemp(val out: ByteArrayOutputStream) : SyncTempHandle

    private class FakeTree : SyncTreePort {
        val files = linkedMapOf<String, ByteArray>()
        val mtimes = linkedMapOf<String, Long>()
        private val temps = linkedMapOf<SyncTempHandle, ByteArrayOutputStream>()

        override fun isAvailable(): Boolean = true
        override fun scan(): SyncScanResult = SyncScanResult(
            entries = files.map { (path, bytes) ->
                SyncInventoryEntry(
                    path, false, bytes.size.toLong(), mtimes[path] ?: 100, shaHex(bytes),
                )
            },
            docUris = files.keys.associateWith { "fake://$it" },
            truncated = false,
        )
        override fun mkdir(relative: String): Boolean = true
        override fun delete(relative: String): Boolean {
            files.remove(relative)
            return true
        }
        override fun openInput(relative: String): InputStream? =
            files[relative]?.let(::ByteArrayInputStream)
        override fun createTemp(profileId: String, relative: String): SyncTempHandle {
            val out = ByteArrayOutputStream()
            val temp = FakeTemp(out)
            temps[temp] = out
            return temp
        }
        override fun openOutput(temp: SyncTempHandle): OutputStream = temps.getValue(temp)
        override fun replaceFromTemp(
            temp: SyncTempHandle,
            relative: String,
            expectedSize: Long,
            expectedShaHex: String,
        ): Boolean {
            val bytes = temps[temp]?.toByteArray() ?: return false
            if (bytes.size.toLong() != expectedSize) return false
            if (shaHex(bytes) != expectedShaHex) return false
            files[relative] = bytes
            return true
        }
        override fun cleanupTemp(profileId: String) = Unit
        override fun copyToConflict(relative: String, source: String, at: Long): String? = null
    }

    private class FakeRepository(profile: SyncProfile) : SyncRepository {
        val profiles = linkedMapOf(profile.id to profile)
        val baselines = linkedMapOf<String, MutableList<SyncBaselineEntry>>()
        var savedBaseline: List<SyncBaselineEntry> = emptyList()
        var lastRunResult: Int? = null
        var lastRunDone: Int? = null
        val insertedConflicts = mutableListOf<SyncConflictRecord>()

        override suspend fun profiles(): List<SyncProfile> = profiles.values.toList()
        override suspend fun profile(id: String): SyncProfile? = profiles[id]
        override suspend fun profileForRoot(rootId: String): SyncProfile? =
            profiles.values.firstOrNull { it.rootId == rootId }
        override suspend fun upsertProfile(profile: SyncProfile) { profiles[profile.id] = profile }
        override suspend fun deleteProfile(id: String) { profiles.remove(id) }
        override suspend fun baseline(profileId: String): List<SyncBaselineEntry> =
            baselines[profileId].orEmpty()
        override suspend fun saveBaseline(
            profileId: String,
            entries: List<SyncBaselineEntry>,
            docUriByPath: Map<String, String>,
            now: Long,
        ) {
            savedBaseline = entries
            baselines[profileId] = entries.toMutableList()
        }
        override suspend fun deleteBaseline(profileId: String, paths: List<String>) {
            baselines[profileId]?.removeAll { it.path in paths }
        }
        override suspend fun deleteAllBaseline(profileId: String) { baselines.remove(profileId) }
        override suspend fun conflicts(profileId: String): List<SyncConflictRecord> = emptyList()
        override suspend fun insertConflict(profileId: String, conflict: SyncConflictRecord) {
            insertedConflicts.add(conflict)
        }
        override suspend fun deleteConflicts(profileId: String) = Unit
        override suspend fun trimConflicts(profileId: String) = Unit
        override suspend fun startRun(profileId: String, startedAt: Long) = Unit
        override suspend fun finishLatestRun(
            profileId: String,
            now: Long,
            result: Int,
            done: Int,
            error: String,
        ) {
            lastRunResult = result
            lastRunDone = done
        }
    }

    private lateinit var repository: FakeRepository
    private lateinit var tree: FakeTree
    private lateinit var controller: SyncController
    private val sent = CopyOnWriteArrayList<FtMessage>()

    @Before
    fun setUp() {
        val context: Context = ApplicationProvider.getApplicationContext()
        repository = FakeRepository(
            SyncProfile(
                id = "p1",
                rootId = "root1",
                rootName = "share",
                treeUri = "content://fake/tree",
                lanAuto = true,
                btSync = false,
            ),
        )
        tree = FakeTree()
        controller = SyncController(
            context = context,
            mainHandler = Handler(Looper.getMainLooper()),
            log = {},
            send = { message -> sent.add(message); true },
            linkKind = { LinkKind.LAN },
            repository = repository,
            treeFactory = { tree },
        )
    }

    @Test
    fun pullFileCompletesAndWritesBaseline() {
        val payload = "hello-sync".toByteArray()
        val sha = shaHex(payload)

        controller.syncNow("p1")
        val begin = await<FtMessage.SyncBegin>()
        controller.handleFrame(
            FtMessage.SyncBeginAck(begin.sessionId, "root1", ProtocolConsts.Sync.BeginResult.OK, 0),
        )
        controller.handleFrame(
            FtMessage.SyncManifest(
                sessionId = begin.sessionId,
                generation = 0,
                seq = 0,
                total = 1,
                fin = true,
                truncated = false,
                caseCollision = false,
                entries = listOf(
                    FtMessage.SyncManifestEntry("pc.txt", false, payload.size.toLong(), 100),
                ),
            ),
        )

        val pull = await<FtMessage.SyncPullRequest>()
        controller.handleFrame(
            FtMessage.SyncPullBegin(
                sessionId = begin.sessionId,
                xferId = pull.xferId,
                path = "pc.txt",
                size = payload.size.toLong(),
                mtimeMs = 100,
                sha256 = sha.hexBytes(),
                offset = 0,
            ),
        )
        controller.handleFrame(
            FtMessage.SyncFileData(
                sessionId = begin.sessionId,
                xferId = pull.xferId,
                offset = 0,
                fin = true,
                data = payload,
            ),
        )

        val end = await<FtMessage.SyncEnd>()
        assertEquals(ProtocolConsts.Sync.EndResult.DONE, end.result)
        assertEquals(1L, end.added)
        assertArrayEquals(payload, tree.files["pc.txt"])
        assertTrue(repository.savedBaseline.isNotEmpty())
        assertEquals(SyncController.RESULT_OK, repository.lastRunResult)
        assertEquals(1, repository.lastRunDone)
    }

    @Test
    fun pushFileCompletes() {
        val payload = "phone-data".toByteArray()
        tree.files["phone.txt"] = payload

        controller.syncNow("p1")
        val begin = await<FtMessage.SyncBegin>()
        controller.handleFrame(
            FtMessage.SyncBeginAck(begin.sessionId, "root1", ProtocolConsts.Sync.BeginResult.OK, 0),
        )
        controller.handleFrame(
            FtMessage.SyncManifest(
                sessionId = begin.sessionId,
                generation = 0,
                seq = 0,
                total = 1,
                fin = true,
                truncated = false,
                caseCollision = false,
                entries = emptyList(),
            ),
        )

        val push = await<FtMessage.SyncPushBegin>()
        assertEquals("phone.txt", push.path)
        controller.handleFrame(
            FtMessage.SyncFileAccept(
                begin.sessionId, push.xferId, ProtocolConsts.Sync.FileAccept.OK,
            ),
        )
        val pushed = awaitPushPayload(push.xferId)
        assertArrayEquals(payload, pushed)
        controller.handleFrame(
            FtMessage.SyncFileResult(
                begin.sessionId, push.xferId, ProtocolConsts.Sync.FileResult.OK,
            ),
        )

        val end = await<FtMessage.SyncEnd>()
        assertEquals(ProtocolConsts.Sync.EndResult.DONE, end.result)
        assertEquals(1L, end.updated)
        assertTrue(repository.savedBaseline.isNotEmpty())
        assertEquals(SyncController.RESULT_OK, repository.lastRunResult)
    }

    @Test
fun deleteGuardWaitsForConfirmationThenDeletes() {
        val payload = "delete-me".toByteArray()
        val sha = shaHex(payload)
        tree.files["old.txt"] = payload
        repository.baselines["p1"] = mutableListOf(
            SyncBaselineEntry(
                path = "old.txt",
                isDir = false,
                pcSize = payload.size.toLong(),
                pcMtimeMs = 100,
                pcSha256 = sha,
                phoneSize = payload.size.toLong(),
                phoneMtimeMs = 100,
                phoneSha256 = sha,
            ),
        )
        repository.profiles["p1"] = repository.profiles.getValue("p1").copy(
            deleteGuard = true,
            deleteThreshold = 1,
        )

        controller.syncNow("p1")
        val begin = await<FtMessage.SyncBegin>()
        controller.handleFrame(
            FtMessage.SyncBeginAck(begin.sessionId, "root1", ProtocolConsts.Sync.BeginResult.OK, 0),
        )
        controller.handleFrame(
            FtMessage.SyncManifest(
                sessionId = begin.sessionId,
                generation = 0,
                seq = 0,
                total = 1,
                fin = true,
                truncated = false,
                caseCollision = false,
                entries = emptyList(),
            ),
        )

        assertTrue(
            "未进入删除确认",
            waitUntil(3_000) { controller.status.value?.waitingConfirm == true },
        )
        controller.confirmDeletes()

        val end = await<FtMessage.SyncEnd>()
        assertEquals(ProtocolConsts.Sync.EndResult.DONE, end.result)
        assertEquals(1L, end.deleted)
        assertTrue("手机文件应已删除", tree.files["old.txt"] == null)
        assertTrue(repository.baselines["p1"].orEmpty().isEmpty())
        assertEquals(SyncController.RESULT_OK, repository.lastRunResult)
    }

    @Test
fun conflictRequiresHashThenPcWins() {
        val phonePayload = "phone-version".toByteArray()
        val pcPayload = "pc-version-longer".toByteArray()
        tree.files["both.txt"] = phonePayload
        tree.mtimes["both.txt"] = 200
        val pcSha = shaHex(pcPayload)

        controller.syncNow("p1")
        val begin = await<FtMessage.SyncBegin>()
        controller.handleFrame(
            FtMessage.SyncBeginAck(begin.sessionId, "root1", ProtocolConsts.Sync.BeginResult.OK, 0),
        )
        controller.handleFrame(
            FtMessage.SyncManifest(
                sessionId = begin.sessionId,
                generation = 0,
                seq = 0,
                total = 1,
                fin = true,
                truncated = false,
                caseCollision = false,
                entries = listOf(
                    FtMessage.SyncManifestEntry(
                        "both.txt", false, pcPayload.size.toLong(), 300,
                    ),
                ),
            ),
        )

        val hashReq = await<FtMessage.SyncHashRequest>()
        controller.handleFrame(
            FtMessage.SyncHash(
                sessionId = begin.sessionId,
                reqId = hashReq.reqId,
                items = listOf(
                    FtMessage.SyncHashItem("both.txt", pcSha.hexBytes()),
                ),
            ),
        )

        val pull = await<FtMessage.SyncPullRequest>()
        controller.handleFrame(
            FtMessage.SyncPullBegin(
                sessionId = begin.sessionId,
                xferId = pull.xferId,
                path = "both.txt",
                size = pcPayload.size.toLong(),
                mtimeMs = 300,
                sha256 = pcSha.hexBytes(),
                offset = 0,
            ),
        )
        controller.handleFrame(
            FtMessage.SyncFileData(
                sessionId = begin.sessionId,
                xferId = pull.xferId,
                offset = 0,
                fin = true,
                data = pcPayload,
            ),
        )

        val end = await<FtMessage.SyncEnd>()
        assertEquals(ProtocolConsts.Sync.EndResult.DONE, end.result)
        val conflict = repository.insertedConflicts.single()
        assertEquals("both.txt", conflict.path)
        assertEquals(SyncConflictWinner.PC.ordinal, conflict.winner)
        assertArrayEquals(pcPayload, tree.files["both.txt"])
    }

    private fun waitUntil(timeoutMs: Long, condition: () -> Boolean): Boolean {
        val deadline = System.currentTimeMillis() + timeoutMs
        while (System.currentTimeMillis() < deadline) {
            if (condition()) return true
            Thread.sleep(10)
        }
        return condition()
    }

    @Test
fun cancelDuringPullRecordsCancelledRun() {
        val payload = "partial".toByteArray()
        val sha = shaHex(payload)

        controller.syncNow("p1")
        val begin = await<FtMessage.SyncBegin>()
        controller.handleFrame(
            FtMessage.SyncBeginAck(begin.sessionId, "root1", ProtocolConsts.Sync.BeginResult.OK, 0),
        )
        controller.handleFrame(
            FtMessage.SyncManifest(
                sessionId = begin.sessionId,
                generation = 0,
                seq = 0,
                total = 1,
                fin = true,
                truncated = false,
                caseCollision = false,
                entries = listOf(
                    FtMessage.SyncManifestEntry("pc.txt", false, payload.size.toLong(), 100),
                ),
            ),
        )
        val pull = await<FtMessage.SyncPullRequest>()
        controller.handleFrame(
            FtMessage.SyncPullBegin(
                sessionId = begin.sessionId,
                xferId = pull.xferId,
                path = "pc.txt",
                size = payload.size.toLong(),
                mtimeMs = 100,
                sha256 = sha.hexBytes(),
                offset = 0,
            ),
        )
        controller.cancel()

        val cancel = await<FtMessage.SyncCancel>()
        assertEquals(begin.sessionId, cancel.sessionId)
        assertTrue(
            "取消后应写入 CANCELLED 运行记录，实际=${repository.lastRunResult}",
            waitUntil(3_000) { repository.lastRunResult == SyncController.RESULT_CANCELLED },
        )
        assertTrue("取消后不应落盘", tree.files["pc.txt"] == null)
    }

    /** 上传分块可能包含末尾空 FIN 帧：等 FIN 后按 offset 拼出完整 payload。 */
    private fun awaitPushPayload(xferId: Int, timeoutMs: Long = 5_000): ByteArray {
        val deadline = System.currentTimeMillis() + timeoutMs
        while (System.currentTimeMillis() < deadline) {
            val frames = sent.filterIsInstance<FtMessage.SyncFileData>().filter { it.xferId == xferId }
            if (frames.any { it.fin }) {
                val out = ByteArrayOutputStream()
                frames.sortedBy { it.offset }.forEach { out.write(it.data) }
                return out.toByteArray()
            }
            Thread.sleep(10)
        }
        throw AssertionError("上传未收到 FIN 数据帧，已收到=${sent.map { it::class.simpleName }}")
    }

    private inline fun <reified T : FtMessage> await(timeoutMs: Long = 5_000): T {
        val deadline = System.currentTimeMillis() + timeoutMs
        while (System.currentTimeMillis() < deadline) {
            sent.firstOrNull { it is T }?.let { return it as T }
            Thread.sleep(10)
        }
        throw AssertionError("未收到 ${T::class.simpleName}，已收到=${sent.map { it::class.simpleName }}")
    }

    private fun String.hexBytes(): ByteArray =
        chunked(2).map { it.toInt(16).toByte() }.toByteArray()

    private companion object {
        fun shaHex(bytes: ByteArray): String =
            MessageDigest.getInstance("SHA-256").digest(bytes)
                .joinToString("") { "%02x".format(it) }
    }
}