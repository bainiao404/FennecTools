package com.fennectools.core.sync

import android.content.Context
import com.fennectools.core.storage.SyncConflictEntity
import com.fennectools.core.storage.SyncDao
import com.fennectools.core.storage.SyncDatabase
import com.fennectools.core.storage.SyncEntryEntity
import com.fennectools.core.storage.SyncProfileEntity
import com.fennectools.core.storage.SyncRunEntity
import com.fennectools.core.sync.SyncBaselineEntry
import com.fennectools.core.sync.SyncConflictRecord
import com.fennectools.core.sync.SyncProfile
import com.fennectools.core.sync.SyncRepository

/**
 * S2：`SyncRepository` 的 Room 实现。
 * 控制器不再直接依赖 Room 实体/DAO；后续可用 fake 在 JVM/仪器测试中驱动同步流程。
 */
class RoomSyncRepository(private val dao: SyncDao) : SyncRepository {

    companion object {
        fun create(context: Context): RoomSyncRepository =
            RoomSyncRepository(SyncDatabase.create(context.applicationContext).syncDao())
    }

    override suspend fun profiles(): List<SyncProfile> = dao.profiles().map { it.toDomain() }

    override suspend fun profile(id: String): SyncProfile? = dao.profile(id)?.toDomain()

    override suspend fun profileForRoot(rootId: String): SyncProfile? =
        dao.profileForRoot(rootId)?.toDomain()

    override suspend fun upsertProfile(profile: SyncProfile) = dao.upsertProfile(profile.toEntity())

    override suspend fun deleteProfile(id: String) = dao.deleteProfile(id)

    override suspend fun baseline(profileId: String): List<SyncBaselineEntry> =
        dao.entries(profileId).map { it.toBaseline() }

    override suspend fun saveBaseline(
        profileId: String,
        entries: List<SyncBaselineEntry>,
        docUriByPath: Map<String, String>,
        now: Long,
    ) {
        if (entries.isEmpty()) return
        dao.upsertEntries(
            entries.map { it.toEntity(profileId, now, docUriByPath[it.path].orEmpty()) },
        )
    }

    override suspend fun deleteBaseline(profileId: String, paths: List<String>) {
        if (paths.isNotEmpty()) dao.deleteEntries(profileId, paths)
    }

    override suspend fun deleteAllBaseline(profileId: String) = dao.deleteAllEntries(profileId)

    override suspend fun conflicts(profileId: String): List<SyncConflictRecord> =
        dao.conflicts(profileId).map { it.toRecord() }

    override suspend fun insertConflict(profileId: String, conflict: SyncConflictRecord) {
        dao.insertConflict(
            SyncConflictEntity(
                profileId = profileId,
                path = conflict.path,
                kind = conflict.kind,
                winner = conflict.winner,
                detail = conflict.detail,
                copyPath = conflict.copyPath,
                at = conflict.at,
            ),
        )
    }

    override suspend fun deleteConflicts(profileId: String) = dao.deleteConflicts(profileId)

    override suspend fun trimConflicts(profileId: String) = dao.trimConflicts(profileId)

    override suspend fun startRun(profileId: String, startedAt: Long) {
        dao.insertRun(SyncRunEntity(profileId = profileId, startedAt = startedAt))
    }

    override suspend fun finishLatestRun(
        profileId: String,
        now: Long,
        result: Int,
        done: Int,
        error: String,
    ) {
        dao.updateLastRun(profileId, now, result, error)
        val runs = dao.runs(profileId, 1)
        if (runs.isNotEmpty()) {
            dao.finishRun(runs.first().id, now, result, done, 0, 0, 0, 0, error)
        }
        dao.trimRuns(profileId)
    }
}

private fun SyncProfileEntity.toDomain() = SyncProfile(
    id = id,
    rootId = rootId,
    rootName = rootName,
    treeUri = treeUri,
    lanAuto = lanAuto,
    btSync = btSync,
    deleteGuard = deleteGuard,
    deleteThreshold = deleteThreshold,
    keepConflictCopy = keepConflictCopy,
    createdAt = createdAt,
    lastSyncAt = lastSyncAt,
    lastResult = lastResult,
    lastError = lastError,
)

private fun SyncProfile.toEntity() = SyncProfileEntity(
    id = id,
    rootId = rootId,
    rootName = rootName,
    treeUri = treeUri,
    lanAuto = lanAuto,
    btSync = btSync,
    deleteGuard = deleteGuard,
    deleteThreshold = deleteThreshold,
    keepConflictCopy = keepConflictCopy,
    createdAt = createdAt,
    lastSyncAt = lastSyncAt,
    lastResult = lastResult,
    lastError = lastError,
)

private fun SyncEntryEntity.toBaseline() = SyncBaselineEntry(
    path = path,
    isDir = isDir,
    pcSize = pcSize,
    pcMtimeMs = pcMtimeMs,
    pcSha256 = pcSha256.ifEmpty { null },
    phoneSize = phoneSize,
    phoneMtimeMs = phoneMtimeMs,
    phoneSha256 = phoneSha256.ifEmpty { null },
)

private fun SyncBaselineEntry.toEntity(
    profileId: String,
    now: Long,
    docUri: String,
) = SyncEntryEntity(
    profileId = profileId,
    path = path,
    isDir = isDir,
    pcSize = pcSize,
    pcMtimeMs = pcMtimeMs,
    pcSha256 = pcSha256.orEmpty(),
    phoneSize = phoneSize,
    phoneMtimeMs = phoneMtimeMs,
    phoneSha256 = phoneSha256.orEmpty(),
    docUri = docUri,
    updatedAt = now,
)

private fun SyncConflictEntity.toRecord() = SyncConflictRecord(
    id = id,
    path = path,
    kind = kind,
    winner = winner,
    detail = detail,
    copyPath = copyPath,
    at = at,
)