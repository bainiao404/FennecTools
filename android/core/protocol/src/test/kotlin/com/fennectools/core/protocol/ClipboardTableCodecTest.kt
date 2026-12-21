package com.fennectools.core.protocol

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith
import kotlin.test.assertIs
import kotlin.test.assertTrue

class ClipboardTableCodecTest {
    private val hash = ByteArray(32) { (it + 1).toByte() }

    private fun entry(id: Long, kind: Int = ProtocolConsts.ClipboardTable.KIND_TEXT, pinned: Boolean = false) =
        FtMessage.ClipboardTableEntry(
            id = id,
            kind = kind,
            flags = if (pinned) ProtocolConsts.ClipboardTable.ENTRY_FLAG_PINNED else 0,
            createdAtMs = 1000 + id,
            sizeBytes = 5,
            width = if (kind == ProtocolConsts.ClipboardTable.KIND_IMAGE) 64 else 0,
            height = if (kind == ProtocolConsts.ClipboardTable.KIND_IMAGE) 48 else 0,
            sha256 = hash,
            preview = "预览$id",
        )

    private fun roundtrip(message: FtMessage, seq: Int = 7): FtMessage {
        val frame = FrameCodec.encode(message, seq)
        val decoded = FrameCodec.decode(frame)
        assertEquals(seq, decoded.seq)
        assertEquals(message, decoded.message)
        assertEquals(FrameCodec.typeOf(message), FrameCodec.typeOf(decoded.message))
        return decoded.message
    }

    @Test
    fun `snapshot roundtrip and page bounds`() {
        val snapshot = FtMessage.ClipboardTableSnapshot(
            table = ProtocolConsts.ClipboardTable.TABLE_ANDROID,
            revision = 42,
            start = 0,
            total = 2,
            flags = 0,
            entries = listOf(entry(1, pinned = true), entry(2, ProtocolConsts.ClipboardTable.KIND_IMAGE)),
        )
        val decoded = assertIs<FtMessage.ClipboardTableSnapshot>(roundtrip(snapshot))
        assertEquals(ProtocolConsts.MsgType.CLIPBOARD_TABLE_SNAPSHOT, FrameCodec.typeOf(decoded))
        assertEquals(2, decoded.entries.size)
        assertTrue(decoded.entries.first().flags and ProtocolConsts.ClipboardTable.ENTRY_FLAG_PINNED != 0)

        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(snapshot.copy(total = 101), 1)
        }
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(snapshot.copy(total = 1), 1)
        }
    }

    @Test
    fun `delta actions roundtrip`() {
        val add = FtMessage.ClipboardTableDelta(
            table = ProtocolConsts.ClipboardTable.TABLE_PC,
            revision = 9,
            action = ProtocolConsts.ClipboardTable.DeltaAction.ADD,
            id = 3,
            entry = entry(3),
        )
        roundtrip(add)
        roundtrip(add.copy(action = ProtocolConsts.ClipboardTable.DeltaAction.PIN, entry = entry(3, pinned = true)))
        roundtrip(add.copy(action = ProtocolConsts.ClipboardTable.DeltaAction.REMOVE, entry = null))
        roundtrip(add.copy(action = ProtocolConsts.ClipboardTable.DeltaAction.CLEAR, id = 0, entry = null))

        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(add.copy(entry = null), 1)
        }
    }

    @Test
    fun `item request item and ack roundtrip`() {
        val request = FtMessage.ClipboardTableItemRequest(
            reqId = 11,
            table = ProtocolConsts.ClipboardTable.TABLE_PC,
            id = 4,
            kind = ProtocolConsts.ClipboardTable.KIND_TEXT,
            sha256 = hash,
            flags = 0,
        )
        val decoded = assertIs<FtMessage.ClipboardTableItemRequest>(roundtrip(request))
        assertEquals(ProtocolConsts.MsgType.CLIPBOARD_TABLE_ITEM_REQ, FrameCodec.typeOf(decoded))

        val item = FtMessage.ClipboardTableItem(
            reqId = 11,
            table = ProtocolConsts.ClipboardTable.TABLE_PC,
            id = 4,
            kind = ProtocolConsts.ClipboardTable.KIND_TEXT,
            total = 5,
            sha256 = hash,
            fin = true,
            error = false,
            data = byteArrayOf(1, 2, 3),
        )
        val decodedItem = assertIs<FtMessage.ClipboardTableItem>(roundtrip(item))
        assertEquals(ProtocolConsts.MsgType.CLIPBOARD_TABLE_ITEM, FrameCodec.typeOf(decodedItem))

        val error = item.copy(total = 0, fin = true, error = true, data = ByteArray(0), sha256 = ByteArray(32))
        roundtrip(error)

        val ack = FtMessage.ClipboardTableItemAck(
            11, ProtocolConsts.ClipboardTable.TABLE_PC, 4,
            ProtocolConsts.ClipboardTable.Result.OK,
        )
        roundtrip(ack)

        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(item.copy(error = true), 1)
        }
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(item.copy(total = ProtocolConsts.ClipboardTable.MAX_TEXT_BYTES + 1), 1)
        }
    }

    @Test
    fun `op and result roundtrip`() {
        for (action in ProtocolConsts.ClipboardTable.OpAction.PIN..ProtocolConsts.ClipboardTable.OpAction.SYNC_REQ) {
            val id: Long = if (action == ProtocolConsts.ClipboardTable.OpAction.CLEAR ||
                action == ProtocolConsts.ClipboardTable.OpAction.SYNC_REQ
            ) 0L else 8L
            roundtrip(
                FtMessage.ClipboardTableOp(
                    21, ProtocolConsts.ClipboardTable.TABLE_ANDROID, action, id,
                ),
            )
        }
        roundtrip(
            FtMessage.ClipboardTableResult(
                21, ProtocolConsts.ClipboardTable.TABLE_ANDROID,
                ProtocolConsts.ClipboardTable.OpAction.PIN,
                ProtocolConsts.ClipboardTable.Result.OK, 42,
            ),
        )
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(
                FtMessage.ClipboardTableOp(0, 0, ProtocolConsts.ClipboardTable.OpAction.CLEAR, 0),
                1,
            )
        }
    }

    @Test
    fun `paste apply and content roundtrip`() {
        roundtrip(FtMessage.ClipboardPasteByEntry(31, 0, 5, 0))
        roundtrip(FtMessage.ClipboardPasteResult(31, 0, 5, 0))
        roundtrip(FtMessage.ClipboardApplyEntry(32, 1, 6, 0))
        roundtrip(FtMessage.ClipboardApplyResult(32, 1, 6, 0))
        roundtrip(FtMessage.ClipboardApplyContent(33, 1, 4, true, "draft".toByteArray()))
        roundtrip(FtMessage.ClipboardContentResult(33, 0))
        roundtrip(FtMessage.ClipboardTableImport(34, 1, 1000, 4, hash, true, "legacy".toByteArray()))
        roundtrip(FtMessage.ClipboardTableImportResult(34, 0, 77))
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(FtMessage.ClipboardPasteByEntry(0, 0, 1, 0), 1)
        }
    }

    @Test
    fun `item max chunk roundtrip`() {
        val chunk = ByteArray(ProtocolConsts.ClipboardTable.ITEM_CHUNK_DATA_BYTES) { 0x5A }
        val item = FtMessage.ClipboardTableItem(
            reqId = 41,
            table = 0,
            id = 9,
            kind = ProtocolConsts.ClipboardTable.KIND_IMAGE,
            total = chunk.size,
            sha256 = hash,
            fin = true,
            error = false,
            data = chunk,
        )
        val frame = FrameCodec.encode(item, 1)
        assertEquals(ProtocolConsts.FRAME_HEADER_SIZE + ProtocolConsts.MAX_PAYLOAD, frame.size)
        assertIs<FtMessage.ClipboardTableItem>(FrameCodec.decode(frame).message)
    }
}