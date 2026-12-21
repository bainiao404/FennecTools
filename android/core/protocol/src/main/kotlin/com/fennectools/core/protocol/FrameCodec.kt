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
}
