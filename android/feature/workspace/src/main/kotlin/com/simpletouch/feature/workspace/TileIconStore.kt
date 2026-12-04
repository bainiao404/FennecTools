package com.simpletouch.feature.workspace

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
import java.io.File
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.Executors

/**
 * 磁贴图标/动态图片仓库（0.42.0）：PC 端 TILE_ICON 分帧 PNG 的磁盘缓存——
 * filesDir/tile_icons/ 以 32 位小写 hex iconId 命名，跨会话稳定（同一图标重连免重传）。
 *
 * - [resolveIcon] 组合期纯缓存查询（绝不阻塞重组）：miss 返回 null=占位，并经 [onMissing]
 *   回调（app 装配层发 TILE_ICON_REQ 拉取）——5s 重试窗去重
 * - [onIconReceived] 分帧累积到 FIN 后由 SessionController 回调（BT 读线程）：落盘+解码+
 *   主线程 revision bump 触发重组
 * - [onIconError]（PC 回 ERROR）加入失败集合，本会话不再重试
 * - [refresh] 扫描目录补解码：支持 run-as 直拷的 E2E 注入路径
 * - 启动 LRU 清理超量旧图标；断线时 [clearFailures] 允许重连后重试失败项
 */
class TileIconStore(
    context: Context,
    private val onMissing: (iconId: String) -> Unit,
) {

    /** 解码修订号：图标落盘/外部直拷刷新后自增（组合期读它触发重组）。 */
    var revision by mutableStateOf(0)
        private set

    private val dir = File(context.filesDir, ICON_DIR)
    private val cache = LruCache<String, ImageBitmap>(CACHE_ENTRIES)
    private val pendingReq = ConcurrentHashMap<String, Long>()
    private val failed = ConcurrentHashMap.newKeySet<String>()
    private val io = Executors.newSingleThreadExecutor()
    private val mainHandler = Handler(Looper.getMainLooper())

    init {
        io.execute {
            dir.mkdirs()
            cleanup()
            refreshSync()
        }
    }

    /** 解析图标（组合期安全：仅查缓存不解码）：miss 记录请求时间并回调 [onMissing]（5s 去重）。 */
    fun resolveIcon(iconId: String): ImageBitmap? {
        val cached = cache.get(iconId)
        if (cached != null) return cached
        if (failed.contains(iconId)) return null
        val now = SystemClock.elapsedRealtime()
        val last = pendingReq[iconId]
        if (last == null || now - last > REQ_RETRY_MS) {
            pendingReq[iconId] = now
            onMissing(iconId)
        }
        return null
    }

    /** PC 端图标到货（FIN 后整图 PNG；BT 线程调用）：落盘+解码+主线程 revision bump。 */
    fun onIconReceived(iconId: String, png: ByteArray) {
        io.execute {
            runCatching {
                dir.mkdirs()
                File(dir, "$iconId.png").writeBytes(png)
            }
            cleanup()
            val bitmap = decodeFile(File(dir, "$iconId.png"))
            mainHandler.post {
                pendingReq.remove(iconId)
                failed.remove(iconId)
                bitmap?.let { cache.put(iconId, it) }
                revision++
            }
        }
    }

    /** PC 回 ERROR（本会话不再重试该 id）；清掉半成品缓存与请求窗口。 */
    fun onIconError(iconId: String) {
        failed.add(iconId)
        pendingReq.remove(iconId)
        mainHandler.post { revision++ }
    }

    /** 断线清理失败集合（重连后允许重新拉取）。 */
    fun clearFailures() {
        failed.clear()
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
        const val ICON_DIR = "tile_icons"
        private const val MAX_FILES = 128
        private const val CACHE_ENTRIES = 64
        private const val MAX_DECODE_PX = 512
        private const val REQ_RETRY_MS = 5_000L
    }
}