package com.fennectools.core.protocol

import java.nio.ByteBuffer
import java.nio.ByteOrder

// Payload 分发：按消息类型编码/解码，具体消息族实现见 Codec*.kt。

internal fun encodePayload(m: FtMessage): ByteArray = when (m) {
    is FtMessage.Hello -> {
        val name = m.name.toByteArray(Charsets.UTF_8)
        check(name.size <= 255) { "name 超过 255 字节" }
        ByteBuffer.allocate(7 + name.size).order(ByteOrder.LITTLE_ENDIAN)
            .putShort(m.version.toShort())
            .putInt(m.caps)
            .put(name.size.toByte())
            .put(name)
            .array()
    }
    is FtMessage.Ready -> ByteArray(0)
    is FtMessage.MouseMove -> short2(m.dx, m.dy)
    is FtMessage.MouseButton -> byteArrayOf(m.button.toByte(), m.action.toByte())
    is FtMessage.MouseScroll -> byteArrayOf(m.dx, m.dy)
    is FtMessage.Key -> byteArrayOf(m.code.toByte(), m.action.toByte(), m.mods.toByte())
    is FtMessage.Text -> fragment(m.fin, m.data)
    is FtMessage.Hotkey -> short2(m.presetId.toShort())
    is FtMessage.HotkeyKeys -> {
        check(m.steps.size in 1..ProtocolConsts.HotkeyKeys.MAX_STEPS) {
            "HOTKEY_KEYS 步数 ${m.steps.size} 越界（1..${ProtocolConsts.HotkeyKeys.MAX_STEPS}）"
        }
        val p = ByteArray(1 + m.steps.size * 2)
        p[0] = m.steps.size.toByte()
        m.steps.forEachIndexed { i, step ->
            p[1 + i * 2] = step.mods.toByte()
            p[2 + i * 2] = step.vk.toByte()
        }
        p
    }
    is FtMessage.GamepadTap -> {
        check(ProtocolConsts.GamepadButton.isValid(m.buttonId)) {
            "GAMEPAD_TAP button ${m.buttonId} 越界（1..${ProtocolConsts.GamepadButton.MAX}）"
        }
        byteArrayOf(m.buttonId.toByte())
    }
    is FtMessage.GamepadBtn -> {
        check(ProtocolConsts.GamepadButton.isValid(m.buttonId)) {
            "GAMEPAD_BTN button ${m.buttonId} 越界（1..${ProtocolConsts.GamepadButton.MAX}）"
        }
        byteArrayOf(m.buttonId.toByte(), if (m.down) 0x01 else 0x00)
    }
    is FtMessage.GamepadAxis -> short2(m.x.toShort(), m.y.toShort())
    is FtMessage.TaskbarSync -> encodeTaskbarSync(m)
    is FtMessage.TaskbarAction -> {
        check(ProtocolConsts.Taskbar.Action.isValid(m.action)) {
            "TASKBAR_ACTION action ${m.action} 越界（1..3）"
        }
        long8(m.id) + byteArrayOf(m.action.toByte())
    }
    is FtMessage.TaskbarIconRequest -> hexTo16(m.iconId, "TASKBAR_ICON_REQ iconId")
    is FtMessage.TaskbarIcon -> {
        val data = m.data
        check(data.size <= ProtocolConsts.Taskbar.MAX_CHUNK_DATA_BYTES) {
            "TASKBAR_ICON 数据块 ${data.size} 字节超上限 ${ProtocolConsts.Taskbar.MAX_CHUNK_DATA_BYTES}"
        }
        hexTo16(m.iconId, "TASKBAR_ICON iconId") +
            byteArrayOf(if (m.fin) 0x01 else 0x00) +
            data
    }
    is FtMessage.TileSync -> {
        check(m.total in 1..ProtocolConsts.Tile.MAX_SYNC_BYTES) {
            "TILE_SYNC total ${m.total} 越界（1..${ProtocolConsts.Tile.MAX_SYNC_BYTES}）"
        }
        check(m.offset in 0 until m.total) { "TILE_SYNC offset ${m.offset} 越界（0..${m.total - 1}）" }
        check(m.data.size <= ProtocolConsts.Tile.SYNC_CHUNK_DATA_BYTES) {
            "TILE_SYNC 数据块 ${m.data.size} 字节超上限 ${ProtocolConsts.Tile.SYNC_CHUNK_DATA_BYTES}"
        }
        check(m.offset + m.data.size <= m.total) {
            "TILE_SYNC offset+size=${m.offset + m.data.size} 超 total=${m.total}"
        }
        if (m.fin) {
            check(m.offset + m.data.size == m.total) {
                "TILE_SYNC FIN 片未到达 total（${m.offset + m.data.size}/${m.total}）"
            }
        } else {
            check(m.offset + m.data.size < m.total) {
                "TILE_SYNC 非 FIN 片已到达 total（${m.offset + m.data.size}/${m.total}）"
            }
        }
        u32(m.revision) + u32(m.total) + u16(m.offset) +
            byteArrayOf((if (m.fin) ProtocolConsts.Tile.SYNC_FLAG_FIN else 0).toByte()) + m.data
    }
    is FtMessage.TileAction -> {
        check(m.tileId in 1..0xFFFF) { "TILE_ACTION tileId ${m.tileId} 越界（1..65535）" }
        hexTo16(m.boardId, "TILE_ACTION boardId") + u16(m.tileId)
    }
    is FtMessage.TileResult -> {
        check(m.tileId in 1..0xFFFF) { "TILE_RESULT tileId ${m.tileId} 越界（1..65535）" }
        check(ProtocolConsts.Tile.Result.isValid(m.result)) {
            "TILE_RESULT result ${m.result} 越界（0..4）"
        }
        hexTo16(m.boardId, "TILE_RESULT boardId") + u16(m.tileId) + byteArrayOf(m.result.toByte())
    }
    is FtMessage.TileIconRequest -> hexTo16(m.iconId, "TILE_ICON_REQ iconId")
    is FtMessage.TileIcon -> {
        check(m.total in 0..ProtocolConsts.Tile.MAX_ICON_BYTES) {
            "TILE_ICON total ${m.total} 越界（0..${ProtocolConsts.Tile.MAX_ICON_BYTES}）"
        }
        check(m.data.size <= ProtocolConsts.Tile.ICON_CHUNK_DATA_BYTES) {
            "TILE_ICON 数据块 ${m.data.size} 字节超上限 ${ProtocolConsts.Tile.ICON_CHUNK_DATA_BYTES}"
        }
        if (m.error) {
            check(m.fin) { "TILE_ICON ERROR 必须 FIN" }
            check(m.total == 0 && m.data.isEmpty()) { "TILE_ICON ERROR 必须 total=0 且无数据" }
        } else {
            check(m.total > 0) { "TILE_ICON total 必须 >0" }
            check(m.data.isNotEmpty()) { "TILE_ICON data 不能为空" }
        }
        var flags = if (m.fin) ProtocolConsts.Tile.ICON_FLAG_FIN else 0
        if (m.error) flags = flags or ProtocolConsts.Tile.ICON_FLAG_ERROR
        hexTo16(m.iconId, "TILE_ICON iconId") + u32(m.total) +
            byteArrayOf(flags.toByte()) + m.data
    }
    is FtMessage.ClipboardSet -> fragment(m.fin, m.data)
    is FtMessage.MsgText -> encodeMsgText(m)
    is FtMessage.MsgDelivered -> encodeMsgDelivered(m)
    is FtMessage.MsgFileOffer -> encodeMsgFileOffer(m)
    is FtMessage.MsgFileAccept -> encodeMsgFileAccept(m)
    is FtMessage.MsgFileData -> encodeMsgFileData(m)
    is FtMessage.MsgFileCancel -> encodeMsgFileCancel(m)
    is FtMessage.MsgFileResult -> encodeMsgFileResult(m)
    is FtMessage.MsgTyping ->
        byteArrayOf(if (m.typing) 0x01 else 0x00)
    is FtMessage.SyncChanged -> encodeSyncChanged(m)
    is FtMessage.SyncBegin -> encodeSyncBegin(m)
    is FtMessage.SyncBeginAck -> encodeSyncBeginAck(m)
    is FtMessage.SyncManifest -> encodeSyncManifest(m)
    is FtMessage.SyncHashRequest -> encodeSyncPaths(m.sessionId, m.reqId, m.paths, "SYNC_HASH_REQ")
    is FtMessage.SyncHash -> encodeSyncHash(m)
    is FtMessage.SyncMkdir -> encodeSyncPaths(m.sessionId, m.reqId, m.paths, "SYNC_MKDIR")
    is FtMessage.SyncDelete -> encodeSyncPaths(m.sessionId, m.reqId, m.paths, "SYNC_DELETE")
    is FtMessage.SyncOpResult -> encodeSyncOpResult(m)
    is FtMessage.SyncPullRequest -> encodeSyncPullRequest(m)
    is FtMessage.SyncPullBegin -> encodeSyncPullBegin(m)
    is FtMessage.SyncPushBegin -> encodeSyncPushBegin(m)
    is FtMessage.SyncFileAccept -> {
        check(ProtocolConsts.Sync.FileAccept.isValid(m.result)) {
            "SYNC_FILE_ACCEPT result ${m.result} 越界（0..4）"
        }
        u32(m.sessionId) + u32(m.xferId) + byteArrayOf(m.result.toByte())
    }
    is FtMessage.SyncFileData -> encodeSyncFileData(m)
    is FtMessage.SyncFileResult -> encodeSyncFileResult(m)
    is FtMessage.SyncEnd -> encodeSyncEnd(m)
    is FtMessage.SyncCancel -> u32(m.sessionId)
    is FtMessage.AudioReq -> byteArrayOf(if (m.on) 0x01 else 0x00)
    is FtMessage.AudioCfg -> encodeAudioCfg(m)
    is FtMessage.AudioData -> encodeAudioData(m)
    is FtMessage.AudioStat -> ByteBuffer.allocate(6).order(ByteOrder.LITTLE_ENDIAN)
        .putShort(m.bufferedMs.toShort())
        .putShort(m.underrunCount.toShort())
        .putShort(m.droppedFrames.toShort())
        .array()
    is FtMessage.AudioStop -> byteArrayOf(m.reason.toByte())
    is FtMessage.MicReq -> byteArrayOf(if (m.on) 0x01 else 0x00)
    is FtMessage.MicCfg -> encodeMicCfg(m)
    is FtMessage.MicData -> encodeMicData(m)
    is FtMessage.MicStat -> ByteBuffer.allocate(6).order(ByteOrder.LITTLE_ENDIAN)
        .putShort(m.bufferedMs.toShort())
        .putShort(m.underrunCount.toShort())
        .putShort(m.droppedFrames.toShort())
        .array()
    is FtMessage.MicStop -> byteArrayOf(m.reason.toByte())
    is FtMessage.FolderSync -> encodeFolderSync(m)
    is FtMessage.FolderListRequest -> encodeFolderListRequest(m)
    is FtMessage.FolderList -> encodeFolderList(m)
    is FtMessage.FolderAction -> encodeFolderAction(m)
    is FtMessage.FolderResult -> encodeFolderResult(m)
    is FtMessage.FolderThumbRequest -> hexTo16(m.thumbId, "FOLDER_THUMB_REQ thumbId")
    is FtMessage.FolderThumb -> encodeFolderThumb(m)
    is FtMessage.FolderPreviewRequest -> encodeFolderPreviewRequest(m)
    is FtMessage.FolderPreview -> encodeFolderPreview(m)
    is FtMessage.LanInfo -> encodeLanInfo(m)
    is FtMessage.LanInfoRequest -> ByteArray(0)
    is FtMessage.ClipboardImage -> encodeClipboardImage(m)
    is FtMessage.ClipboardImageAck -> {
        check(m.result in 0..4) { "CLIPBOARD_IMAGE_ACK result ${m.result} 越界（0..4）" }
        ByteBuffer.allocate(5).order(ByteOrder.LITTLE_ENDIAN)
            .putInt(m.id)
            .put(m.result.toByte())
            .array()
    }
    is FtMessage.ClipboardPaste -> encodeClipboardPaste(m)
    is FtMessage.ClipboardPasteAck -> {
        check(ProtocolConsts.ClipboardPaste.Result.isValid(m.result)) {
            "CLIPBOARD_PASTE_ACK result ${m.result} 越界（0..4）"
        }
        ByteBuffer.allocate(5).order(ByteOrder.LITTLE_ENDIAN)
            .putInt(m.id)
            .put(m.result.toByte())
            .array()
    }
    is FtMessage.Ping -> long8(m.timestamp)
    is FtMessage.Pong -> long8(m.timestamp)
    is FtMessage.Bye -> byteArrayOf(m.reason.toByte())
    is FtMessage.ClipboardTableSnapshot -> encodeClipboardTableSnapshot(m)
    is FtMessage.ClipboardTableDelta -> encodeClipboardTableDelta(m)
    is FtMessage.ClipboardTableItemRequest -> encodeClipboardTableItemRequest(m)
    is FtMessage.ClipboardTableItem -> encodeClipboardTableItem(m)
    is FtMessage.ClipboardTableItemAck -> {
        check(ProtocolConsts.ClipboardTable.isValidTable(m.table)) {
            "CLIPBOARD_TABLE_ITEM_ACK table ${m.table} 越界（0..1）"
        }
        check(m.reqId > 0) { "CLIPBOARD_TABLE_ITEM_ACK reqId 必须 >0" }
        check(m.id > 0) { "CLIPBOARD_TABLE_ITEM_ACK id 必须 >0" }
        check(ProtocolConsts.ClipboardTable.Result.isValid(m.result)) {
            "CLIPBOARD_TABLE_ITEM_ACK result ${m.result} 越界（0..9）"
        }
        u32(m.reqId) + byteArrayOf(m.table.toByte()) + u64(m.id) + byteArrayOf(m.result.toByte())
    }
    is FtMessage.ClipboardTableOp -> {
        check(m.reqId > 0) { "CLIPBOARD_TABLE_OP reqId 必须 >0" }
        check(ProtocolConsts.ClipboardTable.isValidTable(m.table)) {
            "CLIPBOARD_TABLE_OP table ${m.table} 越界（0..1）"
        }
        check(ProtocolConsts.ClipboardTable.OpAction.isValid(m.action)) {
            "CLIPBOARD_TABLE_OP action ${m.action} 越界（1..5）"
        }
        val needsId = m.action == ProtocolConsts.ClipboardTable.OpAction.PIN ||
            m.action == ProtocolConsts.ClipboardTable.OpAction.UNPIN ||
            m.action == ProtocolConsts.ClipboardTable.OpAction.REMOVE
        check(if (needsId) m.id > 0 else m.id == 0L) {
            "CLIPBOARD_TABLE_OP action ${m.action} id=${m.id} 非法"
        }
        u32(m.reqId) + byteArrayOf(m.table.toByte(), m.action.toByte()) + u64(m.id)
    }
    is FtMessage.ClipboardTableResult -> {
        check(m.reqId > 0) { "CLIPBOARD_TABLE_RESULT reqId 必须 >0" }
        check(ProtocolConsts.ClipboardTable.isValidTable(m.table)) {
            "CLIPBOARD_TABLE_RESULT table ${m.table} 越界（0..1）"
        }
        check(ProtocolConsts.ClipboardTable.OpAction.isValid(m.action)) {
            "CLIPBOARD_TABLE_RESULT action ${m.action} 越界（1..5）"
        }
        check(ProtocolConsts.ClipboardTable.Result.isValid(m.result)) {
            "CLIPBOARD_TABLE_RESULT result ${m.result} 越界（0..9）"
        }
        u32(m.reqId) + byteArrayOf(m.table.toByte(), m.action.toByte(), m.result.toByte()) +
            u64(m.revision)
    }
    is FtMessage.ClipboardPasteByEntry -> {
        check(m.reqId > 0) { "CLIPBOARD_PASTE_BY_ENTRY reqId 必须 >0" }
        check(ProtocolConsts.ClipboardTable.isValidTable(m.table)) {
            "CLIPBOARD_PASTE_BY_ENTRY table ${m.table} 越界（0..1）"
        }
        check(m.id > 0) { "CLIPBOARD_PASTE_BY_ENTRY id 必须 >0" }
        check(m.flags and ProtocolConsts.ClipboardTable.PASTE_FLAG_COPY_ONLY.inv() == 0) {
            "CLIPBOARD_PASTE_BY_ENTRY flags 保留位被置位"
        }
        u32(m.reqId) + byteArrayOf(m.table.toByte()) + u64(m.id) + byteArrayOf(m.flags.toByte())
    }
    is FtMessage.ClipboardPasteResult -> {
        check(m.reqId > 0) { "CLIPBOARD_PASTE_RESULT reqId 必须 >0" }
        check(ProtocolConsts.ClipboardTable.isValidTable(m.table)) {
            "CLIPBOARD_PASTE_RESULT table ${m.table} 越界（0..1）"
        }
        check(ProtocolConsts.ClipboardTable.Result.isValid(m.result)) {
            "CLIPBOARD_PASTE_RESULT result ${m.result} 越界（0..9）"
        }
        u32(m.reqId) + byteArrayOf(m.table.toByte()) + u64(m.id) + byteArrayOf(m.result.toByte())
    }
    is FtMessage.ClipboardApplyEntry -> {
        check(m.reqId > 0) { "CLIPBOARD_APPLY_ENTRY reqId 必须 >0" }
        check(ProtocolConsts.ClipboardTable.isValidTable(m.table)) {
            "CLIPBOARD_APPLY_ENTRY table ${m.table} 越界（0..1）"
        }
        check(m.id > 0) { "CLIPBOARD_APPLY_ENTRY id 必须 >0" }
        check(m.flags == 0) { "CLIPBOARD_APPLY_ENTRY flags 保留位被置位" }
        u32(m.reqId) + byteArrayOf(m.table.toByte()) + u64(m.id) + byteArrayOf(m.flags.toByte())
    }
    is FtMessage.ClipboardApplyResult -> {
        check(m.reqId > 0) { "CLIPBOARD_APPLY_RESULT reqId 必须 >0" }
        check(ProtocolConsts.ClipboardTable.isValidTable(m.table)) {
            "CLIPBOARD_APPLY_RESULT table ${m.table} 越界（0..1）"
        }
        check(ProtocolConsts.ClipboardTable.Result.isValid(m.result)) {
            "CLIPBOARD_APPLY_RESULT result ${m.result} 越界（0..9）"
        }
        u32(m.reqId) + byteArrayOf(m.table.toByte()) + u64(m.id) + byteArrayOf(m.result.toByte())
    }
    is FtMessage.ClipboardApplyContent -> encodeClipboardApplyContent(m)
    is FtMessage.ClipboardContentResult -> {
        check(m.reqId > 0) { "CLIPBOARD_CONTENT_RESULT reqId 必须 >0" }
        check(ProtocolConsts.ClipboardTable.Result.isValid(m.result)) {
            "CLIPBOARD_CONTENT_RESULT result ${m.result} 越界（0..9）"
        }
        u32(m.reqId) + byteArrayOf(m.result.toByte())
    }
    is FtMessage.ClipboardTableImport -> encodeClipboardTableImport(m)
    is FtMessage.ClipboardTableImportResult -> {
        check(m.reqId > 0) { "CLIPBOARD_TABLE_IMPORT_RESULT reqId 必须 >0" }
        check(ProtocolConsts.ClipboardTable.Result.isValid(m.result)) {
            "CLIPBOARD_TABLE_IMPORT_RESULT result ${m.result} 越界（0..9）"
        }
        u32(m.reqId) + byteArrayOf(m.result.toByte()) + u64(m.id)
    }
    is FtMessage.Unknown -> m.payload.copyOf()
}
internal fun decodePayload(type: Int, p: ByteArray): FtMessage = when (type) {
    ProtocolConsts.MsgType.HELLO -> {
        requireMin(p, 7)
        val nameLen = p[6].toInt() and 0xFF
        requireLen(p, 7 + nameLen)
        FtMessage.Hello(
            version = (p[0].toInt() and 0xFF) or ((p[1].toInt() and 0xFF) shl 8),
            caps = ByteBuffer.wrap(p, 2, 4).order(ByteOrder.LITTLE_ENDIAN).int,
            name = String(p, 7, nameLen, Charsets.UTF_8),
        )
    }
    ProtocolConsts.MsgType.READY -> requireLen(p, 0, FtMessage.Ready)
    ProtocolConsts.MsgType.MOUSE_MOVE -> {
        requireLen(p, 4)
        val bb = ByteBuffer.wrap(p).order(ByteOrder.LITTLE_ENDIAN)
        FtMessage.MouseMove(bb.short, bb.short)
    }
    ProtocolConsts.MsgType.MOUSE_BUTTON -> {
        requireLen(p, 2)
        FtMessage.MouseButton(p[0].toInt() and 0xFF, p[1].toInt() and 0xFF)
    }
    ProtocolConsts.MsgType.MOUSE_SCROLL -> {
        requireLen(p, 2)
        FtMessage.MouseScroll(p[0], p[1])
    }
    ProtocolConsts.MsgType.KEY -> {
        requireLen(p, 3)
        FtMessage.Key(p[0].toInt() and 0xFF, p[1].toInt() and 0xFF, p[2].toInt() and 0xFF)
    }
    ProtocolConsts.MsgType.TEXT -> {
        requireMin(p, 1)
        FtMessage.Text(p[0].toInt() and 0x01 != 0, p.copyOfRange(1, p.size))
    }
    ProtocolConsts.MsgType.HOTKEY -> {
        requireLen(p, 2)
        FtMessage.Hotkey((p[0].toInt() and 0xFF) or ((p[1].toInt() and 0xFF) shl 8))
    }
    ProtocolConsts.MsgType.HOTKEY_KEYS -> {
        requireMin(p, 1)
        val count = p[0].toInt() and 0xFF
        if (count < 1 || count > ProtocolConsts.HotkeyKeys.MAX_STEPS) {
            throw ProtocolException("HOTKEY_KEYS 步数 $count 越界（1..${ProtocolConsts.HotkeyKeys.MAX_STEPS}）")
        }
        requireLen(p, 1 + count * 2)
        FtMessage.HotkeyKeys(
            List(count) { i ->
                HotkeyStep(p[1 + i * 2].toInt() and 0xFF, p[2 + i * 2].toInt() and 0xFF)
            }
        )
    }
    ProtocolConsts.MsgType.GAMEPAD_TAP -> {
        requireLen(p, 1)
        val button = p[0].toInt() and 0xFF
        if (!ProtocolConsts.GamepadButton.isValid(button)) {
            throw ProtocolException("GAMEPAD_TAP button $button 越界（1..${ProtocolConsts.GamepadButton.MAX}）")
        }
        FtMessage.GamepadTap(button)
    }
    ProtocolConsts.MsgType.GAMEPAD_BTN -> {
        requireLen(p, 2)
        val button = p[0].toInt() and 0xFF
        if (!ProtocolConsts.GamepadButton.isValid(button)) {
            throw ProtocolException("GAMEPAD_BTN button $button 越界（1..${ProtocolConsts.GamepadButton.MAX}）")
        }
        when (p[1].toInt() and 0xFF) {
            0 -> FtMessage.GamepadBtn(button, down = false)
            1 -> FtMessage.GamepadBtn(button, down = true)
            else -> throw ProtocolException("GAMEPAD_BTN down 值非法（仅 0/1）")
        }
    }
    ProtocolConsts.MsgType.GAMEPAD_AXIS -> {
        requireLen(p, 4)
        val bb = ByteBuffer.wrap(p).order(ByteOrder.LITTLE_ENDIAN)
        FtMessage.GamepadAxis(bb.short.toInt(), bb.short.toInt())
    }
    ProtocolConsts.MsgType.CLIPBOARD_SET -> {
        requireMin(p, 1)
        FtMessage.ClipboardSet(p[0].toInt() and 0x01 != 0, p.copyOfRange(1, p.size))
    }
    ProtocolConsts.MsgType.TASKBAR_SYNC -> decodeTaskbarSync(p)
    ProtocolConsts.MsgType.TASKBAR_ACTION -> {
        requireLen(p, 9)
        val action = p[8].toInt() and 0xFF
        if (!ProtocolConsts.Taskbar.Action.isValid(action)) {
            throw ProtocolException("TASKBAR_ACTION action $action 越界（1..3）")
        }
        FtMessage.TaskbarAction(
            id = ByteBuffer.wrap(p, 0, 8).order(ByteOrder.LITTLE_ENDIAN).long,
            action = action,
        )
    }
    ProtocolConsts.MsgType.TASKBAR_ICON_REQ -> {
        requireLen(p, ProtocolConsts.Taskbar.ICON_ID_BYTES)
        FtMessage.TaskbarIconRequest(bytesToHex(p))
    }
    ProtocolConsts.MsgType.TASKBAR_ICON -> {
        requireMin(p, ProtocolConsts.Taskbar.ICON_ID_BYTES + 1)
        FtMessage.TaskbarIcon(
            iconId = bytesToHex(p.copyOfRange(0, ProtocolConsts.Taskbar.ICON_ID_BYTES)),
            fin = p[ProtocolConsts.Taskbar.ICON_ID_BYTES].toInt() and 0x01 != 0,
            data = p.copyOfRange(ProtocolConsts.Taskbar.ICON_ID_BYTES + 1, p.size),
        )
    }
    ProtocolConsts.MsgType.TILE_SYNC -> {
        requireMin(p, 11)
        val revision = readU32(p, 0)
        val total = readU32(p, 4)
        val offset = readU16(p, 8)
        val flags = p[10].toInt() and 0xFF
        if (flags and ProtocolConsts.Tile.SYNC_FLAG_FIN.inv() != 0) {
            throw ProtocolException("TILE_SYNC flags 保留位非 0: 0x${flags.toString(16)}")
        }
        if (total !in 1..ProtocolConsts.Tile.MAX_SYNC_BYTES) {
            throw ProtocolException("TILE_SYNC total $total 越界（1..${ProtocolConsts.Tile.MAX_SYNC_BYTES}）")
        }
        if (offset >= total) throw ProtocolException("TILE_SYNC offset $offset 越界（0..${total - 1}）")
        val data = p.copyOfRange(11, p.size)
        if (data.size > ProtocolConsts.Tile.SYNC_CHUNK_DATA_BYTES) {
            throw ProtocolException("TILE_SYNC 数据块 ${data.size} 超上限 ${ProtocolConsts.Tile.SYNC_CHUNK_DATA_BYTES}")
        }
        if (offset + data.size > total) {
            throw ProtocolException("TILE_SYNC offset+size=${offset + data.size} 超 total=$total")
        }
        val fin = flags and ProtocolConsts.Tile.SYNC_FLAG_FIN != 0
        if (fin && offset + data.size != total) {
            throw ProtocolException("TILE_SYNC FIN 片未到达 total（${offset + data.size}/$total）")
        }
        if (!fin && offset + data.size >= total) {
            throw ProtocolException("TILE_SYNC 非 FIN 片已到达 total（${offset + data.size}/$total）")
        }
        FtMessage.TileSync(revision, total, offset, fin, data)
    }
    ProtocolConsts.MsgType.TILE_ACTION -> {
        requireLen(p, 18)
        val boardId = bytesToHex(p.copyOfRange(0, 16))
        val tileId = readU16(p, 16)
        if (tileId == 0) throw ProtocolException("TILE_ACTION tileId=0")
        FtMessage.TileAction(boardId, tileId)
    }
    ProtocolConsts.MsgType.TILE_RESULT -> {
        requireLen(p, 19)
        val result = p[18].toInt() and 0xFF
        if (!ProtocolConsts.Tile.Result.isValid(result)) {
            throw ProtocolException("TILE_RESULT result $result 越界（0..4）")
        }
        val tileId = readU16(p, 16)
        if (tileId == 0) throw ProtocolException("TILE_RESULT tileId=0")
        FtMessage.TileResult(bytesToHex(p.copyOfRange(0, 16)), tileId, result)
    }
    ProtocolConsts.MsgType.TILE_ICON_REQ -> {
        requireLen(p, ProtocolConsts.Tile.ICON_ID_BYTES)
        FtMessage.TileIconRequest(bytesToHex(p))
    }
    ProtocolConsts.MsgType.TILE_ICON -> {
        requireMin(p, ProtocolConsts.Tile.ICON_ID_BYTES + 5)
        val iconId = bytesToHex(p.copyOfRange(0, ProtocolConsts.Tile.ICON_ID_BYTES))
        val total = readU32(p, ProtocolConsts.Tile.ICON_ID_BYTES)
        val flags = p[ProtocolConsts.Tile.ICON_ID_BYTES + 4].toInt() and 0xFF
        if (flags and (ProtocolConsts.Tile.ICON_FLAG_FIN or ProtocolConsts.Tile.ICON_FLAG_ERROR).inv() != 0) {
            throw ProtocolException("TILE_ICON flags 保留位非 0: 0x${flags.toString(16)}")
        }
        if (total !in 0..ProtocolConsts.Tile.MAX_ICON_BYTES) {
            throw ProtocolException("TILE_ICON total $total 越界（0..${ProtocolConsts.Tile.MAX_ICON_BYTES}）")
        }
        val data = p.copyOfRange(ProtocolConsts.Tile.ICON_ID_BYTES + 5, p.size)
        if (data.size > ProtocolConsts.Tile.ICON_CHUNK_DATA_BYTES) {
            throw ProtocolException("TILE_ICON 数据块 ${data.size} 超上限 ${ProtocolConsts.Tile.ICON_CHUNK_DATA_BYTES}")
        }
        val fin = flags and ProtocolConsts.Tile.ICON_FLAG_FIN != 0
        val error = flags and ProtocolConsts.Tile.ICON_FLAG_ERROR != 0
        if (error) {
            if (!fin) throw ProtocolException("TILE_ICON ERROR 必须 FIN")
            if (total != 0 || data.isNotEmpty()) {
                throw ProtocolException("TILE_ICON ERROR 必须 total=0 且无数据")
            }
        } else {
            if (total <= 0) throw ProtocolException("TILE_ICON total 必须 >0")
            if (data.isEmpty()) throw ProtocolException("TILE_ICON data 不能为空")
        }
        FtMessage.TileIcon(iconId, total, fin, error, data)
    }
    ProtocolConsts.MsgType.MSG_TEXT -> decodeMsgText(p)
    ProtocolConsts.MsgType.MSG_DELIVERED -> decodeMsgDelivered(p)
    ProtocolConsts.MsgType.MSG_FILE_OFFER -> decodeMsgFileOffer(p)
    ProtocolConsts.MsgType.MSG_FILE_ACCEPT -> {
        requireLen(p, 5)
        val result = p[4].toInt() and 0xFF
        if (result > ProtocolConsts.Attachment.AcceptResult.BUSY) {
            throw ProtocolException("MSG_FILE_ACCEPT result $result 越界（0..2）")
        }
        FtMessage.MsgFileAccept(
            tid = ByteBuffer.wrap(p, 0, 4).order(ByteOrder.LITTLE_ENDIAN).int,
            result = result,
        )
    }
    ProtocolConsts.MsgType.MSG_FILE_DATA -> {
        requireMin(p, 5)
        val tid = ByteBuffer.wrap(p, 0, 4).order(ByteOrder.LITTLE_ENDIAN).int
        val data = p.copyOfRange(4, p.size)
        if (data.size > ProtocolConsts.Attachment.MAX_CHUNK_DATA_BYTES) {
            throw ProtocolException("MSG_FILE_DATA 数据块 ${data.size} 超上限")
        }
        FtMessage.MsgFileData(tid, data)
    }
    ProtocolConsts.MsgType.MSG_FILE_CANCEL -> {
        requireLen(p, 5)
        val reason = p[4].toInt() and 0xFF
        if (reason > ProtocolConsts.Attachment.CancelReason.TIMEOUT) {
            throw ProtocolException("MSG_FILE_CANCEL reason $reason 越界（0..3）")
        }
        FtMessage.MsgFileCancel(
            tid = ByteBuffer.wrap(p, 0, 4).order(ByteOrder.LITTLE_ENDIAN).int,
            reason = reason,
        )
    }
    ProtocolConsts.MsgType.MSG_FILE_RESULT -> {
        requireLen(p, 5)
        val result = p[4].toInt() and 0xFF
        if (result > ProtocolConsts.Attachment.ResultCode.SIZE_MISMATCH) {
            throw ProtocolException("MSG_FILE_RESULT result $result 越界（0..4）")
        }
        FtMessage.MsgFileResult(
            tid = ByteBuffer.wrap(p, 0, 4).order(ByteOrder.LITTLE_ENDIAN).int,
            result = result,
        )
    }
    ProtocolConsts.MsgType.MSG_TYPING -> {
        requireLen(p, 1)
        when (p[0].toInt() and 0xFF) {
            0 -> FtMessage.MsgTyping(false)
            1 -> FtMessage.MsgTyping(true)
            else -> throw ProtocolException("MSG_TYPING 值非法（仅 0/1）")
        }
    }
    ProtocolConsts.MsgType.SYNC_CHANGED -> decodeSyncChanged(p)
    ProtocolConsts.MsgType.SYNC_BEGIN -> decodeSyncBegin(p)
    ProtocolConsts.MsgType.SYNC_BEGIN_ACK -> decodeSyncBeginAck(p)
    ProtocolConsts.MsgType.SYNC_MANIFEST -> decodeSyncManifest(p)
    ProtocolConsts.MsgType.SYNC_HASH_REQ -> decodeSyncPaths(p, "SYNC_HASH_REQ")
    ProtocolConsts.MsgType.SYNC_HASH -> decodeSyncHash(p)
    ProtocolConsts.MsgType.SYNC_MKDIR -> decodeSyncPaths(p, "SYNC_MKDIR")
    ProtocolConsts.MsgType.SYNC_DELETE -> decodeSyncPaths(p, "SYNC_DELETE")
    ProtocolConsts.MsgType.SYNC_OP_RESULT -> decodeSyncOpResult(p)
    ProtocolConsts.MsgType.SYNC_PULL_REQ -> decodeSyncPullRequest(p)
    ProtocolConsts.MsgType.SYNC_PULL_BEGIN -> decodeSyncPullBegin(p)
    ProtocolConsts.MsgType.SYNC_PUSH_BEGIN -> decodeSyncPushBegin(p)
    ProtocolConsts.MsgType.SYNC_FILE_ACCEPT -> {
        requireLen(p, 9)
        val result = p[8].toInt() and 0xFF
        if (!ProtocolConsts.Sync.FileAccept.isValid(result)) {
            throw ProtocolException("SYNC_FILE_ACCEPT result $result 越界（0..4）")
        }
        FtMessage.SyncFileAccept(
            sessionId = readU32(p, 0),
            xferId = readU32(p, 4),
            result = result,
        )
    }
    ProtocolConsts.MsgType.SYNC_FILE_DATA -> decodeSyncFileData(p)
    ProtocolConsts.MsgType.SYNC_FILE_RESULT -> decodeSyncFileResult(p)
    ProtocolConsts.MsgType.SYNC_END -> decodeSyncEnd(p)
    ProtocolConsts.MsgType.SYNC_CANCEL -> {
        requireLen(p, 4)
        FtMessage.SyncCancel(readU32(p, 0))
    }
    ProtocolConsts.MsgType.AUDIO_REQ -> {
        requireLen(p, 1)
        when (p[0].toInt() and 0xFF) {
            0 -> FtMessage.AudioReq(on = false)
            1 -> FtMessage.AudioReq(on = true)
            else -> throw ProtocolException("AUDIO_REQ on 值非法（仅 0/1）")
        }
    }
    ProtocolConsts.MsgType.AUDIO_CFG -> decodeAudioCfg(p)
    ProtocolConsts.MsgType.AUDIO_DATA -> {
        requireMin(p, 2) // flags + 至少 1 字节音频数据
        val flags = p[0].toInt() and 0xFF
        if (flags != 0) throw ProtocolException("AUDIO_DATA flags 保留位非 0")
        FtMessage.AudioData(p.copyOfRange(1, p.size))
    }
    ProtocolConsts.MsgType.AUDIO_STAT -> {
        requireLen(p, 6)
        val bb = ByteBuffer.wrap(p).order(ByteOrder.LITTLE_ENDIAN)
        FtMessage.AudioStat(
            bufferedMs = bb.short.toInt() and 0xFFFF,
            underrunCount = bb.short.toInt() and 0xFFFF,
            droppedFrames = bb.short.toInt() and 0xFFFF,
        )
    }
    ProtocolConsts.MsgType.AUDIO_STOP -> {
        requireLen(p, 1)
        FtMessage.AudioStop(p[0].toInt() and 0xFF)
    }
    ProtocolConsts.MsgType.MIC_REQ -> {
        requireLen(p, 1)
        when (p[0].toInt() and 0xFF) {
            0 -> FtMessage.MicReq(on = false)
            1 -> FtMessage.MicReq(on = true)
            else -> throw ProtocolException("MIC_REQ on 值非法（仅 0/1）")
        }
    }
    ProtocolConsts.MsgType.MIC_CFG -> decodeMicCfg(p)
    ProtocolConsts.MsgType.MIC_DATA -> {
        requireMin(p, 2) // flags + 至少 1 字节音频数据
        val flags = p[0].toInt() and 0xFF
        if (flags != 0) throw ProtocolException("MIC_DATA flags 保留位非 0")
        FtMessage.MicData(p.copyOfRange(1, p.size))
    }
    ProtocolConsts.MsgType.MIC_STAT -> {
        requireLen(p, 6)
        val bb = ByteBuffer.wrap(p).order(ByteOrder.LITTLE_ENDIAN)
        FtMessage.MicStat(
            bufferedMs = bb.short.toInt() and 0xFFFF,
            underrunCount = bb.short.toInt() and 0xFFFF,
            droppedFrames = bb.short.toInt() and 0xFFFF,
        )
    }
    ProtocolConsts.MsgType.MIC_STOP -> {
        requireLen(p, 1)
        FtMessage.MicStop(p[0].toInt() and 0xFF)
    }
    ProtocolConsts.MsgType.FOLDER_SYNC -> decodeFolderSync(p)
    ProtocolConsts.MsgType.FOLDER_LIST_REQ -> decodeFolderListRequest(p)
    ProtocolConsts.MsgType.FOLDER_LIST -> decodeFolderList(p)
    ProtocolConsts.MsgType.FOLDER_ACTION -> decodeFolderAction(p)
    ProtocolConsts.MsgType.FOLDER_RESULT -> decodeFolderResult(p)
    ProtocolConsts.MsgType.FOLDER_THUMB_REQ -> {
        requireLen(p, ProtocolConsts.Folder.THUMB_ID_BYTES)
        FtMessage.FolderThumbRequest(bytesToHex(p))
    }
    ProtocolConsts.MsgType.FOLDER_THUMB -> decodeFolderThumb(p)
    ProtocolConsts.MsgType.FOLDER_PREVIEW_REQ -> decodeFolderPreviewRequest(p)
    ProtocolConsts.MsgType.FOLDER_PREVIEW -> decodeFolderPreview(p)
    ProtocolConsts.MsgType.LAN_INFO -> decodeLanInfo(p)
    ProtocolConsts.MsgType.LAN_INFO_REQ -> requireLen(p, 0, FtMessage.LanInfoRequest)
    ProtocolConsts.MsgType.CLIPBOARD_IMAGE -> {
        requireMin(p, 9) // id + total + flags (+ 至多 data)
        val total = ByteBuffer.wrap(p, 4, 4).order(ByteOrder.LITTLE_ENDIAN).int
        if (total !in 1..ProtocolConsts.ClipboardImage.MAX_TOTAL_BYTES) {
            throw ProtocolException(
                "CLIPBOARD_IMAGE total $total 越界（1..${ProtocolConsts.ClipboardImage.MAX_TOTAL_BYTES}）"
            )
        }
        val data = p.copyOfRange(9, p.size)
        if (data.size > ProtocolConsts.ClipboardImage.MAX_CHUNK_DATA_BYTES) {
            throw ProtocolException(
                "CLIPBOARD_IMAGE 数据块 ${data.size} 字节超上限 ${ProtocolConsts.ClipboardImage.MAX_CHUNK_DATA_BYTES}"
            )
        }
        FtMessage.ClipboardImage(
            id = ByteBuffer.wrap(p, 0, 4).order(ByteOrder.LITTLE_ENDIAN).int,
            total = total,
            fin = p[8].toInt() and 0x01 != 0,
            data = data,
        )
    }
    ProtocolConsts.MsgType.CLIPBOARD_IMAGE_ACK -> {
        requireLen(p, 5)
        val result = p[4].toInt() and 0xFF
        if (result > ProtocolConsts.ClipboardImage.Result.DISABLED) {
            throw ProtocolException("CLIPBOARD_IMAGE_ACK result $result 越界（0..4）")
        }
        FtMessage.ClipboardImageAck(
            id = ByteBuffer.wrap(p, 0, 4).order(ByteOrder.LITTLE_ENDIAN).int,
            result = result,
        )
    }
    ProtocolConsts.MsgType.CLIPBOARD_PASTE -> {
        requireMin(p, 11) // id 4 + kind 1 + total 4 + flags 1 + data ≥1
        val id = ByteBuffer.wrap(p, 0, 4).order(ByteOrder.LITTLE_ENDIAN).int
        if (id <= 0) throw ProtocolException("CLIPBOARD_PASTE id $id 非法（必须 >0）")
        val kind = p[4].toInt() and 0xFF
        if (!ProtocolConsts.ClipboardPaste.isValidKind(kind)) {
            throw ProtocolException("CLIPBOARD_PASTE kind $kind 越界（1..2）")
        }
        val total = ByteBuffer.wrap(p, 5, 4).order(ByteOrder.LITTLE_ENDIAN).int
        val maxTotal = ProtocolConsts.ClipboardPaste.maxTotalFor(kind)
        if (total !in 1..maxTotal) {
            throw ProtocolException("CLIPBOARD_PASTE total $total 越界（1..$maxTotal，kind=$kind）")
        }
        val data = p.copyOfRange(10, p.size)
        if (data.size > ProtocolConsts.ClipboardPaste.MAX_CHUNK_DATA_BYTES) {
            throw ProtocolException(
                "CLIPBOARD_PASTE 数据块 ${data.size} 字节超上限 ${ProtocolConsts.ClipboardPaste.MAX_CHUNK_DATA_BYTES}"
            )
        }
        FtMessage.ClipboardPaste(
            id = id,
            kind = kind,
            total = total,
            fin = p[9].toInt() and 0x01 != 0,
            data = data,
        )
    }
    ProtocolConsts.MsgType.CLIPBOARD_PASTE_ACK -> {
        requireLen(p, 5)
        val result = p[4].toInt() and 0xFF
        if (!ProtocolConsts.ClipboardPaste.Result.isValid(result)) {
            throw ProtocolException("CLIPBOARD_PASTE_ACK result $result 越界（0..4）")
        }
        FtMessage.ClipboardPasteAck(
            id = ByteBuffer.wrap(p, 0, 4).order(ByteOrder.LITTLE_ENDIAN).int,
            result = result,
        )
    }
    ProtocolConsts.MsgType.CLIPBOARD_TABLE_SNAPSHOT ->
        decodeClipboardTableSnapshot(p)
    ProtocolConsts.MsgType.CLIPBOARD_TABLE_DELTA ->
        decodeClipboardTableDelta(p)
    ProtocolConsts.MsgType.CLIPBOARD_TABLE_ITEM_REQ ->
        decodeClipboardTableItemRequest(p)
    ProtocolConsts.MsgType.CLIPBOARD_TABLE_ITEM ->
        decodeClipboardTableItem(p)
    ProtocolConsts.MsgType.CLIPBOARD_TABLE_ITEM_ACK -> {
        requireLen(p, 14)
        val reqId = readU32(p, 0)
        val table = p[4].toInt() and 0xFF
        val id = readU64(p, 5)
        val result = p[13].toInt() and 0xFF
        if (reqId <= 0) throw ProtocolException("CLIPBOARD_TABLE_ITEM_ACK reqId 必须 >0")
        if (!ProtocolConsts.ClipboardTable.isValidTable(table)) {
            throw ProtocolException("CLIPBOARD_TABLE_ITEM_ACK table $table 越界（0..1）")
        }
        if (id <= 0) throw ProtocolException("CLIPBOARD_TABLE_ITEM_ACK id 必须 >0")
        if (!ProtocolConsts.ClipboardTable.Result.isValid(result)) {
            throw ProtocolException("CLIPBOARD_TABLE_ITEM_ACK result $result 越界（0..9）")
        }
        FtMessage.ClipboardTableItemAck(reqId, table, id, result)
    }
    ProtocolConsts.MsgType.CLIPBOARD_TABLE_OP -> {
        requireLen(p, 14)
        val reqId = readU32(p, 0)
        val table = p[4].toInt() and 0xFF
        val action = p[5].toInt() and 0xFF
        val id = readU64(p, 6)
        if (reqId <= 0) throw ProtocolException("CLIPBOARD_TABLE_OP reqId 必须 >0")
        if (!ProtocolConsts.ClipboardTable.isValidTable(table)) {
            throw ProtocolException("CLIPBOARD_TABLE_OP table $table 越界（0..1）")
        }
        if (!ProtocolConsts.ClipboardTable.OpAction.isValid(action)) {
            throw ProtocolException("CLIPBOARD_TABLE_OP action $action 越界（1..5）")
        }
        val needsId = action == ProtocolConsts.ClipboardTable.OpAction.PIN ||
            action == ProtocolConsts.ClipboardTable.OpAction.UNPIN ||
            action == ProtocolConsts.ClipboardTable.OpAction.REMOVE
        if (if (needsId) id <= 0 else id != 0L) {
            throw ProtocolException("CLIPBOARD_TABLE_OP action $action id=$id 非法")
        }
        FtMessage.ClipboardTableOp(reqId, table, action, id)
    }
    ProtocolConsts.MsgType.CLIPBOARD_TABLE_RESULT -> {
        requireLen(p, 15)
        val reqId = readU32(p, 0)
        val table = p[4].toInt() and 0xFF
        val action = p[5].toInt() and 0xFF
        val result = p[6].toInt() and 0xFF
        val revision = readU64(p, 7)
        if (reqId <= 0) throw ProtocolException("CLIPBOARD_TABLE_RESULT reqId 必须 >0")
        if (!ProtocolConsts.ClipboardTable.isValidTable(table)) {
            throw ProtocolException("CLIPBOARD_TABLE_RESULT table $table 越界（0..1）")
        }
        if (!ProtocolConsts.ClipboardTable.OpAction.isValid(action)) {
            throw ProtocolException("CLIPBOARD_TABLE_RESULT action $action 越界（1..5）")
        }
        if (!ProtocolConsts.ClipboardTable.Result.isValid(result)) {
            throw ProtocolException("CLIPBOARD_TABLE_RESULT result $result 越界（0..9）")
        }
        FtMessage.ClipboardTableResult(reqId, table, action, result, revision)
    }
    ProtocolConsts.MsgType.CLIPBOARD_PASTE_BY_ENTRY -> {
        requireLen(p, 14)
        val reqId = readU32(p, 0)
        val table = p[4].toInt() and 0xFF
        val id = readU64(p, 5)
        val flags = p[13].toInt() and 0xFF
        if (reqId <= 0) throw ProtocolException("CLIPBOARD_PASTE_BY_ENTRY reqId 必须 >0")
        if (!ProtocolConsts.ClipboardTable.isValidTable(table)) {
            throw ProtocolException("CLIPBOARD_PASTE_BY_ENTRY table $table 越界（0..1）")
        }
        if (id <= 0) throw ProtocolException("CLIPBOARD_PASTE_BY_ENTRY id 必须 >0")
        if (flags and ProtocolConsts.ClipboardTable.PASTE_FLAG_COPY_ONLY.inv() != 0) {
            throw ProtocolException("CLIPBOARD_PASTE_BY_ENTRY flags 保留位被置位")
        }
        FtMessage.ClipboardPasteByEntry(reqId, table, id, flags)
    }
    ProtocolConsts.MsgType.CLIPBOARD_PASTE_RESULT -> {
        requireLen(p, 14)
        val reqId = readU32(p, 0)
        val table = p[4].toInt() and 0xFF
        val id = readU64(p, 5)
        val result = p[13].toInt() and 0xFF
        if (reqId <= 0) throw ProtocolException("CLIPBOARD_PASTE_RESULT reqId 必须 >0")
        if (!ProtocolConsts.ClipboardTable.isValidTable(table)) {
            throw ProtocolException("CLIPBOARD_PASTE_RESULT table $table 越界（0..1）")
        }
        if (!ProtocolConsts.ClipboardTable.Result.isValid(result)) {
            throw ProtocolException("CLIPBOARD_PASTE_RESULT result $result 越界（0..9）")
        }
        FtMessage.ClipboardPasteResult(reqId, table, id, result)
    }
    ProtocolConsts.MsgType.CLIPBOARD_APPLY_ENTRY -> {
        requireLen(p, 14)
        val reqId = readU32(p, 0)
        val table = p[4].toInt() and 0xFF
        val id = readU64(p, 5)
        val flags = p[13].toInt() and 0xFF
        if (reqId <= 0) throw ProtocolException("CLIPBOARD_APPLY_ENTRY reqId 必须 >0")
        if (!ProtocolConsts.ClipboardTable.isValidTable(table)) {
            throw ProtocolException("CLIPBOARD_APPLY_ENTRY table $table 越界（0..1）")
        }
        if (id <= 0) throw ProtocolException("CLIPBOARD_APPLY_ENTRY id 必须 >0")
        if (flags != 0) throw ProtocolException("CLIPBOARD_APPLY_ENTRY flags 保留位被置位")
        FtMessage.ClipboardApplyEntry(reqId, table, id, flags)
    }
    ProtocolConsts.MsgType.CLIPBOARD_APPLY_RESULT -> {
        requireLen(p, 14)
        val reqId = readU32(p, 0)
        val table = p[4].toInt() and 0xFF
        val id = readU64(p, 5)
        val result = p[13].toInt() and 0xFF
        if (reqId <= 0) throw ProtocolException("CLIPBOARD_APPLY_RESULT reqId 必须 >0")
        if (!ProtocolConsts.ClipboardTable.isValidTable(table)) {
            throw ProtocolException("CLIPBOARD_APPLY_RESULT table $table 越界（0..1）")
        }
        if (!ProtocolConsts.ClipboardTable.Result.isValid(result)) {
            throw ProtocolException("CLIPBOARD_APPLY_RESULT result $result 越界（0..9）")
        }
        FtMessage.ClipboardApplyResult(reqId, table, id, result)
    }
    ProtocolConsts.MsgType.CLIPBOARD_APPLY_CONTENT ->
        decodeClipboardApplyContent(p)
    ProtocolConsts.MsgType.CLIPBOARD_CONTENT_RESULT -> {
        requireLen(p, 5)
        val reqId = readU32(p, 0)
        val result = p[4].toInt() and 0xFF
        if (reqId <= 0) throw ProtocolException("CLIPBOARD_CONTENT_RESULT reqId 必须 >0")
        if (!ProtocolConsts.ClipboardTable.Result.isValid(result)) {
            throw ProtocolException("CLIPBOARD_CONTENT_RESULT result $result 越界（0..9）")
        }
        FtMessage.ClipboardContentResult(reqId, result)
    }
    ProtocolConsts.MsgType.CLIPBOARD_TABLE_IMPORT ->
        decodeClipboardTableImport(p)
    ProtocolConsts.MsgType.CLIPBOARD_TABLE_IMPORT_RESULT -> {
        requireLen(p, 13)
        val reqId = readU32(p, 0)
        val result = p[4].toInt() and 0xFF
        val id = readU64(p, 5)
        if (reqId <= 0) throw ProtocolException("CLIPBOARD_TABLE_IMPORT_RESULT reqId 必须 >0")
        if (!ProtocolConsts.ClipboardTable.Result.isValid(result)) {
            throw ProtocolException("CLIPBOARD_TABLE_IMPORT_RESULT result $result 越界（0..9）")
        }
        FtMessage.ClipboardTableImportResult(reqId, result, id)
    }
    ProtocolConsts.MsgType.PING -> {
        requireLen(p, 8)
        FtMessage.Ping(ByteBuffer.wrap(p).order(ByteOrder.LITTLE_ENDIAN).long)
    }
    ProtocolConsts.MsgType.PONG -> {
        requireLen(p, 8)
        FtMessage.Pong(ByteBuffer.wrap(p).order(ByteOrder.LITTLE_ENDIAN).long)
    }
    ProtocolConsts.MsgType.BYE -> {
        requireLen(p, 1)
        FtMessage.Bye(p[0].toInt() and 0xFF)
    }
    else -> FtMessage.Unknown(type, p)
}
