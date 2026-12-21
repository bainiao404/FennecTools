package com.fennectools.core.sync

import kotlin.test.Test
import kotlin.test.assertEquals

class SyncTransferQueueTest {

    @Test
    fun ordersMkdirTransfersThenDeletesDeepestFirst() {
        val ops = listOf(
            SyncOperation.DeletePc("a/b/c"),
            SyncOperation.PushFile("x.txt", 1, 2, "aa"),
            SyncOperation.MkdirPc("d"),
            SyncOperation.DeletePhone("a/b"),
            SyncOperation.CreatePhoneDir("e"),
            SyncOperation.PullFile("y.txt", 1, 2),
        )
        val ordered = SyncTransferQueue.ordered(ops)
        assertEquals(
            listOf(
                "MkdirPc:d",
                "CreatePhoneDir:e",
                "PushFile:x.txt",
                "PullFile:y.txt",
                "DeletePc:a/b/c",
                "DeletePhone:a/b",
            ),
            ordered.map { tag(it) },
        )
    }

    @Test
    fun keepsPlannerOrderWithinSamePriority() {
        val ops = listOf(
            SyncOperation.PullFile("first", 1, 1),
            SyncOperation.PushFile("second", 1, 1, "bb"),
            SyncOperation.PullFile("third", 1, 1),
        )
        assertEquals(
            listOf("first", "second", "third"),
            SyncTransferQueue.ordered(ops).map { path(it) },
        )
    }

    @Test
    fun describeUsesDirectionArrows() {
        assertEquals("↓ a", SyncTransferQueue.describe(SyncOperation.PullFile("a", 0, 0)))
        assertEquals("↑ b", SyncTransferQueue.describe(SyncOperation.PushFile("b", 0, 0, "")))
        assertEquals("删除 c", SyncTransferQueue.describe(SyncOperation.DeletePhone("c")))
    }

    private fun tag(op: SyncOperation): String = when (op) {
        is SyncOperation.MkdirPc -> "MkdirPc:${op.path}"
        is SyncOperation.CreatePhoneDir -> "CreatePhoneDir:${op.path}"
        is SyncOperation.PullFile -> "PullFile:${op.path}"
        is SyncOperation.PushFile -> "PushFile:${op.path}"
        is SyncOperation.DeletePc -> "DeletePc:${op.path}"
        is SyncOperation.DeletePhone -> "DeletePhone:${op.path}"
    }

    private fun path(op: SyncOperation): String = when (op) {
        is SyncOperation.MkdirPc -> op.path
        is SyncOperation.CreatePhoneDir -> op.path
        is SyncOperation.PullFile -> op.path
        is SyncOperation.PushFile -> op.path
        is SyncOperation.DeletePc -> op.path
        is SyncOperation.DeletePhone -> op.path
    }
}