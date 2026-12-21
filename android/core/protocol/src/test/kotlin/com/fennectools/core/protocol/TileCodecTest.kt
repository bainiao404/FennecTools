package com.fennectools.core.protocol

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith
import kotlin.test.assertIs
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** TILE_*（0x79–0x7D，协议 v2.2）编解码、布局文档与边界。 */
class TileCodecTest {
    private val boardId = "00112233445566778899aabbccddeeff"
    private val iconId = "0123456789abcdef0123456789abcdef"

    private inline fun <reified T : FtMessage> roundTrip(message: T, seq: Int = 0x5A): T {
        val frame = FrameCodec.decode(FrameCodec.encode(message, seq))
        assertEquals(seq, frame.seq)
        return assertIs<T>(frame.message)
    }

    private fun sampleDocument(): TileDocument = TileDocument(
        defaultBoardId = boardId,
        boards = listOf(
            TileBoard(
                id = boardId,
                name = "办公",
                columns = 4,
                tiles = listOf(
                    Tile(
                        id = 1, row = 0, col = 0, spanW = 2, spanH = 1,
                        colorArgb = 0xFF0078D4.toInt(),
                        iconId = iconId,
                        label = "代码",
                    ),
                    Tile(
                        id = 2, row = 0, col = 2, spanW = 1, spanH = 2,
                        colorArgb = 0xFF8764B8.toInt(),
                        iconId = "ffeeddccbbaa99887766554433221100",
                        label = "浏览器",
                    ),
                ),
            )
        ),
    )

    @Test
    fun sync分片往返() {
        val data = ByteArray(64) { it.toByte() }
        val first = FtMessage.TileSync(7, 129, 0, fin = false, data)
        assertEquals(first, roundTrip(first))
        val rest = ByteArray(65) { (it + 64).toByte() }
        val fin = FtMessage.TileSync(7, 129, 64, fin = true, rest)
        assertEquals(fin, roundTrip(fin))
    }

    @Test
    fun sync分片越界与FIN一致性() {
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(FtMessage.TileSync(1, 0, 0, false, ByteArray(1)), 0)
        }
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(FtMessage.TileSync(1, 10, 0, true, ByteArray(9)), 0)
        }
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(FtMessage.TileSync(1, 10, 5, false, ByteArray(5)), 0)
        }
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(
                FtMessage.TileSync(1, 10, 0, false, ByteArray(ProtocolConsts.Tile.SYNC_CHUNK_DATA_BYTES + 1)),
                0,
            )
        }
    }

    @Test
    fun action与result往返() {
        val action = FtMessage.TileAction(boardId, 42)
        assertEquals(action, roundTrip(action))
        val result = FtMessage.TileResult(boardId, 42, ProtocolConsts.Tile.Result.DENIED)
        assertEquals(result, roundTrip(result))
    }

    @Test
    fun action与result值域() {
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(FtMessage.TileAction(boardId, 0), 0)
        }
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(FtMessage.TileResult(boardId, 1, 5), 0)
        }
        assertFailsWith<ProtocolException> {
            FrameCodec.decode(frameOf(0x7A, ByteArray(16) + byteArrayOf(0, 0)))
        }
        var frame = frameOf(0x7B, ByteArray(16) + byteArrayOf(1, 0, 9))
        assertFailsWith<ProtocolException> { FrameCodec.decode(frame) }
    }

    @Test
    fun icon请求与普通图标往返() {
        val req = FtMessage.TileIconRequest(iconId)
        assertEquals(req, roundTrip(req))
        val icon = FtMessage.TileIcon(iconId, 8, fin = true, error = false, data = byteArrayOf(0x89.toByte(), 0x50, 0x4E, 0x47))
        assertEquals(icon, roundTrip(icon))
    }

    @Test
    fun icon错误帧往返且必须FIN() {
        val error = FtMessage.TileIcon(iconId, 0, fin = true, error = true, data = ByteArray(0))
        assertEquals(error, roundTrip(error))
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(FtMessage.TileIcon(iconId, 0, fin = false, error = true, data = ByteArray(0)), 0)
        }
        assertFailsWith<IllegalStateException> {
            FrameCodec.encode(FtMessage.TileIcon(iconId, 1, fin = true, error = false, data = ByteArray(0)), 0)
        }
    }

    @Test
    fun 文档编码与解析往返() {
        val doc = sampleDocument()
        val bytes = TileDocumentCodec.encode(doc)
        assertEquals(121, bytes.size)
        assertEquals(
            "0200112233445566778899aabbccddeeff0100112233445566778899aabbccddeeff06e58a9ee585ac" +
                "040200010000000201d47800ff0123456789abcdef0123456789abcdef06e4bba3e7a081" +
                "00000000020000020102b86487ffffeeddccbbaa9988776655443322110009e6b58fe8a788e599a800000000",
            bytes.joinToString("") { "%02x".format(it) },
        )
        val parsed = TileDocumentCodec.parse(bytes)
        assertEquals(doc, parsed)
    }

    @Test
    fun 文档经分片帧重组后解析() {
        val doc = sampleDocument()
        val bytes = TileDocumentCodec.encode(doc)
        val cut = 64
        val first = FrameCodec.encode(FtMessage.TileSync(7, bytes.size, 0, false, bytes.copyOfRange(0, cut)), 0x3E)
        val fin = FrameCodec.encode(
            FtMessage.TileSync(7, bytes.size, cut, true, bytes.copyOfRange(cut, bytes.size)),
            0x3F,
        )
        val reassembled = java.io.ByteArrayOutputStream()
        for (frame in listOf(first, fin)) {
            val msg = assertIs<FtMessage.TileSync>(FrameCodec.decode(frame).message)
            reassembled.write(msg.data)
        }
        assertEquals(doc, TileDocumentCodec.parse(reassembled.toByteArray()))
    }

    @Test
    fun 空板文档() {
        val doc = TileDocument(defaultBoardId = null, boards = emptyList())
        val bytes = TileDocumentCodec.encode(doc)
        assertEquals(18, bytes.size)
        val parsed = TileDocumentCodec.parse(bytes)
        assertEquals(0, parsed.boards.size)
        assertNull(parsed.defaultBoardId)
    }

    @Test
    fun 文档解析拒绝畸形() {
        val valid = TileDocumentCodec.encode(sampleDocument())
        assertFailsWith<ProtocolException> { TileDocumentCodec.parse(valid.copyOfRange(0, valid.size - 1)) }
        assertFailsWith<ProtocolException> { TileDocumentCodec.parse(valid + byteArrayOf(0)) }
        assertFailsWith<ProtocolException> { TileDocumentCodec.parse(byteArrayOf(1) + valid.copyOfRange(1, valid.size)) }
    }

    @Test
    fun 文档编码拒绝重叠与重复ID() {
        val overlap = TileDocument(
            null,
            listOf(
                TileBoard(
                    "00112233445566778899aabbccddeeff", "板", 4,
                    listOf(
                        Tile(1, 0, 0, 2, 1, 0), Tile(2, 0, 1, 1, 1, 0),
                    ),
                )
            ),
        )
        // 编码侧快速失败（KDoc：越界数据抛 IllegalArgumentException）
        assertFailsWith<IllegalArgumentException> { TileDocumentCodec.encode(overlap) }
        val dup = overlap.copy(
            boards = listOf(
                overlap.boards[0].copy(
                    tiles = listOf(Tile(1, 0, 0, 1, 1, 0), Tile(1, 1, 0, 1, 1, 0)),
                )
            )
        )
        assertFailsWith<IllegalArgumentException> { TileDocumentCodec.encode(dup) }
    }

    @Test
    fun 文档解析拒绝重叠() {
        // 直接构造原始字节（绕过 encode 的防御），验证接收端 parse 同样拒绝重叠；
        // 否则对端发来的畸形文档只会在 encode 层被保护，解析层无回归。
        assertFailsWith<ProtocolException> { TileDocumentCodec.parse(rawOverlapDoc()) }
    }

    private fun rawOverlapDoc(): ByteArray {
        val out = java.io.ByteArrayOutputStream()
        out.write(2) // version
        out.write(ByteArray(16)) // defaultBoardId=null
        out.write(1) // boardCount
        out.write(hexBytes(boardId))
        out.write(0) // nameLen
        out.write(4) // columns
        out.write(2); out.write(0) // tileCount (LE)
        writeRawTile(out, id = 1, col = 0, spanW = 2)
        writeRawTile(out, id = 2, col = 1) // 与 tile 1 重叠（col 0..2 vs 1..2）
        return out.toByteArray()
    }

    private fun writeRawTile(
        out: java.io.ByteArrayOutputStream,
        id: Int,
        col: Int,
        spanW: Int = 1,
    ) {
        out.write(id and 0xFF); out.write((id ushr 8) and 0xFF)
        out.write(0) // row
        out.write(col)
        out.write(spanW); out.write(1) // spanW/spanH
        out.write(ByteArray(4)) // colorArgb
        out.write(ByteArray(16)) // iconId=null
        out.write(0) // labelLen
        out.write(ByteArray(4)) // liveKind/Style/Flags/Aux
    }

    private fun hexBytes(hex: String): ByteArray =
        ByteArray(hex.length / 2) { hex.substring(it * 2, it * 2 + 2).toInt(16).toByte() }

    @Test
    fun 文档解析拒绝越界跨格() {
        val doc = TileDocument(
            null,
            listOf(
                TileBoard(
                    "00112233445566778899aabbccddeeff", "板", 2,
                    listOf(Tile(1, 0, 1, 2, 1, 0)),
                )
            ),
        )
        assertFailsWith<IllegalArgumentException> { TileDocumentCodec.encode(doc) }
    }

    @Test
    fun 文档编码拒绝超长文本() {
        val long = TileDocument(
            null,
            listOf(
                TileBoard(
                    "00112233445566778899aabbccddeeff", "板", 4,
                    listOf(Tile(1, 0, 0, 1, 1, 0, label = "x".repeat(49))),
                )
            ),
        )
        assertFailsWith<IllegalArgumentException> { TileDocumentCodec.encode(long) }
    }

    @Test
    fun 文档保留live字段() {
        val doc = TileDocument(
            null,
            listOf(
                TileBoard(
                    "00112233445566778899aabbccddeeff", "板", 4,
                    listOf(Tile(1, 0, 0, 1, 1, 0, liveKind = 3, liveStyle = 2, liveFlags = 1, liveAux = 2)),
                )
            ),
        )
        val parsed = TileDocumentCodec.parse(TileDocumentCodec.encode(doc))
        val tile = parsed.boards[0].tiles[0]
        assertEquals(3, tile.liveKind)
        assertEquals(2, tile.liveStyle)
        assertEquals(1, tile.liveFlags)
        assertEquals(2, tile.liveAux)
    }

    @Test
    fun 文档颜色按Int位模式保留() {
        val doc = sampleDocument()
        val parsed = TileDocumentCodec.parse(TileDocumentCodec.encode(doc))
        assertEquals(0xFF0078D4.toInt(), parsed.boards[0].tiles[0].colorArgb)
        assertEquals(0xFF8764B8.toInt(), parsed.boards[0].tiles[1].colorArgb)
    }

    @Test
    fun 无图标null全0往返() {
        val doc = TileDocument(
            null,
            listOf(
                TileBoard(
                    "00112233445566778899aabbccddeeff", "板", 4,
                    listOf(Tile(1, 0, 0, 1, 1, 0xFF000000.toInt(), iconId = null, label = "")),
                )
            ),
        )
        val parsed = TileDocumentCodec.parse(TileDocumentCodec.encode(doc))
        assertNull(parsed.boards[0].tiles[0].iconId)
        assertEquals("", parsed.boards[0].tiles[0].label)
    }

    private fun frameOf(type: Int, payload: ByteArray): ByteArray {
        val out = ByteArray(4 + payload.size)
        out[0] = payload.size.toByte()
        out[1] = (payload.size ushr 8).toByte()
        out[2] = type.toByte()
        out[3] = 0
        payload.copyInto(out, 4)
        return out
    }
}