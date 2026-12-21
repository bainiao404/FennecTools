package com.fennectools.core.sync

/**
 * SYNC_HASH_REQ 分批（S2 自 SyncController 抽出）。
 *
 * 按**响应帧**尺寸估算：每条响应 = pathLen(2) + path + sha256(32)，请求靠响应尺寸分批，
 * 否则响应会超出单帧上限，PC 编码失败且静默不回（0.41.0 E2E 修复）。
 */
object SyncHashBatcher {

    fun batches(
        paths: List<String>,
        maxPayload: Int,
        headerBytes: Int = 8,
        sha256Bytes: Int = 32,
    ): List<List<String>> {
        if (paths.isEmpty()) return emptyList()
        val perItemExtra = 2 + sha256Bytes
        val result = mutableListOf<List<String>>()
        var batch = mutableListOf<String>()
        var bytes = headerBytes

        fun flush() {
            if (batch.isEmpty()) return
            result.add(batch)
            batch = mutableListOf()
            bytes = headerBytes
        }

        for (path in paths) {
            val cost = perItemExtra + path.toByteArray(Charsets.UTF_8).size
            // 单条超上限时仍单独成批（由协议层校验兜底），与旧实现一致。
            if (batch.isNotEmpty() && bytes + cost > maxPayload) flush()
            batch.add(path)
            bytes += cost
        }
        flush()
        return result
    }
}