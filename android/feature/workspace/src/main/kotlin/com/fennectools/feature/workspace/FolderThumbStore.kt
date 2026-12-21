package com.fennectools.feature.workspace

import android.content.Context
import android.graphics.BitmapFactory
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.util.LruCache
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import com.fennectools.core.protocol.ProtocolConsts
import java.io.File
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.Executors

/**
 * 文件夹缩略图仓库（0.36.0）：PC Shell 生成的 128px PNG，按 thumbId（32 位小写 hex =
 * MD5(路径|size|mtime)）落盘 filesDir/folder_thumbs/——文件变化即新键，旧缓存自然过期。
 *
 * 模式同 TaskbarIconStore：组合期纯缓存查询（miss 经 [onMissing] 发 FOLDER_THUMB_REQ，
 * 5s 重试窗去重）；到货后落盘+后台解码+主线程 revision bump；[refresh] 支持 run-as 直拷注入；
 * LRU 清理保留最近 128 张。超过 [MAX_PNG_BYTES] 的异常数据丢弃（防内存/磁盘滥用）。
 */
class FolderThumbStore(
    context: Context,
    private val onMissing: (thumbId: String) -> Unit,
) {
    var revision by mutableStateOf(0)
        private set

    private val dir = File(context.filesDir, THUMB_DIR)
    private val cache = LruCache<String, ImageBitmap>(CACHE_ENTRIES)
    private val pendingReq = ConcurrentHashMap<String, Long>()
    private val io = Executors.newSingleThreadExecutor { Thread(it, "folder-thumb-io") }
    private val mainHandler = Handler(Looper.getMainLooper())

    init {
        io.execute {
            dir.mkdirs()
            cleanup()
            refreshSync()
        }
    }

    /** 组合期纯缓存查询；miss 时 5s 窗口内只发一次 REQ。 */
    fun resolveThumb(thumbId: String): ImageBitmap? {
        if (thumbId.isEmpty() || thumbId.all { it == '0' }) return null
        val cached = cache.get(thumbId)
        if (cached != null) return cached
        val now = SystemClock.elapsedRealtime()
        val last = pendingReq[thumbId]
        if (last == null || now - last > REQ_RETRY_MS) {
            pendingReq[thumbId] = now
            onMissing(thumbId)
        }
        return null
    }

    /** PC 端缩略图到货（FIN 后整图 PNG；BT 线程调用）。 */
    fun onThumbReceived(thumbId: String, png: ByteArray) {
        if (png.isEmpty() || png.size > MAX_PNG_BYTES) {
            pendingReq.remove(thumbId)
            return
        }
        io.execute {
            runCatching {
                dir.mkdirs()
                File(dir, "$thumbId.png").writeBytes(png)
            }
            cleanup()
            val bitmap = decodeFile(File(dir, "$thumbId.png"))
            mainHandler.post {
                pendingReq.remove(thumbId)
                bitmap?.let { cache.put(thumbId, it) }
                revision++
            }
        }
    }

    /** 外部直拷注入（E2E）：扫描目录补解码未缓存的新文件。 */
    fun refresh() {
        io.execute {
            refreshSync()
            mainHandler.post { revision++ }
        }
    }

    private fun refreshSync() {
        dir.listFiles { f -> f.isFile && f.extension == "png" }?.forEach { f ->
            if (cache.get(f.nameWithoutExtension) == null) {
                decodeFile(f)?.let { cache.put(f.nameWithoutExtension, it) }
            }
        }
    }

    private fun cleanup() {
        val files = dir.listFiles { f -> f.isFile && f.extension == "png" } ?: return
        if (files.size <= MAX_FILES) return
        files.sortedByDescending { it.lastModified() }
            .drop(MAX_FILES)
            .forEach { runCatching { it.delete() } }
    }

    private fun decodeFile(file: File): ImageBitmap? = runCatching {
        val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
        BitmapFactory.decodeFile(file.absolutePath, bounds)
        if (bounds.outWidth <= 0 || bounds.outHeight <= 0) return@runCatching null
        var sample = 1
        while (maxOf(bounds.outWidth, bounds.outHeight) / (sample * 2) >= MAX_DECODE_PX) sample *= 2
        val opts = BitmapFactory.Options().apply { inSampleSize = sample }
        BitmapFactory.decodeFile(file.absolutePath, opts)?.asImageBitmap()
    }.getOrNull()

    companion object {
        const val THUMB_DIR = "folder_thumbs"
        private const val MAX_FILES = 128
        private const val CACHE_ENTRIES = 64
        private const val MAX_DECODE_PX = 256
        private const val MAX_PNG_BYTES = ProtocolConsts.Folder.THUMB_MAX_BYTES
        private const val REQ_RETRY_MS = 5_000L
    }
}