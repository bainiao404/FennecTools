package com.fennectools.core.sync

/** 一次手机目录扫描结果（SAF 适配层产出，纯 Kotlin 模型）。 */
data class SyncScanResult(
    val entries: List<SyncInventoryEntry>,
    val docUris: Map<String, String>,
    val truncated: Boolean,
)