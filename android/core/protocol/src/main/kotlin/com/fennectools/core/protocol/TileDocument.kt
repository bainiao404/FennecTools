package com.fennectools.core.protocol

/**
 * 磁贴板布局文档（协议 v2.2 TILE_SYNC 的 data 段，version=2）。
 *
 * 0.42.0 起磁贴板改为**自由画布 + 网格吸附**：板只有一份扁平磁贴列表，每个磁贴携带
 * PC 端拖放后吸附到的绝对 row/col（不再有分组/组标题）。手机只解析/渲染/回发 id，
 * **动作目标不在文档内**（PC 本地保存并按 boardId+tileId 执行）。
 *
 * - `id` 均为 32 位小写 hex；`defaultBoardId=null` = 无默认板（全 0）
 * - `iconId=null` = 无图标（全 0）
 * - `colorArgb` 为 0xAARRGGBB（Int 位模式），接收方强制 alpha=FF
 * - 同板磁贴矩形不得重叠（PC 拖放/规整保证；解析端防御）
 * - live 字段 v2.2 恒 0；v2.3 起启用，未识别值按静态回退
 */
data class TileDocument(
    val defaultBoardId: String?,
    val boards: List<TileBoard>,
    val version: Int = VERSION,
) {
    companion object {
        /** 文档版本 2（v1 分组格式已废弃，不做兼容）。 */
        const val VERSION = 2
    }
}

data class TileBoard(
    val id: String,
    val name: String,
    val columns: Int,
    val tiles: List<Tile>,
) {
    val tileCount: Int get() = tiles.size
}

data class Tile(
    val id: Int,
    val row: Int,
    val col: Int,
    val spanW: Int,
    val spanH: Int,
    val colorArgb: Int,
    val iconId: String? = null,
    val label: String = "",
    val liveKind: Int = 0,
    val liveStyle: Int = 0,
    val liveFlags: Int = 0,
    val liveAux: Int = 0,
)

/**
 * TILE_SYNC 布局文档编解码（纯 Kotlin，JVM 单测覆盖）。解析对畸形数据抛 [ProtocolException]；
 * 编码对越界数据抛 [IllegalArgumentException]（供 PC 样本向量/测试使用）。
 */
object TileDocumentCodec {

    fun parse(bytes: ByteArray): TileDocument {
        val r = Reader(bytes)
        val version = r.u8()
        if (version != TileDocument.VERSION) {
            throw ProtocolException("TILE_SYNC 文档版本 $version 不支持（期望 ${TileDocument.VERSION}）")
        }
        val defaultIdBytes = r.bytes(ProtocolConsts.Tile.ICON_ID_BYTES)
        val defaultBoardId = hexOrNull(defaultIdBytes)
        val boardCount = r.u8()
        if (boardCount > ProtocolConsts.Tile.MAX_BOARDS) {
            throw ProtocolException("TILE_SYNC boardCount $boardCount 越界（≤${ProtocolConsts.Tile.MAX_BOARDS}）")
        }
        val boards = ArrayList<TileBoard>(boardCount)
        val boardIds = HashSet<String>()
        repeat(boardCount) { bi ->
            val id = bytesToHex(r.bytes(ProtocolConsts.Tile.ICON_ID_BYTES))
            if (!boardIds.add(id)) throw ProtocolException("TILE_SYNC 板 id 重复: $id")
            val nameLen = r.u8()
            if (nameLen > ProtocolConsts.Tile.MAX_NAME_BYTES) {
                throw ProtocolException("TILE_SYNC 板 $bi 名称 $nameLen 字节超上限 ${ProtocolConsts.Tile.MAX_NAME_BYTES}")
            }
            val name = r.string(nameLen)
            val columns = r.u8()
            if (columns !in ProtocolConsts.Tile.MIN_COLUMNS..ProtocolConsts.Tile.MAX_COLUMNS) {
                throw ProtocolException("TILE_SYNC 板 $bi columns $columns 越界（2..6）")
            }
            val tileCount = r.u16()
            if (tileCount > ProtocolConsts.Tile.MAX_TILES_PER_BOARD) {
                throw ProtocolException("TILE_SYNC 板 $bi tileCount $tileCount 越界（≤${ProtocolConsts.Tile.MAX_TILES_PER_BOARD}）")
            }
            val tiles = ArrayList<Tile>(tileCount)
            val tileIds = HashSet<Int>()
            repeat(tileCount) { ti ->
                val tileId = r.u16()
                if (tileId == 0) throw ProtocolException("TILE_SYNC 板 $bi 磁贴 id=0")
                if (!tileIds.add(tileId)) throw ProtocolException("TILE_SYNC 板 $bi 磁贴 id 重复: $tileId")
                val row = r.u8()
                val col = r.u8()
                val spanW = r.u8()
                val spanH = r.u8()
                if (row > ProtocolConsts.Tile.MAX_ROW) {
                    throw ProtocolException("TILE_SYNC 磁贴 $tileId row $row 越界（≤${ProtocolConsts.Tile.MAX_ROW}）")
                }
                if (col >= columns) {
                    throw ProtocolException("TILE_SYNC 磁贴 $tileId col $col 越界（<columns=$columns）")
                }
                if (spanW !in 1..ProtocolConsts.Tile.MAX_SPAN_W || spanH !in 1..ProtocolConsts.Tile.MAX_SPAN_H) {
                    throw ProtocolException("TILE_SYNC 磁贴 $tileId span ${spanW}x$spanH 越界")
                }
                if (col + spanW > columns) {
                    throw ProtocolException("TILE_SYNC 磁贴 $tileId col+spanW=${col + spanW} 超 columns=$columns")
                }
                val color = r.u32()
                val iconId = hexOrNull(r.bytes(ProtocolConsts.Tile.ICON_ID_BYTES))
                val labelLen = r.u8()
                if (labelLen > ProtocolConsts.Tile.MAX_LABEL_BYTES) {
                    throw ProtocolException("TILE_SYNC 磁贴 $tileId 标签 $labelLen 字节超上限 ${ProtocolConsts.Tile.MAX_LABEL_BYTES}")
                }
                val label = r.string(labelLen)
                val liveKind = r.u8()
                val liveStyle = r.u8()
                if (!ProtocolConsts.Tile.LiveKind.isValid(liveKind)) {
                    throw ProtocolException("TILE_SYNC 磁贴 $tileId liveKind $liveKind 越界")
                }
                if (!ProtocolConsts.Tile.LiveStyle.isValid(liveStyle)) {
                    throw ProtocolException("TILE_SYNC 磁贴 $tileId liveStyle $liveStyle 越界")
                }
                val liveFlags = r.u8()
                val liveAux = r.u8()
                val tile = Tile(
                    id = tileId,
                    row = row,
                    col = col,
                    spanW = spanW,
                    spanH = spanH,
                    colorArgb = color,
                    iconId = iconId,
                    label = label,
                    liveKind = liveKind,
                    liveStyle = liveStyle,
                    liveFlags = liveFlags,
                    liveAux = liveAux,
                )
                // 扁平画布：同板矩形不得重叠（PC 拖放保证；接收端防御，防叠画布）
                for (other in tiles) {
                    if (overlaps(tile, other)) {
                        throw ProtocolException("TILE_SYNC 板 $bi 磁贴 ${tile.id} 与 ${other.id} 矩形重叠")
                    }
                }
                tiles.add(tile)
            }
            boards.add(TileBoard(id, name, columns, tiles))
        }
        if (!r.atEnd()) throw ProtocolException("TILE_SYNC 文档尾部多余 ${r.remaining()} 字节")
        return TileDocument(defaultBoardId = defaultBoardId, boards = boards, version = version)
    }

    fun encode(document: TileDocument): ByteArray {
        val out = java.io.ByteArrayOutputStream()
        out.write(document.version)
        out.write(hexBytes(document.defaultBoardId, "defaultBoardId"))
        if (document.boards.size > ProtocolConsts.Tile.MAX_BOARDS) {
            throw IllegalArgumentException("TILE_SYNC boardCount ${document.boards.size} 越界")
        }
        out.write(document.boards.size)
        val boardIds = HashSet<String>()
        for (board in document.boards) {
            if (!boardIds.add(board.id.lowercase())) throw IllegalArgumentException("TILE_SYNC 板 id 重复: ${board.id}")
            out.write(hexBytes(board.id, "boardId"))
            writeString(out, board.name, ProtocolConsts.Tile.MAX_NAME_BYTES, "board.name")
            if (board.columns !in ProtocolConsts.Tile.MIN_COLUMNS..ProtocolConsts.Tile.MAX_COLUMNS) {
                throw IllegalArgumentException("TILE_SYNC columns ${board.columns} 越界")
            }
            out.write(board.columns)
            if (board.tiles.size > ProtocolConsts.Tile.MAX_TILES_PER_BOARD) {
                throw IllegalArgumentException("TILE_SYNC tileCount ${board.tiles.size} 越界")
            }
            writeU16(out, board.tiles.size)
            val ids = HashSet<Int>()
            val placed = ArrayList<Tile>(board.tiles.size)
            for (tile in board.tiles) {
                if (tile.id !in 1..0xFFFF) throw IllegalArgumentException("TILE_SYNC tileId ${tile.id} 越界")
                if (!ids.add(tile.id)) throw IllegalArgumentException("TILE_SYNC 磁贴 id 重复: ${tile.id}")
                if (tile.row !in 0..ProtocolConsts.Tile.MAX_ROW) {
                    throw IllegalArgumentException("TILE_SYNC row ${tile.row} 越界")
                }
                if (tile.col !in 0 until board.columns) {
                    throw IllegalArgumentException("TILE_SYNC col ${tile.col} 越界")
                }
                if (tile.spanW !in 1..ProtocolConsts.Tile.MAX_SPAN_W ||
                    tile.spanH !in 1..ProtocolConsts.Tile.MAX_SPAN_H
                ) {
                    throw IllegalArgumentException("TILE_SYNC span ${tile.spanW}x${tile.spanH} 越界")
                }
                if (tile.col + tile.spanW > board.columns) {
                    throw IllegalArgumentException("TILE_SYNC col+spanW=${tile.col + tile.spanW} 超 columns=${board.columns}")
                }
                for (other in placed) {
                    if (overlaps(tile, other)) {
                        throw IllegalArgumentException("TILE_SYNC 磁贴 ${tile.id} 与 ${other.id} 矩形重叠")
                    }
                }
                placed.add(tile)
                if (!ProtocolConsts.Tile.LiveKind.isValid(tile.liveKind)) {
                    throw IllegalArgumentException("TILE_SYNC liveKind ${tile.liveKind} 越界")
                }
                if (!ProtocolConsts.Tile.LiveStyle.isValid(tile.liveStyle)) {
                    throw IllegalArgumentException("TILE_SYNC liveStyle ${tile.liveStyle} 越界")
                }
                writeU16(out, tile.id)
                out.write(tile.row)
                out.write(tile.col)
                out.write(tile.spanW)
                out.write(tile.spanH)
                writeU32(out, tile.colorArgb)
                out.write(hexBytes(tile.iconId, "iconId"))
                writeString(out, tile.label, ProtocolConsts.Tile.MAX_LABEL_BYTES, "tile.label")
                out.write(tile.liveKind)
                out.write(tile.liveStyle)
                out.write(tile.liveFlags)
                out.write(tile.liveAux)
            }
        }
        val bytes = out.toByteArray()
        if (bytes.size > ProtocolConsts.Tile.MAX_SYNC_BYTES) {
            throw IllegalArgumentException("TILE_SYNC 文档 ${bytes.size} 字节超上限 ${ProtocolConsts.Tile.MAX_SYNC_BYTES}")
        }
        return bytes
    }

    private fun overlaps(a: Tile, b: Tile): Boolean =
        a.col < b.col + b.spanW && b.col < a.col + a.spanW &&
            a.row < b.row + b.spanH && b.row < a.row + a.spanH

    private fun writeU16(out: java.io.ByteArrayOutputStream, value: Int) {
        out.write(value and 0xFF)
        out.write((value ushr 8) and 0xFF)
    }

    private fun writeU32(out: java.io.ByteArrayOutputStream, value: Int) {
        repeat(4) { shift -> out.write((value ushr (shift * 8)) and 0xFF) }
    }

    private fun writeString(out: java.io.ByteArrayOutputStream, value: String, max: Int, what: String) {
        val bytes = value.toByteArray(Charsets.UTF_8)
        if (bytes.size > max) throw IllegalArgumentException("TILE_SYNC $what ${bytes.size} 字节超上限 $max")
        out.write(bytes.size)
        out.write(bytes)
    }

    private fun hexBytes(hex: String?, what: String): ByteArray {
        if (hex.isNullOrEmpty()) return ByteArray(ProtocolConsts.Tile.ICON_ID_BYTES)
        if (hex.length != ProtocolConsts.Tile.ICON_ID_BYTES * 2) {
            throw IllegalArgumentException("TILE_SYNC $what 必须是 32 位 hex，实际 ${hex.length} 位")
        }
        return ByteArray(ProtocolConsts.Tile.ICON_ID_BYTES) { i ->
            val hi = hexChar(hex[i * 2], what)
            val lo = hexChar(hex[i * 2 + 1], what)
            ((hi shl 4) or lo).toByte()
        }
    }

    private fun hexChar(c: Char, what: String): Int = when (c) {
        in '0'..'9' -> c - '0'
        in 'a'..'f' -> c - 'a' + 10
        in 'A'..'F' -> c - 'A' + 10
        else -> throw IllegalArgumentException("TILE_SYNC $what 含非法 hex 字符 '$c'")
    }

    private fun bytesToHex(bytes: ByteArray): String {
        val sb = StringBuilder(bytes.size * 2)
        for (b in bytes) {
            sb.append(HEX[(b.toInt() shr 4) and 0x0F])
            sb.append(HEX[b.toInt() and 0x0F])
        }
        return sb.toString()
    }

    private fun hexOrNull(bytes: ByteArray): String? = if (bytes.all { it == 0.toByte() }) null else bytesToHex(bytes)

    private val HEX = "0123456789abcdef".toCharArray()

    private class Reader(private val bytes: ByteArray) {
        private var pos = 0

        fun remaining(): Int = bytes.size - pos
        fun atEnd(): Boolean = pos == bytes.size

        fun u8(): Int {
            if (pos >= bytes.size) throw ProtocolException("TILE_SYNC 文档截断（u8）")
            return bytes[pos++].toInt() and 0xFF
        }

        fun u16(): Int {
            if (remaining() < 2) throw ProtocolException("TILE_SYNC 文档截断（u16）")
            val v = (bytes[pos].toInt() and 0xFF) or ((bytes[pos + 1].toInt() and 0xFF) shl 8)
            pos += 2
            return v
        }

        fun u32(): Int {
            if (remaining() < 4) throw ProtocolException("TILE_SYNC 文档截断（u32）")
            var v = 0
            repeat(4) { i -> v = v or ((bytes[pos + i].toInt() and 0xFF) shl (i * 8)) }
            pos += 4
            return v
        }

        fun bytes(count: Int): ByteArray {
            if (count < 0 || remaining() < count) throw ProtocolException("TILE_SYNC 文档截断（$count 字节）")
            val out = bytes.copyOfRange(pos, pos + count)
            pos += count
            return out
        }

        fun string(count: Int): String = String(bytes(count), Charsets.UTF_8)
    }
}