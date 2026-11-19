package com.simpletouch.app

import android.content.Context
import android.graphics.BitmapFactory
import android.net.Uri
import android.provider.OpenableColumns
import android.util.LruCache
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import com.simpletouch.feature.workspace.BUILTIN_ICON_PREFIX
import com.simpletouch.feature.workspace.BuiltinIcons
import com.simpletouch.feature.workspace.FILE_ICON_PREFIX
import com.simpletouch.feature.workspace.ResourceItem
import java.io.File
import java.util.concurrent.Executors

/**
 * 自定义图标仓库（0.16.0）：进程级单例（SimpleTouchApp 托管），模式同 SoundEffectPlayer。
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

    private val appContext = context.applicationContext
    private val dir = File(appContext.filesDir, ICON_DIR)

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
     * 导入自定义图标（**同步 IO，调用方须切线程**）：SAF uri 内容复制进 filesDir/icons/
     * （文件名消毒 + 重名避让「名(2)」），超过 [MAX_IMPORT_BYTES]/空流/非图片字节拒绝
     * （半成品清理）。成功预解码入缓存并刷新列表，返回图标标识 `file:<文件名>`；
     * 失败返回 null。
     */
    fun importIcon(uri: Uri): String? {
        val baseName = sanitizeName(queryDisplayName(uri) ?: "import")
        if (baseName.isEmpty()) return null
        if (!dir.exists() && !dir.mkdirs()) return null
        val ext = baseName.substringAfterLast('.', "")
        val stem = baseName.substringBeforeLast('.', baseName).ifEmpty { "import" }
        var name = baseName
        var n = 2
        while (File(dir, name).exists()) {
            name = if (ext.isEmpty()) "$stem($n)" else "$stem($n).$ext"
            n++
        }
        val target = File(dir, name)
        return try {
            appContext.contentResolver.openInputStream(uri)?.use { input ->
                target.outputStream().use { output ->
                    var total = 0L
                    val buf = ByteArray(8192)
                    while (true) {
                        val read = input.read(buf)
                        if (read < 0) break
                        total += read
                        if (total > MAX_IMPORT_BYTES) throw IllegalStateException("图标超过 2MB 上限")
                        output.write(buf, 0, read)
                    }
                    if (total == 0L) throw IllegalStateException("空文件")
                }
            } ?: return null
            // 图片字节解码校验（picker MIME 可被绕过；非图片落盘无意义）
            val bitmap = decodeFile(target) ?: throw IllegalStateException("非图片文件或解码失败")
            cache.put(name, bitmap)
            refreshIcons()
            fileIconId(name)
        } catch (_: Exception) {
            target.delete() // 半成品清理（超限/空流/非图片/读写出错）
            null
        }
    }

    /** 删除自定义图标（内置图标拒绝）：文件 + 位图缓存一并释放，列表刷新。 */
    fun deleteIcon(iconId: String): Boolean {
        if (!iconId.startsWith(FILE_ICON_PREFIX)) return false
        val file = File(dir, iconId.removePrefix(FILE_ICON_PREFIX))
        val removed = file.delete()
        cache.remove(iconId.removePrefix(FILE_ICON_PREFIX))
        refreshIcons()
        return removed
    }

    /**
     * 扫描 icons 目录刷新列表；新文件补解码（支持外部直拷的 E2E 注入路径）。
     * 解码失败的文件不入列表（损坏/非图片直拷静默隐藏，渲染侧兜底本就回退文字）。
     */
    private fun refreshIcons() {
        val files = dir.listFiles()?.filter { it.isFile }?.sortedBy { it.name } ?: emptyList()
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
    private fun decodeFile(file: File): ImageBitmap? = runCatching {
        val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
        BitmapFactory.decodeFile(file.absolutePath, bounds)
        if (bounds.outWidth <= 0 || bounds.outHeight <= 0) return@runCatching null
        var sample = 1
        while (maxOf(bounds.outWidth, bounds.outHeight) / (sample * 2) >= MAX_DECODE_PX) sample *= 2
        val opts = BitmapFactory.Options().apply { inSampleSize = sample }
        BitmapFactory.decodeFile(file.absolutePath, opts)?.asImageBitmap()
    }.getOrNull()

    /** uri 显示名：file:// 直接取路径文件名（无 ContentProvider 可查）；content:// 走 OpenableColumns.DISPLAY_NAME，拿不到回 null。 */
    private fun queryDisplayName(uri: Uri): String? =
        if (uri.scheme == "file") {
            uri.path?.let { File(it).name }
        } else {
            appContext.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { cursor ->
                if (cursor.moveToFirst()) cursor.getString(0) else null
            }
        }

    companion object {
        const val ICON_DIR = "icons"

        /** 导入大小上限 2MB（同音效导入；原图落盘、渲染侧按需降采样）。 */
        const val MAX_IMPORT_BYTES = 2 * 1024 * 1024

        /** 预解码目标边长上限（px）：512×512×4≈1MB/张，LruCache 32 张 ≤32MB 内存可控。 */
        private const val MAX_DECODE_PX = 512
        private const val CACHE_ENTRIES = 32

        /** 图标文件名消毒：去路径分隔/控制符，截断 64 字符（同 SoundEffectPlayer）。 */
        private fun sanitizeName(raw: String): String =
            raw.replace(Regex("[\\\\/:*?\"<>|\\x00-\\x1f]"), "_").trim().take(64)

        private fun fileIconId(name: String) = FILE_ICON_PREFIX + name
    }
}
