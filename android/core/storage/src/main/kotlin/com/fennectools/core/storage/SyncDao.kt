package com.fennectools.core.storage

import androidx.room.Dao
import androidx.room.Insert
import androidx.room.OnConflictStrategy
import androidx.room.Query
import androidx.room.Transaction

@Dao
interface SyncDao {
    // ---- profiles ----
    @Insert(onConflict = OnConflictStrategy.REPLACE)
    suspend fun upsertProfile(profile: SyncProfileEntity)

    @Query("SELECT * FROM sync_profiles ORDER BY created_at ASC")
    suspend fun profiles(): List<SyncProfileEntity>

    @Query("SELECT * FROM sync_profiles WHERE root_id=:rootId LIMIT 1")
    suspend fun profileForRoot(rootId: String): SyncProfileEntity?

    @Query("SELECT * FROM sync_profiles WHERE id=:id LIMIT 1")
    suspend fun profile(id: String): SyncProfileEntity?

    @Query("DELETE FROM sync_profiles WHERE id=:id")
    suspend fun deleteProfile(id: String)

    @Query("UPDATE sync_profiles SET last_sync_at=:at, last_result=:result, last_error=:error WHERE id=:id")
    suspend fun updateLastRun(id: String, at: Long, result: Int, error: String)

    // ---- baseline ----
    @Insert(onConflict = OnConflictStrategy.REPLACE)
    suspend fun upsertEntries(entries: List<SyncEntryEntity>)

    @Query("SELECT * FROM sync_entries WHERE profile_id=:profileId")
    suspend fun entries(profileId: String): List<SyncEntryEntity>

    @Query("DELETE FROM sync_entries WHERE profile_id=:profileId AND path IN (:paths)")
    suspend fun deleteEntries(profileId: String, paths: List<String>)

    @Query("DELETE FROM sync_entries WHERE profile_id=:profileId")
    suspend fun deleteAllEntries(profileId: String)

    @Query("UPDATE sync_entries SET doc_uri=:docUri WHERE profile_id=:profileId AND path=:path")
    suspend fun updateDocUri(profileId: String, path: String, docUri: String)

    // ---- conflicts ----
    @Insert
    suspend fun insertConflict(conflict: SyncConflictEntity)

    @Query("SELECT * FROM sync_conflicts WHERE profile_id=:profileId ORDER BY at DESC, id DESC LIMIT :limit")
    suspend fun conflicts(profileId: String, limit: Int = 100): List<SyncConflictEntity>

    @Query("SELECT COUNT(*) FROM sync_conflicts WHERE profile_id=:profileId")
    suspend fun conflictCount(profileId: String): Int

    @Query("DELETE FROM sync_conflicts WHERE profile_id=:profileId")
    suspend fun deleteConflicts(profileId: String)

    @Transaction
    suspend fun trimConflicts(profileId: String, max: Int = 1000) {
        val count = conflictCount(profileId)
        if (count <= max) return
        deleteOldConflicts(profileId, count - max)
    }

    @Query(
        "DELETE FROM sync_conflicts WHERE id IN " +
            "(SELECT id FROM sync_conflicts WHERE profile_id=:profileId " +
            "ORDER BY at DESC, id DESC LIMIT -1 OFFSET :offset)",
    )
    suspend fun deleteOldConflicts(profileId: String, offset: Int)

    // ---- runs ----
    @Insert
    suspend fun insertRun(run: SyncRunEntity): Long

    @Query("UPDATE sync_runs SET ended_at=:endedAt, result=:result, added=:added, updated=:updated, deleted=:deleted, conflicts=:conflicts, failed=:failed, detail=:detail WHERE id=:id")
    suspend fun finishRun(
        id: Long,
        endedAt: Long,
        result: Int,
        added: Int,
        updated: Int,
        deleted: Int,
        conflicts: Int,
        failed: Int,
        detail: String,
    )

    @Query("SELECT * FROM sync_runs WHERE profile_id=:profileId ORDER BY started_at DESC LIMIT :limit")
    suspend fun runs(profileId: String, limit: Int = 20): List<SyncRunEntity>

    @Transaction
    suspend fun trimRuns(profileId: String, max: Int = 50) {
        deleteOldRuns(profileId, max)
    }

    @Query(
        "DELETE FROM sync_runs WHERE id IN (SELECT id FROM sync_runs WHERE profile_id=:profileId " +
            "ORDER BY started_at DESC LIMIT -1 OFFSET :offset)",
    )
    suspend fun deleteOldRuns(profileId: String, offset: Int)
}
