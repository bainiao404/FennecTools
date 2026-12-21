package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/** S1：TASKBAR/TILE/FOLDER_THUMB 共用分帧累积器的行为矩阵。 */
class MultipartAssemblerTest {

    @Test
    fun pendingThenComplete() {
        val asm = MultipartAssembler(maxBytes = 16)
        assertEquals(MultipartAssembler.Result.Pending, asm.append("a", byteArrayOf(1, 2), fin = false))
        val done = asm.append("a", byteArrayOf(3), fin = true)
        assertTrue(done is MultipartAssembler.Result.Complete)
        assertArrayEquals(byteArrayOf(1, 2, 3), (done as MultipartAssembler.Result.Complete).bytes)
    }

    @Test
    fun interleavedIdsDoNotMix() {
        val asm = MultipartAssembler(maxBytes = 16)
        asm.append("a", byteArrayOf(1), fin = false)
        asm.append("b", byteArrayOf(9), fin = false)
        val a = asm.append("a", byteArrayOf(2), fin = true)
        val b = asm.append("b", byteArrayOf(8), fin = true)
        assertArrayEquals(byteArrayOf(1, 2), (a as MultipartAssembler.Result.Complete).bytes)
        assertArrayEquals(byteArrayOf(9, 8), (b as MultipartAssembler.Result.Complete).bytes)
    }

    @Test
    fun overLimitDropsBuffer() {
        val asm = MultipartAssembler(maxBytes = 4)
        asm.append("a", byteArrayOf(1, 2, 3), fin = false)
        assertEquals(MultipartAssembler.Result.Dropped, asm.append("a", byteArrayOf(4, 5), fin = false))
        // 丢弃后同 id 重新开始，不继承旧半包。
        assertTrue(asm.append("a", byteArrayOf(7), fin = true) is MultipartAssembler.Result.Complete)
    }

    @Test
    fun expectedTotalMismatchOnFinDrops() {
        val asm = MultipartAssembler(maxBytes = 16)
        asm.append("a", byteArrayOf(1, 2), fin = false, expectedTotal = 3)
        assertEquals(MultipartAssembler.Result.Dropped, asm.append("a", byteArrayOf(3, 4), fin = true, expectedTotal = 3))
    }

    @Test
    fun overshootExpectedTotalDropsImmediately() {
        val asm = MultipartAssembler(maxBytes = 16)
        asm.append("a", byteArrayOf(1, 2), fin = false, expectedTotal = 3)
        assertEquals(
            MultipartAssembler.Result.Dropped,
            asm.append("a", byteArrayOf(3, 4), fin = false, expectedTotal = 3),
        )
    }

    @Test
    fun resetClearsPartialBuffers() {
        val asm = MultipartAssembler(maxBytes = 16)
        asm.append("a", byteArrayOf(1), fin = false)
        asm.reset()
        assertTrue(asm.append("a", byteArrayOf(2), fin = true) is MultipartAssembler.Result.Complete)
    }

    @Test
    fun removeClearsOneId() {
        val asm = MultipartAssembler(maxBytes = 16)
        asm.append("a", byteArrayOf(1), fin = false)
        asm.remove("a")
        assertTrue(asm.append("a", byteArrayOf(2), fin = true) is MultipartAssembler.Result.Complete)
    }
}