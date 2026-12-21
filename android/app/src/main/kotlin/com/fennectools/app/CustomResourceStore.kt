package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import android.content.Context
import android.net.Uri
import android.provider.OpenableColumns
import java.io.File

/**
 * 自定义资源目录通用机制（0.18.0 归一）：filesDir/<dirName> 的文件级 CRUD——
 * SoundEffectPlayer（sounds/）/IconStore（icons/）/VibrationPlayer（vibes/）三处
 * 逐字重复的消毒/重名避让/2MB 上限导入/半成品清理/目录扫描收敛一处（~60 行×3）。
 *
 * - 文件名消毒：去路径分隔/控制符，截断 64 字符（保留扩展名）
 * - 重名避让：「名(2)」「名(3)」…（vibes 编辑器保存=每次保存产生新文件不覆盖）
 * - 导入（SAF uri）：复制落盘 + [MAX_IMPORT_BYTES] 上限/空流拒绝 + 失败半成品清理；
 *   [importFromUri] 为同步 IO，调用方须切线程（弹层内 Dispatchers.IO 先例）
 * - uri 显示名：file:// 直接取路径文件名（无 ContentProvider 可查）、content:// 走
 *   OpenableColumns.DISPLAY_NAME 拿不到回 null（0.8.0 经验 #43 同款分流）
 */
internal class CustomResourceStore(context: Context, val dirName: String) {

    private val appContext = context.applicationContext
    private val dir = File(appContext.filesDir, dirName)

    /** 目录下全部普通文件（按文件名序；目录不存在返回空表）。 */
    fun listFiles(): List<File> =
        dir.listFiles()?.filter { it.isFile }?.sortedBy { it.name } ?: emptyList()

    /** 目录内目标文件句柄（[name] 未经消毒的调用方责任）。 */
    fun file(name: String): File = File(dir, name)

    fun ensureDir(): Boolean = dir.exists() || dir.mkdirs()

    /**
     * SAF uri → 落盘复制（消毒+重名避让+限长+半成品清理）：复制后调 [accept] 校验
     * （如图片解码校验），校验失败同样清理返回 null。**同步 IO，调用方须切线程。**
     */
    fun importFromUri(
        uri: Uri,
        accept: (File) -> Boolean = { true },
    ): File? {
        val baseName = sanitizeName(displayName(uri) ?: "import")
        if (baseName.isEmpty()) return null
        if (!ensureDir()) return null
        val target = file(uniqueName(baseName) ?: return null)
        return try {
            appContext.contentResolver.openInputStream(uri)?.use { input ->
                target.outputStream().use { output ->
                    var total = 0L
                    val buf = ByteArray(8192)
                    while (true) {
                        val read = input.read(buf)
                        if (read < 0) break
                        total += read
                        if (total > MAX_IMPORT_BYTES) throw IllegalStateException("超过 2MB 上限")
                        output.write(buf, 0, read)
                    }
                    if (total == 0L) throw IllegalStateException("空文件")
                }
            } ?: return null
            if (!accept(target)) throw IllegalStateException("内容校验未通过")
            target
        } catch (_: Exception) {
            target.delete() // 半成品清理（超限/空流/校验未过/读写出错）
            null
        }
    }

    /**
     * 直写文件保存（vibes 编辑器路径）：[baseName] 消毒+重名避让（「名(2).json」——
     * 每次保存产生新文件不覆盖，旧模式可在弹层删除）后交 [write] 落盘，失败半成品清理。
     * **同步 IO，调用方须切线程。**
     */
    fun saveFile(baseName: String, write: (File) -> Unit): File? {
        val name = sanitizeName(baseName)
        if (name.isEmpty()) return null
        if (!ensureDir()) return null
        var fileName = "$name.json"
        var n = 2
        while (file(fileName).exists()) {
            fileName = "$name($n).json"
            n++
        }
        val target = file(fileName)
        return try {
            write(target)
            target
        } catch (_: Exception) {
            target.delete()
            null
        }
    }

    fun delete(name: String): Boolean = file(name).delete()

    /** uri 显示名：file:// 直接取路径文件名；content:// 查 OpenableColumns，拿不到回 null。 */
    private fun displayName(uri: Uri): String? =
        if (uri.scheme == "file") {
            uri.path?.let { File(it).name }
        } else {
            appContext.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { cursor ->
                if (cursor.moveToFirst()) cursor.getString(0) else null
            }
        }

    /** 重名避让：`名(2)`、`名(3)`…（保留扩展名供播放器解码识别）。 */
    private fun uniqueName(baseName: String): String {
        val ext = baseName.substringAfterLast('.', "")
        val stem = baseName.substringBeforeLast('.', baseName).ifEmpty { "import" }
        var name = baseName
        var n = 2
        while (file(name).exists()) {
            name = if (ext.isEmpty()) "$stem($n)" else "$stem($n).$ext"
            n++
        }
        return name
    }

    companion object {
        /** 导入大小上限 2MB（短音效/图标画布渲染均够用；沿用 0.15.0/0.16.0 语义）。 */
        const val MAX_IMPORT_BYTES = 2 * 1024 * 1024

        /** 文件名消毒：去路径分隔/控制符，截断 64 字符（三仓库同款正则收敛一处）。 */
        fun sanitizeName(raw: String): String =
            raw.replace(Regex("[\\\\/:*?\"<>|\\x00-\\x1f]"), "_").trim().take(64)
    }
}
