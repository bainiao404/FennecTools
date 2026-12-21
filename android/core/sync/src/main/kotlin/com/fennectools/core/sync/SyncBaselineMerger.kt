package com.fennectools.core.sync

/**
 * 收尾扫描回填 baseline（S2 自 SyncController 抽出）。
 *
 * 拉取写入后手机 mtime 由 SAF 决定、规划时未知；若不回填，下一轮会因
 * base.phoneSha 为空把"手机已修改"误判为真（PC 删除 → 反向上传，0.41.0 真机 E2E 修复）。
 */
object SyncBaselineMerger {

    fun merge(
        upserts: List<SyncBaselineEntry>,
        phoneByPath: Map<String, SyncInventoryEntry>,
    ): List<SyncBaselineEntry> = upserts.map { base ->
        val phone = phoneByPath[base.path]
        if (base.isDir || phone == null) {
            base
        } else {
            base.copy(
                phoneSize = phone.size,
                phoneMtimeMs = phone.mtimeMs,
                phoneSha256 = phone.sha256 ?: base.phoneSha256,
            )
        }
    }
}