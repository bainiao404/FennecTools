package com.fennectools.core.sync

import android.content.Context
import androidx.room.Room
import androidx.test.core.app.ApplicationProvider
import androidx.test.ext.junit.runners.AndroidJUnit4
import com.fennectools.core.storage.SyncDatabase
import com.fennectools.core.sync.SyncBaselineEntry
import com.fennectools.core.sync.SyncConflictRecord
import com.fennectools.core.sync.SyncProfile
import kotlinx.coroutines.runBlocking
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith

/** S2：Room 版 SyncRepository 的映射/级联/事务语义。 */
@RunWith(AndroidJUnit4::class)
class RoomSyncRepositoryTest {

    private lateinit var database: SyncDatabase
    private lateinit var repository: RoomSyncRepository

    @Before
    fun setUp() {
        val context: Context = ApplicationProvider.getApplicationContext()
        database = Room.inMemoryDatabaseBuilder(context, SyncDatabase::class.java)
            .allowMainThreadQueries()
            .build()
        repository = RoomSyncRepository(database.syncDao())
    }

    @After
    fun tearDown() {
        database.close()
    }

    private fun profile(id: String = "p1", rootId: String = "root1") = SyncProfile(
        id = id,
        rootId = rootId,
        rootName = "share",
        treeUri = "content://test/tree/$rootId",
        createdAt = 100,
    )

    @Test
    fun profileRoundTripAndDeleteCascade() = runBlocking {
        repository.upsertProfile(profile())
        assertEquals("share", repository.profile("p1")?.rootName)
        assertEquals("p1", repository.profileForRoot("root1")?.id)
        assertEquals(1, repository.profiles().size)

        repository.saveBaseline(
            profileId = "p1",
            entries = listOf(
                SyncBaselineEntry("a.txt", false, 1, 2, "pc", 3, 4, "phone"),
            ),
            docUriByPath = mapOf("a.txt" to "content://doc/a"),
            now = 200,
        )
        assertEquals(1, repository.baseline("p1").size)

        repository.deleteProfile("p1")
        assertNull(repository.profile("p1"))
        assertTrue(repository.baseline("p1").isEmpty())
    }

    @Test
    fun baselineSaveDeleteAndAll() = runBlocking {
        repository.upsertProfile(profile())
        repository.saveBaseline(
            profileId = "p1",
            entries = listOf(
                SyncBaselineEntry("a.txt", false, 1, 2, "pc-a", 3, 4, "phone-a"),
                SyncBaselineEntry("dir", true, 0, 0, null, 0, 0, null),
            ),
            docUriByPath = mapOf("a.txt" to "doc-a", "dir" to "doc-dir"),
            now = 200,
        )
        assertEquals(2, repository.baseline("p1").size)

        repository.deleteBaseline("p1", listOf("a.txt"))
        assertEquals(listOf("dir"), repository.baseline("p1").map { it.path })

        repository.deleteAllBaseline("p1")
        assertTrue(repository.baseline("p1").isEmpty())
    }

    @Test
    fun conflictAndRunLifecycle() = runBlocking {
        repository.upsertProfile(profile())
        repository.insertConflict(
            "p1",
            SyncConflictRecord(path = "a.txt", kind = 1, winner = 0, detail = "d", at = 300),
        )
        repository.trimConflicts("p1")
        val conflict = repository.conflicts("p1").single()
        assertEquals("a.txt", conflict.path)
        assertEquals(300, conflict.at)

        repository.startRun("p1", startedAt = 400)
        repository.finishLatestRun(
            profileId = "p1",
            now = 500,
            result = SyncController.RESULT_OK,
            done = 3,
            error = "",
        )
        val updated = repository.profile("p1")
        assertEquals(500L, updated?.lastSyncAt)
        assertEquals(SyncController.RESULT_OK, updated?.lastResult)

        repository.deleteConflicts("p1")
        assertTrue(repository.conflicts("p1").isEmpty())
    }
}