package com.simpletouch.protocol

import java.nio.ByteBuffer
import java.nio.ByteOrder

/** 帧编解码：[len:u16][type:u8][seq:u8][payload]，小端。与 docs/protocol.md §2 对应。 */
object FrameCodec {

    fun typeOf(message: StMessage): Int = when (message) {
        is StMessage.Hello -> ProtocolConsts.MsgType.HELLO
        is StMessage.Ready -> ProtocolConsts.MsgType.READY
        is StMessage.MouseMove -> ProtocolConsts.MsgType.MOUSE_MOVE
        is StMessage.MouseButton -> ProtocolConsts.MsgType.MOUSE_BUTTON
        is StMessage.MouseScroll -> ProtocolConsts.MsgType.MOUSE_SCROLL
        is StMessage.Key -> ProtocolConsts.MsgType.KEY
        is StMessage.Text -> ProtocolConsts.MsgType.TEXT
        is StMessage.Hotkey -> ProtocolConsts.MsgType.HOTKEY
        is StMessage.HotkeyKeys -> ProtocolConsts.MsgType.HOTKEY_KEYS
        is StMessage.GamepadTap -> ProtocolConsts.MsgType.GAMEPAD_TAP
        is StMessage.GamepadBtn -> ProtocolConsts.MsgType.GAMEPAD_BTN
        is StMessage.GamepadAxis -> ProtocolConsts.MsgType.GAMEPAD_AXIS
        is StMessage.TaskbarSync -> ProtocolConsts.MsgType.TASKBAR_SYNC
        is StMessage.TaskbarAction -> ProtocolConsts.MsgType.TASKBAR_ACTION
        is StMessage.TaskbarIconRequest -> ProtocolConsts.MsgType.TASKBAR_ICON_REQ
        is StMessage.TaskbarIcon -> ProtocolConsts.MsgType.TASKBAR_ICON
        is StMessage.ClipboardSet -> ProtocolConsts.MsgType.CLIPBOARD_SET
        is StMessage.FileOffer -> ProtocolConsts.MsgType.FILE_OFFER
        is StMessage.FileAccept -> ProtocolConsts.MsgType.FILE_ACCEPT
        is StMessage.FileData -> ProtocolConsts.MsgType.FILE_DATA
        is StMessage.FileCancel -> ProtocolConsts.MsgType.FILE_CANCEL
        is StMessage.FileResult -> ProtocolConsts.MsgType.FILE_RESULT
        is StMessage.AudioReq -> ProtocolConsts.MsgType.AUDIO_REQ
        is StMessage.AudioCfg -> ProtocolConsts.MsgType.AUDIO_CFG
        is StMessage.AudioData -> ProtocolConsts.MsgType.AUDIO_DATA
        is StMessage.AudioStat -> ProtocolConsts.MsgType.AUDIO_STAT
        is StMessage.AudioStop -> ProtocolConsts.MsgType.AUDIO_STOP
        is StMessage.ClipboardImage -> ProtocolConsts.MsgType.CLIPBOARD_IMAGE
        is StMessage.ClipboardImageAck -> ProtocolConsts.MsgType.CLIPBOARD_IMAGE_ACK
        is StMessage.Ping -> ProtocolConsts.MsgType.PING
        is StMessage.Pong -> ProtocolConsts.MsgType.PONG
        is StMessage.Bye -> ProtocolConsts.MsgType.BYE
        is StMessage.Unknown -> message.type
    }

    fun encode(message: StMessage, seq: Int): ByteArray {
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

    private fun encodePayload(m: StMessage): ByteArray = when (m) {
        is StMessage.Hello -> {
            val name = m.name.toByteArray(Charsets.UTF_8)
            check(name.size <= 255) { "name 超过 255 字节" }
            ByteBuffer.allocate(7 + name.size).order(ByteOrder.LITTLE_ENDIAN)
                .putShort(m.version.toShort())
                .putInt(m.caps)
                .put(name.size.toByte())
                .put(name)
                .array()
        }
        is StMessage.Ready -> ByteArray(0)
        is StMessage.MouseMove -> short2(m.dx, m.dy)
        is StMessage.MouseButton -> byteArrayOf(m.button.toByte(), m.action.toByte())
        is StMessage.MouseScroll -> byteArrayOf(m.dx, m.dy)
        is StMessage.Key -> byteArrayOf(m.code.toByte(), m.action.toByte(), m.mods.toByte())
        is StMessage.Text -> fragment(m.fin, m.data)
        is StMessage.Hotkey -> short2(m.presetId.toShort())
        is StMessage.HotkeyKeys -> {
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
        is StMessage.GamepadTap -> {
            check(ProtocolConsts.GamepadButton.isValid(m.buttonId)) {
                "GAMEPAD_TAP button ${m.buttonId} 越界（1..${ProtocolConsts.GamepadButton.MAX}）"
            }
            byteArrayOf(m.buttonId.toByte())
        }
        is StMessage.GamepadBtn -> {
            check(ProtocolConsts.GamepadButton.isValid(m.buttonId)) {
                "GAMEPAD_BTN button ${m.buttonId} 越界（1..${ProtocolConsts.GamepadButton.MAX}）"
            }
            byteArrayOf(m.buttonId.toByte(), if (m.down) 0x01 else 0x00)
        }
        is StMessage.GamepadAxis -> short2(m.x.toShort(), m.y.toShort())
        is StMessage.TaskbarSync -> encodeTaskbarSync(m)
        is StMessage.TaskbarAction -> {
            check(ProtocolConsts.Taskbar.Action.isValid(m.action)) {
                "TASKBAR_ACTION action ${m.action} 越界（1..3）"
            }
            long8(m.id) + byteArrayOf(m.action.toByte())
        }
        is StMessage.TaskbarIconRequest -> hexTo16(m.iconId, "TASKBAR_ICON_REQ iconId")
        is StMessage.TaskbarIcon -> {
            val data = m.data
            check(data.size <= ProtocolConsts.Taskbar.MAX_CHUNK_DATA_BYTES) {
                "TASKBAR_ICON 数据块 ${data.size} 字节超上限 ${ProtocolConsts.Taskbar.MAX_CHUNK_DATA_BYTES}"
            }
            hexTo16(m.iconId, "TASKBAR_ICON iconId") +
                byteArrayOf(if (m.fin) 0x01 else 0x00) +
                data
        }
        is StMessage.ClipboardSet -> fragment(m.fin, m.data)
        is StMessage.FileOffer -> encodeFileOffer(m)
        is StMessage.FileAccept -> byteArrayOf(m.tid.toByte(), m.result.toByte())
        is StMessage.FileData -> encodeFileData(m)
        is StMessage.FileCancel -> byteArrayOf(m.tid.toByte(), m.reason.toByte())
        is StMessage.FileResult -> byteArrayOf(m.tid.toByte(), m.result.toByte())
        is StMessage.AudioReq -> byteArrayOf(if (m.on) 0x01 else 0x00)
        is StMessage.AudioCfg -> encodeAudioCfg(m)
        is StMessage.AudioData -> encodeAudioData(m)
        is StMessage.AudioStat -> ByteBuffer.allocate(6).order(ByteOrder.LITTLE_ENDIAN)
            .putShort(m.bufferedMs.toShort())
            .putShort(m.underrunCount.toShort())
            .putShort(m.droppedFrames.toShort())
            .array()
        is StMessage.AudioStop -> byteArrayOf(m.reason.toByte())
        is StMessage.ClipboardImage -> encodeClipboardImage(m)
        is StMessage.ClipboardImageAck -> {
            check(m.result in 0..4) { "CLIPBOARD_IMAGE_ACK result ${m.result} 越界（0..4）" }
            ByteBuffer.allocate(5).order(ByteOrder.LITTLE_ENDIAN)
                .putInt(m.id)
                .put(m.result.toByte())
                .array()
        }
        is StMessage.Ping -> long8(m.timestamp)
        is StMessage.Pong -> long8(m.timestamp)
        is StMessage.Bye -> byteArrayOf(m.reason.toByte())
        is StMessage.Unknown -> m.payload.copyOf()
    }

    private fun decodePayload(type: Int, p: ByteArray): StMessage = when (type) {
        ProtocolConsts.MsgType.HELLO -> {
            requireMin(p, 7)
            val nameLen = p[6].toInt() and 0xFF
            requireLen(p, 7 + nameLen)
            StMessage.Hello(
                version = (p[0].toInt() and 0xFF) or ((p[1].toInt() and 0xFF) shl 8),
                caps = ByteBuffer.wrap(p, 2, 4).order(ByteOrder.LITTLE_ENDIAN).int,
                name = String(p, 7, nameLen, Charsets.UTF_8),
            )
        }
        ProtocolConsts.MsgType.READY -> requireLen(p, 0, StMessage.Ready)
        ProtocolConsts.MsgType.MOUSE_MOVE -> {
            requireLen(p, 4)
            val bb = ByteBuffer.wrap(p).order(ByteOrder.LITTLE_ENDIAN)
            StMessage.MouseMove(bb.short, bb.short)
        }
        ProtocolConsts.MsgType.MOUSE_BUTTON -> {
            requireLen(p, 2)
            StMessage.MouseButton(p[0].toInt() and 0xFF, p[1].toInt() and 0xFF)
        }
        ProtocolConsts.MsgType.MOUSE_SCROLL -> {
            requireLen(p, 2)
            StMessage.MouseScroll(p[0], p[1])
        }
        ProtocolConsts.MsgType.KEY -> {
            requireLen(p, 3)
            StMessage.Key(p[0].toInt() and 0xFF, p[1].toInt() and 0xFF, p[2].toInt() and 0xFF)
        }
        ProtocolConsts.MsgType.TEXT -> {
            requireMin(p, 1)
            StMessage.Text(p[0].toInt() and 0x01 != 0, p.copyOfRange(1, p.size))
        }
        ProtocolConsts.MsgType.HOTKEY -> {
            requireLen(p, 2)
            StMessage.Hotkey((p[0].toInt() and 0xFF) or ((p[1].toInt() and 0xFF) shl 8))
        }
        ProtocolConsts.MsgType.HOTKEY_KEYS -> {
            requireMin(p, 1)
            val count = p[0].toInt() and 0xFF
            if (count < 1 || count > ProtocolConsts.HotkeyKeys.MAX_STEPS) {
                throw ProtocolException("HOTKEY_KEYS 步数 $count 越界（1..${ProtocolConsts.HotkeyKeys.MAX_STEPS}）")
            }
            requireLen(p, 1 + count * 2)
            StMessage.HotkeyKeys(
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
            StMessage.GamepadTap(button)
        }
        ProtocolConsts.MsgType.GAMEPAD_BTN -> {
            requireLen(p, 2)
            val button = p[0].toInt() and 0xFF
            if (!ProtocolConsts.GamepadButton.isValid(button)) {
                throw ProtocolException("GAMEPAD_BTN button $button 越界（1..${ProtocolConsts.GamepadButton.MAX}）")
            }
            when (p[1].toInt() and 0xFF) {
                0 -> StMessage.GamepadBtn(button, down = false)
                1 -> StMessage.GamepadBtn(button, down = true)
                else -> throw ProtocolException("GAMEPAD_BTN down 值非法（仅 0/1）")
            }
        }
        ProtocolConsts.MsgType.GAMEPAD_AXIS -> {
            requireLen(p, 4)
            val bb = ByteBuffer.wrap(p).order(ByteOrder.LITTLE_ENDIAN)
            StMessage.GamepadAxis(bb.short.toInt(), bb.short.toInt())
        }
        ProtocolConsts.MsgType.CLIPBOARD_SET -> {
            requireMin(p, 1)
            StMessage.ClipboardSet(p[0].toInt() and 0x01 != 0, p.copyOfRange(1, p.size))
        }
        ProtocolConsts.MsgType.TASKBAR_SYNC -> decodeTaskbarSync(p)
        ProtocolConsts.MsgType.TASKBAR_ACTION -> {
            requireLen(p, 9)
            val action = p[8].toInt() and 0xFF
            if (!ProtocolConsts.Taskbar.Action.isValid(action)) {
                throw ProtocolException("TASKBAR_ACTION action $action 越界（1..3）")
            }
            StMessage.TaskbarAction(
                id = ByteBuffer.wrap(p, 0, 8).order(ByteOrder.LITTLE_ENDIAN).long,
                action = action,
            )
        }
        ProtocolConsts.MsgType.TASKBAR_ICON_REQ -> {
            requireLen(p, ProtocolConsts.Taskbar.ICON_ID_BYTES)
            StMessage.TaskbarIconRequest(bytesToHex(p))
        }
        ProtocolConsts.MsgType.TASKBAR_ICON -> {
            requireMin(p, ProtocolConsts.Taskbar.ICON_ID_BYTES + 1)
            StMessage.TaskbarIcon(
                iconId = bytesToHex(p.copyOfRange(0, ProtocolConsts.Taskbar.ICON_ID_BYTES)),
                fin = p[ProtocolConsts.Taskbar.ICON_ID_BYTES].toInt() and 0x01 != 0,
                data = p.copyOfRange(ProtocolConsts.Taskbar.ICON_ID_BYTES + 1, p.size),
            )
        }
        ProtocolConsts.MsgType.FILE_OFFER -> decodeFileOffer(p)
        ProtocolConsts.MsgType.FILE_ACCEPT -> {
            requireLen(p, 2)
            StMessage.FileAccept(p[0].toInt() and 0xFF, p[1].toInt() and 0xFF)
        }
        ProtocolConsts.MsgType.FILE_DATA -> {
            requireMin(p, 1)
            StMessage.FileData(p[0].toInt() and 0xFF, p.copyOfRange(1, p.size))
        }
        ProtocolConsts.MsgType.FILE_CANCEL -> {
            requireLen(p, 2)
            StMessage.FileCancel(p[0].toInt() and 0xFF, p[1].toInt() and 0xFF)
        }
        ProtocolConsts.MsgType.FILE_RESULT -> {
            requireLen(p, 2)
            StMessage.FileResult(p[0].toInt() and 0xFF, p[1].toInt() and 0xFF)
        }
        ProtocolConsts.MsgType.AUDIO_REQ -> {
            requireLen(p, 1)
            when (p[0].toInt() and 0xFF) {
                0 -> StMessage.AudioReq(on = false)
                1 -> StMessage.AudioReq(on = true)
                else -> throw ProtocolException("AUDIO_REQ on 值非法（仅 0/1）")
            }
        }
        ProtocolConsts.MsgType.AUDIO_CFG -> decodeAudioCfg(p)
        ProtocolConsts.MsgType.AUDIO_DATA -> {
            requireMin(p, 2) // flags + 至少 1 字节音频数据
            val flags = p[0].toInt() and 0xFF
            if (flags != 0) throw ProtocolException("AUDIO_DATA flags 保留位非 0")
            StMessage.AudioData(p.copyOfRange(1, p.size))
        }
        ProtocolConsts.MsgType.AUDIO_STAT -> {
            requireLen(p, 6)
            val bb = ByteBuffer.wrap(p).order(ByteOrder.LITTLE_ENDIAN)
            StMessage.AudioStat(
                bufferedMs = bb.short.toInt() and 0xFFFF,
                underrunCount = bb.short.toInt() and 0xFFFF,
                droppedFrames = bb.short.toInt() and 0xFFFF,
            )
        }
        ProtocolConsts.MsgType.AUDIO_STOP -> {
            requireLen(p, 1)
            StMessage.AudioStop(p[0].toInt() and 0xFF)
        }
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
            StMessage.ClipboardImage(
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
            StMessage.ClipboardImageAck(
                id = ByteBuffer.wrap(p, 0, 4).order(ByteOrder.LITTLE_ENDIAN).int,
                result = result,
            )
        }
        ProtocolConsts.MsgType.PING -> {
            requireLen(p, 8)
            StMessage.Ping(ByteBuffer.wrap(p).order(ByteOrder.LITTLE_ENDIAN).long)
        }
        ProtocolConsts.MsgType.PONG -> {
            requireLen(p, 8)
            StMessage.Pong(ByteBuffer.wrap(p).order(ByteOrder.LITTLE_ENDIAN).long)
        }
        ProtocolConsts.MsgType.BYE -> {
            requireLen(p, 1)
            StMessage.Bye(p[0].toInt() and 0xFF)
        }
        else -> StMessage.Unknown(type, p)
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
    private fun encodeClipboardImage(m: StMessage.ClipboardImage): ByteArray {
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

    /** FILE_OFFER 编码：[tid][nameLen][name UTF-8][size:u64 LE][sha256:32B]（协议 v1.2/0.8.0）。 */
    private fun encodeFileOffer(m: StMessage.FileOffer): ByteArray {
        val name = m.name.toByteArray(Charsets.UTF_8)
        check(name.size in 1..ProtocolConsts.FileTransfer.MAX_NAME_BYTES) {
            "FILE_OFFER 文件名 ${name.size} 字节越界（1..${ProtocolConsts.FileTransfer.MAX_NAME_BYTES}）"
        }
        check(m.sha256.size == ProtocolConsts.FileTransfer.SHA256_BYTES) {
            "FILE_OFFER sha256 必须 ${ProtocolConsts.FileTransfer.SHA256_BYTES} 字节"
        }
        check(m.size >= 0) { "FILE_OFFER size 不能为负" }
        return ByteBuffer.allocate(2 + name.size + 8 + ProtocolConsts.FileTransfer.SHA256_BYTES)
            .order(ByteOrder.LITTLE_ENDIAN)
            .put(m.tid.toByte())
            .put(name.size.toByte())
            .put(name)
            .putLong(m.size)
            .put(m.sha256)
            .array()
    }

    private fun decodeFileOffer(p: ByteArray): StMessage {
        val fixedTail = 8 + ProtocolConsts.FileTransfer.SHA256_BYTES // size + sha256
        requireMin(p, 2 + fixedTail)
        val nameLen = p[1].toInt() and 0xFF
        requireLen(p, 2 + nameLen + fixedTail)
        val sha = p.copyOfRange(2 + nameLen + 8, p.size)
        return StMessage.FileOffer(
            tid = p[0].toInt() and 0xFF,
            name = String(p, 2, nameLen, Charsets.UTF_8),
            size = ByteBuffer.wrap(p, 2 + nameLen, 8).order(ByteOrder.LITTLE_ENDIAN).long,
            sha256 = sha,
        )
    }

    /** FILE_DATA 编码：[tid][data ≤4095B]；空数据块无意义（结束由累计字节数判定）。 */
    private fun encodeFileData(m: StMessage.FileData): ByteArray {
        check(m.data.size in 1..ProtocolConsts.FileTransfer.MAX_CHUNK_DATA_BYTES) {
            "FILE_DATA 数据块 ${m.data.size} 字节越界（1..${ProtocolConsts.FileTransfer.MAX_CHUNK_DATA_BYTES}）"
        }
        val payload = ByteArray(1 + m.data.size)
        payload[0] = m.tid.toByte()
        m.data.copyInto(payload, 1)
        return payload
    }

    /**
     * AUDIO_CFG 编码：[codec][sampleRate:u32 LE][channels][bitrateKbps:u16 LE][ascLen][asc]（协议 v1.7/0.26.0）。
     * codec 未收录 / ascLen 越界 / 采样率非正 / 声道越界均为编码错误。
     */
    private fun encodeAudioCfg(m: StMessage.AudioCfg): ByteArray {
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

    private fun decodeAudioCfg(p: ByteArray): StMessage {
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
        return StMessage.AudioCfg(
            codec = codec,
            sampleRate = ByteBuffer.wrap(p, 1, 4).order(ByteOrder.LITTLE_ENDIAN).int,
            channels = channels,
            bitrateKbps = ByteBuffer.wrap(p, 6, 2).order(ByteOrder.LITTLE_ENDIAN).short.toInt() and 0xFFFF,
            asc = p.copyOfRange(9, 9 + ascLen),
        )
    }

    /** AUDIO_DATA 编码：[flags=0][data ≤4095B]；空数据帧无意义（连续流靠发送节奏维持）。 */
    private fun encodeAudioData(m: StMessage.AudioData): ByteArray {
        check(m.data.size in 1..ProtocolConsts.Audio.MAX_DATA_BYTES) {
            "AUDIO_DATA 数据 ${m.data.size} 字节越界（1..${ProtocolConsts.Audio.MAX_DATA_BYTES}）"
        }
        val payload = ByteArray(1 + m.data.size)
        payload[0] = 0x00 // flags 保留位恒 0
        m.data.copyInto(payload, 1)
        return payload
    }

    /**
     * TASKBAR_SYNC 编码：[count][item×(id:u64][state][iconId:16B][titleLen][title]]（协议 v1.6/0.24.0）。
     * 条目数/iconId 长度/标题字节数越界均为编码错误。
     */
    private fun encodeTaskbarSync(m: StMessage.TaskbarSync): ByteArray {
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

    private fun decodeTaskbarSync(p: ByteArray): StMessage {
        requireMin(p, 1)
        val count = p[0].toInt() and 0xFF
        if (count > ProtocolConsts.Taskbar.MAX_ITEMS) {
            throw ProtocolException("TASKBAR_SYNC 条目数 $count 越界（≤${ProtocolConsts.Taskbar.MAX_ITEMS}）")
        }
        val items = ArrayList<StMessage.TaskbarApp>(count)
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
            items.add(StMessage.TaskbarApp(id, state, iconId, title))
        }
        if (i != p.size) throw ProtocolException("TASKBAR_SYNC 载荷尾部多余 ${p.size - i} 字节")
        return StMessage.TaskbarSync(items)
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

    private fun requireLen(p: ByteArray, expected: Int, message: StMessage): StMessage {
        requireLen(p, expected)
        return message
    }

    private fun requireMin(p: ByteArray, min: Int) {
        check(p.size >= min) { "载荷长度 ${p.size} < 最低 $min" }
    }
}
