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
 * 任务栏图标仓库（0.24.0）：PC 端提取的应用图标 PNG 磁盘缓存——filesDir/taskbar_icons/
 * 以 32 位小写 hex iconId（=MD5(小写规范化 exe 路径或 AUMID)）命名，**跨会话稳定**
 * （同一应用重连免重传）。
 *
 * - [resolveIcon] 组合期纯缓存查询（同 IconStore 哲学，绝不阻塞重组）：miss 返回 null=
 *   渲染占位，并经 [onMissing] 回调（app 装配层发 TASKBAR_ICON_REQ）拉取——
 *   **5s 重试窗去重**（丢失帧/断线自愈，无需感知会话生命周期）
 * - [onIconReceived]（SessionController 分帧累积到 FIN 后回调，BT 线程）：同步 IO 落盘+
 *   后台解码+主线程 revision bump 触发重组（缓存查询结果变化靠 revision 感知）
 * - [refresh] 扫描目录补解码：支持 run-as 直拷 filesDir/taskbar_icons/ 的 E2E 注入路径
 *   （经验 #28/#43 同款）
 * - 启动 LRU 清理超量旧图标（防目录无限增长；缓存键跨会话稳定，长尾自然收敛）
 */
class TaskbarIconStore(
    context: Context,
    private val onMissing: (iconId: String) -> Unit,
) {

    /** 解码修订号：图标落盘/外部直拷刷新后自增（组合期读它触发重组）。 */
    var revision by mutableStateOf(0)
        private set

    private val dir = File(context.filesDir, ICON_DIR)

    /** 位图缓存（键=32 位小写 hex iconId）。 */
    private val cache = LruCache<String, ImageBitmap>(CACHE_ENTRIES)

    /** 已发请求时间戳（iconId→elapsedRealtime ms；5s 内不重复请求）。 */
    private val pendingReq = ConcurrentHashMap<String, Long>()

    /** 落盘/解码/清理串行执行器（BT 读线程回调 → IO 线程，主线程只收结果）。 */
    private val io = Executors.newSingleThreadExecutor()

    private val mainHandler = Handler(Looper.getMainLooper())

    init {
        io.execute {
            dir.mkdirs()
            cleanup()
            refreshSync()
        }
    }

    /**
     * 解析图标位图（**组合期安全**：仅查缓存不解码）：miss 记录请求时间并回调 [onMissing]
     * （5s 重试窗去重），返回 null=渲染侧占位圆+标题首字。
     */
    fun resolveIcon(iconId: String): ImageBitmap? {
        val cached = cache.get(iconId)
        if (cached != null) return cached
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
                bitmap?.let { cache.put(iconId, it) }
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

    /** LRU 清理：按修改时间保留最近 [MAX_FILES] 个图标文件。 */
    private fun cleanup() {
        val files = dir.listFiles { f -> f.isFile && f.extension == "png" } ?: return
        if (files.size <= MAX_FILES) return
        files.sortedByDescending { it.lastModified() }
            .drop(MAX_FILES)
            .forEach { runCatching { it.delete() } }
    }

    /** 两段式解码至 ≤[MAX_DECODE_PX]（同 IconStore；PNG 源即目标尺寸，通常 1:1 解码）。 */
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
        const val ICON_DIR = "taskbar_icons"

        /** 目录文件上限（LRU 清理）。 */
        private const val MAX_FILES = 64

        /** 位图缓存条数（任务栏条目 ≤32 富余）。 */
        private const val CACHE_ENTRIES = 40

        /** 预解码目标边长上限（px）。 */
        private const val MAX_DECODE_PX = 512

        /** 图标请求重试窗（ms）：丢失帧/断线后自愈。 */
        private const val REQ_RETRY_MS = 5_000L
    }
}
