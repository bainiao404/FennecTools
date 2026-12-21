package com.fennectools.feature.clipboard

import com.fennectools.core.protocol.ProtocolConsts
import java.nio.ByteBuffer
import java.nio.charset.Charset
import java.nio.charset.CodingErrorAction
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * CLIPBOARD_PASTE 分帧计划器（0.31.0，JVM）：文本码点边界/图片块大小/total/FIN/上限拒绝。
 */
class ClipboardPasteFramesTest {

    private val utf8 = Charset.forName("UTF-8")

    private fun assertCompleteCodePoints(bytes: ByteArray) {
        utf8.newDecoder()
            .onMalformedInput(CodingErrorAction.REPORT)
            .onUnmappableCharacter(CodingErrorAction.REPORT)
            .decode(ByteBuffer.wrap(bytes))
    }

    @Test
    fun 文本短内容_单帧FIN且total为UTF8字节数() {
        val plan = ClipboardPasteFrames.planText(1, "你好")!!
        assertEquals(ProtocolConsts.ClipboardPaste.KIND_TEXT, plan.kind)
        assertEquals(6, plan.total)
        assertEquals(1, plan.frames.size)
        assertTrue(plan.frames[0].fin)
        assertEquals(1, plan.frames[0].id)
        assertEquals(6, plan.frames[0].total)
        assertTrue(plan.frames[0].data.contentEquals("你好".toByteArray()))
    }

    @Test
    fun 文本恰好单帧上限_单帧FIN() {
        val text = "a".repeat(ProtocolConsts.ClipboardPaste.MAX_CHUNK_DATA_BYTES)
        val plan = ClipboardPasteFrames.planText(2, text)!!
        assertEquals(1, plan.frames.size)
        assertEquals(ProtocolConsts.ClipboardPaste.MAX_CHUNK_DATA_BYTES, plan.total)
        assertTrue(plan.frames[0].fin)
    }

    @Test
    fun 文本长内容_多帧不拆码点且末帧FIN() {
        val text = "剪贴板快捷粘贴".repeat(200) // 7×3B×200 = 4200B > 4086
        val plan = ClipboardPasteFrames.planText(3, text)!!
        assertTrue(plan.frames.size > 1)
        val all = ArrayList<Byte>()
        plan.frames.forEachIndexed { index, frame ->
            assertTrue(frame.data.size <= ProtocolConsts.ClipboardPaste.MAX_CHUNK_DATA_BYTES)
            assertEquals(plan.total, frame.total)
            assertEquals(index == plan.frames.lastIndex, frame.fin)
            assertCompleteCodePoints(frame.data)
            all.addAll(frame.data.toList())
        }
        assertEquals(text.toByteArray(utf8).toList(), all)
        assertEquals(text.toByteArray(utf8).size, plan.total)
        assertTrue(plan.lastFin)
    }

    @Test
    fun 文本空或超上限_id非法_返回null() {
        assertNull(ClipboardPasteFrames.planText(1, ""))
        assertNull(ClipboardPasteFrames.planText(0, "abc"))
        assertNull(ClipboardPasteFrames.planText(-1, "abc"))
        assertNull(
            ClipboardPasteFrames.planText(1, "a".repeat(ProtocolConsts.ClipboardPaste.MAX_TEXT_BYTES + 1)),
        )
    }

    @Test
    fun 图片_按块切分且末帧FIN() {
        val png = ByteArray(10_000) { (it % 251).toByte() }
        val plan = ClipboardPasteFrames.planImage(7, png)!!
        assertEquals(ProtocolConsts.ClipboardPaste.KIND_IMAGE, plan.kind)
        assertEquals(png.size, plan.total)
        val expectedFrames =
            (png.size + ProtocolConsts.ClipboardPaste.MAX_CHUNK_DATA_BYTES - 1) /
                ProtocolConsts.ClipboardPaste.MAX_CHUNK_DATA_BYTES
        assertEquals(expectedFrames, plan.frames.size)
        val all = ArrayList<Byte>()
        plan.frames.forEachIndexed { index, frame ->
            assertTrue(frame.data.size <= ProtocolConsts.ClipboardPaste.MAX_CHUNK_DATA_BYTES)
            assertEquals(index == plan.frames.lastIndex, frame.fin)
            all.addAll(frame.data.toList())
        }
        assertTrue(all.toByteArray().contentEquals(png))
        assertFalse(plan.frames.dropLast(1).any { it.fin })
    }

    @Test
    fun 图片空或超上限_id非法_返回null() {
        assertNull(ClipboardPasteFrames.planImage(1, ByteArray(0)))
        assertNull(ClipboardPasteFrames.planImage(0, ByteArray(1)))
        assertNull(ClipboardPasteFrames.planImage(1, ByteArray(ProtocolConsts.ClipboardPaste.MAX_IMAGE_BYTES + 1)))
    }
}