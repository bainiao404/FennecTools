package com.fennectools.core.sync

/**
 * S2：同步传输执行状态（纯 Kotlin，泛型 payload 承载 I/O 句柄）。
 *
 * 负责：操作队列顺序、已完成/总数、失败计数、当前 pull/push 传输的 xferId 与进度。
 * SAF 的 OutputStream/DocumentFile/InputStream 由 app 侧作为 payload 注入，core 不依赖 Android。
 */
class SyncTransferTracker<PullPayload, PushPayload> {

    data class PullProgress<P>(
        val xferId: Int,
        val path: String,
        val expectedSize: Long,
        val expectedSha: String,
        val payload: P,
        var written: Long = 0,
    )

    data class PushProgress<Q>(
        val xferId: Int,
        val path: String,
        val size: Long,
        val mtimeMs: Long,
        val sha256: String,
        val payload: Q,
        var sent: Long = 0,
    )

    var total: Int = 0
        private set

    var done: Int = 0
        private set

    var failed: Int = 0
        private set

    var pull: PullProgress<PullPayload>? = null
        private set

    var push: PushProgress<PushPayload>? = null
        private set

    private val queue = ArrayDeque<SyncOperation>()

    /** 开始执行计划：重置统计并按 SyncTransferQueue 规则排序。 */
    fun start(plan: SyncPlan) {
        queue.clear()
        queue.addAll(SyncTransferQueue.ordered(plan.operations))
        total = queue.size
        done = 0
        failed = 0
        pull = null
        push = null
    }

    /** 取下一个操作（计入 done）；队列空返回 null（调用方收尾）。 */
    fun next(): SyncOperation? {
        val op = queue.removeFirstOrNull() ?: return null
        done++
        return op
    }

    fun markFailed() {
        failed++
    }

    fun beginPull(
        xferId: Int,
        path: String,
        expectedSize: Long,
        expectedSha: String,
        payload: PullPayload,
    ): PullProgress<PullPayload> {
        val progress = PullProgress(xferId, path, expectedSize, expectedSha, payload)
        pull = progress
        return progress
    }

    /** 追加已写入字节；xferId 不匹配返回 null（旧会话/重复帧）。 */
    fun addPullBytes(xferId: Int, count: Long): PullProgress<PullPayload>? {
        val progress = pull?.takeIf { it.xferId == xferId } ?: return null
        progress.written += count
        return progress
    }

    /** 结束 pull 并清空当前状态；xferId 不匹配返回 null。 */
    fun finishPull(xferId: Int): PullProgress<PullPayload>? {
        val progress = pull?.takeIf { it.xferId == xferId } ?: return null
        pull = null
        return progress
    }

    fun beginPush(
        xferId: Int,
        path: String,
        size: Long,
        mtimeMs: Long,
        sha256: String,
        payload: PushPayload,
    ): PushProgress<PushPayload> {
        val progress = PushProgress(xferId, path, size, mtimeMs, sha256, payload)
        push = progress
        return progress
    }

    /** 记录已发送字节；xferId 不匹配返回 null。 */
    fun addPushSent(xferId: Int, count: Long): PushProgress<PushPayload>? {
        val progress = push?.takeIf { it.xferId == xferId } ?: return null
        progress.sent += count
        return progress
    }

    /** 结束 push 并清空当前状态；xferId 不匹配返回 null。 */
    fun finishPush(xferId: Int): PushProgress<PushPayload>? {
        val progress = push?.takeIf { it.xferId == xferId } ?: return null
        push = null
        return progress
    }

    /**
     * 断线/取消：清空队列与当前传输，但**保留** total/done/failed，
     * 以便用户取消时运行记录仍能写入已完成的进度（与旧实现一致）。
     */
    fun clearActive() {
        queue.clear()
        pull = null
        push = null
    }

    /** 新会话开始：统计与队列全部归零。 */
    fun reset() {
        clearActive()
        total = 0
        done = 0
        failed = 0
    }
}