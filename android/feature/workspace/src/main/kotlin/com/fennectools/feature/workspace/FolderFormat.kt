package com.fennectools.feature.workspace

import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/**
 * 文件夹组件展示格式化（0.36.0，纯逻辑可 JVM 单测）：
 * 大小/时间/相对路径拼接/扩展名标签/下载确认阈值。UI 与弹层共用，避免两处漂移。
 */
object FolderFormat {

    /** 大文件下载确认阈值（20MB；按 BT 实测 ~95KB/s 约 3.6 分钟）。 */
    const val LARGE_DOWNLOAD_BYTES = 20L * 1024 * 1024

    /** 字节数 → 人类可读（B/KB/MB/GB，1 位小数；0 保留 0 B）。 */
    fun size(bytes: Long): String {
        if (bytes < 1024) return "$bytes B"
        val kb = bytes / 1024.0
        if (kb < 1024) return String.format(Locale.US, "%.1f KB", kb)
        val mb = kb / 1024.0
        if (mb < 1024) return String.format(Locale.US, "%.1f MB", mb)
        return String.format(Locale.US, "%.1f GB", mb / 1024.0)
    }

    /** Unix 秒 → "yyyy-MM-dd HH:mm"；0/负值返回空串（不显示）。 */
    fun time(seconds: Long): String {
        if (seconds <= 0) return ""
        return SimpleDateFormat("yyyy-MM-dd HH:mm", Locale.getDefault()).format(Date(seconds * 1000))
    }

    /** 扩展名（大写，最多 5 字符）；无扩展名/隐藏文件返回空串。 */
    fun extension(name: String): String {
        val dot = name.lastIndexOf('.')
        if (dot <= 0 || dot == name.length - 1) return ""
        return name.substring(dot + 1).uppercase(Locale.US).take(5)
    }

    /** 子路径拼接：relPath 为空 → child；否则 relPath/child。 */
    fun childPath(relPath: String, child: String): String =
        if (relPath.isEmpty()) child else "$relPath/$child"

    /** 父路径：空/无分隔符返回空串（回到 root）。 */
    fun parentPath(relPath: String): String {
        val idx = relPath.lastIndexOf('/')
        return if (idx < 0) "" else relPath.substring(0, idx)
    }

    /** 当前目录名（root 为空串时用 root 名）。 */
    fun currentName(relPath: String, rootName: String): String {
        if (relPath.isEmpty()) return rootName
        return relPath.substringAfterLast('/').ifEmpty { rootName }
    }

    /** 面包屑文本（root 名 + 相对路径，"/" 分隔）。 */
    fun breadcrumb(rootName: String, relPath: String): String =
        if (relPath.isEmpty()) rootName else "$rootName / " + relPath.replace("/", " / ")

    fun isLargeDownload(size: Long): Boolean = size >= LARGE_DOWNLOAD_BYTES

    /** FOLDER_LIST 错误码（或本地超时）→ 中文提示。 */
    fun listErrorText(code: Int): String = when (code) {
        FolderListing.FOLDER_LIST_TIMEOUT -> "PC 未响应（超时）"
        1 -> "目录不存在"
        2 -> "PC 拒绝访问（权限或路径越界）"
        4 -> "目录层级过深"
        else -> "目录读取失败"
    }
}