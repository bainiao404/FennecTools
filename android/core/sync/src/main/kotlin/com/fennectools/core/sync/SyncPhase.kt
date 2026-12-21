package com.fennectools.core.sync

/**
 * 同步会话阶段（S2：替代 `SyncController` 内的字符串 phase）。
 *
 * - [token] 仅用于日志/状态机比较（稳定标识，不直接展示）
 * - [headline] 给用户的状态标题
 * - [stallTimeoutMs] 该阶段允许的最长无进展时间（看门狗阈值）
 */
enum class SyncPhase(
    val token: String,
    val headline: String,
    val stallTimeoutMs: Long,
) {
    IDLE("IDLE", "空闲", 120_000L),
    BEGIN("BEGIN", "等待 PC 清单", 10_000L),
    MANIFEST("MANIFEST", "接收 PC 清单", 30_000L),
    PLANNING("PLANNING", "本地校验/规划", 120_000L),
    HASH("HASH", "请求 PC 内容指纹", 120_000L),
    WAITING_CONFIRM("WAITING_CONFIRM", "等待删除确认", 120_000L),
    TRANSFERRING("TRANSFERRING", "同步中", 120_000L),
    DONE("DONE", "已完成", 120_000L),
    FAILED("FAILED", "失败", 120_000L),
    ;

    companion object {
        fun fromToken(token: String): SyncPhase = entries.firstOrNull { it.token == token } ?: IDLE
    }
}