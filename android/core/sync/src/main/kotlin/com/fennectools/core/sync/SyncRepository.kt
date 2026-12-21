package com.fennectools.core.sync

/** 同步 profile（Room `sync_profiles` 的纯 Kotlin 投影）。 */
data class SyncProfile(
    val id: String,
    val rootId: String,
    val rootName: String,
    val treeUri: String,
    val lanAuto: Boolean = true,
    val btSync: Boolean = false,
    val deleteGuard: Boolean = false,
    val deleteThreshold: Int = 1000,
    val keepConflictCopy: Boolean = false,
    val createdAt: Long = 0,
    val lastSyncAt: Long = 0,
    val lastResult: Int = 0,
    val lastError: String = "",
)

/** 冲突记录（Room `sync_conflicts` 的纯 Kotlin 投影）。 */
data class SyncConflictRecord(
    val id: Long = 0,
    val path: String,
    val kind: Int,
    val winner: Int,
    val detail: String = "",
    val copyPath: String = "",
    val at: Long,
)

/**
 * S2：同步持久化端口（app 侧 Room 实现，core 不依赖 Android/Room）。
 * 所有方法在 sync worker 线程调用；实现可阻塞。
 */
interface SyncRepository {
    suspend fun profiles(): List<SyncProfile>
    suspend fun profile(id: String): SyncProfile?
    suspend fun profileForRoot(rootId: String): SyncProfile?
    suspend fun upsertProfile(profile: SyncProfile)
    suspend fun deleteProfile(id: String)

    suspend fun baseline(profileId: String): List<SyncBaselineEntry>
    suspend fun saveBaseline(
        profileId: String,
        entries: List<SyncBaselineEntry>,
        docUriByPath: Map<String, String>,
        now: Long,
    )
    suspend fun deleteBaseline(profileId: String, paths: List<String>)
    suspend fun deleteAllBaseline(profileId: String)

    suspend fun conflicts(profileId: String): List<SyncConflictRecord>
    suspend fun insertConflict(profileId: String, conflict: SyncConflictRecord)
    suspend fun deleteConflicts(profileId: String)
    suspend fun trimConflicts(profileId: String)

    suspend fun startRun(profileId: String, startedAt: Long)

    /** 结束最近一次 run + 更新 profile 汇总 + 裁剪历史（原 finishRun 事务语义）。 */
    suspend fun finishLatestRun(
        profileId: String,
        now: Long,
        result: Int,
        done: Int,
        error: String,
    )
}