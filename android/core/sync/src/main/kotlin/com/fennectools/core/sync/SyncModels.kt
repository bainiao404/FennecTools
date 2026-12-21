package com.fennectools.core.sync

/**
 * 文件夹自动同步（协议 v2.1/0.41.0）纯 Kotlin 模型。
 *
 * 手机端是唯一的计划/冲突裁决方；PC 只提供 inventory、哈希与文件/目录原语。
 * 所有路径都是根内 POSIX 风格相对路径（`/` 分隔，无前导 `/`）。
 */

/** 一端 inventory 条目。手机侧文件条目必须带全量 SHA-256 hex；目录 SHA 为 null。 */
data class SyncInventoryEntry(
    val path: String,
    val isDir: Boolean,
    val size: Long = 0,
    val mtimeMs: Long = 0,
    val sha256: String? = null,
)

/** baseline：上次成功同步后的共同状态（两端各自的 size/mtime + 内容 SHA hex）。 */
data class SyncBaselineEntry(
    val path: String,
    val isDir: Boolean,
    val pcSize: Long,
    val pcMtimeMs: Long,
    val pcSha256: String?,
    val phoneSize: Long,
    val phoneMtimeMs: Long,
    val phoneSha256: String?,
)

/** PC/手机目录/文件操作；执行顺序由控制器保证（mkdir → 传输 → delete）。 */
sealed class SyncOperation {
    data class MkdirPc(val path: String) : SyncOperation()
    data class PullFile(val path: String, val expectedSize: Long, val expectedMtimeMs: Long) : SyncOperation()
    data class CreatePhoneDir(val path: String) : SyncOperation()
    data class PushFile(val path: String, val size: Long, val mtimeMs: Long, val sha256: String) : SyncOperation()
    data class DeletePc(val path: String) : SyncOperation()
    data class DeletePhone(val path: String) : SyncOperation()
}

enum class SyncConflictKind { BOTH_CHANGED, BOTH_NEW, DELETE_VS_MODIFY, TYPE_MISMATCH }

enum class SyncConflictWinner { PC, PHONE }

data class SyncConflict(
    val path: String,
    val kind: SyncConflictKind,
    val winner: SyncConflictWinner,
    val detail: String,
)

data class SyncStats(
    val pulled: Int = 0,
    val pushed: Int = 0,
    val deletedPhone: Int = 0,
    val deletedPc: Int = 0,
    val conflicts: Int = 0,
)

data class SyncPlan(
    val operations: List<SyncOperation>,
    val conflicts: List<SyncConflict>,
    val baselineUpserts: List<SyncBaselineEntry>,
    val baselineDeletes: List<String>,
    val stats: SyncStats,
    /** 需要先向 PC 请求 SHA 才能继续裁决的路径；控制器取回后应重新规划。 */
    val pendingPcHashPaths: List<String>,
)

data class SyncPlanOptions(
    /** false 时 D5 冲突裁决无法比较手机 mtime，按 D12 PC 胜出。 */
    val phoneMtimeReliable: Boolean = true,
)

/** 规范化路径键：POSIX 分隔 + NFC（这里用 Unicode 原样，仅统一分隔符/大小写）。 */
fun syncPathKey(path: String): String = path.replace('\\', '/').lowercase()

fun syncPathSegments(path: String): List<String> =
    syncPathKey(path).split('/').filter { it.isNotEmpty() }
