package com.fennectools.core.protocol

import java.nio.ByteBuffer
import java.nio.ByteOrder

/** 帧编解码：[len:u16][type:u8][seq:u8][payload]，小端。与 docs/protocol.md §2 对应。 */
object FrameCodec {

    fun typeOf(message: FtMessage): Int = when (message) {
        is FtMessage.Hello -> ProtocolConsts.MsgType.HELLO
        is FtMessage.Ready -> ProtocolConsts.MsgType.READY
        is FtMessage.MouseMove -> ProtocolConsts.MsgType.MOUSE_MOVE
        is FtMessage.MouseButton -> ProtocolConsts.MsgType.MOUSE_BUTTON
        is FtMessage.MouseScroll -> ProtocolConsts.MsgType.MOUSE_SCROLL
        is FtMessage.Key -> ProtocolConsts.MsgType.KEY
        is FtMessage.Text -> ProtocolConsts.MsgType.TEXT
        is FtMessage.Hotkey -> ProtocolConsts.MsgType.HOTKEY
        is FtMessage.HotkeyKeys -> ProtocolConsts.MsgType.HOTKEY_KEYS
        is FtMessage.GamepadTap -> ProtocolConsts.MsgType.GAMEPAD_TAP
        is FtMessage.GamepadBtn -> ProtocolConsts.MsgType.GAMEPAD_BTN
        is FtMessage.GamepadAxis -> ProtocolConsts.MsgType.GAMEPAD_AXIS
        is FtMessage.TaskbarSync -> ProtocolConsts.MsgType.TASKBAR_SYNC
        is FtMessage.TaskbarAction -> ProtocolConsts.MsgType.TASKBAR_ACTION
        is FtMessage.TaskbarIconRequest -> ProtocolConsts.MsgType.TASKBAR_ICON_REQ
        is FtMessage.TaskbarIcon -> ProtocolConsts.MsgType.TASKBAR_ICON
        is FtMessage.TileSync -> ProtocolConsts.MsgType.TILE_SYNC
        is FtMessage.TileAction -> ProtocolConsts.MsgType.TILE_ACTION
        is FtMessage.TileResult -> ProtocolConsts.MsgType.TILE_RESULT
        is FtMessage.TileIconRequest -> ProtocolConsts.MsgType.TILE_ICON_REQ
        is FtMessage.TileIcon -> ProtocolConsts.MsgType.TILE_ICON
        is FtMessage.ClipboardSet -> ProtocolConsts.MsgType.CLIPBOARD_SET
        is FtMessage.MsgText -> ProtocolConsts.MsgType.MSG_TEXT
        is FtMessage.MsgDelivered -> ProtocolConsts.MsgType.MSG_DELIVERED
        is FtMessage.MsgFileOffer -> ProtocolConsts.MsgType.MSG_FILE_OFFER
        is FtMessage.MsgFileAccept -> ProtocolConsts.MsgType.MSG_FILE_ACCEPT
        is FtMessage.MsgFileData -> ProtocolConsts.MsgType.MSG_FILE_DATA
        is FtMessage.MsgFileCancel -> ProtocolConsts.MsgType.MSG_FILE_CANCEL
        is FtMessage.MsgFileResult -> ProtocolConsts.MsgType.MSG_FILE_RESULT
        is FtMessage.MsgTyping -> ProtocolConsts.MsgType.MSG_TYPING
        is FtMessage.SyncChanged -> ProtocolConsts.MsgType.SYNC_CHANGED
        is FtMessage.SyncBegin -> ProtocolConsts.MsgType.SYNC_BEGIN
        is FtMessage.SyncBeginAck -> ProtocolConsts.MsgType.SYNC_BEGIN_ACK
        is FtMessage.SyncManifest -> ProtocolConsts.MsgType.SYNC_MANIFEST
        is FtMessage.SyncHashRequest -> ProtocolConsts.MsgType.SYNC_HASH_REQ
        is FtMessage.SyncHash -> ProtocolConsts.MsgType.SYNC_HASH
        is FtMessage.SyncMkdir -> ProtocolConsts.MsgType.SYNC_MKDIR
        is FtMessage.SyncDelete -> ProtocolConsts.MsgType.SYNC_DELETE
        is FtMessage.SyncOpResult -> ProtocolConsts.MsgType.SYNC_OP_RESULT
        is FtMessage.SyncPullRequest -> ProtocolConsts.MsgType.SYNC_PULL_REQ
        is FtMessage.SyncPullBegin -> ProtocolConsts.MsgType.SYNC_PULL_BEGIN
        is FtMessage.SyncPushBegin -> ProtocolConsts.MsgType.SYNC_PUSH_BEGIN
        is FtMessage.SyncFileAccept -> ProtocolConsts.MsgType.SYNC_FILE_ACCEPT
        is FtMessage.SyncFileData -> ProtocolConsts.MsgType.SYNC_FILE_DATA
        is FtMessage.SyncFileResult -> ProtocolConsts.MsgType.SYNC_FILE_RESULT
        is FtMessage.SyncEnd -> ProtocolConsts.MsgType.SYNC_END
        is FtMessage.SyncCancel -> ProtocolConsts.MsgType.SYNC_CANCEL
        is FtMessage.AudioReq -> ProtocolConsts.MsgType.AUDIO_REQ
        is FtMessage.AudioCfg -> ProtocolConsts.MsgType.AUDIO_CFG
        is FtMessage.AudioData -> ProtocolConsts.MsgType.AUDIO_DATA
        is FtMessage.AudioStat -> ProtocolConsts.MsgType.AUDIO_STAT
        is FtMessage.AudioStop -> ProtocolConsts.MsgType.AUDIO_STOP
        is FtMessage.ClipboardImage -> ProtocolConsts.MsgType.CLIPBOARD_IMAGE
        is FtMessage.ClipboardImageAck -> ProtocolConsts.MsgType.CLIPBOARD_IMAGE_ACK
        is FtMessage.ClipboardPaste -> ProtocolConsts.MsgType.CLIPBOARD_PASTE
        is FtMessage.ClipboardPasteAck -> ProtocolConsts.MsgType.CLIPBOARD_PASTE_ACK
        is FtMessage.MicReq -> ProtocolConsts.MsgType.MIC_REQ
        is FtMessage.MicCfg -> ProtocolConsts.MsgType.MIC_CFG
        is FtMessage.MicData -> ProtocolConsts.MsgType.MIC_DATA
        is FtMessage.MicStat -> ProtocolConsts.MsgType.MIC_STAT
        is FtMessage.MicStop -> ProtocolConsts.MsgType.MIC_STOP
        is FtMessage.FolderSync -> ProtocolConsts.MsgType.FOLDER_SYNC
        is FtMessage.FolderListRequest -> ProtocolConsts.MsgType.FOLDER_LIST_REQ
        is FtMessage.FolderList -> ProtocolConsts.MsgType.FOLDER_LIST
        is FtMessage.FolderAction -> ProtocolConsts.MsgType.FOLDER_ACTION
        is FtMessage.FolderResult -> ProtocolConsts.MsgType.FOLDER_RESULT
        is FtMessage.FolderThumbRequest -> ProtocolConsts.MsgType.FOLDER_THUMB_REQ
        is FtMessage.FolderThumb -> ProtocolConsts.MsgType.FOLDER_THUMB
        is FtMessage.FolderPreviewRequest -> ProtocolConsts.MsgType.FOLDER_PREVIEW_REQ
        is FtMessage.FolderPreview -> ProtocolConsts.MsgType.FOLDER_PREVIEW
        is FtMessage.LanInfo -> ProtocolConsts.MsgType.LAN_INFO
        is FtMessage.LanInfoRequest -> ProtocolConsts.MsgType.LAN_INFO_REQ
        is FtMessage.Ping -> ProtocolConsts.MsgType.PING
        is FtMessage.Pong -> ProtocolConsts.MsgType.PONG
        is FtMessage.Bye -> ProtocolConsts.MsgType.BYE
        is FtMessage.ClipboardTableSnapshot -> ProtocolConsts.MsgType.CLIPBOARD_TABLE_SNAPSHOT
        is FtMessage.ClipboardTableDelta -> ProtocolConsts.MsgType.CLIPBOARD_TABLE_DELTA
        is FtMessage.ClipboardTableItemRequest -> ProtocolConsts.MsgType.CLIPBOARD_TABLE_ITEM_REQ
        is FtMessage.ClipboardTableItem -> ProtocolConsts.MsgType.CLIPBOARD_TABLE_ITEM
        is FtMessage.ClipboardTableItemAck -> ProtocolConsts.MsgType.CLIPBOARD_TABLE_ITEM_ACK
        is FtMessage.ClipboardTableOp -> ProtocolConsts.MsgType.CLIPBOARD_TABLE_OP
        is FtMessage.ClipboardTableResult -> ProtocolConsts.MsgType.CLIPBOARD_TABLE_RESULT
        is FtMessage.ClipboardPasteByEntry -> ProtocolConsts.MsgType.CLIPBOARD_PASTE_BY_ENTRY
        is FtMessage.ClipboardPasteResult -> ProtocolConsts.MsgType.CLIPBOARD_PASTE_RESULT
        is FtMessage.ClipboardApplyEntry -> ProtocolConsts.MsgType.CLIPBOARD_APPLY_ENTRY
        is FtMessage.ClipboardApplyResult -> ProtocolConsts.MsgType.CLIPBOARD_APPLY_RESULT
        is FtMessage.ClipboardApplyContent -> ProtocolConsts.MsgType.CLIPBOARD_APPLY_CONTENT
        is FtMessage.ClipboardContentResult -> ProtocolConsts.MsgType.CLIPBOARD_CONTENT_RESULT
        is FtMessage.ClipboardTableImport -> ProtocolConsts.MsgType.CLIPBOARD_TABLE_IMPORT
        is FtMessage.ClipboardTableImportResult -> ProtocolConsts.MsgType.CLIPBOARD_TABLE_IMPORT_RESULT
        is FtMessage.Unknown -> message.type
    }

    fun encode(message: FtMessage, seq: Int): ByteArray {
        val payload = encodePayload(message)
        require(payload.size <= ProtocolConsts.MAX_PAYLOAD) { "payload ${payload.size} 超上限 ${ProtocolConsts.MAX_PAYLOAD}" }

        val frame = ByteArray(ProtocolConsts.FRAME_HEADER_SIZE + payload.size)
        val bb = ByteBuffer.wrap(frame).order(ByteOrder.LITTLE_ENDIAN)
        bb.putShort(payload.size.toShort())
        bb.put(typeOf(message).toByte())
        bb.put(seq.toByte())
        bb.put(payload)
        return frame
    }

    fun decode(frame: ByteArray, offset: Int = 0, count: Int = frame.size - offset): ParsedFrame {
        if (count < ProtocolConsts.FRAME_HEADER_SIZE) throw ProtocolException("帧不完整：不足 4 字节帧头")
        val bb = ByteBuffer.wrap(frame, offset, count).order(ByteOrder.LITTLE_ENDIAN)
        val len = bb.short.toInt() and 0xFFFF
        if (len > ProtocolConsts.MAX_PAYLOAD) throw ProtocolException("payload 超上限: $len")
        if (count < ProtocolConsts.FRAME_HEADER_SIZE + len) throw ProtocolException("帧不完整：payload 截断")

        val type = bb.get().toInt() and 0xFF
        val seq = bb.get().toInt() and 0xFF
        val payload = ByteArray(len)
        bb.get(payload)
        return ParsedFrame(seq, decodePayload(type, payload))
    }

    private fun encodePayload(m: FtMessage): ByteArray = when (m) {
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

    private fun decodePayload(type: Int, p: ByteArray): FtMessage = when (type) {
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

    // ---------- SYNC_*（协议 v2.1/0.41.0，docs/protocol.md §4） ----------

    private fun syncRootIdBytes(rootId: String, what: String): ByteArray {
        check(rootId.length == ProtocolConsts.Sync.ROOT_ID_BYTES * 2) {
            "$what rootId 必须是 ${ProtocolConsts.Sync.ROOT_ID_BYTES * 2} 位 hex，实际 ${rootId.length} 位"
        }
        return hexTo16(rootId, what)
    }

    private fun encodeSyncPath(path: String, what: String): ByteArray {
        val bytes = path.toByteArray(Charsets.UTF_8)
        check(bytes.isNotEmpty()) { "$what path 不能为空" }
        check(bytes.size <= ProtocolConsts.Sync.MAX_PATH_BYTES) {
            "$what path ${bytes.size} 字节超上限 ${ProtocolConsts.Sync.MAX_PATH_BYTES}"
        }
        check(bytes.none { it == 0.toByte() }) { "$what path 含 NUL" }
        check(!path.startsWith("/") && !path.startsWith("\\")) { "$what path 必须是相对路径: $path" }
        val segments = path.split('/', '\\')
        check(segments.size <= ProtocolConsts.Sync.MAX_PATH_DEPTH) {
            "$what path 深度超上限 ${ProtocolConsts.Sync.MAX_PATH_DEPTH}"
        }
        check(segments.none { it.isEmpty() || it == "." || it == ".." }) {
            "$what path 含空/./.. 段: $path"
        }
        return bytes
    }

    private fun decodeSyncPath(p: ByteArray, offset: Int, pathLen: Int, what: String): String {
        if (pathLen !in 1..ProtocolConsts.Sync.MAX_PATH_BYTES) {
            throw ProtocolException("$what pathLen $pathLen 越界（1..${ProtocolConsts.Sync.MAX_PATH_BYTES}）")
        }
        if (p.size - offset < pathLen) throw ProtocolException("$what path 截断")
        val path = String(p, offset, pathLen, Charsets.UTF_8)
        if (path.contains('\u0000')) throw ProtocolException("$what path 含 NUL")
        if (path.startsWith("/") || path.startsWith("\\")) {
            throw ProtocolException("$what path 必须是相对路径: $path")
        }
        val segments = path.split('/', '\\')
        if (segments.size > ProtocolConsts.Sync.MAX_PATH_DEPTH) {
            throw ProtocolException("$what path 深度超上限 ${ProtocolConsts.Sync.MAX_PATH_DEPTH}")
        }
        if (segments.any { it.isEmpty() || it == "." || it == ".." }) {
            throw ProtocolException("$what path 含空/./.. 段: $path")
        }
        return path
    }

    private fun encodeSyncChanged(m: FtMessage.SyncChanged): ByteArray {
        check(m.generation in 0..0xFFFFFFFFL) { "SYNC_CHANGED generation ${m.generation} 越界（u32）" }
        return syncRootIdBytes(m.rootId, "SYNC_CHANGED") + u32(m.generation.toInt())
    }

    private fun decodeSyncChanged(p: ByteArray): FtMessage.SyncChanged {
        requireLen(p, ProtocolConsts.Sync.ROOT_ID_BYTES + 4)
        return FtMessage.SyncChanged(
            rootId = bytesToHex(p.copyOfRange(0, ProtocolConsts.Sync.ROOT_ID_BYTES)),
            generation = readU32(p, ProtocolConsts.Sync.ROOT_ID_BYTES).toLong() and 0xFFFFFFFFL,
        )
    }

    private fun encodeSyncBegin(m: FtMessage.SyncBegin): ByteArray {
        check(m.flags == 0) { "SYNC_BEGIN flags V1 必须为 0" }
        return u32(m.sessionId) + syncRootIdBytes(m.rootId, "SYNC_BEGIN") + byteArrayOf(m.flags.toByte())
    }

    private fun decodeSyncBegin(p: ByteArray): FtMessage.SyncBegin {
        requireLen(p, 4 + ProtocolConsts.Sync.ROOT_ID_BYTES + 1)
        val flags = p[4 + ProtocolConsts.Sync.ROOT_ID_BYTES].toInt() and 0xFF
        if (flags != 0) throw ProtocolException("SYNC_BEGIN flags V1 必须为 0: 0x${flags.toString(16)}")
        return FtMessage.SyncBegin(
            sessionId = readU32(p, 0),
            rootId = bytesToHex(p.copyOfRange(4, 4 + ProtocolConsts.Sync.ROOT_ID_BYTES)),
            flags = flags,
        )
    }

    private fun encodeSyncBeginAck(m: FtMessage.SyncBeginAck): ByteArray {
        check(ProtocolConsts.Sync.BeginResult.isValid(m.result)) {
            "SYNC_BEGIN_ACK result ${m.result} 越界（0..4）"
        }
        check(m.generation in 0..0xFFFFFFFFL) { "SYNC_BEGIN_ACK generation ${m.generation} 越界（u32）" }
        return u32(m.sessionId) + syncRootIdBytes(m.rootId, "SYNC_BEGIN_ACK") +
            byteArrayOf(m.result.toByte()) + u32(m.generation.toInt())
    }

    private fun decodeSyncBeginAck(p: ByteArray): FtMessage.SyncBeginAck {
        requireLen(p, 4 + ProtocolConsts.Sync.ROOT_ID_BYTES + 1 + 4)
        val result = p[4 + ProtocolConsts.Sync.ROOT_ID_BYTES].toInt() and 0xFF
        if (!ProtocolConsts.Sync.BeginResult.isValid(result)) {
            throw ProtocolException("SYNC_BEGIN_ACK result $result 越界（0..4）")
        }
        return FtMessage.SyncBeginAck(
            sessionId = readU32(p, 0),
            rootId = bytesToHex(p.copyOfRange(4, 4 + ProtocolConsts.Sync.ROOT_ID_BYTES)),
            result = result,
            generation = readU32(p, 4 + ProtocolConsts.Sync.ROOT_ID_BYTES + 1).toLong() and 0xFFFFFFFFL,
        )
    }

    private fun encodeSyncManifest(m: FtMessage.SyncManifest): ByteArray {
        check(m.entries.size <= ProtocolConsts.Sync.MAX_ENTRIES) {
            "SYNC_MANIFEST 条目数 ${m.entries.size} 超上限 ${ProtocolConsts.Sync.MAX_ENTRIES}"
        }
        check(m.total in 0..ProtocolConsts.Sync.MAX_ENTRIES) {
            "SYNC_MANIFEST total ${m.total} 越界（0..${ProtocolConsts.Sync.MAX_ENTRIES}）"
        }
        check(m.seq in 0..0xFFFF) { "SYNC_MANIFEST seq ${m.seq} 越界（u16）" }
        check(m.generation in 0..0xFFFFFFFFL) { "SYNC_MANIFEST generation ${m.generation} 越界（u32）" }
        var flags = 0
        if (m.fin) flags = flags or ProtocolConsts.Sync.MANIFEST_FLAG_FIN
        if (m.truncated) flags = flags or ProtocolConsts.Sync.MANIFEST_FLAG_TRUNCATED
        if (m.caseCollision) flags = flags or ProtocolConsts.Sync.MANIFEST_FLAG_CASE_COLLISION
        val out = java.io.ByteArrayOutputStream()
        out.write(u32(m.sessionId), 0, 4)
        out.write(u32(m.generation.toInt()), 0, 4)
        writeU16(out, m.seq)
        writeU16(out, m.total)
        out.write(flags)
        writeU16(out, m.entries.size)
        for (entry in m.entries) {
            val path = encodeSyncPath(entry.path, "SYNC_MANIFEST")
            check(entry.size >= 0) { "SYNC_MANIFEST size ${entry.size} 不能为负" }
            check(entry.mtimeMs >= 0) { "SYNC_MANIFEST mtime ${entry.mtimeMs} 不能为负" }
            writeU16(out, path.size)
            out.write(path, 0, path.size)
            out.write(if (entry.isDir) ProtocolConsts.Sync.ENTRY_FLAG_DIR else 0)
            out.write(u64(entry.size), 0, 8)
            out.write(u64(entry.mtimeMs), 0, 8)
        }
        val payload = out.toByteArray()
        check(payload.size <= ProtocolConsts.MAX_PAYLOAD) {
            "SYNC_MANIFEST payload ${payload.size} 超上限 ${ProtocolConsts.MAX_PAYLOAD}"
        }
        return payload
    }

    private fun decodeSyncManifest(p: ByteArray): FtMessage.SyncManifest {
        requireMin(p, ProtocolConsts.Sync.MANIFEST_HEADER_BYTES)
        val sessionId = readU32(p, 0)
        val generation = readU32(p, 4).toLong() and 0xFFFFFFFFL
        val seq = readU16(p, 8)
        val total = readU16(p, 10)
        if (total > ProtocolConsts.Sync.MAX_ENTRIES) {
            throw ProtocolException("SYNC_MANIFEST total $total 超上限 ${ProtocolConsts.Sync.MAX_ENTRIES}")
        }
        val flags = p[12].toInt() and 0xFF
        if (flags and 0xF8 != 0) throw ProtocolException("SYNC_MANIFEST flags 保留位非 0: 0x${flags.toString(16)}")
        val count = readU16(p, 13)
        if (count > ProtocolConsts.Sync.MAX_ENTRIES) {
            throw ProtocolException("SYNC_MANIFEST count $count 超上限 ${ProtocolConsts.Sync.MAX_ENTRIES}")
        }
        var i = ProtocolConsts.Sync.MANIFEST_HEADER_BYTES
        val entries = ArrayList<FtMessage.SyncManifestEntry>(count)
        repeat(count) { n ->
            if (p.size - i < 2) throw ProtocolException("SYNC_MANIFEST 条目 $n 缺少 pathLen")
            val pathLen = readU16(p, i)
            i += 2
            val path = decodeSyncPath(p, i, pathLen, "SYNC_MANIFEST")
            i += pathLen
            if (p.size - i < 1 + 8 + 8) throw ProtocolException("SYNC_MANIFEST 条目 $n 截断")
            val entryFlags = p[i].toInt() and 0xFF
            i += 1
            if (entryFlags and ProtocolConsts.Sync.ENTRY_FLAG_DIR.inv() != 0) {
                throw ProtocolException("SYNC_MANIFEST 条目 $n flags 保留位非 0")
            }
            val size = readU64(p, i)
            i += 8
            val mtime = readU64(p, i)
            i += 8
            if (size < 0 || mtime < 0) throw ProtocolException("SYNC_MANIFEST 条目 $n size/mtime 为负")
            entries.add(
                FtMessage.SyncManifestEntry(
                    path = path,
                    isDir = entryFlags and ProtocolConsts.Sync.ENTRY_FLAG_DIR != 0,
                    size = size,
                    mtimeMs = mtime,
                )
            )
        }
        if (i != p.size) throw ProtocolException("SYNC_MANIFEST 载荷尾部多余 ${p.size - i} 字节")
        return FtMessage.SyncManifest(
            sessionId = sessionId,
            generation = generation,
            seq = seq,
            total = total,
            fin = flags and ProtocolConsts.Sync.MANIFEST_FLAG_FIN != 0,
            truncated = flags and ProtocolConsts.Sync.MANIFEST_FLAG_TRUNCATED != 0,
            caseCollision = flags and ProtocolConsts.Sync.MANIFEST_FLAG_CASE_COLLISION != 0,
            entries = entries,
        )
    }

    private fun encodeSyncPaths(sessionId: Int, reqId: Int, paths: List<String>, what: String): ByteArray {
        check(reqId in 0..0xFFFF) { "$what reqId $reqId 越界（u16）" }
        check(paths.isNotEmpty()) { "$what paths 不能为空" }
        check(paths.size <= 0xFFFF) { "$what paths 数量 ${paths.size} 超上限 65535" }
        val out = java.io.ByteArrayOutputStream()
        out.write(u32(sessionId), 0, 4)
        writeU16(out, reqId)
        writeU16(out, paths.size)
        for (path in paths) {
            val bytes = encodeSyncPath(path, what)
            writeU16(out, bytes.size)
            out.write(bytes, 0, bytes.size)
        }
        val payload = out.toByteArray()
        check(payload.size <= ProtocolConsts.MAX_PAYLOAD) {
            "$what payload ${payload.size} 超上限 ${ProtocolConsts.MAX_PAYLOAD}"
        }
        return payload
    }

    private fun decodeSyncPaths(p: ByteArray, what: String): FtMessage {
        requireMin(p, 8)
        val sessionId = readU32(p, 0)
        val reqId = readU16(p, 4)
        val count = readU16(p, 6)
        if (count == 0) throw ProtocolException("$what count 不能为 0")
        var i = 8
        val paths = ArrayList<String>(count)
        repeat(count) { n ->
            if (p.size - i < 2) throw ProtocolException("$what 条目 $n 缺少 pathLen")
            val pathLen = readU16(p, i)
            i += 2
            val path = decodeSyncPath(p, i, pathLen, what)
            i += pathLen
            paths.add(path)
        }
        if (i != p.size) throw ProtocolException("$what 载荷尾部多余 ${p.size - i} 字节")
        return when (what) {
            "SYNC_HASH_REQ" -> FtMessage.SyncHashRequest(sessionId, reqId, paths)
            "SYNC_MKDIR" -> FtMessage.SyncMkdir(sessionId, reqId, paths)
            "SYNC_DELETE" -> FtMessage.SyncDelete(sessionId, reqId, paths)
            else -> throw ProtocolException("$what 未知路径帧")
        }
    }

    private fun encodeSyncHash(m: FtMessage.SyncHash): ByteArray {
        check(m.items.size <= 0xFFFF) { "SYNC_HASH 条目数 ${m.items.size} 超上限 65535" }
        val out = java.io.ByteArrayOutputStream()
        out.write(u32(m.sessionId), 0, 4)
        writeU16(out, m.reqId)
        writeU16(out, m.items.size)
        for (item in m.items) {
            val path = encodeSyncPath(item.path, "SYNC_HASH")
            check(item.sha256.size == ProtocolConsts.Sync.SHA256_BYTES) {
                "SYNC_HASH SHA 长度 ${item.sha256.size} ≠ ${ProtocolConsts.Sync.SHA256_BYTES}"
            }
            writeU16(out, path.size)
            out.write(path, 0, path.size)
            out.write(item.sha256, 0, item.sha256.size)
        }
        val payload = out.toByteArray()
        check(payload.size <= ProtocolConsts.MAX_PAYLOAD) {
            "SYNC_HASH payload ${payload.size} 超上限 ${ProtocolConsts.MAX_PAYLOAD}"
        }
        return payload
    }

    private fun decodeSyncHash(p: ByteArray): FtMessage.SyncHash {
        requireMin(p, 8)
        val sessionId = readU32(p, 0)
        val reqId = readU16(p, 4)
        val count = readU16(p, 6)
        var i = 8
        val items = ArrayList<FtMessage.SyncHashItem>(count)
        repeat(count) { n ->
            if (p.size - i < 2) throw ProtocolException("SYNC_HASH 条目 $n 缺少 pathLen")
            val pathLen = readU16(p, i)
            i += 2
            val path = decodeSyncPath(p, i, pathLen, "SYNC_HASH")
            i += pathLen
            if (p.size - i < ProtocolConsts.Sync.SHA256_BYTES) {
                throw ProtocolException("SYNC_HASH 条目 $n SHA 截断")
            }
            val sha = p.copyOfRange(i, i + ProtocolConsts.Sync.SHA256_BYTES)
            i += ProtocolConsts.Sync.SHA256_BYTES
            items.add(FtMessage.SyncHashItem(path, sha))
        }
        if (i != p.size) throw ProtocolException("SYNC_HASH 载荷尾部多余 ${p.size - i} 字节")
        return FtMessage.SyncHash(sessionId, reqId, items)
    }

    private fun encodeSyncOpResult(m: FtMessage.SyncOpResult): ByteArray {
        check(ProtocolConsts.Sync.Op.isValid(m.op)) { "SYNC_OP_RESULT op ${m.op} 越界（1..2）" }
        check(ProtocolConsts.Sync.OpResult.isValid(m.result)) {
            "SYNC_OP_RESULT result ${m.result} 越界（0..3）"
        }
        check(m.failed in 0..0xFFFF) { "SYNC_OP_RESULT failed ${m.failed} 越界（u16）" }
        return u32(m.sessionId) + u16(m.reqId) +
            byteArrayOf(m.op.toByte(), m.result.toByte()) + u16(m.failed)
    }

    private fun decodeSyncOpResult(p: ByteArray): FtMessage.SyncOpResult {
        requireLen(p, 10)
        val op = p[6].toInt() and 0xFF
        val result = p[7].toInt() and 0xFF
        if (!ProtocolConsts.Sync.Op.isValid(op)) throw ProtocolException("SYNC_OP_RESULT op $op 越界（1..2）")
        if (!ProtocolConsts.Sync.OpResult.isValid(result)) {
            throw ProtocolException("SYNC_OP_RESULT result $result 越界（0..3）")
        }
        return FtMessage.SyncOpResult(
            sessionId = readU32(p, 0),
            reqId = readU16(p, 4),
            op = op,
            result = result,
            failed = readU16(p, 8),
        )
    }

    private fun encodeSyncPullRequest(m: FtMessage.SyncPullRequest): ByteArray {
        check(m.expectedSize >= 0) { "SYNC_PULL_REQ expectedSize 不能为负" }
        check(m.expectedMtimeMs >= 0) { "SYNC_PULL_REQ expectedMtime 不能为负" }
        val path = encodeSyncPath(m.path, "SYNC_PULL_REQ")
        return u32(m.sessionId) + u32(m.xferId) + u16(path.size) + path +
            u64(m.expectedSize) + u64(m.expectedMtimeMs)
    }

    private fun decodeSyncPullRequest(p: ByteArray): FtMessage.SyncPullRequest {
        requireMin(p, 4 + 4 + 2 + 1 + 8 + 8)
        val pathLen = readU16(p, 8)
        val path = decodeSyncPath(p, 10, pathLen, "SYNC_PULL_REQ")
        val tail = 10 + pathLen
        requireLen(p, tail + 16)
        return FtMessage.SyncPullRequest(
            sessionId = readU32(p, 0),
            xferId = readU32(p, 4),
            path = path,
            expectedSize = readU64(p, tail),
            expectedMtimeMs = readU64(p, tail + 8),
        )
    }

    private fun encodeSyncPullBegin(m: FtMessage.SyncPullBegin): ByteArray {
        check(m.size >= 0 && m.mtimeMs >= 0 && m.offset >= 0) { "SYNC_PULL_BEGIN 元数据不能为负" }
        check(m.sha256.size == ProtocolConsts.Sync.SHA256_BYTES) { "SYNC_PULL_BEGIN SHA 长度非法" }
        val path = encodeSyncPath(m.path, "SYNC_PULL_BEGIN")
        return u32(m.sessionId) + u32(m.xferId) + u16(path.size) + path +
            u64(m.size) + u64(m.mtimeMs) + m.sha256 + u64(m.offset)
    }

    private fun decodeSyncPullBegin(p: ByteArray): FtMessage.SyncPullBegin {
        requireMin(p, 4 + 4 + 2 + 1 + 8 + 8 + ProtocolConsts.Sync.SHA256_BYTES + 8)
        val pathLen = readU16(p, 8)
        val path = decodeSyncPath(p, 10, pathLen, "SYNC_PULL_BEGIN")
        var i = 10 + pathLen
        requireLen(p, i + 8 + 8 + ProtocolConsts.Sync.SHA256_BYTES + 8)
        val size = readU64(p, i)
        i += 8
        val mtime = readU64(p, i)
        i += 8
        val sha = p.copyOfRange(i, i + ProtocolConsts.Sync.SHA256_BYTES)
        i += ProtocolConsts.Sync.SHA256_BYTES
        val offset = readU64(p, i)
        if (size < 0 || mtime < 0 || offset < 0) throw ProtocolException("SYNC_PULL_BEGIN 元数据为负")
        return FtMessage.SyncPullBegin(readU32(p, 0), readU32(p, 4), path, size, mtime, sha, offset)
    }

    private fun encodeSyncPushBegin(m: FtMessage.SyncPushBegin): ByteArray {
        check(m.size >= 0 && m.mtimeMs >= 0) { "SYNC_PUSH_BEGIN 元数据不能为负" }
        check(m.sha256.size == ProtocolConsts.Sync.SHA256_BYTES) { "SYNC_PUSH_BEGIN SHA 长度非法" }
        check(m.flags and ProtocolConsts.Sync.PUSH_FLAG_OVERWRITE.inv() == 0) {
            "SYNC_PUSH_BEGIN flags 保留位非 0: 0x${m.flags.toString(16)}"
        }
        val path = encodeSyncPath(m.path, "SYNC_PUSH_BEGIN")
        return u32(m.sessionId) + u32(m.xferId) + u16(path.size) + path +
            u64(m.size) + u64(m.mtimeMs) + m.sha256 + byteArrayOf(m.flags.toByte())
    }

    private fun decodeSyncPushBegin(p: ByteArray): FtMessage.SyncPushBegin {
        requireMin(p, 4 + 4 + 2 + 1 + 8 + 8 + ProtocolConsts.Sync.SHA256_BYTES + 1)
        val pathLen = readU16(p, 8)
        val path = decodeSyncPath(p, 10, pathLen, "SYNC_PUSH_BEGIN")
        var i = 10 + pathLen
        requireLen(p, i + 8 + 8 + ProtocolConsts.Sync.SHA256_BYTES + 1)
        val size = readU64(p, i)
        i += 8
        val mtime = readU64(p, i)
        i += 8
        val sha = p.copyOfRange(i, i + ProtocolConsts.Sync.SHA256_BYTES)
        i += ProtocolConsts.Sync.SHA256_BYTES
        val flags = p[i].toInt() and 0xFF
        if (flags and ProtocolConsts.Sync.PUSH_FLAG_OVERWRITE.inv() != 0) {
            throw ProtocolException("SYNC_PUSH_BEGIN flags 保留位非 0")
        }
        if (size < 0 || mtime < 0) throw ProtocolException("SYNC_PUSH_BEGIN 元数据为负")
        return FtMessage.SyncPushBegin(readU32(p, 0), readU32(p, 4), path, size, mtime, sha, flags)
    }

    private fun encodeSyncFileData(m: FtMessage.SyncFileData): ByteArray {
        check(m.offset >= 0) { "SYNC_FILE_DATA offset 不能为负" }
        check(m.data.size <= ProtocolConsts.Sync.MAX_FILE_CHUNK_BYTES) {
            "SYNC_FILE_DATA 数据块 ${m.data.size} 超上限 ${ProtocolConsts.Sync.MAX_FILE_CHUNK_BYTES}"
        }
        return u32(m.sessionId) + u32(m.xferId) + u64(m.offset) +
            byteArrayOf(if (m.fin) ProtocolConsts.Sync.FILE_DATA_FLAG_FIN.toByte() else 0) + m.data
    }

    private fun decodeSyncFileData(p: ByteArray): FtMessage.SyncFileData {
        requireMin(p, ProtocolConsts.Sync.FILE_DATA_HEADER_BYTES)
        val data = p.copyOfRange(ProtocolConsts.Sync.FILE_DATA_HEADER_BYTES, p.size)
        if (data.size > ProtocolConsts.Sync.MAX_FILE_CHUNK_BYTES) {
            throw ProtocolException("SYNC_FILE_DATA 数据块 ${data.size} 超上限")
        }
        val flags = p[16].toInt() and 0xFF
        if (flags and 0xFE != 0) throw ProtocolException("SYNC_FILE_DATA flags 保留位非 0")
        val offset = readU64(p, 8)
        if (offset < 0) throw ProtocolException("SYNC_FILE_DATA offset 为负")
        return FtMessage.SyncFileData(
            sessionId = readU32(p, 0),
            xferId = readU32(p, 4),
            offset = offset,
            fin = flags and ProtocolConsts.Sync.FILE_DATA_FLAG_FIN != 0,
            data = data,
        )
    }

    private fun encodeSyncFileResult(m: FtMessage.SyncFileResult): ByteArray {
        check(ProtocolConsts.Sync.FileResult.isValid(m.result)) {
            "SYNC_FILE_RESULT result ${m.result} 越界（0..6）"
        }
        val detail = m.detail.toByteArray(Charsets.UTF_8)
        check(detail.size <= 255) { "SYNC_FILE_RESULT detail ${detail.size} 字节超上限 255" }
        return u32(m.sessionId) + u32(m.xferId) + byteArrayOf(m.result.toByte(), detail.size.toByte()) + detail
    }

    private fun decodeSyncFileResult(p: ByteArray): FtMessage.SyncFileResult {
        requireMin(p, 10)
        val result = p[8].toInt() and 0xFF
        if (!ProtocolConsts.Sync.FileResult.isValid(result)) {
            throw ProtocolException("SYNC_FILE_RESULT result $result 越界（0..6）")
        }
        val detailLen = p[9].toInt() and 0xFF
        requireLen(p, 10 + detailLen)
        return FtMessage.SyncFileResult(
            sessionId = readU32(p, 0),
            xferId = readU32(p, 4),
            result = result,
            detail = String(p, 10, detailLen, Charsets.UTF_8),
        )
    }

    private fun encodeSyncEnd(m: FtMessage.SyncEnd): ByteArray {
        check(ProtocolConsts.Sync.EndResult.isValid(m.result)) { "SYNC_END result ${m.result} 越界（0..3）" }
        listOf(m.added, m.updated, m.deleted, m.conflicts, m.failed).forEach { value ->
            check(value in 0..0xFFFFFFFFL) { "SYNC_END 统计 $value 越界（u32）" }
        }
        return u32(m.sessionId) + byteArrayOf(m.result.toByte()) +
            u32(m.added.toInt()) + u32(m.updated.toInt()) + u32(m.deleted.toInt()) +
            u32(m.conflicts.toInt()) + u32(m.failed.toInt())
    }

    private fun decodeSyncEnd(p: ByteArray): FtMessage.SyncEnd {
        requireLen(p, 25)
        val result = p[4].toInt() and 0xFF
        if (!ProtocolConsts.Sync.EndResult.isValid(result)) {
            throw ProtocolException("SYNC_END result $result 越界（0..3）")
        }
        return FtMessage.SyncEnd(
            sessionId = readU32(p, 0),
            result = result,
            added = readU32(p, 5).toLong() and 0xFFFFFFFFL,
            updated = readU32(p, 9).toLong() and 0xFFFFFFFFL,
            deleted = readU32(p, 13).toLong() and 0xFFFFFFFFL,
            conflicts = readU32(p, 17).toLong() and 0xFFFFFFFFL,
            failed = readU32(p, 21).toLong() and 0xFFFFFFFFL,
        )
    }

    // ---------- FOLDER_*（协议 v1.11/0.36.0，docs/protocol.md §4） ----------

    // ---------- LAN_INFO（协议 v1.12/0.37.0，docs/protocol.md §4） ----------

    /**
     * LAN_INFO 编码：[flags][port:u16][pcId:16B][nameLen][name][addrCount][ipv4 4B×n]。
     * flags 保留位非 0、未监听时 port/地址非空、监听中无地址或 port=0 均为编码错误。
     */
    private fun encodeLanInfo(m: FtMessage.LanInfo): ByteArray {
        val allowed = ProtocolConsts.Lan.FLAG_LISTENING or ProtocolConsts.Lan.FLAG_PAIRING_ENABLED
        check(m.flags and allowed.inv() == 0) {
            "LAN_INFO flags 保留位非 0: 0x${m.flags.toString(16)}"
        }
        val listening = m.flags and ProtocolConsts.Lan.FLAG_LISTENING != 0
        if (listening) {
            check(m.port in 1..0xFFFF) { "LAN_INFO 监听中 port ${m.port} 越界（1..65535）" }
            check(m.addresses.size in 1..ProtocolConsts.Lan.MAX_ADDRESSES) {
                "LAN_INFO 地址数 ${m.addresses.size} 越界（监听中 1..${ProtocolConsts.Lan.MAX_ADDRESSES}）"
            }
        } else {
            check(m.port == 0 && m.addresses.isEmpty()) {
                "LAN_INFO 未监听时 port 必须为 0 且地址为空"
            }
        }
        val pcId = hexTo16(m.pcId, "LAN_INFO pcId")
        val name = m.name.toByteArray(Charsets.UTF_8)
        check(name.size <= ProtocolConsts.Lan.MAX_NAME_BYTES) {
            "LAN_INFO 名称 ${name.size} 字节超上限 ${ProtocolConsts.Lan.MAX_NAME_BYTES}"
        }
        val addrs = m.addresses.map { ipv4ToBytes(it, "LAN_INFO address") }
        val out = ByteArray(21 + name.size + 4 * addrs.size)
        out[0] = m.flags.toByte()
        out[1] = (m.port and 0xFF).toByte()
        out[2] = ((m.port shr 8) and 0xFF).toByte()
        pcId.copyInto(out, 3)
        out[19] = name.size.toByte()
        name.copyInto(out, 20)
        out[20 + name.size] = addrs.size.toByte()
        addrs.forEachIndexed { i, addr -> addr.copyInto(out, 21 + name.size + i * 4) }
        return out
    }

    private fun decodeLanInfo(p: ByteArray): FtMessage.LanInfo {
        requireMin(p, 21)
        val flags = p[0].toInt() and 0xFF
        val allowed = ProtocolConsts.Lan.FLAG_LISTENING or ProtocolConsts.Lan.FLAG_PAIRING_ENABLED
        if (flags and allowed.inv() != 0) {
            throw ProtocolException("LAN_INFO flags 保留位非 0: 0x${flags.toString(16)}")
        }
        val port = readU16(p, 1)
        val nameLen = p[19].toInt() and 0xFF
        if (nameLen > ProtocolConsts.Lan.MAX_NAME_BYTES) {
            throw ProtocolException("LAN_INFO nameLen $nameLen 超上限 ${ProtocolConsts.Lan.MAX_NAME_BYTES}")
        }
        if (p.size < 21 + nameLen) throw ProtocolException("LAN_INFO 载荷在 addrCount 前截断")
        val count = p[20 + nameLen].toInt() and 0xFF
        if (count > ProtocolConsts.Lan.MAX_ADDRESSES) {
            throw ProtocolException("LAN_INFO addrCount $count 超上限 ${ProtocolConsts.Lan.MAX_ADDRESSES}")
        }
        if (p.size != 21 + nameLen + count * 4) {
            throw ProtocolException("LAN_INFO 载荷长度 ${p.size} ≠ 期望 ${21 + nameLen + count * 4}")
        }
        val listening = flags and ProtocolConsts.Lan.FLAG_LISTENING != 0
        if (listening) {
            if (port == 0) throw ProtocolException("LAN_INFO 监听中 port 不能为 0")
            if (count == 0) throw ProtocolException("LAN_INFO 监听中至少需要 1 个地址")
        } else if (port != 0 || count != 0) {
            throw ProtocolException("LAN_INFO 未监听时 port 必须为 0 且地址为空")
        }
        val addresses = List(count) { bytesToIpv4(p, 21 + nameLen + it * 4) }
        return FtMessage.LanInfo(
            flags = flags,
            port = port,
            pcId = bytesToHex(p.copyOfRange(3, 3 + ProtocolConsts.Lan.PC_ID_BYTES)),
            name = String(p, 20, nameLen, Charsets.UTF_8),
            addresses = addresses,
        )
    }

    /** 严格解析点分 IPv4（4 段 0..255）；产出 4B。 */
    private fun ipv4ToBytes(value: String, what: String): ByteArray {
        val parts = value.split('.')
        require(parts.size == 4) { "$what 不是点分 IPv4: $value" }
        return ByteArray(4) { i ->
            val part = parts[i]
            require(part.isNotEmpty() && part.length <= 3 && part.all { it in '0'..'9' }) {
                "$what 不是点分 IPv4: $value"
            }
            val n = part.toInt()
            require(n in 0..255) { "$what 不是点分 IPv4: $value" }
            n.toByte()
        }
    }

    private fun bytesToIpv4(p: ByteArray, offset: Int): String =
        "${p[offset].toInt() and 0xFF}.${p[offset + 1].toInt() and 0xFF}." +
            "${p[offset + 2].toInt() and 0xFF}.${p[offset + 3].toInt() and 0xFF}"

    private fun encodeFolderSync(m: FtMessage.FolderSync): ByteArray {
        check(m.roots.size <= ProtocolConsts.Folder.MAX_ROOTS) {
            "FOLDER_SYNC 条目数 ${m.roots.size} 越界（≤${ProtocolConsts.Folder.MAX_ROOTS}）"
        }
        val out = java.io.ByteArrayOutputStream()
        out.write(m.roots.size)
        for (root in m.roots) {
            val name = root.name.toByteArray(Charsets.UTF_8)
            val path = root.path.toByteArray(Charsets.UTF_8)
            check(name.size <= ProtocolConsts.Folder.ROOT_NAME_MAX_BYTES) {
                "FOLDER_SYNC 名称 ${name.size} 字节超上限 ${ProtocolConsts.Folder.ROOT_NAME_MAX_BYTES}"
            }
            check(path.size <= ProtocolConsts.Folder.ROOT_PATH_MAX_BYTES) {
                "FOLDER_SYNC 路径 ${path.size} 字节超上限 ${ProtocolConsts.Folder.ROOT_PATH_MAX_BYTES}"
            }
            check(root.itemCount in 0..0xFFFF) { "FOLDER_SYNC itemCount ${root.itemCount} 越界（0..65535）" }
            val id = hexTo16(root.id, "FOLDER_SYNC rootId")
            out.write(id, 0, id.size)
            var flags = 0
            if (root.available) flags = flags or ProtocolConsts.Folder.ROOT_FLAG_AVAILABLE
            if (root.writable) flags = flags or ProtocolConsts.Folder.ROOT_FLAG_WRITABLE
            if (root.syncReady) flags = flags or ProtocolConsts.Folder.ROOT_FLAG_SYNC_READY
            out.write(flags)
            out.write(name.size)
            out.write(name, 0, name.size)
            writeU16(out, path.size)
            out.write(path, 0, path.size)
            writeU16(out, root.itemCount)
        }
        return out.toByteArray()
    }

    private fun decodeFolderSync(p: ByteArray): FtMessage.FolderSync {
        requireMin(p, 1)
        val count = p[0].toInt() and 0xFF
        if (count > ProtocolConsts.Folder.MAX_ROOTS) {
            throw ProtocolException("FOLDER_SYNC 条目数 $count 越界（≤${ProtocolConsts.Folder.MAX_ROOTS}）")
        }
        val roots = ArrayList<FtMessage.FolderRoot>(count)
        var i = 1
        for (n in 0 until count) {
            if (p.size - i < ProtocolConsts.Folder.ROOT_ID_BYTES + 2) {
                throw ProtocolException("FOLDER_SYNC 条目 $n 截断（id/flags/nameLen）")
            }
            val id = bytesToHex(p.copyOfRange(i, i + ProtocolConsts.Folder.ROOT_ID_BYTES))
            i += ProtocolConsts.Folder.ROOT_ID_BYTES
            val flags = p[i].toInt() and 0xFF
            i += 1
            if (flags and 0xF8 != 0) throw ProtocolException("FOLDER_SYNC 条目 $n flags 保留位非 0: 0x${flags.toString(16)}")
            val nameLen = p[i].toInt() and 0xFF
            i += 1
            if (nameLen > ProtocolConsts.Folder.ROOT_NAME_MAX_BYTES) {
                throw ProtocolException(
                    "FOLDER_SYNC 条目 $n nameLen $nameLen 超上限 ${ProtocolConsts.Folder.ROOT_NAME_MAX_BYTES}"
                )
            }
            if (p.size - i < nameLen) throw ProtocolException("FOLDER_SYNC 条目 $n name 截断")
            val name = String(p, i, nameLen, Charsets.UTF_8)
            i += nameLen
            if (p.size - i < 2) throw ProtocolException("FOLDER_SYNC 条目 $n 缺少 pathLen")
            val pathLen = readU16(p, i)
            i += 2
            if (pathLen > ProtocolConsts.Folder.ROOT_PATH_MAX_BYTES) {
                throw ProtocolException(
                    "FOLDER_SYNC 条目 $n pathLen $pathLen 超上限 ${ProtocolConsts.Folder.ROOT_PATH_MAX_BYTES}"
                )
            }
            if (p.size - i < pathLen) throw ProtocolException("FOLDER_SYNC 条目 $n path 截断")
            val path = String(p, i, pathLen, Charsets.UTF_8)
            i += pathLen
            if (p.size - i < 2) throw ProtocolException("FOLDER_SYNC 条目 $n 缺少 itemCount")
            val itemCount = readU16(p, i)
            i += 2
            roots.add(
                FtMessage.FolderRoot(
                    id = id,
                    available = flags and ProtocolConsts.Folder.ROOT_FLAG_AVAILABLE != 0,
                    name = name,
                    path = path,
                    itemCount = itemCount,
                    writable = flags and ProtocolConsts.Folder.ROOT_FLAG_WRITABLE != 0,
                    syncReady = flags and ProtocolConsts.Folder.ROOT_FLAG_SYNC_READY != 0,
                )
            )
        }
        if (i != p.size) throw ProtocolException("FOLDER_SYNC 载荷尾部多余 ${p.size - i} 字节")
        return FtMessage.FolderSync(roots)
    }

    private fun encodeFolderListRequest(m: FtMessage.FolderListRequest): ByteArray {
        val path = encodeRelPath(m.path, "FOLDER_LIST_REQ")
        return u16(m.reqId) + hexTo16(m.rootId, "FOLDER_LIST_REQ rootId") +
            u16(m.startIndex) + u16(path.size) + path
    }

    private fun decodeFolderListRequest(p: ByteArray): FtMessage.FolderListRequest {
        val fixedLen = 2 + ProtocolConsts.Folder.ROOT_ID_BYTES + 2 + 2
        if (p.size < fixedLen) throw ProtocolException("FOLDER_LIST_REQ 载荷过短")
        val pathLen = readU16(p, 2 + ProtocolConsts.Folder.ROOT_ID_BYTES + 2)
        if (pathLen > ProtocolConsts.Folder.MAX_REL_PATH_BYTES) {
            throw ProtocolException(
                "FOLDER_LIST_REQ pathLen $pathLen 超上限 ${ProtocolConsts.Folder.MAX_REL_PATH_BYTES}"
            )
        }
        if (p.size != fixedLen + pathLen) {
            throw ProtocolException("FOLDER_LIST_REQ 载荷长度 ${p.size} ≠ 期望 ${fixedLen + pathLen}")
        }
        return FtMessage.FolderListRequest(
            reqId = readU16(p, 0),
            rootId = bytesToHex(p.copyOfRange(2, 2 + ProtocolConsts.Folder.ROOT_ID_BYTES)),
            startIndex = readU16(p, 2 + ProtocolConsts.Folder.ROOT_ID_BYTES),
            path = String(p, fixedLen, pathLen, Charsets.UTF_8),
        )
    }

    private fun encodeFolderList(m: FtMessage.FolderList): ByteArray {
        check(m.entries.size <= ProtocolConsts.Folder.MAX_ENTRIES_PER_FRAME) {
            "FOLDER_LIST 条目数 ${m.entries.size} 超上限 ${ProtocolConsts.Folder.MAX_ENTRIES_PER_FRAME}"
        }
        check(ProtocolConsts.Folder.ListResult.isValid(m.result)) {
            "FOLDER_LIST result ${m.result} 越界（0..4）"
        }
        check(m.flags and ProtocolConsts.Folder.LIST_FLAG_TRUNCATED.inv() == 0) {
            "FOLDER_LIST flags 保留位非 0: 0x${m.flags.toString(16)}"
        }
        check(m.total in 0..ProtocolConsts.Folder.MAX_ENTRIES) {
            "FOLDER_LIST total ${m.total} 超上限 ${ProtocolConsts.Folder.MAX_ENTRIES}"
        }
        val out = java.io.ByteArrayOutputStream()
        val rootId = hexTo16(m.rootId, "FOLDER_LIST rootId")
        out.write(u16(m.reqId), 0, 2)
        out.write(rootId, 0, rootId.size)
        out.write(u16(m.startIndex), 0, 2)
        out.write(u16(m.total), 0, 2)
        out.write(u16(m.entries.size), 0, 2)
        out.write(m.result)
        out.write(m.flags)
        for (entry in m.entries) {
            val name = entry.name.toByteArray(Charsets.UTF_8)
            check(name.size in 1..ProtocolConsts.Folder.ENTRY_NAME_MAX_BYTES) {
                "FOLDER_LIST 名称 ${name.size} 字节越界（1..${ProtocolConsts.Folder.ENTRY_NAME_MAX_BYTES}）"
            }
            val allowed = ProtocolConsts.Folder.ENTRY_FLAG_DIR or ProtocolConsts.Folder.ENTRY_FLAG_THUMB or
                ProtocolConsts.Folder.ENTRY_FLAG_PREVIEW_IMAGE or ProtocolConsts.Folder.ENTRY_FLAG_PREVIEW_TEXT
            check(entry.flags and allowed.inv() == 0) {
                "FOLDER_LIST 条目 flags 保留位非 0: 0x${entry.flags.toString(16)}"
            }
            out.write(name.size)
            out.write(name, 0, name.size)
            out.write(entry.flags)
            out.write(u64(entry.size), 0, 8)
            out.write(u32(entry.mtimeSec.toInt()), 0, 4)
            val thumb = hexTo16(entry.thumbId, "FOLDER_LIST thumbId")
            out.write(thumb, 0, thumb.size)
        }
        val payload = out.toByteArray()
        check(payload.size <= ProtocolConsts.MAX_PAYLOAD) {
            "FOLDER_LIST payload ${payload.size} 超上限 ${ProtocolConsts.MAX_PAYLOAD}"
        }
        return payload
    }

    private fun decodeFolderList(p: ByteArray): FtMessage.FolderList {
        val headerLen = 2 + ProtocolConsts.Folder.ROOT_ID_BYTES + 2 + 2 + 2 + 1 + 1
        if (p.size < headerLen) throw ProtocolException("FOLDER_LIST 载荷过短")
        val count = readU16(p, 2 + ProtocolConsts.Folder.ROOT_ID_BYTES + 2 + 2)
        if (count > ProtocolConsts.Folder.MAX_ENTRIES_PER_FRAME) {
            throw ProtocolException("FOLDER_LIST 条目数 $count 超上限 ${ProtocolConsts.Folder.MAX_ENTRIES_PER_FRAME}")
        }
        val result = p[headerLen - 2].toInt() and 0xFF
        val flags = p[headerLen - 1].toInt() and 0xFF
        if (!ProtocolConsts.Folder.ListResult.isValid(result)) {
            throw ProtocolException("FOLDER_LIST result $result 越界（0..4）")
        }
        if (flags and ProtocolConsts.Folder.LIST_FLAG_TRUNCATED.inv() != 0) {
            throw ProtocolException("FOLDER_LIST flags 保留位非 0: 0x${flags.toString(16)}")
        }
        val total = readU16(p, 2 + ProtocolConsts.Folder.ROOT_ID_BYTES + 2)
        if (total > ProtocolConsts.Folder.MAX_ENTRIES) {
            throw ProtocolException("FOLDER_LIST total $total 超上限 ${ProtocolConsts.Folder.MAX_ENTRIES}")
        }
        val entries = ArrayList<FtMessage.FolderEntry>(count)
        var i = headerLen
        val allowed = ProtocolConsts.Folder.ENTRY_FLAG_DIR or ProtocolConsts.Folder.ENTRY_FLAG_THUMB or
            ProtocolConsts.Folder.ENTRY_FLAG_PREVIEW_IMAGE or ProtocolConsts.Folder.ENTRY_FLAG_PREVIEW_TEXT
        for (n in 0 until count) {
            if (p.size - i < 1) throw ProtocolException("FOLDER_LIST 条目 $n 缺少 nameLen")
            val nameLen = p[i].toInt() and 0xFF
            i += 1
            if (nameLen !in 1..ProtocolConsts.Folder.ENTRY_NAME_MAX_BYTES) {
                throw ProtocolException(
                    "FOLDER_LIST 条目 $n nameLen $nameLen 越界（1..${ProtocolConsts.Folder.ENTRY_NAME_MAX_BYTES}）"
                )
            }
            val fixedEntry = 1 + 8 + 4 + ProtocolConsts.Folder.THUMB_ID_BYTES
            if (p.size - i < nameLen + fixedEntry) throw ProtocolException("FOLDER_LIST 条目 $n 截断")
            val name = String(p, i, nameLen, Charsets.UTF_8)
            i += nameLen
            val entryFlags = p[i].toInt() and 0xFF
            i += 1
            if (entryFlags and allowed.inv() != 0) {
                throw ProtocolException(
                    "FOLDER_LIST 条目 $n flags 保留位非 0: 0x${entryFlags.toString(16)}"
                )
            }
            val size = readU64(p, i)
            i += 8
            val mtime = readU32(p, i)
            i += 4
            val thumbId = bytesToHex(p.copyOfRange(i, i + ProtocolConsts.Folder.THUMB_ID_BYTES))
            i += ProtocolConsts.Folder.THUMB_ID_BYTES
            entries.add(FtMessage.FolderEntry(name, entryFlags, size, mtime.toLong() and 0xFFFFFFFFL, thumbId))
        }
        if (i != p.size) throw ProtocolException("FOLDER_LIST 载荷尾部多余 ${p.size - i} 字节")
        return FtMessage.FolderList(
            reqId = readU16(p, 0),
            rootId = bytesToHex(p.copyOfRange(2, 2 + ProtocolConsts.Folder.ROOT_ID_BYTES)),
            startIndex = readU16(p, 2 + ProtocolConsts.Folder.ROOT_ID_BYTES),
            total = total,
            result = result,
            flags = flags,
            entries = entries,
        )
    }

    private fun encodeFolderAction(m: FtMessage.FolderAction): ByteArray {
        check(ProtocolConsts.Folder.Action.isValidRequest(m.action)) {
            "FOLDER_ACTION action ${m.action} 越界（1..4）"
        }
        val path = encodeRelPath(m.path, "FOLDER_ACTION")
        return u16(m.reqId) + hexTo16(m.rootId, "FOLDER_ACTION rootId") +
            byteArrayOf(m.action.toByte()) + u16(path.size) + path
    }

    private fun decodeFolderAction(p: ByteArray): FtMessage.FolderAction {
        val fixedLen = 2 + ProtocolConsts.Folder.ROOT_ID_BYTES + 1 + 2
        if (p.size < fixedLen) throw ProtocolException("FOLDER_ACTION 载荷过短")
        val action = p[2 + ProtocolConsts.Folder.ROOT_ID_BYTES].toInt() and 0xFF
        if (!ProtocolConsts.Folder.Action.isValidRequest(action)) {
            throw ProtocolException("FOLDER_ACTION action $action 越界（1..4）")
        }
        val pathLen = readU16(p, 2 + ProtocolConsts.Folder.ROOT_ID_BYTES + 1)
        if (pathLen > ProtocolConsts.Folder.MAX_REL_PATH_BYTES) {
            throw ProtocolException("FOLDER_ACTION pathLen $pathLen 超上限 ${ProtocolConsts.Folder.MAX_REL_PATH_BYTES}")
        }
        if (p.size != fixedLen + pathLen) {
            throw ProtocolException("FOLDER_ACTION 载荷长度 ${p.size} ≠ 期望 ${fixedLen + pathLen}")
        }
        return FtMessage.FolderAction(
            reqId = readU16(p, 0),
            rootId = bytesToHex(p.copyOfRange(2, 2 + ProtocolConsts.Folder.ROOT_ID_BYTES)),
            action = action,
            path = String(p, fixedLen, pathLen, Charsets.UTF_8),
        )
    }

    private fun encodeFolderResult(m: FtMessage.FolderResult): ByteArray {
        check(ProtocolConsts.Folder.Action.isValidResultAction(m.action)) {
            "FOLDER_RESULT action ${m.action} 越界（1..5）"
        }
        check(ProtocolConsts.Folder.Result.isValid(m.result)) {
            "FOLDER_RESULT result ${m.result} 越界（0..6）"
        }
        return u16(m.reqId) + byteArrayOf(m.action.toByte(), m.result.toByte())
    }

    private fun decodeFolderResult(p: ByteArray): FtMessage.FolderResult {
        requireLen(p, 4)
        val action = p[2].toInt() and 0xFF
        val result = p[3].toInt() and 0xFF
        if (!ProtocolConsts.Folder.Action.isValidResultAction(action)) {
            throw ProtocolException("FOLDER_RESULT action $action 越界（1..5）")
        }
        if (!ProtocolConsts.Folder.Result.isValid(result)) {
            throw ProtocolException("FOLDER_RESULT result $result 越界（0..6）")
        }
        return FtMessage.FolderResult(readU16(p, 0), action, result)
    }

    private fun encodeFolderThumb(m: FtMessage.FolderThumb): ByteArray {
        check(m.data.size in 1..ProtocolConsts.Folder.THUMB_CHUNK_DATA_BYTES) {
            "FOLDER_THUMB 数据块 ${m.data.size} 字节越界（1..${ProtocolConsts.Folder.THUMB_CHUNK_DATA_BYTES}）"
        }
        return hexTo16(m.thumbId, "FOLDER_THUMB thumbId") +
            byteArrayOf(if (m.fin) 0x01 else 0x00) + m.data
    }

    private fun decodeFolderThumb(p: ByteArray): FtMessage.FolderThumb {
        requireMin(p, ProtocolConsts.Folder.THUMB_ID_BYTES + 1)
        val flags = p[ProtocolConsts.Folder.THUMB_ID_BYTES].toInt() and 0xFF
        if (flags and 0x01.inv() != 0) {
            throw ProtocolException("FOLDER_THUMB flags 保留位非 0: 0x${flags.toString(16)}")
        }
        return FtMessage.FolderThumb(
            thumbId = bytesToHex(p.copyOfRange(0, ProtocolConsts.Folder.THUMB_ID_BYTES)),
            fin = flags and 0x01 != 0,
            data = p.copyOfRange(ProtocolConsts.Folder.THUMB_ID_BYTES + 1, p.size),
        )
    }

    private fun encodeFolderPreviewRequest(m: FtMessage.FolderPreviewRequest): ByteArray {
        check(ProtocolConsts.Folder.PreviewKind.isValid(m.kind)) {
            "FOLDER_PREVIEW_REQ kind ${m.kind} 越界（1..2）"
        }
        val path = encodeRelPath(m.path, "FOLDER_PREVIEW_REQ")
        return u16(m.reqId) + hexTo16(m.rootId, "FOLDER_PREVIEW_REQ rootId") +
            byteArrayOf(m.kind.toByte()) + u16(path.size) + path
    }

    private fun decodeFolderPreviewRequest(p: ByteArray): FtMessage.FolderPreviewRequest {
        val fixedLen = 2 + ProtocolConsts.Folder.ROOT_ID_BYTES + 1 + 2
        if (p.size < fixedLen) throw ProtocolException("FOLDER_PREVIEW_REQ 载荷过短")
        val kind = p[2 + ProtocolConsts.Folder.ROOT_ID_BYTES].toInt() and 0xFF
        if (!ProtocolConsts.Folder.PreviewKind.isValid(kind)) {
            throw ProtocolException("FOLDER_PREVIEW_REQ kind $kind 越界（1..2）")
        }
        val pathLen = readU16(p, 2 + ProtocolConsts.Folder.ROOT_ID_BYTES + 1)
        if (pathLen > ProtocolConsts.Folder.MAX_REL_PATH_BYTES) {
            throw ProtocolException(
                "FOLDER_PREVIEW_REQ pathLen $pathLen 超上限 ${ProtocolConsts.Folder.MAX_REL_PATH_BYTES}"
            )
        }
        if (p.size != fixedLen + pathLen) {
            throw ProtocolException("FOLDER_PREVIEW_REQ 载荷长度 ${p.size} ≠ 期望 ${fixedLen + pathLen}")
        }
        return FtMessage.FolderPreviewRequest(
            reqId = readU16(p, 0),
            rootId = bytesToHex(p.copyOfRange(2, 2 + ProtocolConsts.Folder.ROOT_ID_BYTES)),
            kind = kind,
            path = String(p, fixedLen, pathLen, Charsets.UTF_8),
        )
    }

    private fun encodeFolderPreview(m: FtMessage.FolderPreview): ByteArray {
        check(ProtocolConsts.Folder.PreviewKind.isValid(m.kind)) {
            "FOLDER_PREVIEW kind ${m.kind} 越界（1..2）"
        }
        val maxTotal = ProtocolConsts.Folder.PreviewKind.maxTotalFor(m.kind)
        check(m.total in 1..maxTotal) {
            "FOLDER_PREVIEW total ${m.total} 越界（1..$maxTotal）"
        }
        check(m.data.size in 1..ProtocolConsts.Folder.PREVIEW_CHUNK_DATA_BYTES) {
            "FOLDER_PREVIEW 数据块 ${m.data.size} 字节越界（1..${ProtocolConsts.Folder.PREVIEW_CHUNK_DATA_BYTES}）"
        }
        check(m.data.size <= m.total) { "FOLDER_PREVIEW 数据块 ${m.data.size} > total ${m.total}" }
        val flags = (if (m.fin) ProtocolConsts.Folder.PREVIEW_FLAG_FIN else 0) or
            (if (m.truncated) ProtocolConsts.Folder.PREVIEW_FLAG_TRUNCATED else 0)
        return u16(m.reqId) + byteArrayOf(m.kind.toByte()) + u32(m.total) +
            byteArrayOf(flags.toByte()) + m.data
    }

    private fun decodeFolderPreview(p: ByteArray): FtMessage.FolderPreview {
        requireMin(p, 8)
        val kind = p[2].toInt() and 0xFF
        if (!ProtocolConsts.Folder.PreviewKind.isValid(kind)) {
            throw ProtocolException("FOLDER_PREVIEW kind $kind 越界（1..2）")
        }
        val total = readU32(p, 3)
        val maxTotal = ProtocolConsts.Folder.PreviewKind.maxTotalFor(kind)
        if (total !in 1..maxTotal) {
            throw ProtocolException("FOLDER_PREVIEW total $total 越界（1..$maxTotal）")
        }
        val flags = p[7].toInt() and 0xFF
        val allowed = ProtocolConsts.Folder.PREVIEW_FLAG_FIN or ProtocolConsts.Folder.PREVIEW_FLAG_TRUNCATED
        if (flags and allowed.inv() != 0) {
            throw ProtocolException("FOLDER_PREVIEW flags 保留位非 0: 0x${flags.toString(16)}")
        }
        val data = p.copyOfRange(8, p.size)
        if (data.size !in 1..ProtocolConsts.Folder.PREVIEW_CHUNK_DATA_BYTES) {
            throw ProtocolException(
                "FOLDER_PREVIEW 数据块 ${data.size} 字节越界（1..${ProtocolConsts.Folder.PREVIEW_CHUNK_DATA_BYTES}）"
            )
        }
        if (data.size > total) throw ProtocolException("FOLDER_PREVIEW 数据块 ${data.size} > total $total")
        return FtMessage.FolderPreview(
            reqId = readU16(p, 0),
            kind = kind,
            total = total,
            fin = flags and ProtocolConsts.Folder.PREVIEW_FLAG_FIN != 0,
            truncated = flags and ProtocolConsts.Folder.PREVIEW_FLAG_TRUNCATED != 0,
            data = data,
        )
    }

    private fun encodeRelPath(path: String, what: String): ByteArray {
        val bytes = path.toByteArray(Charsets.UTF_8)
        check(bytes.size <= ProtocolConsts.Folder.MAX_REL_PATH_BYTES) {
            "$what 相对路径 ${bytes.size} 字节超上限 ${ProtocolConsts.Folder.MAX_REL_PATH_BYTES}"
        }
        return bytes
    }

    private fun u16(value: Int): ByteArray =
        ByteBuffer.allocate(2).order(ByteOrder.LITTLE_ENDIAN).putShort(value.toShort()).array()

    private fun u32(value: Int): ByteArray =
        ByteBuffer.allocate(4).order(ByteOrder.LITTLE_ENDIAN).putInt(value).array()

    private fun u64(value: Long): ByteArray =
        ByteBuffer.allocate(8).order(ByteOrder.LITTLE_ENDIAN).putLong(value).array()

    private fun readU16(p: ByteArray, offset: Int): Int =
        ByteBuffer.wrap(p, offset, 2).order(ByteOrder.LITTLE_ENDIAN).short.toInt() and 0xFFFF

    private fun readU32(p: ByteArray, offset: Int): Int =
        ByteBuffer.wrap(p, offset, 4).order(ByteOrder.LITTLE_ENDIAN).int

    private fun readU64(p: ByteArray, offset: Int): Long =
        ByteBuffer.wrap(p, offset, 8).order(ByteOrder.LITTLE_ENDIAN).long

    private fun writeU16(out: java.io.ByteArrayOutputStream, value: Int) {
        out.write(value and 0xFF)
        out.write((value shr 8) and 0xFF)
    }

    private fun fragment(fin: Boolean, data: ByteArray): ByteArray {
        val payload = ByteArray(1 + data.size)
        payload[0] = if (fin) 0x01 else 0x00
        data.copyInto(payload, 1)
        return payload
    }

    /**
     * CLIPBOARD_IMAGE 编码：[id:u32][total:u32][flags][data ≤4087B]（协议 v1.8/0.30.0）。
     * total 越界 / 数据块超上限均为编码错误（与 TASKBAR_ICON 同风格）。
     */
    private fun encodeClipboardImage(m: FtMessage.ClipboardImage): ByteArray {
        check(m.total in 1..ProtocolConsts.ClipboardImage.MAX_TOTAL_BYTES) {
            "CLIPBOARD_IMAGE total ${m.total} 越界（1..${ProtocolConsts.ClipboardImage.MAX_TOTAL_BYTES}）"
        }
        check(m.data.size <= ProtocolConsts.ClipboardImage.MAX_CHUNK_DATA_BYTES) {
            "CLIPBOARD_IMAGE 数据块 ${m.data.size} 字节超上限 ${ProtocolConsts.ClipboardImage.MAX_CHUNK_DATA_BYTES}"
        }
        return ByteBuffer.allocate(9 + m.data.size).order(ByteOrder.LITTLE_ENDIAN)
            .putInt(m.id)
            .putInt(m.total)
            .put(if (m.fin) 0x01 else 0x00)
            .put(m.data)
            .array()
    }

    /**
     * CLIPBOARD_PASTE 编码：[id:u32][kind][total:u32][flags][data ≤4086B]（协议 v1.9/0.31.0）。
     * id=0 / kind 越界 / total 越界（按 kind）/ 数据块超上限均为编码错误（与 CLIPBOARD_IMAGE 同风格）。
     */
    private fun encodeClipboardPaste(m: FtMessage.ClipboardPaste): ByteArray {
        check(m.id > 0) { "CLIPBOARD_PASTE id ${m.id} 非法（必须 >0）" }
        check(ProtocolConsts.ClipboardPaste.isValidKind(m.kind)) {
            "CLIPBOARD_PASTE kind ${m.kind} 越界（1..2）"
        }
        val maxTotal = ProtocolConsts.ClipboardPaste.maxTotalFor(m.kind)
        check(m.total in 1..maxTotal) {
            "CLIPBOARD_PASTE total ${m.total} 越界（1..$maxTotal，kind=${m.kind}）"
        }
        check(m.data.size <= ProtocolConsts.ClipboardPaste.MAX_CHUNK_DATA_BYTES) {
            "CLIPBOARD_PASTE 数据块 ${m.data.size} 字节超上限 ${ProtocolConsts.ClipboardPaste.MAX_CHUNK_DATA_BYTES}"
        }
        return ByteBuffer.allocate(10 + m.data.size).order(ByteOrder.LITTLE_ENDIAN)
            .putInt(m.id)
            .put(m.kind.toByte())
            .putInt(m.total)
            .put(if (m.fin) 0x01 else 0x00)
            .put(m.data)
            .array()
    }

    /**
     * MSG_TEXT 编码：[id:u64][sentAt:u64][total:u32][flags][data]（协议 v2.0/0.40.0）。
     * id 非 0；total 1..16384；data ≤4070B 且不超过 total；flags bit0=FIN。
     */
    private fun encodeMsgText(m: FtMessage.MsgText): ByteArray {
        check(m.id > 0) { "MSG_TEXT id 必须为正" }
        check(m.total in 1..ProtocolConsts.Message.MAX_TEXT_BYTES) {
            "MSG_TEXT total ${m.total} 越界（1..${ProtocolConsts.Message.MAX_TEXT_BYTES}）"
        }
        check(m.data.size <= ProtocolConsts.Message.MAX_TEXT_CHUNK_BYTES) {
            "MSG_TEXT 数据块 ${m.data.size} 字节超上限 ${ProtocolConsts.Message.MAX_TEXT_CHUNK_BYTES}"
        }
        check(m.data.size <= m.total) { "MSG_TEXT 数据块 ${m.data.size} 超过 total ${m.total}" }
        return ByteBuffer.allocate(21 + m.data.size).order(ByteOrder.LITTLE_ENDIAN)
            .putLong(m.id)
            .putLong(m.sentAtMs)
            .putInt(m.total)
            .put(if (m.fin) ProtocolConsts.Message.FLAG_FIN.toByte() else 0)
            .put(m.data)
            .array()
    }

    private fun decodeMsgText(p: ByteArray): FtMessage {
        requireMin(p, 21)
        val bb = ByteBuffer.wrap(p).order(ByteOrder.LITTLE_ENDIAN)
        val id = bb.long
        if (id <= 0) throw ProtocolException("MSG_TEXT id 必须为正")
        val sentAt = bb.long
        val total = bb.int
        if (total !in 1..ProtocolConsts.Message.MAX_TEXT_BYTES) {
            throw ProtocolException("MSG_TEXT total $total 越界（1..16384）")
        }
        val flags = bb.get().toInt() and 0xFF
        val data = p.copyOfRange(21, p.size)
        if (data.size > ProtocolConsts.Message.MAX_TEXT_CHUNK_BYTES || data.size > total) {
            throw ProtocolException("MSG_TEXT 数据块 ${data.size} 非法（total=$total）")
        }
        return FtMessage.MsgText(
            id = id,
            sentAtMs = sentAt,
            total = total,
            fin = flags and ProtocolConsts.Message.FLAG_FIN != 0,
            data = data,
        )
    }

    /** MSG_DELIVERED 编码：[count][id:u64 × count]；count 1..32，id 非 0。 */
    private fun encodeMsgDelivered(m: FtMessage.MsgDelivered): ByteArray {
        check(m.ids.size in 1..ProtocolConsts.Message.MAX_DELIVERED_PER_FRAME) {
            "MSG_DELIVERED 数量 ${m.ids.size} 越界（1..32）"
        }
        val p = ByteBuffer.allocate(1 + m.ids.size * 8).order(ByteOrder.LITTLE_ENDIAN)
            .put(m.ids.size.toByte())
        for (id in m.ids) {
            check(id > 0) { "MSG_DELIVERED id 必须为正" }
            p.putLong(id)
        }
        return p.array()
    }

    private fun decodeMsgDelivered(p: ByteArray): FtMessage {
        requireMin(p, 1)
        val count = p[0].toInt() and 0xFF
        if (count !in 1..ProtocolConsts.Message.MAX_DELIVERED_PER_FRAME) {
            throw ProtocolException("MSG_DELIVERED 数量 $count 越界（1..32）")
        }
        requireLen(p, 1 + count * 8)
        val bb = ByteBuffer.wrap(p, 1, count * 8).order(ByteOrder.LITTLE_ENDIAN)
        val ids = ArrayList<Long>(count)
        repeat(count) {
            val id = bb.long
            if (id <= 0) throw ProtocolException("MSG_DELIVERED id 必须为正")
            ids.add(id)
        }
        return FtMessage.MsgDelivered(ids)
    }

    /**
     * MSG_FILE_OFFER 编码（协议 v2.0/0.40.0）：
     * [messageId:u64][tid:u32][sentAt:u64][purpose][nameLen][name][size:u64][sha256:32B]
     * [captionLen][caption]。name 1..255B、caption ≤255B、purpose 0/1。
     */
    private fun encodeMsgFileOffer(m: FtMessage.MsgFileOffer): ByteArray {
        val name = m.name.toByteArray(Charsets.UTF_8)
        val caption = m.caption.toByteArray(Charsets.UTF_8)
        check(name.size in 1..ProtocolConsts.Attachment.MAX_NAME_BYTES) {
            "MSG_FILE_OFFER 文件名 ${name.size} 字节越界（1..255）"
        }
        check(caption.size <= ProtocolConsts.Attachment.MAX_CAPTION_BYTES) {
            "MSG_FILE_OFFER 说明 ${caption.size} 字节超上限 255"
        }
        check(m.purpose == ProtocolConsts.Attachment.PURPOSE_CHAT ||
            m.purpose == ProtocolConsts.Attachment.PURPOSE_FOLDER_DOWNLOAD) {
            "MSG_FILE_OFFER purpose ${m.purpose} 未收录（0/1）"
        }
        check(m.sha256.size == ProtocolConsts.Attachment.SHA256_BYTES) {
            "MSG_FILE_OFFER sha256 必须 32 字节"
        }
        check(m.size >= 0) { "MSG_FILE_OFFER size 不能为负" }
        return ByteBuffer.allocate(63 + name.size + caption.size)
            .order(ByteOrder.LITTLE_ENDIAN)
            .putLong(m.messageId)
            .putInt(m.tid)
            .putLong(m.sentAtMs)
            .put(m.purpose.toByte())
            .put(name.size.toByte())
            .put(name)
            .putLong(m.size)
            .put(m.sha256)
            .put(caption.size.toByte())
            .put(caption)
            .array()
    }

    private fun decodeMsgFileOffer(p: ByteArray): FtMessage {
        // 固定头 22B + 至少 1B name + size 8 + sha 32 + captionLen 1
        requireMin(p, 63)
        val bb = ByteBuffer.wrap(p).order(ByteOrder.LITTLE_ENDIAN)
        val messageId = bb.long
        val tid = bb.int
        val sentAt = bb.long
        val purpose = bb.get().toInt() and 0xFF
        if (purpose != ProtocolConsts.Attachment.PURPOSE_CHAT &&
            purpose != ProtocolConsts.Attachment.PURPOSE_FOLDER_DOWNLOAD
        ) {
            throw ProtocolException("MSG_FILE_OFFER purpose $purpose 越界（0/1）")
        }
        val nameLen = bb.get().toInt() and 0xFF
        if (nameLen == 0) throw ProtocolException("MSG_FILE_OFFER nameLen 为 0")
        requireMin(p, 63 + nameLen)
        val name = String(p, 22, nameLen, Charsets.UTF_8)
        val size = ByteBuffer.wrap(p, 22 + nameLen, 8).order(ByteOrder.LITTLE_ENDIAN).long
        if (size < 0) throw ProtocolException("MSG_FILE_OFFER size 超出 int64")
        val shaOffset = 22 + nameLen + 8
        val sha = p.copyOfRange(shaOffset, shaOffset + ProtocolConsts.Attachment.SHA256_BYTES)
        val captionOffset = shaOffset + ProtocolConsts.Attachment.SHA256_BYTES
        val captionLen = p[captionOffset].toInt() and 0xFF
        requireLen(p, captionOffset + 1 + captionLen)
        val caption = String(p, captionOffset + 1, captionLen, Charsets.UTF_8)
        return FtMessage.MsgFileOffer(
            messageId = messageId,
            tid = tid,
            sentAtMs = sentAt,
            purpose = purpose,
            name = name,
            size = size,
            sha256 = sha,
            caption = caption,
        )
    }

    private fun encodeMsgFileAccept(m: FtMessage.MsgFileAccept): ByteArray {
        check(m.result in 0..ProtocolConsts.Attachment.AcceptResult.BUSY) {
            "MSG_FILE_ACCEPT result ${m.result} 越界（0..2）"
        }
        return ByteBuffer.allocate(5).order(ByteOrder.LITTLE_ENDIAN)
            .putInt(m.tid)
            .put(m.result.toByte())
            .array()
    }

    /** MSG_FILE_DATA 编码：[tid:u32][data ≤4092B]；空数据块无意义。 */
    private fun encodeMsgFileData(m: FtMessage.MsgFileData): ByteArray {
        check(m.data.size in 1..ProtocolConsts.Attachment.MAX_CHUNK_DATA_BYTES) {
            "MSG_FILE_DATA 数据块 ${m.data.size} 字节越界（1..4092）"
        }
        val payload = ByteArray(4 + m.data.size)
        ByteBuffer.wrap(payload).order(ByteOrder.LITTLE_ENDIAN).putInt(m.tid)
        m.data.copyInto(payload, 4)
        return payload
    }

    private fun encodeMsgFileCancel(m: FtMessage.MsgFileCancel): ByteArray {
        check(m.reason in 0..ProtocolConsts.Attachment.CancelReason.TIMEOUT) {
            "MSG_FILE_CANCEL reason ${m.reason} 越界（0..3）"
        }
        return ByteBuffer.allocate(5).order(ByteOrder.LITTLE_ENDIAN)
            .putInt(m.tid)
            .put(m.reason.toByte())
            .array()
    }

    private fun encodeMsgFileResult(m: FtMessage.MsgFileResult): ByteArray {
        check(m.result in 0..ProtocolConsts.Attachment.ResultCode.SIZE_MISMATCH) {
            "MSG_FILE_RESULT result ${m.result} 越界（0..4）"
        }
        return ByteBuffer.allocate(5).order(ByteOrder.LITTLE_ENDIAN)
            .putInt(m.tid)
            .put(m.result.toByte())
            .array()
    }

    /**
     * AUDIO_CFG 编码：[codec][sampleRate:u32 LE][channels][bitrateKbps:u16 LE][ascLen][asc]（协议 v1.7/0.26.0）。
     * codec 未收录 / ascLen 越界 / 采样率非正 / 声道越界均为编码错误。
     */
    private fun encodeAudioCfg(m: FtMessage.AudioCfg): ByteArray {
        check(m.codec == ProtocolConsts.Audio.CODEC_AAC_LC) {
            "AUDIO_CFG codec ${m.codec} 未收录（当前仅 AAC-LC=1）"
        }
        check(m.asc.size in 1..ProtocolConsts.Audio.MAX_ASC_BYTES) {
            "AUDIO_CFG asc ${m.asc.size} 字节越界（1..${ProtocolConsts.Audio.MAX_ASC_BYTES}）"
        }
        check(m.sampleRate > 0) { "AUDIO_CFG sampleRate 必须为正" }
        check(m.channels in 1..2) { "AUDIO_CFG channels ${m.channels} 越界（1..2）" }
        return ByteBuffer.allocate(9 + m.asc.size).order(ByteOrder.LITTLE_ENDIAN)
            .put(m.codec.toByte())
            .putInt(m.sampleRate)
            .put(m.channels.toByte())
            .putShort(m.bitrateKbps.toShort())
            .put(m.asc.size.toByte())
            .put(m.asc)
            .array()
    }

    private fun decodeAudioCfg(p: ByteArray): FtMessage {
        requireMin(p, 10) // codec + sampleRate + channels + bitrateKbps + ascLen + asc≥1B
        val codec = p[0].toInt() and 0xFF
        if (codec != ProtocolConsts.Audio.CODEC_AAC_LC) {
            throw ProtocolException("AUDIO_CFG codec $codec 未收录（当前仅 AAC-LC=1）")
        }
        val ascLen = p[8].toInt() and 0xFF
        if (ascLen !in 1..ProtocolConsts.Audio.MAX_ASC_BYTES) {
            throw ProtocolException("AUDIO_CFG ascLen $ascLen 越界（1..${ProtocolConsts.Audio.MAX_ASC_BYTES}）")
        }
        requireLen(p, 9 + ascLen)
        val channels = p[5].toInt() and 0xFF
        if (channels !in 1..2) throw ProtocolException("AUDIO_CFG channels $channels 越界（1..2）")
        return FtMessage.AudioCfg(
            codec = codec,
            sampleRate = ByteBuffer.wrap(p, 1, 4).order(ByteOrder.LITTLE_ENDIAN).int,
            channels = channels,
            bitrateKbps = ByteBuffer.wrap(p, 6, 2).order(ByteOrder.LITTLE_ENDIAN).short.toInt() and 0xFFFF,
            asc = p.copyOfRange(9, 9 + ascLen),
        )
    }

    /** AUDIO_DATA 编码：[flags=0][data ≤4095B]；空数据帧无意义（连续流靠发送节奏维持）。 */
    private fun encodeAudioData(m: FtMessage.AudioData): ByteArray {
        check(m.data.size in 1..ProtocolConsts.Audio.MAX_DATA_BYTES) {
            "AUDIO_DATA 数据 ${m.data.size} 字节越界（1..${ProtocolConsts.Audio.MAX_DATA_BYTES}）"
        }
        val payload = ByteArray(1 + m.data.size)
        payload[0] = 0x00 // flags 保留位恒 0
        m.data.copyInto(payload, 1)
        return payload
    }

    /**
     * MIC_CFG 编码：[codec][sampleRate:u32 LE][channels][bitrateKbps:u16 LE][ascLen][asc]
     * （协议 v1.10/0.33.0；布局与 AUDIO_CFG 相同、方向相反）。
     */
    private fun encodeMicCfg(m: FtMessage.MicCfg): ByteArray {
        check(m.codec == ProtocolConsts.Mic.CODEC_AAC_LC) {
            "MIC_CFG codec ${m.codec} 未收录（当前仅 AAC-LC=1）"
        }
        check(m.asc.size in 1..ProtocolConsts.Mic.MAX_ASC_BYTES) {
            "MIC_CFG asc ${m.asc.size} 字节越界（1..${ProtocolConsts.Mic.MAX_ASC_BYTES}）"
        }
        check(m.sampleRate > 0) { "MIC_CFG sampleRate 必须为正" }
        check(m.channels in 1..2) { "MIC_CFG channels ${m.channels} 越界（1..2）" }
        return ByteBuffer.allocate(9 + m.asc.size).order(ByteOrder.LITTLE_ENDIAN)
            .put(m.codec.toByte())
            .putInt(m.sampleRate)
            .put(m.channels.toByte())
            .putShort(m.bitrateKbps.toShort())
            .put(m.asc.size.toByte())
            .put(m.asc)
            .array()
    }

    private fun decodeMicCfg(p: ByteArray): FtMessage.MicCfg {
        requireMin(p, 10)
        val codec = p[0].toInt() and 0xFF
        if (codec != ProtocolConsts.Mic.CODEC_AAC_LC) {
            throw ProtocolException("MIC_CFG codec $codec 未收录（当前仅 AAC-LC=1）")
        }
        val ascLen = p[8].toInt() and 0xFF
        if (ascLen !in 1..ProtocolConsts.Mic.MAX_ASC_BYTES) {
            throw ProtocolException("MIC_CFG ascLen $ascLen 越界（1..${ProtocolConsts.Mic.MAX_ASC_BYTES}）")
        }
        requireLen(p, 9 + ascLen)
        val channels = p[5].toInt() and 0xFF
        if (channels !in 1..2) throw ProtocolException("MIC_CFG channels $channels 越界（1..2）")
        val sampleRate = ByteBuffer.wrap(p, 1, 4).order(ByteOrder.LITTLE_ENDIAN).int
        if (sampleRate <= 0) throw ProtocolException("MIC_CFG sampleRate 必须为正")
        return FtMessage.MicCfg(
            codec = codec,
            sampleRate = sampleRate,
            channels = channels,
            bitrateKbps = ByteBuffer.wrap(p, 6, 2).order(ByteOrder.LITTLE_ENDIAN).short.toInt() and 0xFFFF,
            asc = p.copyOfRange(9, 9 + ascLen),
        )
    }

    /** MIC_DATA 编码：[flags=0][data ≤4095B]；空数据帧无意义。 */
    private fun encodeMicData(m: FtMessage.MicData): ByteArray {
        check(m.data.size in 1..ProtocolConsts.Mic.MAX_DATA_BYTES) {
            "MIC_DATA 数据 ${m.data.size} 字节越界（1..${ProtocolConsts.Mic.MAX_DATA_BYTES}）"
        }
        val payload = ByteArray(1 + m.data.size)
        payload[0] = 0x00
        m.data.copyInto(payload, 1)
        return payload
    }

    /**
     * TASKBAR_SYNC 编码：[count][item×(id:u64][state][iconId:16B][titleLen][title]]（协议 v1.6/0.24.0）。
     * 条目数/iconId 长度/标题字节数越界均为编码错误。
     */
    private fun encodeTaskbarSync(m: FtMessage.TaskbarSync): ByteArray {
        check(m.items.size <= ProtocolConsts.Taskbar.MAX_ITEMS) {
            "TASKBAR_SYNC 条目数 ${m.items.size} 越界（≤${ProtocolConsts.Taskbar.MAX_ITEMS}）"
        }
        val out = java.io.ByteArrayOutputStream()
        out.write(m.items.size)
        for (item in m.items) {
            val title = item.title.toByteArray(Charsets.UTF_8)
            check(title.size <= ProtocolConsts.Taskbar.TITLE_MAX_BYTES) {
                "TASKBAR_SYNC 标题 ${title.size} 字节超上限 ${ProtocolConsts.Taskbar.TITLE_MAX_BYTES}"
            }
            check(ProtocolConsts.Taskbar.isValidState(item.state)) {
                "TASKBAR_SYNC state ${item.state} 越界（0..3）"
            }
            out.write(long8(item.id), 0, 8)
            out.write(item.state)
            out.write(hexTo16(item.iconId, "TASKBAR_SYNC iconId"), 0, ProtocolConsts.Taskbar.ICON_ID_BYTES)
            out.write(title.size)
            out.write(title, 0, title.size)
        }
        return out.toByteArray()
    }

    private fun decodeTaskbarSync(p: ByteArray): FtMessage {
        requireMin(p, 1)
        val count = p[0].toInt() and 0xFF
        if (count > ProtocolConsts.Taskbar.MAX_ITEMS) {
            throw ProtocolException("TASKBAR_SYNC 条目数 $count 越界（≤${ProtocolConsts.Taskbar.MAX_ITEMS}）")
        }
        val items = ArrayList<FtMessage.TaskbarApp>(count)
        var i = 1
        for (n in 0 until count) {
            val fixed = 8 + 1 + ProtocolConsts.Taskbar.ICON_ID_BYTES + 1
            if (p.size - i < fixed) throw ProtocolException("TASKBAR_SYNC 条目 $n 截断")
            val id = ByteBuffer.wrap(p, i, 8).order(ByteOrder.LITTLE_ENDIAN).long
            i += 8
            val state = p[i].toInt() and 0xFF
            i += 1
            if (!ProtocolConsts.Taskbar.isValidState(state)) {
                throw ProtocolException("TASKBAR_SYNC state $state 越界（0..3）")
            }
            val iconId = bytesToHex(p.copyOfRange(i, i + ProtocolConsts.Taskbar.ICON_ID_BYTES))
            i += ProtocolConsts.Taskbar.ICON_ID_BYTES
            val titleLen = p[i].toInt() and 0xFF
            i += 1
            if (p.size - i < titleLen) throw ProtocolException("TASKBAR_SYNC 条目 $n 标题截断")
            val title = String(p, i, titleLen, Charsets.UTF_8)
            i += titleLen
            items.add(FtMessage.TaskbarApp(id, state, iconId, title))
        }
        if (i != p.size) throw ProtocolException("TASKBAR_SYNC 载荷尾部多余 ${p.size - i} 字节")
        return FtMessage.TaskbarSync(items)
    }

    /** 16 字节 iconId ↔ 32 位小写 hex（双端缓存键统一小写）。 */
    private fun bytesToHex(bytes: ByteArray): String {
        val sb = StringBuilder(bytes.size * 2)
        for (b in bytes) {
            sb.append(HEX_CHARS[(b.toInt() shr 4) and 0x0F])
            sb.append(HEX_CHARS[b.toInt() and 0x0F])
        }
        return sb.toString()
    }

    private fun hexTo16(hex: String, what: String): ByteArray {
        check(hex.length == ProtocolConsts.Taskbar.ICON_ID_BYTES * 2) {
            "$what 必须是 ${ProtocolConsts.Taskbar.ICON_ID_BYTES * 2} 位 hex，实际 ${hex.length} 位"
        }
        val out = ByteArray(ProtocolConsts.Taskbar.ICON_ID_BYTES)
        for (i in out.indices) {
            val hi = hexCharValue(hex[i * 2], what)
            val lo = hexCharValue(hex[i * 2 + 1], what)
            out[i] = ((hi shl 4) or lo).toByte()
        }
        return out
    }

    private fun hexCharValue(c: Char, what: String): Int {
        val v = when (c) {
            in '0'..'9' -> c - '0'
            in 'a'..'f' -> c - 'a' + 10
            in 'A'..'F' -> c - 'A' + 10
            else -> throw IllegalArgumentException("$what 含非法 hex 字符 '$c'")
        }
        return v
    }

    private val HEX_CHARS = "0123456789abcdef".toCharArray()

    private fun short2(a: Short, b: Short? = null): ByteArray {
        val n = if (b == null) 2 else 4
        val bb = ByteBuffer.allocate(n).order(ByteOrder.LITTLE_ENDIAN)
        bb.putShort(a)
        b?.let { bb.putShort(it) }
        return bb.array()
    }

    private fun long8(v: Long): ByteArray =
        ByteBuffer.allocate(8).order(ByteOrder.LITTLE_ENDIAN).putLong(v).array()

    private fun requireLen(p: ByteArray, expected: Int) {
        check(p.size == expected) { "载荷长度 ${p.size} ≠ 期望 $expected" }
    }

    private fun requireLen(p: ByteArray, expected: Int, message: FtMessage): FtMessage {
        requireLen(p, expected)
        return message
    }

    private fun requireMin(p: ByteArray, min: Int) {
        check(p.size >= min) { "载荷长度 ${p.size} < 最低 $min" }
    }

    // ---------- CLIPBOARD_TABLE_*（协议 v3.0，docs/protocol.md §4） ----------

    private fun encodeClipboardTableSnapshot(m: FtMessage.ClipboardTableSnapshot): ByteArray {
        val ct = ProtocolConsts.ClipboardTable
        check(ct.isValidTable(m.table)) { "CLIPBOARD_TABLE_SNAPSHOT table ${m.table} 越界（0..1）" }
        check(m.total in 0..ct.MAX_ENTRIES) { "CLIPBOARD_TABLE_SNAPSHOT total ${m.total} 越界（0..100）" }
        check(m.entries.size <= ct.MAX_ENTRIES_PER_SNAPSHOT) {
            "CLIPBOARD_TABLE_SNAPSHOT 单页 ${m.entries.size} 条超上限 ${ct.MAX_ENTRIES_PER_SNAPSHOT}"
        }
        check(m.flags == 0) { "CLIPBOARD_TABLE_SNAPSHOT flags 保留位被置位" }
        if (m.total == 0) {
            check(m.start == 0 && m.entries.isEmpty()) { "CLIPBOARD_TABLE_SNAPSHOT 空表必须 start=0 且无条目" }
        } else {
            check(m.start in 0 until m.total) { "CLIPBOARD_TABLE_SNAPSHOT start ${m.start} 越界（0..${m.total - 1}）" }
            check(m.entries.isNotEmpty()) { "CLIPBOARD_TABLE_SNAPSHOT 非空表页不能为空" }
            check(m.start + m.entries.size <= m.total) { "CLIPBOARD_TABLE_SNAPSHOT 页超出 total" }
        }
        val out = java.io.ByteArrayOutputStream()
        out.write(m.table)
        out.write(u64(m.revision))
        writeU16(out, m.start)
        writeU16(out, m.total)
        out.write(m.flags)
        for (e in m.entries) writeClipboardEntry(out, e, withId = true)
        return out.toByteArray()
    }

    private fun encodeClipboardTableDelta(m: FtMessage.ClipboardTableDelta): ByteArray {
        val ct = ProtocolConsts.ClipboardTable
        check(ct.isValidTable(m.table)) { "CLIPBOARD_TABLE_DELTA table ${m.table} 越界（0..1）" }
        check(ProtocolConsts.ClipboardTable.DeltaAction.isValid(m.action)) { "CLIPBOARD_TABLE_DELTA action ${m.action} 越界（1..8）" }
        val hasMeta = ProtocolConsts.ClipboardTable.DeltaAction.hasMetadata(m.action)
        if (hasMeta) {
            val entry = m.entry
            check(entry != null && m.id > 0 && entry.id == m.id) {
                "CLIPBOARD_TABLE_DELTA 元数据动作需要 id>0 且 entry.id 一致"
            }
        } else if (m.action == ProtocolConsts.ClipboardTable.DeltaAction.REMOVE) {
            check(m.id > 0) { "CLIPBOARD_TABLE_DELTA REMOVE id 必须 >0" }
        } else {
            check(m.id == 0L) { "CLIPBOARD_TABLE_DELTA CLEAR/TRIM/RESET id 必须为 0" }
        }
        val out = java.io.ByteArrayOutputStream()
        out.write(m.table)
        out.write(u64(m.revision))
        out.write(m.action)
        out.write(u64(m.id))
        if (hasMeta) writeClipboardEntry(out, m.entry!!, withId = false)
        return out.toByteArray()
    }

    private fun encodeClipboardTableItemRequest(m: FtMessage.ClipboardTableItemRequest): ByteArray {
        val ct = ProtocolConsts.ClipboardTable
        check(m.reqId > 0) { "CLIPBOARD_TABLE_ITEM_REQ reqId 必须 >0" }
        check(ct.isValidTable(m.table)) { "CLIPBOARD_TABLE_ITEM_REQ table ${m.table} 越界（0..1）" }
        check(m.id > 0) { "CLIPBOARD_TABLE_ITEM_REQ id 必须 >0" }
        check(ct.isValidKind(m.kind)) { "CLIPBOARD_TABLE_ITEM_REQ kind ${m.kind} 越界（1..2）" }
        check(m.flags == 0) { "CLIPBOARD_TABLE_ITEM_REQ flags 保留位被置位" }
        check(m.sha256.size == 32) { "CLIPBOARD_TABLE_ITEM_REQ sha256 必须 32 字节" }
        return u32(m.reqId) + byteArrayOf(m.table.toByte()) + u64(m.id) +
            byteArrayOf(m.kind.toByte()) + m.sha256 + byteArrayOf(m.flags.toByte())
    }

    private fun encodeClipboardTableItem(m: FtMessage.ClipboardTableItem): ByteArray {
        val ct = ProtocolConsts.ClipboardTable
        check(m.reqId > 0) { "CLIPBOARD_TABLE_ITEM reqId 必须 >0" }
        check(ct.isValidTable(m.table)) { "CLIPBOARD_TABLE_ITEM table ${m.table} 越界（0..1）" }
        check(m.id > 0) { "CLIPBOARD_TABLE_ITEM id 必须 >0" }
        check(ct.isValidKind(m.kind)) { "CLIPBOARD_TABLE_ITEM kind ${m.kind} 越界（1..2）" }
        check(m.data.size <= ct.ITEM_CHUNK_DATA_BYTES) {
            "CLIPBOARD_TABLE_ITEM 数据块 ${m.data.size} 超上限 ${ct.ITEM_CHUNK_DATA_BYTES}"
        }
        check(m.sha256.size == 32) { "CLIPBOARD_TABLE_ITEM sha256 必须 32 字节" }
        var flags = 0
        if (m.fin) flags = flags or ct.ITEM_FLAG_FIN
        if (m.error) flags = flags or ct.ITEM_FLAG_ERROR
        if (m.error) {
            check(m.fin && m.total == 0 && m.data.isEmpty()) {
                "CLIPBOARD_TABLE_ITEM ERROR 必须 FIN 且 total=0、无数据"
            }
            check(m.sha256.all { it.toInt() == 0 }) { "CLIPBOARD_TABLE_ITEM ERROR hash 必须全 0" }
        } else {
            val maxTotal = ct.maxTotalFor(m.kind)
            check(m.total in 1..maxTotal) { "CLIPBOARD_TABLE_ITEM total ${m.total} 越界（1..$maxTotal）" }
            check(m.data.isNotEmpty()) { "CLIPBOARD_TABLE_ITEM 非 ERROR 数据不能为空" }
            check(m.data.size <= m.total) { "CLIPBOARD_TABLE_ITEM 数据块超过 total" }
        }
        return u32(m.reqId) + byteArrayOf(m.table.toByte()) + u64(m.id) +
            byteArrayOf(m.kind.toByte()) + u32(m.total) + m.sha256 +
            byteArrayOf(flags.toByte()) + m.data
    }

    private fun encodeClipboardApplyContent(m: FtMessage.ClipboardApplyContent): ByteArray {
        val ct = ProtocolConsts.ClipboardTable
        check(m.reqId > 0) { "CLIPBOARD_APPLY_CONTENT reqId 必须 >0" }
        check(ct.isValidKind(m.kind)) { "CLIPBOARD_APPLY_CONTENT kind ${m.kind} 越界（1..2）" }
        val maxTotal = ct.maxTotalFor(m.kind)
        check(m.total in 1..maxTotal) { "CLIPBOARD_APPLY_CONTENT total ${m.total} 越界（1..$maxTotal）" }
        check(m.data.size <= ct.APPLY_CHUNK_DATA_BYTES) {
            "CLIPBOARD_APPLY_CONTENT 数据块 ${m.data.size} 超上限 ${ct.APPLY_CHUNK_DATA_BYTES}"
        }
        return u32(m.reqId) + byteArrayOf(m.kind.toByte()) + u32(m.total) +
            byteArrayOf((if (m.fin) ct.ITEM_FLAG_FIN else 0).toByte()) + m.data
    }

    private fun encodeClipboardTableImport(m: FtMessage.ClipboardTableImport): ByteArray {
        val ct = ProtocolConsts.ClipboardTable
        check(m.reqId > 0) { "CLIPBOARD_TABLE_IMPORT reqId 必须 >0" }
        check(ct.isValidKind(m.kind)) { "CLIPBOARD_TABLE_IMPORT kind ${m.kind} 越界（1..2）" }
        val maxTotal = ct.maxTotalFor(m.kind)
        check(m.total in 1..maxTotal) { "CLIPBOARD_TABLE_IMPORT total ${m.total} 越界（1..$maxTotal）" }
        check(m.data.size <= ct.IMPORT_CHUNK_DATA_BYTES) {
            "CLIPBOARD_TABLE_IMPORT 数据块 ${m.data.size} 超上限 ${ct.IMPORT_CHUNK_DATA_BYTES}"
        }
        check(m.sha256.size == 32) { "CLIPBOARD_TABLE_IMPORT sha256 必须 32 字节" }
        return u32(m.reqId) + byteArrayOf(m.kind.toByte()) + u64(m.createdAtMs) +
            u32(m.total) + m.sha256 +
            byteArrayOf((if (m.fin) ct.IMPORT_FLAG_FIN else 0).toByte()) + m.data
    }

    private fun writeClipboardEntry(
        out: java.io.ByteArrayOutputStream,
        e: FtMessage.ClipboardTableEntry,
        withId: Boolean,
    ) {
        val ct = ProtocolConsts.ClipboardTable
        check(e.id > 0) { "CLIPBOARD_TABLE entry id 必须 >0" }
        check(ct.isValidKind(e.kind)) { "CLIPBOARD_TABLE entry kind ${e.kind} 越界（1..2）" }
        check(e.flags and ct.ENTRY_FLAG_PINNED.inv() == 0) { "CLIPBOARD_TABLE entry flags 保留位被置位" }
        val maxTotal = ct.maxTotalFor(e.kind)
        check(e.sizeBytes in 0..maxTotal) { "CLIPBOARD_TABLE entry size ${e.sizeBytes} 越界（0..$maxTotal）" }
        check(e.sha256.size == 32) { "CLIPBOARD_TABLE entry sha256 必须 32 字节" }
        val preview = e.preview.toByteArray(Charsets.UTF_8)
        check(preview.size <= ct.MAX_PREVIEW_BYTES) {
            "CLIPBOARD_TABLE entry preview ${preview.size} 字节超上限 ${ct.MAX_PREVIEW_BYTES}"
        }
        if (withId) out.write(u64(e.id))
        out.write(e.kind)
        out.write(e.flags)
        out.write(u64(e.createdAtMs))
        out.write(u32(e.sizeBytes))
        writeU16(out, e.width)
        writeU16(out, e.height)
        out.write(e.sha256, 0, 32)
        writeU16(out, preview.size)
        out.write(preview, 0, preview.size)
    }

    private fun readClipboardEntry(
        p: ByteArray,
        start: Int,
        withId: Boolean,
        what: String,
    ): Pair<FtMessage.ClipboardTableEntry, Int> {
        val ct = ProtocolConsts.ClipboardTable
        var i = start
        if (withId) {
            if (p.size - i < 8) throw ProtocolException("$what id 截断")
            i += 8
        }
        if (p.size - i < 52) throw ProtocolException("$what 元数据截断")
        val id = if (withId) readU64(p, start) else 0L
        if (withId && id <= 0) throw ProtocolException("$what id 必须 >0")
        val kind = p[i].toInt() and 0xFF
        i += 1
        if (!ct.isValidKind(kind)) throw ProtocolException("$what kind $kind 越界（1..2）")
        val flags = p[i].toInt() and 0xFF
        i += 1
        if (flags and ct.ENTRY_FLAG_PINNED.inv() != 0) {
            throw ProtocolException("$what flags 保留位被置位")
        }
        val createdAtMs = readU64(p, i)
        i += 8
        val sizeBytes = readU32(p, i)
        i += 4
        if (sizeBytes < 0 || sizeBytes > ct.maxTotalFor(kind)) {
            throw ProtocolException("$what size $sizeBytes 越界")
        }
        val width = readU16(p, i)
        i += 2
        val height = readU16(p, i)
        i += 2
        val sha256 = p.copyOfRange(i, i + 32)
        i += 32
        val previewLen = readU16(p, i)
        i += 2
        if (previewLen > ct.MAX_PREVIEW_BYTES) throw ProtocolException("$what preview 超上限")
        if (p.size - i < previewLen) throw ProtocolException("$what preview 截断")
        val preview = String(p, i, previewLen, Charsets.UTF_8)
        i += previewLen
        return FtMessage.ClipboardTableEntry(
            id = id,
            kind = kind,
            flags = flags,
            createdAtMs = createdAtMs,
            sizeBytes = sizeBytes,
            width = width,
            height = height,
            sha256 = sha256,
            preview = preview,
        ) to i
    }

    private fun decodeClipboardTableSnapshot(p: ByteArray): FtMessage {
        val ct = ProtocolConsts.ClipboardTable
        requireMin(p, ct.SNAPSHOT_HEADER_BYTES)
        val table = p[0].toInt() and 0xFF
        if (!ct.isValidTable(table)) throw ProtocolException("CLIPBOARD_TABLE_SNAPSHOT table $table 越界（0..1）")
        val revision = readU64(p, 1)
        val start = readU16(p, 9)
        val total = readU16(p, 11)
        val flags = p[13].toInt() and 0xFF
        if (flags != 0) throw ProtocolException("CLIPBOARD_TABLE_SNAPSHOT flags 保留位被置位")
        if (total > ct.MAX_ENTRIES) throw ProtocolException("CLIPBOARD_TABLE_SNAPSHOT total $total 超上限 100")
        if (total == 0) {
            if (start != 0 || p.size != ct.SNAPSHOT_HEADER_BYTES) {
                throw ProtocolException("CLIPBOARD_TABLE_SNAPSHOT 空表载荷非法")
            }
            return FtMessage.ClipboardTableSnapshot(table, revision, start, total, flags, emptyList())
        }
        if (start >= total) throw ProtocolException("CLIPBOARD_TABLE_SNAPSHOT start $start 越界")
        val entries = ArrayList<FtMessage.ClipboardTableEntry>()
        var i = ct.SNAPSHOT_HEADER_BYTES
        while (i < p.size) {
            if (entries.size == ct.MAX_ENTRIES_PER_SNAPSHOT) {
                throw ProtocolException("CLIPBOARD_TABLE_SNAPSHOT 单页超上限 16")
            }
            val (entry, next) = readClipboardEntry(p, i, withId = true, what = "CLIPBOARD_TABLE_SNAPSHOT")
            if (entries.any { it.id == entry.id }) {
                throw ProtocolException("CLIPBOARD_TABLE_SNAPSHOT 重复 id ${entry.id}")
            }
            entries.add(entry)
            i = next
        }
        if (entries.isEmpty()) throw ProtocolException("CLIPBOARD_TABLE_SNAPSHOT 非空表页不能为空")
        if (start + entries.size > total) throw ProtocolException("CLIPBOARD_TABLE_SNAPSHOT 页超出 total")
        return FtMessage.ClipboardTableSnapshot(table, revision, start, total, flags, entries)
    }

    private fun decodeClipboardTableDelta(p: ByteArray): FtMessage {
        val ct = ProtocolConsts.ClipboardTable
        requireMin(p, ct.DELTA_HEADER_BYTES)
        val table = p[0].toInt() and 0xFF
        if (!ct.isValidTable(table)) throw ProtocolException("CLIPBOARD_TABLE_DELTA table $table 越界（0..1）")
        val revision = readU64(p, 1)
        val action = p[9].toInt() and 0xFF
        if (!ProtocolConsts.ClipboardTable.DeltaAction.isValid(action)) {
            throw ProtocolException("CLIPBOARD_TABLE_DELTA action $action 越界（1..8）")
        }
        val id = readU64(p, 10)
        if (ProtocolConsts.ClipboardTable.DeltaAction.hasMetadata(action)) {
            if (id <= 0) throw ProtocolException("CLIPBOARD_TABLE_DELTA 元数据动作 id 必须 >0")
            val (entry, next) = readClipboardEntry(p, 18, withId = false, what = "CLIPBOARD_TABLE_DELTA")
            if (next != p.size) throw ProtocolException("CLIPBOARD_TABLE_DELTA 尾部多余 ${p.size - next} 字节")
            return FtMessage.ClipboardTableDelta(
                table, revision, action, id,
                entry.copy(id = id),
            )
        }
        if (action == ProtocolConsts.ClipboardTable.DeltaAction.REMOVE) {
            if (id <= 0) throw ProtocolException("CLIPBOARD_TABLE_DELTA REMOVE id 必须 >0")
        } else if (id != 0L) {
            throw ProtocolException("CLIPBOARD_TABLE_DELTA CLEAR/TRIM/RESET id 必须为 0")
        }
        if (p.size != ct.DELTA_HEADER_BYTES) {
            throw ProtocolException("CLIPBOARD_TABLE_DELTA 尾部多余 ${p.size - ct.DELTA_HEADER_BYTES} 字节")
        }
        return FtMessage.ClipboardTableDelta(table, revision, action, id, null)
    }

    private fun decodeClipboardTableItemRequest(p: ByteArray): FtMessage {
        val ct = ProtocolConsts.ClipboardTable
        requireLen(p, 47)
        val reqId = readU32(p, 0)
        val table = p[4].toInt() and 0xFF
        val id = readU64(p, 5)
        val kind = p[13].toInt() and 0xFF
        val sha256 = p.copyOfRange(14, 46)
        val flags = p[46].toInt() and 0xFF
        if (reqId <= 0) throw ProtocolException("CLIPBOARD_TABLE_ITEM_REQ reqId 必须 >0")
        if (!ct.isValidTable(table)) throw ProtocolException("CLIPBOARD_TABLE_ITEM_REQ table $table 越界（0..1）")
        if (id <= 0) throw ProtocolException("CLIPBOARD_TABLE_ITEM_REQ id 必须 >0")
        if (!ct.isValidKind(kind)) throw ProtocolException("CLIPBOARD_TABLE_ITEM_REQ kind $kind 越界（1..2）")
        if (flags != 0) throw ProtocolException("CLIPBOARD_TABLE_ITEM_REQ flags 保留位被置位")
        return FtMessage.ClipboardTableItemRequest(reqId, table, id, kind, sha256, flags)
    }

    private fun decodeClipboardTableItem(p: ByteArray): FtMessage {
        val ct = ProtocolConsts.ClipboardTable
        requireMin(p, ct.ITEM_HEADER_BYTES)
        val reqId = readU32(p, 0)
        val table = p[4].toInt() and 0xFF
        val id = readU64(p, 5)
        val kind = p[13].toInt() and 0xFF
        val total = readU32(p, 14)
        val sha256 = p.copyOfRange(18, 50)
        val flags = p[50].toInt() and 0xFF
        if (reqId <= 0) throw ProtocolException("CLIPBOARD_TABLE_ITEM reqId 必须 >0")
        if (!ct.isValidTable(table)) throw ProtocolException("CLIPBOARD_TABLE_ITEM table $table 越界（0..1）")
        if (id <= 0) throw ProtocolException("CLIPBOARD_TABLE_ITEM id 必须 >0")
        if (!ct.isValidKind(kind)) throw ProtocolException("CLIPBOARD_TABLE_ITEM kind $kind 越界（1..2）")
        if (flags and (ct.ITEM_FLAG_FIN or ct.ITEM_FLAG_ERROR).inv() != 0) {
            throw ProtocolException("CLIPBOARD_TABLE_ITEM flags 保留位被置位")
        }
        val fin = flags and ct.ITEM_FLAG_FIN != 0
        val error = flags and ct.ITEM_FLAG_ERROR != 0
        if (error) {
            if (!fin || total != 0 || p.size != ct.ITEM_HEADER_BYTES) {
                throw ProtocolException("CLIPBOARD_TABLE_ITEM ERROR 载荷非法")
            }
            if (!sha256.all { it.toInt() == 0 }) {
                throw ProtocolException("CLIPBOARD_TABLE_ITEM ERROR hash 必须全 0")
            }
            return FtMessage.ClipboardTableItem(reqId, table, id, kind, total, sha256, fin, true, ByteArray(0))
        }
        if (total <= 0 || total > ct.maxTotalFor(kind)) {
            throw ProtocolException("CLIPBOARD_TABLE_ITEM total $total 越界")
        }
        if (p.size == ct.ITEM_HEADER_BYTES) throw ProtocolException("CLIPBOARD_TABLE_ITEM 数据为空")
        if (p.size - ct.ITEM_HEADER_BYTES > ct.ITEM_CHUNK_DATA_BYTES) {
            throw ProtocolException("CLIPBOARD_TABLE_ITEM 数据块超上限")
        }
        if (p.size - ct.ITEM_HEADER_BYTES > total) {
            throw ProtocolException("CLIPBOARD_TABLE_ITEM 数据块超过 total")
        }
        return FtMessage.ClipboardTableItem(
            reqId, table, id, kind, total, sha256, fin, false,
            p.copyOfRange(ct.ITEM_HEADER_BYTES, p.size),
        )
    }

    private fun decodeClipboardApplyContent(p: ByteArray): FtMessage {
        val ct = ProtocolConsts.ClipboardTable
        requireMin(p, ct.APPLY_HEADER_BYTES)
        val reqId = readU32(p, 0)
        val kind = p[4].toInt() and 0xFF
        val total = readU32(p, 5)
        val flags = p[9].toInt() and 0xFF
        if (reqId <= 0) throw ProtocolException("CLIPBOARD_APPLY_CONTENT reqId 必须 >0")
        if (!ct.isValidKind(kind)) throw ProtocolException("CLIPBOARD_APPLY_CONTENT kind $kind 越界（1..2）")
        if (total <= 0 || total > ct.maxTotalFor(kind)) {
            throw ProtocolException("CLIPBOARD_APPLY_CONTENT total $total 越界")
        }
        if (flags and ct.ITEM_FLAG_FIN.inv() != 0) {
            throw ProtocolException("CLIPBOARD_APPLY_CONTENT flags 保留位被置位")
        }
        val data = p.copyOfRange(ct.APPLY_HEADER_BYTES, p.size)
        if (data.size > ct.APPLY_CHUNK_DATA_BYTES) {
            throw ProtocolException("CLIPBOARD_APPLY_CONTENT 数据块超上限")
        }
        return FtMessage.ClipboardApplyContent(reqId, kind, total, flags and ct.ITEM_FLAG_FIN != 0, data)
    }

    private fun decodeClipboardTableImport(p: ByteArray): FtMessage {
        val ct = ProtocolConsts.ClipboardTable
        requireMin(p, ct.IMPORT_HEADER_BYTES)
        val reqId = readU32(p, 0)
        val kind = p[4].toInt() and 0xFF
        val createdAtMs = readU64(p, 5)
        val total = readU32(p, 13)
        val sha256 = p.copyOfRange(17, 49)
        val flags = p[49].toInt() and 0xFF
        if (reqId <= 0) throw ProtocolException("CLIPBOARD_TABLE_IMPORT reqId 必须 >0")
        if (!ct.isValidKind(kind)) throw ProtocolException("CLIPBOARD_TABLE_IMPORT kind $kind 越界（1..2）")
        if (total <= 0 || total > ct.maxTotalFor(kind)) {
            throw ProtocolException("CLIPBOARD_TABLE_IMPORT total $total 越界")
        }
        if (flags and ct.IMPORT_FLAG_FIN.inv() != 0) {
            throw ProtocolException("CLIPBOARD_TABLE_IMPORT flags 保留位被置位")
        }
        val data = p.copyOfRange(ct.IMPORT_HEADER_BYTES, p.size)
        if (data.size > ct.IMPORT_CHUNK_DATA_BYTES) {
            throw ProtocolException("CLIPBOARD_TABLE_IMPORT 数据块超上限")
        }
        return FtMessage.ClipboardTableImport(
            reqId, kind, createdAtMs, total, sha256, flags and ct.IMPORT_FLAG_FIN != 0, data,
        )
    }
}
