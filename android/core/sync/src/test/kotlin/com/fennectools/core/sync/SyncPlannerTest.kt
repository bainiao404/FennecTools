package com.fennectools.core.sync

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertIs
import kotlin.test.assertTrue

class SyncPlannerTest {
    private fun file(
        path: String,
        size: Long = 10,
        mtime: Long = 100,
        sha: String? = "sha-$path",
    ) = SyncInventoryEntry(path, false, size, mtime, sha)

    private fun dir(path: String, mtime: Long = 100) = SyncInventoryEntry(path, true, 0, mtime, null)

    private fun base(
        path: String,
        pcSha: String? = "sha-$path",
        phoneSha: String? = "sha-$path",
        pcSize: Long = 10,
        pcMtime: Long = 100,
        phoneSize: Long = 10,
        phoneMtime: Long = 100,
        isDir: Boolean = false,
    ) = SyncBaselineEntry(path, isDir, pcSize, pcMtime, pcSha, phoneSize, phoneMtime, phoneSha)

    @Test
    fun 首次合并_单侧新增() {
        val plan = SyncPlanner.plan(
            pc = listOf(file("pc-only.txt"), dir("pc-dir")),
            phone = listOf(file("phone-only.txt"), dir("phone-dir")),
        )
        assertTrue(plan.pendingPcHashPaths.isEmpty())
        assertEquals(
            listOf<SyncOperation>(
                SyncOperation.CreatePhoneDir("pc-dir"),
                SyncOperation.PullFile("pc-only.txt", 10, 100),
                SyncOperation.MkdirPc("phone-dir"),
                SyncOperation.PushFile("phone-only.txt", 10, 100, "sha-phone-only.txt"),
            ),
            plan.operations,
        )
        assertEquals(4, plan.baselineUpserts.size)
    }

    @Test
    fun 首次同名相同内容只写baseline() {
        val plan = SyncPlanner.plan(
            pc = listOf(file("same.txt", sha = "same-sha")),
            phone = listOf(file("same.txt", sha = "same-sha")),
        )
        assertTrue(plan.operations.isEmpty())
        assertTrue(plan.pendingPcHashPaths.isEmpty())
        assertEquals(1, plan.baselineUpserts.size)
    }

    @Test
    fun 首次同名不同内容_最新修改优先() {
        val plan = SyncPlanner.plan(
            pc = listOf(file("conflict.txt", mtime = 200, sha = "pc-sha")),
            phone = listOf(file("conflict.txt", mtime = 300, sha = "phone-sha")),
        )
        assertEquals(1, plan.conflicts.size)
        assertEquals(SyncConflictWinner.PHONE, plan.conflicts.single().winner)
        assertIs<SyncOperation.PushFile>(plan.operations.single())
    }

    @Test
    fun 首次同名不同内容_平手PC胜() {
        val plan = SyncPlanner.plan(
            pc = listOf(file("tie.txt", mtime = 300, sha = "pc-sha")),
            phone = listOf(file("tie.txt", mtime = 300, sha = "phone-sha")),
        )
        assertEquals(SyncConflictWinner.PC, plan.conflicts.single().winner)
        assertIs<SyncOperation.PullFile>(plan.operations.single())
    }

    @Test
    fun 手机mtime不可靠时PC胜() {
        val plan = SyncPlanner.plan(
            pc = listOf(file("unreliable.txt", mtime = 100, sha = "pc-sha")),
            phone = listOf(file("unreliable.txt", mtime = 900, sha = "phone-sha")),
            pcShas = mapOf("unreliable.txt" to "pc-sha"),
            options = SyncPlanOptions(phoneMtimeReliable = false),
        )
        assertEquals(SyncConflictWinner.PC, plan.conflicts.single().winner)
        assertIs<SyncOperation.PullFile>(plan.operations.single())
    }

    @Test
    fun 单侧修改按baseline传播() {
        val plan = SyncPlanner.plan(
            pc = listOf(file("pulled.txt", size = 20, mtime = 200, sha = "pulled-new")),
            phone = listOf(file("pushed.txt", size = 30, mtime = 300, sha = "phone-new")),
            baseline = listOf(base("pulled.txt"), base("pushed.txt")),
        )
        assertEquals(
            listOf<SyncOperation>(
                SyncOperation.PullFile("pulled.txt", 20, 200),
                SyncOperation.PushFile("pushed.txt", 30, 300, "phone-new"),
            ),
            plan.operations,
        )
    }

    @Test
    fun 严格删除_未修改侧跟随删除() {
        val plan = SyncPlanner.plan(
            pc = listOf(file("keep.txt"), file("deleted-pc.txt")),
            phone = listOf(file("keep.txt"), file("deleted-phone.txt")),
            baseline = listOf(base("deleted-phone.txt"), base("deleted-pc.txt"), base("keep.txt")),
        )
        assertEquals(
            listOf<SyncOperation>(
                SyncOperation.DeletePc("deleted-pc.txt"),
                SyncOperation.DeletePhone("deleted-phone.txt"),
            ),
            plan.operations,
        )
        assertEquals(listOf("deleted-pc.txt", "deleted-phone.txt"), plan.baselineDeletes)
    }

    @Test
    fun 删除与修改冲突保留修改方() {
        // PC 删除、手机修改
        val pcDeleted = SyncPlanner.plan(
            pc = emptyList(),
            phone = listOf(file("resurrect.txt", size = 99, mtime = 900, sha = "phone-new")),
            baseline = listOf(base("resurrect.txt")),
        )
        assertEquals(SyncConflictWinner.PHONE, pcDeleted.conflicts.single().winner)
        assertIs<SyncOperation.PushFile>(pcDeleted.operations.single())

        // 手机删除、PC 修改（PC SHA 未变=仅元数据 → 仍删除）
        val metadataOnly = SyncPlanner.plan(
            pc = listOf(file("metadata-only.txt", size = 11, mtime = 200, sha = "sha-metadata-only.txt")),
            phone = emptyList(),
            baseline = listOf(base("metadata-only.txt")),
            pcShas = mapOf("metadata-only.txt" to "sha-metadata-only.txt"),
        )
        assertIs<SyncOperation.DeletePc>(metadataOnly.operations.single())

        // 手机删除、PC 内容变化 → 保留 PC
        val pcModified = SyncPlanner.plan(
            pc = listOf(file("pc-modified.txt", size = 20, mtime = 200, sha = "pc-new")),
            phone = emptyList(),
            baseline = listOf(base("pc-modified.txt")),
            pcShas = mapOf("pc-modified.txt" to "pc-new"),
        )
        assertEquals(SyncConflictWinner.PC, pcModified.conflicts.single().winner)
        assertIs<SyncOperation.PullFile>(pcModified.operations.single())
    }

    @Test
    fun 两端都改且SHA相同只更新baseline() {
        val plan = SyncPlanner.plan(
            pc = listOf(file("both.txt", size = 20, mtime = 200, sha = "same-new")),
            phone = listOf(file("both.txt", size = 20, mtime = 300, sha = "same-new")),
            baseline = listOf(base("both.txt")),
            pcShas = mapOf("both.txt" to "same-new"),
        )
        assertTrue(plan.operations.isEmpty())
        assertTrue(plan.conflicts.isEmpty())
        assertEquals(1, plan.baselineUpserts.size)
    }

    @Test
    fun 两端都改_最新修改优先() {
        val plan = SyncPlanner.plan(
            pc = listOf(file("both.txt", size = 20, mtime = 400, sha = "pc-new")),
            phone = listOf(file("both.txt", size = 30, mtime = 300, sha = "phone-new")),
            baseline = listOf(base("both.txt")),
            pcShas = mapOf("both.txt" to "pc-new"),
        )
        assertEquals(SyncConflictWinner.PC, plan.conflicts.single().winner)
        assertIs<SyncOperation.PullFile>(plan.operations.single())
    }

    @Test
    fun 缺PC哈希时输出pending并重跑后裁决() {
        val first = SyncPlanner.plan(
            pc = listOf(file("pending.txt", mtime = 200, sha = null)),
            phone = listOf(file("pending.txt", mtime = 100, sha = "phone-sha")),
        )
        assertEquals(listOf("pending.txt"), first.pendingPcHashPaths)
        assertTrue(first.operations.isEmpty())

        val second = SyncPlanner.plan(
            pc = listOf(file("pending.txt", mtime = 200, sha = null)),
            phone = listOf(file("pending.txt", mtime = 100, sha = "phone-sha")),
            pcShas = mapOf("pending.txt" to "pc-sha"),
        )
        assertTrue(second.pendingPcHashPaths.isEmpty())
        assertEquals(SyncConflictWinner.PC, second.conflicts.single().winner)
        assertIs<SyncOperation.PullFile>(second.operations.single())
    }

    @Test
    fun 空目录参与同步与删除() {
        val created = SyncPlanner.plan(pc = listOf(dir("new-dir")), phone = emptyList())
        assertIs<SyncOperation.CreatePhoneDir>(created.operations.single())

        val deleted = SyncPlanner.plan(
            pc = emptyList(),
            phone = listOf(dir("old-dir")),
            baseline = listOf(base("old-dir", isDir = true)),
        )
        assertIs<SyncOperation.DeletePhone>(deleted.operations.single())
    }

    @Test
    fun 同名类型冲突跳过() {
        val plan = SyncPlanner.plan(
            pc = listOf(dir("mixed")),
            phone = listOf(file("mixed", sha = "phone-sha")),
        )
        assertEquals(SyncConflictKind.TYPE_MISMATCH, plan.conflicts.single().kind)
        assertTrue(plan.operations.isEmpty())
    }

    @Test
    fun baseline清除与统计() {
        val plan = SyncPlanner.plan(
            pc = emptyList(),
            phone = emptyList(),
            baseline = listOf(base("gone.txt")),
        )
        assertTrue(plan.operations.isEmpty())
        assertEquals(listOf("gone.txt"), plan.baselineDeletes)
        assertEquals(0, plan.stats.deletedPhone + plan.stats.deletedPc)
    }
}
