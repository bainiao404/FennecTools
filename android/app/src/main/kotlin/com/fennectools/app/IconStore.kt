package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import android.content.Context
import android.graphics.BitmapFactory
import android.net.Uri
import android.util.LruCache
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import com.fennectools.core.workspace.BUILTIN_ICON_PREFIX
import com.fennectools.core.workspace.BuiltinIcons
import com.fennectools.core.workspace.FILE_ICON_PREFIX
import com.fennectools.core.workspace.ResourceItem
import java.util.concurrent.Executors

/**
 * 自定义图标仓库（0.16.0；0.18.0 文件级共性收敛进 [CustomResourceStore]）：
 * 进程级单例（FennecToolsApp 托管）。
 *
 * - 图标来源：内置 14 款（workspace 模块 BuiltinIcons 矢量目录）+ 自定义导入
 *   （filesDir/icons/，SAF 复制落盘，图片字节经 BitmapFactory 解码校验）
 * - 启动即后台预解码全部自定义文件至 ≤[MAX_DECODE_PX] 入 LruCache（同 SoundPool 预加载
 *   哲学）——组合期 resolveIcon 纯缓存查询零解码卡顿；未就绪项渲染侧回退文字标签兜底
 * - 导入/删除为同步 IO（调用方切线程，弹层已 Dispatchers.IO）；刷新列表时对新文件补解码
 *   ——支持 run-as 直拷 filesDir/icons/ 的 E2E 注入路径（MIUI SAF picker 不响应 adb
 *   注入，0.8.0 经验 #28）
 */
class IconStore(context: Context) {

    /** 图标列表（内置在前 + 自定义按文件名序）：导入/删除/重启扫描后自动刷新。 */
    var icons by mutableStateOf<List<ResourceItem>>(emptyList())
        private set

    private val store = CustomResourceStore(context, ICON_DIR)

    /** 自定义图标位图缓存（键=文件名；容量按方案组件数上限富余取 32）。 */
    private val cache = LruCache<String, ImageBitmap>(CACHE_ENTRIES)

    /** 预解码/列表扫描的后台执行器（单线程串行，避免启动与导入并发解码竞争）。 */
    private val io = Executors.newSingleThreadExecutor()

    init {
        io.execute { refreshIcons() }
    }

    /**
     * 解析图标位图（**组合期安全**：仅查缓存不解码，[ImageBitmap] 未就绪/非 file 域返回
     * null——渲染侧静默回退文字标签，绝不阻塞重组）。
     */
    fun resolveIcon(iconId: String?): ImageBitmap? {
        if (iconId == null || !iconId.startsWith(FILE_ICON_PREFIX)) return null
        return cache.get(iconId.removePrefix(FILE_ICON_PREFIX))
    }

    /**
     * 导入自定义图标（**同步 IO，调用方须切线程**）：SAF uri 复制进 filesDir/icons/
     * （消毒/重名避让/2MB 上限，见 [CustomResourceStore]）+ 图片字节解码校验
     * （picker MIME 可被绕过；非图片落盘无意义）。成功预解码入缓存并刷新列表，
     * 返回图标标识 `file:<文件名>`；失败返回 null。
     */
    fun importIcon(uri: Uri): String? {
        val target = store.importFromUri(uri, accept = { decodeFile(it) != null }) ?: return null
        cache.put(target.name, decodeFile(target))
        refreshIcons()
        return fileIconId(target.name)
    }

    /** 删除自定义图标（内置图标拒绝）：文件 + 位图缓存一并释放，列表刷新。 */
    fun deleteIcon(iconId: String): Boolean {
        if (!iconId.startsWith(FILE_ICON_PREFIX)) return false
        val removed = store.delete(iconId.removePrefix(FILE_ICON_PREFIX))
        cache.remove(iconId.removePrefix(FILE_ICON_PREFIX))
        refreshIcons()
        return removed
    }

    /**
     * 扫描 icons 目录刷新列表；新文件补解码（支持外部直拷的 E2E 注入路径）。
     * 解码失败的文件不入列表（损坏/非图片直拷静默隐藏，渲染侧兜底本就回退文字）。
     */
    private fun refreshIcons() {
        val files = store.listFiles()
        val decoded = files.mapNotNull { f ->
            if (cache.get(f.name) == null) decodeFile(f)?.let { cache.put(f.name, it) }
            if (cache.get(f.name) != null) f else null
        }
        icons = BuiltinIcons.ALL.map { ResourceItem(id = BUILTIN_ICON_PREFIX + it.name, label = it.label, builtin = true) } +
            decoded.map { ResourceItem(id = fileIconId(it.name), label = it.nameWithoutExtension, builtin = false) }
    }

    /**
     * 两段式解码（decodeBounds → inSampleSize 至 ≤[MAX_DECODE_PX]）——画布按钮图标
     * 无需原始分辨率，控制单张位图内存 ≤1MB（512×512×4）。
     */
    private fun decodeFile(file: java.io.File): ImageBitmap? = runCatching {
        val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
        BitmapFactory.decodeFile(file.absolutePath, bounds)
        if (bounds.outWidth <= 0 || bounds.outHeight <= 0) return@runCatching null
        var sample = 1
        while (maxOf(bounds.outWidth, bounds.outHeight) / (sample * 2) >= MAX_DECODE_PX) sample *= 2
        val opts = BitmapFactory.Options().apply { inSampleSize = sample }
        BitmapFactory.decodeFile(file.absolutePath, opts)?.asImageBitmap()
    }.getOrNull()

    companion object {
        const val ICON_DIR = "icons"

        /** 预解码目标边长上限（px）：512×512×4≈1MB/张，LruCache 32 张 ≤32MB 内存可控。 */
        private const val MAX_DECODE_PX = 512
        private const val CACHE_ENTRIES = 32

        private fun fileIconId(name: String) = FILE_ICON_PREFIX + name
    }
}
