package com.fennectools.core.sync

import kotlin.test.Test
import kotlin.test.assertEquals

class SyncBaselineMergerTest {

    private fun base(
        path: String,
        isDir: Boolean = false,
        phoneSha: String? = "old",
    ) = SyncBaselineEntry(
        path = path,
        isDir = isDir,
        pcSize = 1,
        pcMtimeMs = 2,
        pcSha256 = "pc",
        phoneSize = 3,
        phoneMtimeMs = 4,
        phoneSha256 = phoneSha,
    )

    @Test
    fun fillsPhoneFieldsFromScanForFiles() {
        val phone = SyncInventoryEntry("a.txt", false, size = 10, mtimeMs = 20, sha256 = "new")
        val merged = SyncBaselineMerger.merge(listOf(base("a.txt")), mapOf("a.txt" to phone)).single()
        assertEquals(10, merged.phoneSize)
        assertEquals(20, merged.phoneMtimeMs)
        assertEquals("new", merged.phoneSha256)
    }

    @Test
    fun keepsBaseWhenPhoneEntryMissing() {
        val merged = SyncBaselineMerger.merge(listOf(base("gone.txt")), emptyMap()).single()
        assertEquals(3, merged.phoneSize)
        assertEquals("old", merged.phoneSha256)
    }

    @Test
    fun keepsBaseShaWhenScanShaMissing() {
        val phone = SyncInventoryEntry("a.txt", false, size = 10, mtimeMs = 20, sha256 = null)
        val merged = SyncBaselineMerger.merge(listOf(base("a.txt")), mapOf("a.txt" to phone)).single()
        assertEquals(10, merged.phoneSize)
        assertEquals("old", merged.phoneSha256)
    }

    @Test
    fun directoriesAreNeverOverwrittenByScan() {
        val phone = SyncInventoryEntry("dir", true, size = 99, mtimeMs = 99, sha256 = null)
        val merged = SyncBaselineMerger.merge(listOf(base("dir", isDir = true)), mapOf("dir" to phone)).single()
        assertEquals(3, merged.phoneSize)
        assertEquals(4, merged.phoneMtimeMs)
    }
}