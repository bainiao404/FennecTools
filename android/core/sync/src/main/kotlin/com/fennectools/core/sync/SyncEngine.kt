package com.fennectools.core.sync

/** 一页 SYNC_MANIFEST（协议类型在 app 侧映射；引擎只处理纯数据）。 */
data class SyncManifestPage(
    val sessionId: Int,
    val entries: List<SyncInventoryEntry>,
    val truncated: Boolean,
    val caseCollision: Boolean,
    val fin: Boolean,
)

/** SYNC_HASH 响应条目（sha256 为小写 hex）。 */
data class SyncHashItem(val path: String, val sha256: String)

enum class SyncBeginResult { OK, BUSY, DENIED, OTHER }

sealed interface SyncBeginOutcome {
    data object Ignored : SyncBeginOutcome
    data object Manifest : SyncBeginOutcome
    data class Failed(val error: String) : SyncBeginOutcome
}

sealed interface SyncManifestOutcome {
    data object Ignored : SyncManifestOutcome
    data object Pending : SyncManifestOutcome
    data class Ready(val entries: List<SyncInventoryEntry>) : SyncManifestOutcome
    data class Aborted(val error: String) : SyncManifestOutcome
}

sealed interface SyncHashOutcome {
    data object Ignored : SyncHashOutcome
    data object Pending : SyncHashOutcome
    data object ReadyToReplan : SyncHashOutcome
}

sealed interface SyncPlanDecision {
    data class RequestHashes(val plan: SyncPlan) : SyncPlanDecision
    data class AwaitDeleteConfirm(val plan: SyncPlan, val deleteCount: Int) : SyncPlanDecision
    data class Execute(val plan: SyncPlan) : SyncPlanDecision
}

/**
 * S2：同步会话状态机（纯 Kotlin）。
 *
 * 只负责协议阶段、manifest 累积、哈希等待与**规划决策**；SAF/Room/发送/状态 UI
 * 仍由 app 侧 SyncController 执行。目标是把"何时请求哈希 / 何时等待删除确认 /
 * 何时开始执行"这些高风险判断变成可 JVM 测试的纯逻辑。
 */
class SyncEngine {

    var phase: SyncPhase = SyncPhase.IDLE
        private set

    var sessionId: Int = 0
        private set

    val pendingHashCount: Int get() = pendingHashes.size

    private var manifestSessionId = 0
    private val manifestPages = mutableListOf<SyncManifestPage>()
    private var pcEntries: List<SyncInventoryEntry> = emptyList()
    private var pendingHashes = linkedSetOf<String>()
    private val pcHashes = linkedMapOf<String, String>()
    private var lastOptions = SyncPlanOptions()
    private var deleteGuard = false
    private var deleteThreshold = 1000
    private var pendingPlan: SyncPlan? = null

    fun begin(sessionId: Int) {
        this.sessionId = sessionId
        phase = SyncPhase.BEGIN
        manifestSessionId = 0
        manifestPages.clear()
        pcEntries = emptyList()
        pendingHashes.clear()
        pcHashes.clear()
        pendingPlan = null
    }

    fun onBeginAck(sessionId: Int, result: SyncBeginResult): SyncBeginOutcome {
        if (sessionId != this.sessionId) return SyncBeginOutcome.Ignored
        return when (result) {
            SyncBeginResult.OK -> {
                phase = SyncPhase.MANIFEST
                manifestSessionId = sessionId
                SyncBeginOutcome.Manifest
            }
            SyncBeginResult.BUSY -> fail("PC 会话忙")
            SyncBeginResult.DENIED -> fail("PC 未开放写入")
            SyncBeginResult.OTHER -> fail("PC 拒绝同步")
        }
    }

    fun onManifest(page: SyncManifestPage): SyncManifestOutcome {
        if (page.sessionId != sessionId || phase != SyncPhase.MANIFEST) {
            return SyncManifestOutcome.Ignored
        }
        if (page.sessionId != manifestSessionId) {
            manifestPages.clear()
            manifestSessionId = page.sessionId
        }
        manifestPages.add(page)
        if (!page.fin) return SyncManifestOutcome.Pending

        val pages = manifestPages.toList()
        manifestPages.clear()
        val last = pages.last()
        if (last.truncated || last.caseCollision) {
            phase = SyncPhase.FAILED
            return SyncManifestOutcome.Aborted("PC 目录超限")
        }
        pcEntries = pages.flatMap { it.entries }
        return SyncManifestOutcome.Ready(pcEntries)
    }

    /**
     * 首次规划（manifest 完成后调用）。返回下一步决策：
     * 请求 PC 哈希 / 等待删除确认 / 直接执行。
     */
    fun plan(
        phone: List<SyncInventoryEntry>,
        baseline: List<SyncBaselineEntry>,
        options: SyncPlanOptions = SyncPlanOptions(),
        deleteGuard: Boolean,
        deleteThreshold: Int,
    ): SyncPlanDecision {
        phase = SyncPhase.PLANNING
        this.lastOptions = options
        this.deleteGuard = deleteGuard
        this.deleteThreshold = deleteThreshold
        val plan = SyncPlanner.plan(pcEntries, phone, baseline, pcHashes, options)
        return decide(plan)
    }

    /** 哈希全部到齐后重跑规划（phone/baseline 由调用方重新扫描/读取）。 */
    fun replan(
        phone: List<SyncInventoryEntry>,
        baseline: List<SyncBaselineEntry>,
    ): SyncPlanDecision {
        val plan = SyncPlanner.plan(pcEntries, phone, baseline, pcHashes, lastOptions)
        return decide(plan)
    }

    fun onHashes(sessionId: Int, items: List<SyncHashItem>): SyncHashOutcome {
        if (sessionId != this.sessionId || phase != SyncPhase.HASH) {
            return SyncHashOutcome.Ignored
        }
        for (item in items) {
            pendingHashes.remove(item.path)
            pcHashes[syncPathKey(item.path)] = item.sha256
        }
        if (pendingHashes.isEmpty()) {
            phase = SyncPhase.PLANNING
            return SyncHashOutcome.ReadyToReplan
        }
        return SyncHashOutcome.Pending
    }

    /** 用户在删除保护弹层确认；返回待执行计划（无等待则 null）。 */
    fun confirmDeletes(): SyncPlan? {
        if (phase != SyncPhase.WAITING_CONFIRM) return null
        val plan = pendingPlan
        pendingPlan = null
        phase = SyncPhase.TRANSFERRING
        return plan
    }

    /** 用户跳过删除：过滤删除操作且不清理基线（避免下轮反向上传）。 */
    fun skipDeletes(): SyncPlan? {
        if (phase != SyncPhase.WAITING_CONFIRM) return null
        val plan = pendingPlan ?: return null
        pendingPlan = null
        phase = SyncPhase.TRANSFERRING
        return plan.copy(
            operations = plan.operations.filterNot {
                it is SyncOperation.DeletePc || it is SyncOperation.DeletePhone
            },
            baselineDeletes = emptyList(),
        )
    }

    fun reset() {
        phase = SyncPhase.IDLE
        sessionId = 0
        manifestSessionId = 0
        manifestPages.clear()
        pcEntries = emptyList()
        pendingHashes.clear()
        pcHashes.clear()
        pendingPlan = null
    }

    private fun decide(plan: SyncPlan): SyncPlanDecision {
        if (plan.pendingPcHashPaths.isNotEmpty()) {
            pendingHashes.clear()
            pendingHashes.addAll(plan.pendingPcHashPaths)
            phase = SyncPhase.HASH
            return SyncPlanDecision.RequestHashes(plan)
        }
        val deleteCount = plan.operations.count {
            it is SyncOperation.DeletePc || it is SyncOperation.DeletePhone
        }
        if (deleteGuard && deleteCount >= deleteThreshold) {
            pendingPlan = plan
            phase = SyncPhase.WAITING_CONFIRM
            return SyncPlanDecision.AwaitDeleteConfirm(plan, deleteCount)
        }
        phase = SyncPhase.TRANSFERRING
        return SyncPlanDecision.Execute(plan)
    }

    private fun fail(error: String): SyncBeginOutcome.Failed {
        phase = SyncPhase.FAILED
        return SyncBeginOutcome.Failed(error)
    }
}