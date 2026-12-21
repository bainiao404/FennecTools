package com.fennectools.core.sync

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue

class SyncHashBatcherTest {

    @Test
    fun emptyInputProducesNoBatch() {
        assertEquals(emptyList(), SyncHashBatcher.batches(emptyList(), maxPayload = 100))
    }

    @Test
    fun splitsByEstimatedResponseSize() {
        // header 8 + per item (2 + 32 + 1 byte path) = 43；max 80 → 每批 2 条。
        val batches = SyncHashBatcher.batches(listOf("a", "b", "c"), maxPayload = 80)
        assertEquals(listOf(listOf("a", "b"), listOf("c")), batches)
    }

    @Test
    fun preservesPathOrderAcrossBatches() {
        val paths = (1..20).map { "dir/file-$it.txt" }
        val batches = SyncHashBatcher.batches(paths, maxPayload = 160)
        assertEquals(paths, batches.flatten())
        assertTrue(batches.size > 1)
    }

    @Test
    fun oversizedSinglePathStillFormsOneBatch() {
        val huge = "x".repeat(200)
        val batches = SyncHashBatcher.batches(listOf(huge), maxPayload = 80)
        assertEquals(listOf(listOf(huge)), batches)
    }
}