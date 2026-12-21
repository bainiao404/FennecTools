package com.fennectools.core.storage

import androidx.room.ColumnInfo
import androidx.room.Entity
import androidx.room.ForeignKey
import androidx.room.Index
import androidx.room.PrimaryKey

/** 0.41.0 文件夹自动同步：手机端 profile（一条 PC root ↔ 一个 SAF 目录）。 */
@Entity(tableName = "sync_profiles", indices = [Index(value = ["root_id"], unique = true)])
data class SyncProfileEntity(
    @PrimaryKey @ColumnInfo(name = "id") val id: String,
    @ColumnInfo(name = "root_id") val rootId: String,
    @ColumnInfo(name = "root_name") val rootName: String,
    @ColumnInfo(name = "tree_uri") val treeUri: String,
    @ColumnInfo(name = "lan_auto", defaultValue = "1") val lanAuto: Boolean = true,
    @ColumnInfo(name = "bt_sync", defaultValue = "0") val btSync: Boolean = false,
    @ColumnInfo(name = "delete_guard", defaultValue = "0") val deleteGuard: Boolean = false,
    @ColumnInfo(name = "delete_threshold", defaultValue = "1000") val deleteThreshold: Int = 1000,
    @ColumnInfo(name = "keep_conflict_copy", defaultValue = "0") val keepConflictCopy: Boolean = false,
    @ColumnInfo(name = "created_at") val createdAt: Long,
    @ColumnInfo(name = "last_sync_at", defaultValue = "0") val lastSyncAt: Long = 0,
    @ColumnInfo(name = "last_result", defaultValue = "0") val lastResult: Int = 0,
    @ColumnInfo(name = "last_error", defaultValue = "") val lastError: String = "",
)

/** baseline：上次成功同步后的两端元数据与 SHA。 */
@Entity(
    tableName = "sync_entries",
    primaryKeys = ["profile_id", "path"],
    foreignKeys = [
        ForeignKey(
            entity = SyncProfileEntity::class,
            parentColumns = ["id"],
            childColumns = ["profile_id"],
            onDelete = ForeignKey.CASCADE,
        ),
    ],
    indices = [Index(value = ["profile_id"])],
)
data class SyncEntryEntity(
    @ColumnInfo(name = "profile_id") val profileId: String,
    @ColumnInfo(name = "path") val path: String,
    @ColumnInfo(name = "is_dir") val isDir: Boolean,
    @ColumnInfo(name = "pc_size", defaultValue = "0") val pcSize: Long = 0,
    @ColumnInfo(name = "pc_mtime", defaultValue = "0") val pcMtimeMs: Long = 0,
    @ColumnInfo(name = "pc_sha", defaultValue = "") val pcSha256: String = "",
    @ColumnInfo(name = "phone_size", defaultValue = "0") val phoneSize: Long = 0,
    @ColumnInfo(name = "phone_mtime", defaultValue = "0") val phoneMtimeMs: Long = 0,
    @ColumnInfo(name = "phone_sha", defaultValue = "") val phoneSha256: String = "",
    @ColumnInfo(name = "doc_uri", defaultValue = "") val docUri: String = "",
    @ColumnInfo(name = "updated_at", defaultValue = "0") val updatedAt: Long = 0,
)

/** 冲突记录（最多 1000 条，控制器裁剪）。 */
@Entity(
    tableName = "sync_conflicts",
    foreignKeys = [
        ForeignKey(
            entity = SyncProfileEntity::class,
            parentColumns = ["id"],
            childColumns = ["profile_id"],
            onDelete = ForeignKey.CASCADE,
        ),
    ],
    indices = [Index(value = ["profile_id"])],
)
data class SyncConflictEntity(
    @PrimaryKey(autoGenerate = true) @ColumnInfo(name = "id") val id: Long = 0,
    @ColumnInfo(name = "profile_id") val profileId: String,
    @ColumnInfo(name = "path") val path: String,
    @ColumnInfo(name = "kind") val kind: Int,
    @ColumnInfo(name = "winner") val winner: Int,
    @ColumnInfo(name = "detail", defaultValue = "") val detail: String = "",
    @ColumnInfo(name = "copy_path", defaultValue = "") val copyPath: String = "",
    @ColumnInfo(name = "at") val at: Long,
)

/** 同步运行记录（最多 50 条）。 */
@Entity(
    tableName = "sync_runs",
    foreignKeys = [
        ForeignKey(
            entity = SyncProfileEntity::class,
            parentColumns = ["id"],
            childColumns = ["profile_id"],
            onDelete = ForeignKey.CASCADE,
        ),
    ],
    indices = [Index(value = ["profile_id"])],
)
data class SyncRunEntity(
    @PrimaryKey(autoGenerate = true) @ColumnInfo(name = "id") val id: Long = 0,
    @ColumnInfo(name = "profile_id") val profileId: String,
    @ColumnInfo(name = "started_at") val startedAt: Long,
    @ColumnInfo(name = "ended_at", defaultValue = "0") val endedAt: Long = 0,
    @ColumnInfo(name = "result", defaultValue = "0") val result: Int = 0,
    @ColumnInfo(name = "added", defaultValue = "0") val added: Int = 0,
    @ColumnInfo(name = "updated", defaultValue = "0") val updated: Int = 0,
    @ColumnInfo(name = "deleted", defaultValue = "0") val deleted: Int = 0,
    @ColumnInfo(name = "conflicts", defaultValue = "0") val conflicts: Int = 0,
    @ColumnInfo(name = "failed", defaultValue = "0") val failed: Int = 0,
    @ColumnInfo(name = "detail", defaultValue = "") val detail: String = "",
)
