package com.fennectools.core.sync

import android.content.Context
import android.net.Uri
import com.fennectools.core.sync.SyncScanResult
import java.io.InputStream
import java.io.OutputStream

/** 下载临时文档的不透明句柄（SAF 实现内部包装 DocumentFile；测试可用任意实现）。 */
interface SyncTempHandle

/**
 * S2：SAF 目标目录端口。控制器只依赖本接口，不直接触 DocumentFile/ContentResolver；
 * 默认实现 [SyncTreeStore] 保留原有 moveDocument/备份替换等真机修复。
 */
interface SyncTreePort {
    fun isAvailable(): Boolean
    fun scan(): SyncScanResult
    fun mkdir(relative: String): Boolean
    fun delete(relative: String): Boolean
    fun openInput(relative: String): InputStream?
    fun createTemp(profileId: String, relative: String): SyncTempHandle?
    fun openOutput(temp: SyncTempHandle): OutputStream?
    fun replaceFromTemp(
        temp: SyncTempHandle,
        relative: String,
        expectedSize: Long,
        expectedShaHex: String,
    ): Boolean
    fun cleanupTemp(profileId: String)
    fun copyToConflict(relative: String, source: String, at: Long): String?
}

fun interface SyncTreePortFactory {
    fun create(treeUri: Uri): SyncTreePort
}

/** 默认工厂：每个同步会话按 profile 的 treeUri 建一个 [SyncTreeStore]。 */
class SafSyncTreePortFactory(private val context: Context) : SyncTreePortFactory {
    override fun create(treeUri: Uri): SyncTreePort = SyncTreeStore(context, treeUri)
}