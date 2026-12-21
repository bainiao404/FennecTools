package com.fennectools.core.sync

import android.content.Context
import android.net.Uri
import android.provider.DocumentsContract
import androidx.documentfile.provider.DocumentFile
import com.fennectools.core.sync.SyncInventoryEntry
import com.fennectools.core.sync.SyncScanResult
import java.io.InputStream
import java.io.OutputStream
import java.security.MessageDigest

/**
 * SAF 目标目录访问层（0.41.0）：扫描/读写/备份替换/删除，全部基于用户选择的 treeUri。
 * 所有方法必须在 IO 线程调用；[SyncController] 是唯一调用方。
 */
class SyncTreeStore(
    private val context: Context,
    private val treeUri: Uri,
) : SyncTreePort {
    companion object {
        private const val TEMP_DIR = ".simpletouch-sync"
        private const val CONFLICT_DIR = ".simpletouch-conflicts"
        private const val MAX_ENTRIES = 20000
        private const val MAX_DEPTH = 32
        val RESERVED_NAMES = setOf(TEMP_DIR, ".simpletouch-trash", CONFLICT_DIR)
    }

    private val root: DocumentFile? by lazy { DocumentFile.fromTreeUri(context, treeUri) }

    private class TempHandle(val document: DocumentFile) : SyncTempHandle

    override fun isAvailable(): Boolean = root?.exists() == true && root?.canWrite() == true

    fun displayName(): String = root?.name ?: treeUri.lastPathSegment ?: "SAF"

    /** 递归扫描目标目录；跳过保留目录，文件计算 SHA-256 hex。 */
    override fun scan(): SyncScanResult {
        val entries = mutableListOf<SyncInventoryEntry>()
        val docUris = mutableMapOf<String, String>()
        var truncated = false
        val stack = ArrayDeque<Pair<DocumentFile, String>>()
        root?.let { stack.addLast(it to "") }
        while (stack.isNotEmpty()) {
            val (dir, prefix) = stack.removeLast()
            for (child in dir.listFiles()) {
                val name = child.name ?: continue
                if (name in RESERVED_NAMES || name.startsWith(".")) continue
                val rel = if (prefix.isEmpty()) name else "$prefix/$name"
                if (rel.split('/').size > MAX_DEPTH) continue
                if (entries.size >= MAX_ENTRIES) {
                    truncated = true
                    return SyncScanResult(entries, docUris, truncated)
                }
                if (child.isDirectory) {
                    entries.add(SyncInventoryEntry(rel, true, 0, child.lastModified(), null))
                    docUris[rel] = child.uri.toString()
                    stack.addLast(child to rel)
                } else {
                    var size = child.length()
                    var sha: String? = null
                    runCatching {
                        context.contentResolver.openInputStream(child.uri)?.use { stream ->
                            val digest = MessageDigest.getInstance("SHA-256")
                            val buffer = ByteArray(1 shl 16)
                            var total = 0L
                            while (true) {
                                val read = stream.read(buffer)
                                if (read <= 0) break
                                digest.update(buffer, 0, read)
                                total += read
                            }
                            size = total
                            sha = digest.digest().joinToString("") { "%02x".format(it) }
                        }
                    }
                    entries.add(
                        SyncInventoryEntry(rel, false, size, child.lastModified(), sha),
                    )
                    docUris[rel] = child.uri.toString()
                }
            }
        }
        return SyncScanResult(entries, docUris, truncated)
    }

    fun document(relative: String): DocumentFile? {
        val segments = relative.split('/').filter { it.isNotEmpty() }
        var current = root ?: return null
        for ((index, segment) in segments.withIndex()) {
            val found = current.findFile(segment) ?: return null
            current = found
            if (index == segments.size - 1) return current
        }
        return current
    }

    fun ensureDirs(relative: String): DocumentFile? {
        val segments = relative.split('/').filter { it.isNotEmpty() }
        var current = root ?: return null
        for (segment in segments.dropLast(1)) {
            current = current.findFile(segment) ?: current.createDirectory(segment) ?: return null
        }
        return current
    }

    override fun mkdir(relative: String): Boolean {
        val parent = ensureDirs(relative) ?: return false
        val name = relative.substringAfterLast('/')
        return parent.findFile(name)?.isDirectory == true ||
            parent.createDirectory(name)?.exists() == true
    }

    override fun delete(relative: String): Boolean {
        val target = document(relative) ?: return true
        return target.delete()
    }

    override fun openInput(relative: String): InputStream? =
        document(relative)?.let { context.contentResolver.openInputStream(it.uri) }

    fun lastModified(relative: String): Long = document(relative)?.lastModified() ?: 0L

    fun size(relative: String): Long = document(relative)?.length() ?: 0L

    /** 在目标树保留目录创建一个可写临时 document（下载暂存）。 */
    override fun createTemp(profileId: String, relative: String): SyncTempHandle? {
        val parent = root ?: return null
        var tempRoot = parent.findFile(TEMP_DIR) ?: parent.createDirectory(TEMP_DIR) ?: return null
        val profileDirName = profileId.take(12)
        tempRoot = tempRoot.findFile(profileDirName) ?: tempRoot.createDirectory(profileDirName) ?: return null
        val safe = relative.replace('/', '_').take(120)
        val name = "$safe.${System.currentTimeMillis()}.part"
        return tempRoot.createFile("application/octet-stream", name)?.let(::TempHandle)
    }

    override fun openOutput(temp: SyncTempHandle): OutputStream? {
        val document = (temp as? TempHandle)?.document ?: return null
        return context.contentResolver.openOutputStream(document.uri, "w")
    }

    /** 下载完成：校验 size/sha 后备份替换目标文件。失败时恢复备份并保留旧文件。 */
    /**
     * 下载完成：校验 size/sha 后备份替换目标文件。
     *
     * 注意：SAF 的 [DocumentFile.renameTo] 只改显示名，不会改变所在目录；临时文档位于
     * [TEMP_DIR] 下，必须用 [DocumentsContract.moveDocument] 跨目录移动（provider 不支持时
     * 回退为复制）。0.41.0 真机 E2E 曾因 renameTo 导致下载"成功"但文件留在临时目录，
     * 下一轮把手机判为删除方而误删 PC 文件。
     */
    override fun replaceFromTemp(
        temp: SyncTempHandle,
        relative: String,
        expectedSize: Long,
        expectedShaHex: String,
    ): Boolean {
        val tempDoc = (temp as? TempHandle)?.document ?: return false
        val parent = ensureDirs(relative) ?: return false
        val name = relative.substringAfterLast('/')
        val existing = parent.findFile(name)
        var backup: DocumentFile? = null
        if (existing != null) {
            val backupName = "$name.stbak.${System.currentTimeMillis()}"
            backup = if (existing.renameTo(backupName)) parent.findFile(backupName) else null
            if (backup == null) {
                runCatching { existing.renameTo(name) }
                return false
            }
        }
        if (!placeInto(tempDoc, parent, name)) {
            backup?.renameTo(name)
            return false
        }
        val finalDoc = parent.findFile(name)
        var ok = false
        if (finalDoc != null) {
            runCatching {
                context.contentResolver.openInputStream(finalDoc.uri)?.use { stream ->
                    val digest = MessageDigest.getInstance("SHA-256")
                    val buffer = ByteArray(1 shl 16)
                    var total = 0L
                    while (true) {
                        val read = stream.read(buffer)
                        if (read <= 0) break
                        digest.update(buffer, 0, read)
                        total += read
                    }
                    ok = total == expectedSize &&
                        digest.digest().joinToString("") { "%02x".format(it) } == expectedShaHex
                }
            }
        }
        if (!ok) {
            runCatching { finalDoc?.delete() }
            backup?.renameTo(name)
            return false
        }
        backup?.delete()
        return true
    }

    /** 把临时文档移入 [parent] 并命名为 [name]；优先 moveDocument，回退复制。 */
    private fun placeInto(temp: DocumentFile, parent: DocumentFile, name: String): Boolean {
        val sourceDir = temp.parentFile
        if (sourceDir != null) {
            val movedUri = runCatching {
                DocumentsContract.moveDocument(
                    context.contentResolver,
                    temp.uri,
                    sourceDir.uri,
                    parent.uri,
                )
            }.getOrNull()
            if (movedUri != null) {
                val moved = DocumentFile.fromSingleUri(context, movedUri)
                if (moved != null && moved.name != name) {
                    // renameTo 在 provider 上可能静默失败（实测 ExternalStorageProvider），
                    // 用 DocumentsContract 显式改名并校验；仍失败则删除残留再走复制回退。
                    runCatching {
                        DocumentsContract.renameDocument(context.contentResolver, movedUri, name)
                    }
                }
                if (parent.findFile(name) != null) return true
                runCatching { moved?.delete() }
            }
        }
        val bytes = runCatching {
            context.contentResolver.openInputStream(temp.uri)?.use { it.readBytes() }
        }.getOrNull() ?: return false
        val created = parent.createFile("application/octet-stream", name) ?: return false
        val written = runCatching {
            context.contentResolver.openOutputStream(created.uri, "w")?.use { it.write(bytes) }
        }.isSuccess
        if (!written || created.length() != bytes.size.toLong()) {
            runCatching { created.delete() }
            return false
        }
        if (created.name != name) runCatching { created.renameTo(name) }
        runCatching { temp.delete() }
        return parent.findFile(name) != null
    }

    override fun cleanupTemp(profileId: String) {
        val tempRoot = root?.findFile(TEMP_DIR)?.findFile(profileId.take(12)) ?: return
        val cutoff = System.currentTimeMillis() - 24L * 60 * 60 * 1000
        for (file in tempRoot.listFiles()) {
            if (file.lastModified() < cutoff) file.delete()
        }
    }

    /** D14 冲突副本：把现有文件复制到排除同步的保留目录。 */
    /** 冲突副本：把 [relative] 当前内容复制到保留目录，文件名前缀用 [source]（败方标识）。 */
    override fun copyToConflict(relative: String, source: String, at: Long): String? {
        val doc = document(relative) ?: return null
        if (doc.isDirectory) return null
        val conflictRoot = root?.findFile(CONFLICT_DIR) ?: root?.createDirectory(CONFLICT_DIR) ?: return null
        val stamp = conflictRoot.findFile(at.toString()) ?: conflictRoot.createDirectory(at.toString()) ?: return null
        val fileName = "${source}_${relative.replace('/', '_')}"
        val target = stamp.createFile("application/octet-stream", fileName) ?: return null
        runCatching {
            context.contentResolver.openInputStream(doc.uri)?.use { input ->
                context.contentResolver.openOutputStream(target.uri, "w")?.use { output ->
                    input.copyTo(output)
                }
            }
        } ?: return null
        return target.uri.toString()
    }
}
