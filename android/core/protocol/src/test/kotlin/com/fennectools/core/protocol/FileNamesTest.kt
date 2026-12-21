package com.fennectools.core.protocol

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue

/** MSG_FILE_OFFER nameLen ≤255 字节的落地保障：文件名消毒单测。 */
class FileNamesTest {

    @Test
    fun 消毒_保留正常中英文文件名() {
        assertEquals("报告.txt", FileNames.sanitize("报告.txt"))
        assertEquals("plain.bin", FileNames.sanitize("plain.bin"))
    }

    @Test
    fun 消毒_剥目录成分() {
        assertEquals("passwd", FileNames.sanitize("../etc/passwd"))
        assertEquals("evil.txt", FileNames.sanitize("..\\evil.txt"))
    }

    @Test
    fun 消毒_替换非法字符() {
        assertEquals("a_b_c_d.txt", FileNames.sanitize("a<b>c|d.txt"))
        assertEquals("e_f_g_h.txt", FileNames.sanitize("e:f*g?h.txt"))
    }

    @Test
    fun 消毒_空与点号回退file() {
        assertEquals("file", FileNames.sanitize(""))
        assertEquals("file", FileNames.sanitize(".."))
        assertEquals("file", FileNames.sanitize("   "))
    }

    @Test
    fun 消毒_UTF8字节截断到255() {
        // 100 个汉字 = 300 字节 → 截断到 85 字符 = 255 字节
        val out = FileNames.sanitize("文".repeat(100))
        assertEquals(255, out.toByteArray(Charsets.UTF_8).size)
        assertEquals(85, out.length)
    }

    @Test
    fun 消毒_截断不跨字符边界() {
        // 混合 4 字节 emoji 与汉字：截断必须停在字符边界且 ≤255 字节
        val raw = "\uD83D\uDE00".repeat(63) + "文".repeat(10) // 252 + 30 字节
        val out = FileNames.sanitize(raw)
        assertTrue(out.toByteArray(Charsets.UTF_8).size <= ProtocolConsts.Attachment.MAX_NAME_BYTES)
        assertTrue(out.isNotEmpty())
    }
}
