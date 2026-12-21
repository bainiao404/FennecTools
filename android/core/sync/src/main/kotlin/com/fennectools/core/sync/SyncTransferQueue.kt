package com.fennectools.core.sync

/**
 * 同步操作执行顺序（S2 自 SyncController 抽出）：
 * 建目录 → 文件传输 → 删除；删除按路径深度**从深到浅**，避免先删父目录导致子项失败。
 * 同优先级保持 SyncPlanner 的原始顺序（sortedWith 稳定排序）。
 */
object SyncTransferQueue {

    fun ordered(operations: List<SyncOperation>): List<SyncOperation> =
        operations.sortedWith(
            compareBy(
                { priority(it) },
                {
                    when (it) {
                        is SyncOperation.DeletePc -> -syncPathDepth(it.path)
                        is SyncOperation.DeletePhone -> -syncPathDepth(it.path)
                        else -> 0
                    }
                },
            ),
        )

    fun describe(op: SyncOperation): String = when (op) {
        is SyncOperation.PullFile -> "↓ ${op.path}"
        is SyncOperation.PushFile -> "↑ ${op.path}"
        is SyncOperation.MkdirPc -> "PC 建目录 ${op.path}"
        is SyncOperation.CreatePhoneDir -> "建目录 ${op.path}"
        is SyncOperation.DeletePc -> "删除 PC ${op.path}"
        is SyncOperation.DeletePhone -> "删除 ${op.path}"
    }

    private fun priority(op: SyncOperation): Int = when (op) {
        is SyncOperation.MkdirPc -> 0
        is SyncOperation.CreatePhoneDir -> 1
        is SyncOperation.PullFile -> 2
        is SyncOperation.PushFile -> 2
        is SyncOperation.DeletePc -> 3
        is SyncOperation.DeletePhone -> 3
    }

    private fun syncPathDepth(path: String): Int = path.split('/').size
}