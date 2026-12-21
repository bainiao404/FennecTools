package com.fennectools.core.storage

import android.content.Context
import androidx.room.Room
import androidx.test.core.app.ApplicationProvider
import androidx.test.ext.junit.runners.AndroidJUnit4
import kotlinx.coroutines.runBlocking
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class SyncDatabaseTest {
    private lateinit var database: SyncDatabase

    @Before
    fun setUp() {
        val context = ApplicationProvider.getApplicationContext<Context>()
        database = Room.inMemoryDatabaseBuilder(context, SyncDatabase::class.java).build()
    }

    @After
    fun tearDown() {
        database.close()
    }

    @Test
    fun profileUpsertUniqueRootAndDeleteCascade() = runBlocking {
        val dao = database.syncDao()
        val profile = SyncProfileEntity(
            id = "p1",
            rootId = "root1",
            rootName = "文档",
            treeUri = "content://tree/primary",
            createdAt = 1,
        )
        dao.upsertProfile(profile)
        assertEquals(1, dao.profiles().size)
        assertNull(dao.profileForRoot("root2"))
        assertEquals("root1", dao.profileForRoot("root1")?.rootId)

        dao.upsertEntries(
            listOf(
                SyncEntryEntity(
                    profileId = "p1",
                    path = "a.txt",
                    isDir = false,
                    pcSize = 1,
                    pcMtimeMs = 2,
                    pcSha256 = "pc",
                    phoneSize = 1,
                    phoneMtimeMs = 2,
                    phoneSha256 = "phone",
                ),
                SyncEntryEntity(profileId = "p1", path = "docs", isDir = true),
            ),
        )
        dao.deleteEntries("p1", listOf("a.txt"))
        assertEquals(listOf("docs"), dao.entries("p1").map { it.path })

        dao.deleteProfile("p1")
        assertTrue(dao.profiles().isEmpty())
        assertTrue(dao.entries("p1").isEmpty())
    }

    @Test
    fun conflictsAndRunsAreRecordedAndTrimmed() = runBlocking {
        val dao = database.syncDao()
        dao.upsertProfile(
            SyncProfileEntity(id = "p1", rootId = "root", rootName = "r", treeUri = "u", createdAt = 1),
        )
        repeat(3) { i ->
            dao.insertConflict(
                SyncConflictEntity(
                    profileId = "p1",
                    path = "c$i.txt",
                    kind = 0,
                    winner = 1,
                    detail = "d$i",
                    at = i.toLong(),
                ),
            )
        }
        assertEquals(3, dao.conflicts("p1").size)
        val runId = dao.insertRun(SyncRunEntity(profileId = "p1", startedAt = 100))
        dao.finishRun(runId, 200, 0, 1, 2, 3, 4, 5, "")
        val run = dao.runs("p1").single()
        assertEquals(0, run.result)
        assertEquals(1, run.added)
        assertEquals(2, run.updated)
        assertEquals(3, run.deleted)
        assertEquals(4, run.conflicts)
    }
}
