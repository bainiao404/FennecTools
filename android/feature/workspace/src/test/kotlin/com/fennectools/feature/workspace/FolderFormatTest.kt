package com.fennectools.feature.workspace

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** 0.36.0 文件夹展示纯逻辑（大小/时间/路径/扩展名/错误文案/下载阈值）。 */
class FolderFormatTest {

    @Test
    fun `size 单位与精度`() {
        assertEquals("0 B", FolderFormat.size(0))
        assertEquals("999 B", FolderFormat.size(999))
        assertEquals("1.0 KB", FolderFormat.size(1024))
        assertEquals("1.5 KB", FolderFormat.size(1536))
        assertEquals("1.0 MB", FolderFormat.size(1024L * 1024))
        assertEquals("2.5 GB", FolderFormat.size((2.5 * 1024 * 1024 * 1024).toLong()))
    }

    @Test
    fun `extension 大写且隐藏文件为空`() {
        assertEquals("PNG", FolderFormat.extension("logo.png"))
        assertEquals("TAR", FolderFormat.extension("a.tar"))
        assertEquals("", FolderFormat.extension("README"))
        assertEquals("", FolderFormat.extension(".gitignore"))
        assertEquals("", FolderFormat.extension("abc."))
        assertEquals("ABCDE", FolderFormat.extension("x.abcdefgh"))
    }

    @Test
    fun `childPath 与 parentPath 往返`() {
        assertEquals("a.txt", FolderFormat.childPath("", "a.txt"))
        assertEquals("docs/a.txt", FolderFormat.childPath("docs", "a.txt"))
        assertEquals("docs", FolderFormat.parentPath("docs/a.txt"))
        assertEquals("", FolderFormat.parentPath("a.txt"))
        assertEquals("", FolderFormat.parentPath(""))
        assertEquals("a/b", FolderFormat.parentPath("a/b/c"))
    }

    @Test
    fun `currentName 与 breadcrumb`() {
        assertEquals("根", FolderFormat.currentName("", "根"))
        assertEquals("b", FolderFormat.currentName("a/b", "根"))
        assertEquals("根", FolderFormat.breadcrumb("根", ""))
        assertEquals("根 / a / b", FolderFormat.breadcrumb("根", "a/b"))
    }

    @Test
    fun `大文件阈值与错误文案`() {
        assertFalse(FolderFormat.isLargeDownload(FolderFormat.LARGE_DOWNLOAD_BYTES - 1))
        assertTrue(FolderFormat.isLargeDownload(FolderFormat.LARGE_DOWNLOAD_BYTES))
        assertEquals("PC 未响应（超时）", FolderFormat.listErrorText(FolderListing.FOLDER_LIST_TIMEOUT))
        assertEquals("目录不存在", FolderFormat.listErrorText(1))
        assertEquals("PC 拒绝访问（权限或路径越界）", FolderFormat.listErrorText(2))
        assertEquals("目录层级过深", FolderFormat.listErrorText(4))
        assertEquals("目录读取失败", FolderFormat.listErrorText(3))
    }

    @Test
    fun `time 零值不显示`() {
        assertEquals("", FolderFormat.time(0))
        assertEquals("", FolderFormat.time(-1))
        assertTrue(FolderFormat.time(1_700_000_000).contains("2023"))
    }
}