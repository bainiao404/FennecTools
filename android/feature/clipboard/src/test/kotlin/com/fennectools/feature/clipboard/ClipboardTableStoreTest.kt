package com.fennectools.feature.clipboard

import com.fennectools.core.protocol.ProtocolConsts
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import java.nio.file.Files

class ClipboardTableStoreTest {
    private lateinit var root: java.io.File
    private lateinit var store: ClipboardTableStore

    private val android = ProtocolConsts.ClipboardTable.TABLE_ANDROID
    private val pc = ProtocolConsts.ClipboardTable.TABLE_PC
    private val text = ProtocolConsts.ClipboardTable.KIND_TEXT

    @Before
    fun setUp() {
        root = Files.createTempDirectory("clipboard-table-store").toFile()
        store = ClipboardTableStore(root)
    }

    @After
    fun tearDown() {
        root.deleteRecursively()
    }

    @Test
    fun `adds text and dedups by hash within one table`() {
        val first = store.addLocal(android, text, "hello".toByteArray(), 0, 0, 1000)
        val second = store.addLocal(android, text, "hello".toByteArray(), 0, 0, 2000)
        assertTrue(first.ok)
        assertTrue(second.ok)
        assertTrue(second.deduped)
        assertEquals(first.id, second.id)
        assertEquals(1, store.entries(android).size)
        assertEquals(2000L, store.find(android, first.id)!!.createdAtMs)
        assertEquals(2L, store.revision(android))
    }

    @Test
    fun `tables never merge even for identical content`() {
        val a = store.addLocal(android, text, "same".toByteArray(), 0, 0, 1000)
        val p = store.addLocal(pc, text, "same".toByteArray(), 0, 0, 1000)
        assertTrue(a.ok && p.ok)
        assertEquals(1, store.entries(android).size)
        assertEquals(1, store.entries(pc).size)
        assertEquals(1L, store.revision(android))
        assertEquals(1L, store.revision(pc))
    }

    @Test
    fun `pin is capped at twenty per table`() {
        val ids = (1..21).map { i ->
            store.addLocal(android, text, "item-$i".toByteArray(), 0, 0, i.toLong()).id
        }
        for (i in 0 until 20) assertTrue(store.setPinned(android, ids[i], true))
        assertFalse(store.setPinned(android, ids[20], true))
        assertEquals(20, store.pinnedCount(android))
    }

    @Test
    fun `pinned entries sort first`() {
        val one = store.addLocal(android, text, "one".toByteArray(), 0, 0, 1000).id
        store.addLocal(android, text, "two".toByteArray(), 0, 0, 2000)
        assertTrue(store.setPinned(android, one, true))
        assertEquals(one, store.entries(android).first().id)
    }

    @Test
    fun `current ignores pin order and follows newest timestamp`() {
        val one = store.addLocal(android, text, "one".toByteArray(), 0, 0, 1000).id
        val two = store.addLocal(android, text, "two".toByteArray(), 0, 0, 2000).id
        store.setPinned(android, one, true)
        assertEquals(two, store.current(android)!!.id)
    }

    @Test
    fun `replace mirror reuses content by hash`() {
        store.addLocal(pc, text, "mirror".toByteArray(), 0, 0, 1000)
        val meta = store.find(pc, 1)!!.copy(content = null)
        store.replaceMirror(pc, 5, listOf(meta))
        assertEquals(5L, store.revision(pc))
        assertEquals("mirror", String(store.contentOf(pc, 1)!!, Charsets.UTF_8))
    }

    @Test
    fun `mirror delta add update remove and clear`() {
        val base = ClipboardTableStore.Entry(
            id = 7,
            kind = text,
            pinned = false,
            createdAtMs = 1000,
            sizeBytes = 1,
            width = 0,
            height = 0,
            sha256 = ClipboardTableStore.hashContent(ByteArray(0)),
            preview = "",
            content = null,
        )
        assertTrue(store.applyMirrorDelta(pc, 1, ProtocolConsts.ClipboardTable.DeltaAction.ADD, 7, base))
        assertEquals(1, store.entries(pc).size)
        assertTrue(store.applyMirrorDelta(pc, 2, ProtocolConsts.ClipboardTable.DeltaAction.PIN, 7, base.copy(pinned = true)))
        assertTrue(store.find(pc, 7)!!.pinned)
        assertTrue(store.applyMirrorDelta(pc, 3, ProtocolConsts.ClipboardTable.DeltaAction.REMOVE, 7, null))
        assertNull(store.find(pc, 7))
        assertTrue(store.applyMirrorDelta(pc, 4, ProtocolConsts.ClipboardTable.DeltaAction.CLEAR, 0, null))
        assertTrue(store.entries(pc).isEmpty())
    }

    @Test
    fun `store content verifies sha and writes lazily readable file`() {
        val content = "content".toByteArray()
        val added = store.addLocal(android, text, content, 0, 0, 1000)
        store.clear(android)
        assertFalse(store.hasContent(android, added.id))
        // Re-add a metadata-only entry through mirror, then store the exact content.
        val meta = ClipboardTableStore.Entry(
            id = 9,
            kind = text,
            pinned = false,
            createdAtMs = 2000,
            sizeBytes = content.size,
            width = 0,
            height = 0,
            sha256 = ClipboardTableStore.hashContent(content),
            preview = "content",
        )
        store.replaceMirror(android, 10, listOf(meta))
        assertTrue(store.storeContent(android, 9, content))
        assertEquals("content", String(store.contentOf(android, 9)!!, Charsets.UTF_8))
        assertFalse(store.storeContent(android, 9, "wrong".toByteArray()))
    }

    @Test
    fun `metadata persists across reload`() {
        val added = store.addLocal(android, text, "persisted".toByteArray(), 0, 0, 1234)
        store.setPinned(android, added.id, true)
        val revision = store.revision(android)
        val reloaded = ClipboardTableStore(root)
        val entry = reloaded.find(android, added.id)
        assertNotNull(entry)
        assertTrue(entry!!.pinned)
        assertEquals(1234L, entry.createdAtMs)
        assertEquals(revision, reloaded.revision(android))
        assertEquals("persisted", String(reloaded.contentOf(android, added.id)!!, Charsets.UTF_8))
    }
}