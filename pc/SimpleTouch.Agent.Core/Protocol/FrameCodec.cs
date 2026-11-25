using System.Buffers.Binary;

namespace SimpleTouch.Core.Protocol;

/// <summary>帧编解码：[len:u16][type:u8][seq:u8][payload]，小端。与 docs/protocol.md §2 对应。</summary>
public static class FrameCodec
{
    public static byte TypeOf(ProtocolMessage message) => message switch
    {
        HelloMessage => ProtocolConsts.MsgType.Hello,
        ReadyMessage => ProtocolConsts.MsgType.Ready,
        MouseMoveMessage => ProtocolConsts.MsgType.MouseMove,
        MouseButtonMessage => ProtocolConsts.MsgType.MouseButton,
        MouseScrollMessage => ProtocolConsts.MsgType.MouseScroll,
        KeyMessage => ProtocolConsts.MsgType.Key,
        TextMessage => ProtocolConsts.MsgType.Text,
        HotkeyMessage => ProtocolConsts.MsgType.Hotkey,
        HotkeyKeysMessage => ProtocolConsts.MsgType.HotkeyKeys,
        GamepadTapMessage => ProtocolConsts.MsgType.GamepadTap,
        GamepadBtnMessage => ProtocolConsts.MsgType.GamepadBtn,
        GamepadAxisMessage => ProtocolConsts.MsgType.GamepadAxis,
        TaskbarSyncMessage => ProtocolConsts.MsgType.TaskbarSync,
        TaskbarActionMessage => ProtocolConsts.MsgType.TaskbarAction,
        TaskbarIconRequestMessage => ProtocolConsts.MsgType.TaskbarIconReq,
        TaskbarIconMessage => ProtocolConsts.MsgType.TaskbarIcon,
        ClipboardSetMessage => ProtocolConsts.MsgType.ClipboardSet,
        FileOfferMessage => ProtocolConsts.MsgType.FileOffer,
        FileAcceptMessage => ProtocolConsts.MsgType.FileAccept,
        FileDataMessage => ProtocolConsts.MsgType.FileData,
        FileCancelMessage => ProtocolConsts.MsgType.FileCancel,
        FileResultMessage => ProtocolConsts.MsgType.FileResult,
        AudioReqMessage => ProtocolConsts.MsgType.AudioReq,
        AudioCfgMessage => ProtocolConsts.MsgType.AudioCfg,
        AudioDataMessage => ProtocolConsts.MsgType.AudioData,
        AudioStatMessage => ProtocolConsts.MsgType.AudioStat,
        AudioStopMessage => ProtocolConsts.MsgType.AudioStop,
        ClipboardImageMessage => ProtocolConsts.MsgType.ClipboardImage,
        ClipboardImageAckMessage => ProtocolConsts.MsgType.ClipboardImageAck,
        ClipboardPasteMessage => ProtocolConsts.MsgType.ClipboardPaste,
        ClipboardPasteAckMessage => ProtocolConsts.MsgType.ClipboardPasteAck,
        MicReqMessage => ProtocolConsts.MsgType.MicReq,
        MicCfgMessage => ProtocolConsts.MsgType.MicCfg,
        MicDataMessage => ProtocolConsts.MsgType.MicData,
        MicStatMessage => ProtocolConsts.MsgType.MicStat,
        MicStopMessage => ProtocolConsts.MsgType.MicStop,
        FolderSyncMessage => ProtocolConsts.MsgType.FolderSync,
        FolderListRequestMessage => ProtocolConsts.MsgType.FolderListReq,
        FolderListMessage => ProtocolConsts.MsgType.FolderList,
        FolderActionMessage => ProtocolConsts.MsgType.FolderAction,
        FolderResultMessage => ProtocolConsts.MsgType.FolderResult,
        FolderThumbRequestMessage => ProtocolConsts.MsgType.FolderThumbReq,
        FolderThumbMessage => ProtocolConsts.MsgType.FolderThumb,
        FolderPreviewRequestMessage => ProtocolConsts.MsgType.FolderPreviewReq,
        FolderPreviewMessage => ProtocolConsts.MsgType.FolderPreview,
        LanInfoMessage => ProtocolConsts.MsgType.LanInfo,
        LanInfoRequestMessage => ProtocolConsts.MsgType.LanInfoReq,
        PingMessage => ProtocolConsts.MsgType.Ping,
        PongMessage => ProtocolConsts.MsgType.Pong,
        ByeMessage => ProtocolConsts.MsgType.Bye,
        UnknownMessage u => u.Type,
        _ => throw new InvalidOperationException($"未知消息类型: {message.GetType().Name}"),
    };

    public static byte[] Encode(ProtocolMessage message, byte seq)
    {
        var payload = EncodePayload(message);
        if (payload.Length > ProtocolConsts.MaxPayloadSize)
            throw new InvalidOperationException($"payload {payload.Length} 超上限 {ProtocolConsts.MaxPayloadSize}");

        var frame = new byte[ProtocolConsts.FrameHeaderSize + payload.Length];
        BinaryPrimitives.WriteUInt16LittleEndian(frame, (ushort)payload.Length);
        frame[2] = TypeOf(message);
        frame[3] = seq;
        payload.CopyTo(frame, 4);
        return frame;
    }

    public static ParsedFrame Decode(byte[] frame) => Decode(frame, 0, frame.Length);

    public static ParsedFrame Decode(byte[] buffer, int offset, int count)
    {
        if (count < ProtocolConsts.FrameHeaderSize)
            throw new InvalidDataException("帧不完整：不足 4 字节帧头");
        int len = BinaryPrimitives.ReadUInt16LittleEndian(buffer.AsSpan(offset));
        if (len > ProtocolConsts.MaxPayloadSize)
            throw new InvalidDataException($"payload 超上限: {len}");
        if (count < ProtocolConsts.FrameHeaderSize + len)
            throw new InvalidDataException("帧不完整：payload 截断");

        byte type = buffer[offset + 2];
        byte seq = buffer[offset + 3];
        var payload = buffer.AsSpan(offset + 4, len).ToArray();
        return new ParsedFrame(seq, DecodePayload(type, payload));
    }

    private static byte[] EncodePayload(ProtocolMessage m) => m switch
    {
        HelloMessage h => EncodeHello(h),
        ReadyMessage => [],
        MouseMoveMessage mv => Bytes16(mv.Dx, mv.Dy),
        MouseButtonMessage b => [b.Button, b.Action],
        MouseScrollMessage s => [(byte)s.Dx, (byte)s.Dy],
        KeyMessage k => [k.Code, k.Action, k.Mods],
        TextMessage t => EncodeFragment(t.Fin, t.Data),
        HotkeyMessage hk => Bytes16((short)hk.PresetId),
        HotkeyKeysMessage k => EncodeHotkeyKeys(k),
        GamepadTapMessage g => EncodeGamepadTap(g),
        GamepadBtnMessage g => EncodeGamepadBtn(g),
        GamepadAxisMessage a => Bytes16(a.X, a.Y),
        TaskbarSyncMessage s => EncodeTaskbarSync(s),
        TaskbarActionMessage a => EncodeTaskbarAction(a),
        TaskbarIconRequestMessage r => HexTo16(r.IconId, "TASKBAR_ICON_REQ iconId"),
        TaskbarIconMessage i => EncodeTaskbarIcon(i),
        ClipboardSetMessage c => EncodeFragment(c.Fin, c.Data),
        FileOfferMessage o => EncodeFileOffer(o),
        FileAcceptMessage a => [a.TransferId, a.Result],
        FileDataMessage d => EncodeFileData(d),
        FileCancelMessage c => [c.TransferId, c.Reason],
        FileResultMessage r => [r.TransferId, r.Result],
        AudioReqMessage a => [(byte)(a.On ? 0x01 : 0x00)],
        AudioCfgMessage c => EncodeAudioCfg(c),
        AudioDataMessage d => EncodeAudioData(d),
        AudioStatMessage s => EncodeAudioStat(s),
        AudioStopMessage s => [s.Reason],
        ClipboardImageMessage i => EncodeClipboardImage(i),
        ClipboardImageAckMessage a => EncodeClipboardImageAck(a),
        ClipboardPasteMessage p => EncodeClipboardPaste(p),
        ClipboardPasteAckMessage a => EncodeClipboardPasteAck(a),
        MicReqMessage r => [(byte)(r.On ? 0x01 : 0x00)],
        MicCfgMessage c => EncodeMicCfg(c),
        MicDataMessage d => EncodeMicData(d),
        MicStatMessage s => EncodeMicStat(s),
        MicStopMessage s => [s.Reason],
        FolderSyncMessage s => EncodeFolderSync(s),
        FolderListRequestMessage r => EncodeFolderListRequest(r),
        FolderListMessage l => EncodeFolderList(l),
        FolderActionMessage a => EncodeFolderAction(a),
        FolderResultMessage r => EncodeFolderResult(r),
        FolderThumbRequestMessage r => HexTo16(r.ThumbId, "FOLDER_THUMB_REQ thumbId"),
        FolderThumbMessage t => EncodeFolderThumb(t),
        FolderPreviewRequestMessage r => EncodeFolderPreviewRequest(r),
        FolderPreviewMessage p => EncodeFolderPreview(p),
        LanInfoMessage i => EncodeLanInfo(i),
        LanInfoRequestMessage => [],
        PingMessage p => BitConverter.GetBytes(p.Timestamp),
        PongMessage p => BitConverter.GetBytes(p.Timestamp),
        ByeMessage b => [b.Reason],
        UnknownMessage u => (byte[])u.Payload.Clone(),
        _ => throw new InvalidOperationException($"未知消息类型: {m.GetType().Name}"),
    };

    private static ProtocolMessage DecodePayload(byte type, byte[] p) => type switch
    {
        ProtocolConsts.MsgType.Hello => DecodeHello(p),
        ProtocolConsts.MsgType.Ready => RequireEmpty(p, new ReadyMessage()),
        ProtocolConsts.MsgType.MouseMove => RequireLen(p, 4, new MouseMoveMessage(
            BinaryPrimitives.ReadInt16LittleEndian(p),
            BinaryPrimitives.ReadInt16LittleEndian(p.AsSpan(2)))),
        ProtocolConsts.MsgType.MouseButton => RequireLen(p, 2, new MouseButtonMessage(p[0], p[1])),
        ProtocolConsts.MsgType.MouseScroll => RequireLen(p, 2, new MouseScrollMessage((sbyte)p[0], (sbyte)p[1])),
        ProtocolConsts.MsgType.Key => RequireLen(p, 3, new KeyMessage(p[0], p[1], p[2])),
        ProtocolConsts.MsgType.Text => DecodeFragment(p, static (fin, data) => new TextMessage(fin, data)),
        ProtocolConsts.MsgType.Hotkey => RequireLen(p, 2, new HotkeyMessage(BinaryPrimitives.ReadUInt16LittleEndian(p))),
        ProtocolConsts.MsgType.HotkeyKeys => DecodeHotkeyKeys(p),
        ProtocolConsts.MsgType.GamepadTap => DecodeGamepadTap(p),
        ProtocolConsts.MsgType.GamepadBtn => DecodeGamepadBtn(p),
        ProtocolConsts.MsgType.GamepadAxis => RequireLen(p, 4, new GamepadAxisMessage(
            BinaryPrimitives.ReadInt16LittleEndian(p),
            BinaryPrimitives.ReadInt16LittleEndian(p.AsSpan(2)))),
        ProtocolConsts.MsgType.TaskbarSync => DecodeTaskbarSync(p),
        ProtocolConsts.MsgType.TaskbarAction => DecodeTaskbarAction(p),
        ProtocolConsts.MsgType.TaskbarIconReq => RequireLen(
            p, ProtocolConsts.Taskbar.IconIdBytes,
            new TaskbarIconRequestMessage(BytesToHex(p))),
        ProtocolConsts.MsgType.TaskbarIcon => DecodeTaskbarIcon(p),
        ProtocolConsts.MsgType.ClipboardSet => DecodeFragment(p, static (fin, data) => new ClipboardSetMessage(fin, data)),
        ProtocolConsts.MsgType.FileOffer => DecodeFileOffer(p),
        ProtocolConsts.MsgType.FileAccept => RequireLen(p, 2, new FileAcceptMessage(p[0], p[1])),
        ProtocolConsts.MsgType.FileData => p.Length < 1
            ? throw new InvalidDataException("FILE_DATA 载荷缺少 tid")
            : new FileDataMessage(p[0], p.AsSpan(1).ToArray()),
        ProtocolConsts.MsgType.FileCancel => RequireLen(p, 2, new FileCancelMessage(p[0], p[1])),
        ProtocolConsts.MsgType.FileResult => RequireLen(p, 2, new FileResultMessage(p[0], p[1])),
        ProtocolConsts.MsgType.AudioReq => DecodeAudioReq(p),
        ProtocolConsts.MsgType.AudioCfg => DecodeAudioCfg(p),
        ProtocolConsts.MsgType.AudioData => DecodeAudioData(p),
        ProtocolConsts.MsgType.AudioStat => RequireLen(p, 6, new AudioStatMessage(
            BinaryPrimitives.ReadUInt16LittleEndian(p),
            BinaryPrimitives.ReadUInt16LittleEndian(p.AsSpan(2)),
            BinaryPrimitives.ReadUInt16LittleEndian(p.AsSpan(4)))),
        ProtocolConsts.MsgType.AudioStop => RequireLen(p, 1, new AudioStopMessage(p[0])),
        ProtocolConsts.MsgType.MicReq => DecodeMicReq(p),
        ProtocolConsts.MsgType.MicCfg => DecodeMicCfg(p),
        ProtocolConsts.MsgType.MicData => DecodeMicData(p),
        ProtocolConsts.MsgType.MicStat => RequireLen(p, 6, new MicStatMessage(
            BinaryPrimitives.ReadUInt16LittleEndian(p),
            BinaryPrimitives.ReadUInt16LittleEndian(p.AsSpan(2)),
            BinaryPrimitives.ReadUInt16LittleEndian(p.AsSpan(4)))),
        ProtocolConsts.MsgType.MicStop => RequireLen(p, 1, new MicStopMessage(p[0])),
        ProtocolConsts.MsgType.FolderSync => DecodeFolderSync(p),
        ProtocolConsts.MsgType.FolderListReq => DecodeFolderListRequest(p),
        ProtocolConsts.MsgType.FolderList => DecodeFolderList(p),
        ProtocolConsts.MsgType.FolderAction => DecodeFolderAction(p),
        ProtocolConsts.MsgType.FolderResult => DecodeFolderResult(p),
        ProtocolConsts.MsgType.FolderThumbReq => RequireLen(
            p, ProtocolConsts.Folder.ThumbIdBytes,
            new FolderThumbRequestMessage(BytesToHex(p))),
        ProtocolConsts.MsgType.FolderThumb => DecodeFolderThumb(p),
        ProtocolConsts.MsgType.FolderPreviewReq => DecodeFolderPreviewRequest(p),
        ProtocolConsts.MsgType.FolderPreview => DecodeFolderPreview(p),
        ProtocolConsts.MsgType.LanInfo => DecodeLanInfo(p),
        ProtocolConsts.MsgType.LanInfoReq => RequireEmpty(p, new LanInfoRequestMessage()),
        ProtocolConsts.MsgType.ClipboardImage => DecodeClipboardImage(p),
        ProtocolConsts.MsgType.ClipboardImageAck => DecodeClipboardImageAck(p),
        ProtocolConsts.MsgType.ClipboardPaste => DecodeClipboardPaste(p),
        ProtocolConsts.MsgType.ClipboardPasteAck => DecodeClipboardPasteAck(p),
        ProtocolConsts.MsgType.Ping => RequireLen(p, 8, new PingMessage(BinaryPrimitives.ReadInt64LittleEndian(p))),
        ProtocolConsts.MsgType.Pong => RequireLen(p, 8, new PongMessage(BinaryPrimitives.ReadInt64LittleEndian(p))),
        ProtocolConsts.MsgType.Bye => RequireLen(p, 1, new ByeMessage(p[0])),
        _ => new UnknownMessage(type, p),
    };

    // ---------- LAN_INFO（协议 v1.12/0.37.0，docs/protocol.md §4） ----------

    /// <summary>
    /// LAN_INFO 编码：[flags][port:u16][pcId:16B][nameLen][name][addrCount][ipv4 4B×n]。
    /// flags 保留位非 0、未监听时 port/地址非空、监听中无地址或 port=0 均为编码异常。
    /// </summary>
    private static byte[] EncodeLanInfo(LanInfoMessage m)
    {
        const byte allowed = ProtocolConsts.Lan.FlagListening | ProtocolConsts.Lan.FlagPairingEnabled;
        if ((m.Flags & ~allowed) != 0)
            throw new InvalidOperationException($"LAN_INFO flags 保留位非 0: 0x{m.Flags:X2}");
        bool listening = (m.Flags & ProtocolConsts.Lan.FlagListening) != 0;
        if (listening)
        {
            if (m.Port == 0)
                throw new InvalidOperationException("LAN_INFO 监听中 port 不能为 0");
            if (m.Addresses.Count is < 1 or > ProtocolConsts.Lan.MaxAddresses)
                throw new InvalidOperationException(
                    $"LAN_INFO 地址数 {m.Addresses.Count} 越界（监听中 1..{ProtocolConsts.Lan.MaxAddresses}）");
        }
        else if (m.Port != 0 || m.Addresses.Count != 0)
        {
            throw new InvalidOperationException("LAN_INFO 未监听时 port 必须为 0 且地址为空");
        }

        var pcId = HexTo16(m.PcId, "LAN_INFO pcId");
        var name = System.Text.Encoding.UTF8.GetBytes(m.Name);
        if (name.Length > ProtocolConsts.Lan.MaxNameBytes)
            throw new InvalidOperationException(
                $"LAN_INFO 名称 {name.Length} 字节超上限 {ProtocolConsts.Lan.MaxNameBytes}");
        var addresses = new byte[m.Addresses.Count][];
        for (int i = 0; i < addresses.Length; i++)
            addresses[i] = ParseIpv4(m.Addresses[i], "LAN_INFO address");

        var payload = new byte[21 + name.Length + 4 * addresses.Length];
        payload[0] = m.Flags;
        BinaryPrimitives.WriteUInt16LittleEndian(payload.AsSpan(1), m.Port);
        pcId.CopyTo(payload, 3);
        payload[19] = (byte)name.Length;
        name.CopyTo(payload, 20);
        payload[20 + name.Length] = (byte)addresses.Length;
        for (int i = 0; i < addresses.Length; i++)
            addresses[i].CopyTo(payload, 21 + name.Length + i * 4);
        return payload;
    }

    private static LanInfoMessage DecodeLanInfo(byte[] p)
    {
        if (p.Length < 21)
            throw new InvalidDataException($"LAN_INFO 载荷长度 {p.Length} < 最低 21");
        byte flags = p[0];
        if ((flags & ~(ProtocolConsts.Lan.FlagListening | ProtocolConsts.Lan.FlagPairingEnabled)) != 0)
            throw new InvalidDataException($"LAN_INFO flags 保留位非 0: 0x{flags:X2}");
        ushort port = BinaryPrimitives.ReadUInt16LittleEndian(p.AsSpan(1));
        int nameLen = p[19];
        if (nameLen > ProtocolConsts.Lan.MaxNameBytes)
            throw new InvalidDataException(
                $"LAN_INFO nameLen {nameLen} 超上限 {ProtocolConsts.Lan.MaxNameBytes}");
        if (p.Length < 21 + nameLen)
            throw new InvalidDataException("LAN_INFO 载荷在 addrCount 前截断");
        int count = p[20 + nameLen];
        if (count > ProtocolConsts.Lan.MaxAddresses)
            throw new InvalidDataException(
                $"LAN_INFO addrCount {count} 超上限 {ProtocolConsts.Lan.MaxAddresses}");
        if (p.Length != 21 + nameLen + count * 4)
            throw new InvalidDataException(
                $"LAN_INFO 载荷长度 {p.Length} ≠ 期望 {21 + nameLen + count * 4}");

        bool listening = (flags & ProtocolConsts.Lan.FlagListening) != 0;
        if (listening)
        {
            if (port == 0) throw new InvalidDataException("LAN_INFO 监听中 port 不能为 0");
            if (count == 0) throw new InvalidDataException("LAN_INFO 监听中至少需要 1 个地址");
        }
        else if (port != 0 || count != 0)
        {
            throw new InvalidDataException("LAN_INFO 未监听时 port 必须为 0 且地址为空");
        }

        var addresses = new string[count];
        for (int i = 0; i < count; i++)
            addresses[i] = FormatIpv4(p.AsSpan(21 + nameLen + i * 4, 4));
        return new LanInfoMessage(
            flags, port,
            BytesToHex(p, 3, ProtocolConsts.Lan.PcIdBytes),
            System.Text.Encoding.UTF8.GetString(p, 20, nameLen),
            addresses);
    }

    /// <summary>严格解析点分 IPv4（4 段 0..255）；产出 4B。</summary>
    private static byte[] ParseIpv4(string value, string what)
    {
        var parts = value.Split('.');
        if (parts.Length != 4)
            throw new InvalidOperationException($"{what} 不是点分 IPv4: {value}");
        var bytes = new byte[4];
        for (int i = 0; i < 4; i++)
        {
            if (parts[i].Length is 0 or > 3 ||
                !byte.TryParse(parts[i], System.Globalization.NumberStyles.None,
                    System.Globalization.CultureInfo.InvariantCulture, out bytes[i]))
            {
                throw new InvalidOperationException($"{what} 不是点分 IPv4: {value}");
            }
        }
        return bytes;
    }

    private static string FormatIpv4(ReadOnlySpan<byte> b) => $"{b[0]}.{b[1]}.{b[2]}.{b[3]}";

    private static byte[] EncodeHello(HelloMessage h)
    {
        var name = System.Text.Encoding.UTF8.GetBytes(h.Name);
        if (name.Length > 255) throw new InvalidOperationException("name 超过 255 字节");
        var payload = new byte[7 + name.Length];
        BinaryPrimitives.WriteUInt16LittleEndian(payload, (ushort)h.Version);
        BinaryPrimitives.WriteUInt32LittleEndian(payload.AsSpan(2), (uint)h.Caps);
        payload[6] = (byte)name.Length;
        name.CopyTo(payload, 7);
        return payload;
    }

    private static HelloMessage DecodeHello(byte[] p)
    {
        if (p.Length < 7) throw new InvalidDataException("HELLO 载荷不足 7 字节");
        int nameLen = p[6];
        if (p.Length != 7 + nameLen) throw new InvalidDataException("HELLO name 长度不符");
        var name = System.Text.Encoding.UTF8.GetString(p, 7, nameLen);
        return new HelloMessage(
            BinaryPrimitives.ReadUInt16LittleEndian(p),
            (int)BinaryPrimitives.ReadUInt32LittleEndian(p.AsSpan(2)),
            name);
    }

    private static byte[] EncodeFragment(bool fin, byte[] data)
    {
        var payload = new byte[1 + data.Length];
        payload[0] = fin ? (byte)0x01 : (byte)0x00;
        data.CopyTo(payload, 1);
        return payload;
    }

    private static ProtocolMessage DecodeFragment(byte[] p, Func<bool, byte[], ProtocolMessage> factory)
    {
        if (p.Length < 1) throw new InvalidDataException("分帧载荷缺少 flags");
        return factory((p[0] & 0x01) != 0, p.AsSpan(1).ToArray());
    }

    private static byte[] Bytes16(short a, short b)
    {
        var payload = new byte[4];
        BinaryPrimitives.WriteInt16LittleEndian(payload, a);
        BinaryPrimitives.WriteInt16LittleEndian(payload.AsSpan(2), b);
        return payload;
    }

    private static byte[] Bytes16(short a)
    {
        var payload = new byte[2];
        BinaryPrimitives.WriteInt16LittleEndian(payload, a);
        return payload;
    }

    private static ProtocolMessage RequireLen(byte[] p, int expected, ProtocolMessage message)
    {
        if (p.Length != expected)
            throw new InvalidDataException($"载荷长度 {p.Length} ≠ 期望 {expected}");
        return message;
    }

    /// <summary>HOTKEY_KEYS 编码：[count:u8][steps×(mods:u8, vk:u8)]；步数 1..8 越界即编码异常。</summary>
    private static byte[] EncodeHotkeyKeys(HotkeyKeysMessage k)
    {
        int count = k.Steps.Count;
        if (count < 1 || count > ProtocolConsts.MaxHotkeyKeysSteps)
            throw new InvalidOperationException($"HOTKEY_KEYS 步数 {count} 越界（1..{ProtocolConsts.MaxHotkeyKeysSteps}）");
        if (k.Steps.Any(s => s.Vk > 0xFF))
            throw new InvalidOperationException("HOTKEY_KEYS vk 超出 u8 范围");
        var payload = new byte[1 + count * 2];
        payload[0] = (byte)count;
        for (int i = 0; i < count; i++)
        {
            payload[1 + i * 2] = k.Steps[i].Mods;
            payload[2 + i * 2] = (byte)k.Steps[i].Vk;
        }
        return payload;
    }

    private static ProtocolMessage DecodeHotkeyKeys(byte[] p)
    {
        if (p.Length < 1) throw new InvalidDataException("HOTKEY_KEYS 载荷缺少 count");
        int count = p[0];
        if (count < 1 || count > ProtocolConsts.MaxHotkeyKeysSteps)
            throw new InvalidDataException($"HOTKEY_KEYS 步数 {count} 越界（1..{ProtocolConsts.MaxHotkeyKeysSteps}）");
        if (p.Length != 1 + count * 2)
            throw new InvalidDataException($"HOTKEY_KEYS 载荷长度 {p.Length} ≠ 期望 {1 + count * 2}");
        var steps = new HotkeyStep[count];
        for (int i = 0; i < count; i++)
            steps[i] = new HotkeyStep(p[1 + i * 2], p[2 + i * 2]);
        return new HotkeyKeysMessage(steps);
    }

    private static ProtocolMessage RequireEmpty(byte[] p, ProtocolMessage message) => RequireLen(p, 0, message);

    /// <summary>GAMEPAD_TAP 编码：[button:u8]，值域 1..16 越界即编码异常（协议 v1.3/0.21.0）。</summary>
    private static byte[] EncodeGamepadTap(GamepadTapMessage g)
    {
        if (!ProtocolConsts.GamepadButton.IsValid(g.Button))
            throw new InvalidOperationException($"GAMEPAD_TAP button {g.Button} 越界（1..{ProtocolConsts.GamepadButton.Max}）");
        return [g.Button];
    }

    private static ProtocolMessage DecodeGamepadTap(byte[] p)
    {
        if (p.Length != 1)
            throw new InvalidDataException($"载荷长度 {p.Length} ≠ 期望 1");
        byte button = p[0];
        if (!ProtocolConsts.GamepadButton.IsValid(button))
            throw new InvalidDataException($"GAMEPAD_TAP button {button} 越界（1..{ProtocolConsts.GamepadButton.Max}）");
        return new GamepadTapMessage(button);
    }

    /// <summary>GAMEPAD_BTN 编码：[button:u8][down:u8]（down: 1=按下, 0=抬起），越界即编码异常（协议 v1.4/0.22.0）。</summary>
    private static byte[] EncodeGamepadBtn(GamepadBtnMessage g)
    {
        if (!ProtocolConsts.GamepadButton.IsValid(g.Button))
            throw new InvalidOperationException($"GAMEPAD_BTN button {g.Button} 越界（1..{ProtocolConsts.GamepadButton.Max}）");
        return [g.Button, g.Down ? (byte)0x01 : (byte)0x00];
    }

    private static ProtocolMessage DecodeGamepadBtn(byte[] p)
    {
        if (p.Length != 2)
            throw new InvalidDataException($"载荷长度 {p.Length} ≠ 期望 2");
        byte button = p[0];
        if (!ProtocolConsts.GamepadButton.IsValid(button))
            throw new InvalidDataException($"GAMEPAD_BTN button {button} 越界（1..{ProtocolConsts.GamepadButton.Max}）");
        return p[1] switch
        {
            0x00 => new GamepadBtnMessage(button, Down: false),
            0x01 => new GamepadBtnMessage(button, Down: true),
            _ => throw new InvalidDataException($"GAMEPAD_BTN down 值非法: 0x{p[1]:X2}（仅 0/1）"),
        };
    }

    /// <summary>
    /// CLIPBOARD_IMAGE 编码：[id:u32 LE][total:u32 LE][flags][data ≤4087B]（协议 v1.8/0.30.0）。
    /// total 越界 / 数据块超上限均为编码异常（与 TASKBAR_ICON 同风格）。
    /// </summary>
    private static byte[] EncodeClipboardImage(ClipboardImageMessage i)
    {
        if (i.Total < 1 || i.Total > ProtocolConsts.ClipboardImage.MaxTotalBytes)
            throw new InvalidOperationException(
                $"CLIPBOARD_IMAGE total {i.Total} 越界（1..{ProtocolConsts.ClipboardImage.MaxTotalBytes}）");
        if (i.Data.Length > ProtocolConsts.ClipboardImage.MaxChunkDataBytes)
            throw new InvalidOperationException(
                $"CLIPBOARD_IMAGE 数据块 {i.Data.Length} 字节超上限 {ProtocolConsts.ClipboardImage.MaxChunkDataBytes}");
        var payload = new byte[9 + i.Data.Length];
        BinaryPrimitives.WriteUInt32LittleEndian(payload, i.Id);
        BinaryPrimitives.WriteUInt32LittleEndian(payload.AsSpan(4), (uint)i.Total);
        payload[8] = i.Fin ? (byte)0x01 : (byte)0x00;
        i.Data.CopyTo(payload, 9);
        return payload;
    }

    private static ClipboardImageMessage DecodeClipboardImage(byte[] p)
    {
        if (p.Length < 9) throw new InvalidDataException($"CLIPBOARD_IMAGE 载荷长度 {p.Length} < 最低 9");
        uint id = BinaryPrimitives.ReadUInt32LittleEndian(p);
        uint total = BinaryPrimitives.ReadUInt32LittleEndian(p.AsSpan(4));
        if (total < 1 || total > ProtocolConsts.ClipboardImage.MaxTotalBytes)
            throw new InvalidDataException(
                $"CLIPBOARD_IMAGE total {total} 越界（1..{ProtocolConsts.ClipboardImage.MaxTotalBytes}）");
        var data = p.AsSpan(9).ToArray();
        if (data.Length > ProtocolConsts.ClipboardImage.MaxChunkDataBytes)
            throw new InvalidDataException(
                $"CLIPBOARD_IMAGE 数据块 {data.Length} 字节超上限 {ProtocolConsts.ClipboardImage.MaxChunkDataBytes}");
        return new ClipboardImageMessage(id, (int)total, (p[8] & 0x01) != 0, data);
    }

    private static byte[] EncodeClipboardImageAck(ClipboardImageAckMessage a)
    {
        if (!ProtocolConsts.ClipboardImage.Result.IsValid(a.Result))
            throw new InvalidOperationException($"CLIPBOARD_IMAGE_ACK result {a.Result} 越界（0..4）");
        var payload = new byte[5];
        BinaryPrimitives.WriteUInt32LittleEndian(payload, a.Id);
        payload[4] = a.Result;
        return payload;
    }

    private static ClipboardImageAckMessage DecodeClipboardImageAck(byte[] p)
    {
        if (p.Length != 5) throw new InvalidDataException($"载荷长度 {p.Length} ≠ 期望 5");
        byte result = p[4];
        if (!ProtocolConsts.ClipboardImage.Result.IsValid(result))
            throw new InvalidDataException($"CLIPBOARD_IMAGE_ACK result {result} 越界（0..4）");
        return new ClipboardImageAckMessage(BinaryPrimitives.ReadUInt32LittleEndian(p), result);
    }

    /// <summary>
    /// CLIPBOARD_PASTE 编码：[id:u32 LE][kind:u8][total:u32 LE][flags][data ≤4086B]（协议 v1.9/0.31.0）。
    /// id=0 / kind 越界 / total 越界 / 数据块超上限均为编码异常（与 CLIPBOARD_IMAGE 同风格）。
    /// </summary>
    private static byte[] EncodeClipboardPaste(ClipboardPasteMessage m)
    {
        if (m.Id == 0)
            throw new InvalidOperationException("CLIPBOARD_PASTE id 不能为 0");
        if (!ProtocolConsts.ClipboardPaste.IsValidKind(m.Kind))
            throw new InvalidOperationException($"CLIPBOARD_PASTE kind {m.Kind} 越界（1..2）");
        var maxTotal = ProtocolConsts.ClipboardPaste.MaxTotalFor(m.Kind);
        if (m.Total < 1 || m.Total > maxTotal)
            throw new InvalidOperationException(
                $"CLIPBOARD_PASTE total {m.Total} 越界（1..{maxTotal}，kind={m.Kind}）");
        if (m.Data.Length > ProtocolConsts.ClipboardPaste.MaxChunkDataBytes)
            throw new InvalidOperationException(
                $"CLIPBOARD_PASTE 数据块 {m.Data.Length} 字节超上限 {ProtocolConsts.ClipboardPaste.MaxChunkDataBytes}");

        var payload = new byte[10 + m.Data.Length];
        BinaryPrimitives.WriteUInt32LittleEndian(payload, m.Id);
        payload[4] = m.Kind;
        BinaryPrimitives.WriteUInt32LittleEndian(payload.AsSpan(5), (uint)m.Total);
        payload[9] = m.Fin ? (byte)0x01 : (byte)0x00;
        m.Data.CopyTo(payload, 10);
        return payload;
    }

    private static ClipboardPasteMessage DecodeClipboardPaste(byte[] p)
    {
        if (p.Length < 11) throw new InvalidDataException($"CLIPBOARD_PASTE 载荷长度 {p.Length} < 最低 11");
        uint id = BinaryPrimitives.ReadUInt32LittleEndian(p);
        if (id == 0) throw new InvalidDataException("CLIPBOARD_PASTE id 不能为 0");
        byte kind = p[4];
        if (!ProtocolConsts.ClipboardPaste.IsValidKind(kind))
            throw new InvalidDataException($"CLIPBOARD_PASTE kind {kind} 越界（1..2）");
        uint total = BinaryPrimitives.ReadUInt32LittleEndian(p.AsSpan(5));
        var maxTotal = ProtocolConsts.ClipboardPaste.MaxTotalFor(kind);
        if (total < 1 || total > maxTotal)
            throw new InvalidDataException(
                $"CLIPBOARD_PASTE total {total} 越界（1..{maxTotal}，kind={kind}）");
        var data = p.AsSpan(10).ToArray();
        if (data.Length > ProtocolConsts.ClipboardPaste.MaxChunkDataBytes)
            throw new InvalidDataException(
                $"CLIPBOARD_PASTE 数据块 {data.Length} 字节超上限 {ProtocolConsts.ClipboardPaste.MaxChunkDataBytes}");
        return new ClipboardPasteMessage(id, kind, (int)total, (p[9] & 0x01) != 0, data);
    }

    private static byte[] EncodeClipboardPasteAck(ClipboardPasteAckMessage a)
    {
        if (!ProtocolConsts.ClipboardPaste.Result.IsValid(a.Result))
            throw new InvalidOperationException($"CLIPBOARD_PASTE_ACK result {a.Result} 越界（0..4）");
        var payload = new byte[5];
        BinaryPrimitives.WriteUInt32LittleEndian(payload, a.Id);
        payload[4] = a.Result;
        return payload;
    }

    private static ClipboardPasteAckMessage DecodeClipboardPasteAck(byte[] p)
    {
        if (p.Length != 5) throw new InvalidDataException($"载荷长度 {p.Length} ≠ 期望 5");
        byte result = p[4];
        if (!ProtocolConsts.ClipboardPaste.Result.IsValid(result))
            throw new InvalidDataException($"CLIPBOARD_PASTE_ACK result {result} 越界（0..4）");
        return new ClipboardPasteAckMessage(BinaryPrimitives.ReadUInt32LittleEndian(p), result);
    }

    /// <summary>FILE_OFFER 编码：[tid][nameLen][name UTF-8][size:u64 LE][sha256:32B]（协议 v1.2/0.8.0）。</summary>
    private static byte[] EncodeFileOffer(FileOfferMessage o)
    {
        var name = System.Text.Encoding.UTF8.GetBytes(o.Name);
        if (name.Length == 0 || name.Length > ProtocolConsts.FileTransfer.MaxNameBytes)
            throw new InvalidOperationException($"FILE_OFFER 文件名 {name.Length} 字节越界（1..{ProtocolConsts.FileTransfer.MaxNameBytes}）");
        if (o.Sha256.Length != ProtocolConsts.FileTransfer.Sha256Bytes)
            throw new InvalidOperationException($"FILE_OFFER sha256 必须 {ProtocolConsts.FileTransfer.Sha256Bytes} 字节");
        if (o.Size < 0)
            throw new InvalidOperationException("FILE_OFFER size 不能为负");

        var payload = new byte[2 + name.Length + 8 + ProtocolConsts.FileTransfer.Sha256Bytes];
        payload[0] = o.TransferId;
        payload[1] = (byte)name.Length;
        name.CopyTo(payload, 2);
        BinaryPrimitives.WriteUInt64LittleEndian(payload.AsSpan(2 + name.Length), (ulong)o.Size);
        o.Sha256.CopyTo(payload, 2 + name.Length + 8);
        return payload;
    }

    private static FileOfferMessage DecodeFileOffer(byte[] p)
    {
        const int fixedTail = 8 + ProtocolConsts.FileTransfer.Sha256Bytes; // size + sha256
        if (p.Length < 2 + fixedTail) throw new InvalidDataException("FILE_OFFER 载荷过短");
        int nameLen = p[1];
        if (p.Length != 2 + nameLen + fixedTail)
            throw new InvalidDataException($"FILE_OFFER 载荷长度 {p.Length} 与 nameLen {nameLen} 不符");
        var name = System.Text.Encoding.UTF8.GetString(p, 2, nameLen);
        ulong size = BinaryPrimitives.ReadUInt64LittleEndian(p.AsSpan(2 + nameLen));
        if (size > long.MaxValue) throw new InvalidDataException("FILE_OFFER size 超出 long 范围");
        var sha = new byte[ProtocolConsts.FileTransfer.Sha256Bytes];
        Buffer.BlockCopy(p, 2 + nameLen + 8, sha, 0, ProtocolConsts.FileTransfer.Sha256Bytes);
        return new FileOfferMessage(p[0], name, (long)size, sha);
    }

    /// <summary>FILE_DATA 编码：[tid][data ≤4095B]；空数据块无意义（结束由累计字节数判定）。</summary>
    private static byte[] EncodeFileData(FileDataMessage d)
    {
        if (d.Data.Length == 0 || d.Data.Length > ProtocolConsts.FileTransfer.MaxChunkDataBytes)
            throw new InvalidOperationException($"FILE_DATA 数据块 {d.Data.Length} 字节越界（1..{ProtocolConsts.FileTransfer.MaxChunkDataBytes}）");
        var payload = new byte[1 + d.Data.Length];
        payload[0] = d.TransferId;
        d.Data.CopyTo(payload, 1);
        return payload;
    }

    /// <summary>
    /// AUDIO_CFG 编码：[codec][sampleRate:u32 LE][channels][bitrateKbps:u16 LE][ascLen][asc]（协议 v1.7/0.26.0）。
    /// codec 未收录 / ascLen 越界 / 采样率非正 / 声道越界均为编码异常。
    /// </summary>
    private static byte[] EncodeAudioCfg(AudioCfgMessage c)
    {
        if (c.Codec != ProtocolConsts.Audio.CodecAacLc)
            throw new InvalidOperationException($"AUDIO_CFG codec {c.Codec} 未收录（当前仅 AAC-LC=1）");
        if (c.Asc.Length == 0 || c.Asc.Length > ProtocolConsts.Audio.MaxAscBytes)
            throw new InvalidOperationException($"AUDIO_CFG asc {c.Asc.Length} 字节越界（1..{ProtocolConsts.Audio.MaxAscBytes}）");
        if (c.SampleRate <= 0) throw new InvalidOperationException("AUDIO_CFG sampleRate 必须为正");
        if (c.Channels is < 1 or > 2)
            throw new InvalidOperationException($"AUDIO_CFG channels {c.Channels} 越界（1..2）");
        var payload = new byte[9 + c.Asc.Length];
        payload[0] = c.Codec;
        BinaryPrimitives.WriteUInt32LittleEndian(payload.AsSpan(1), (uint)c.SampleRate);
        payload[5] = c.Channels;
        BinaryPrimitives.WriteUInt16LittleEndian(payload.AsSpan(6), c.BitrateKbps);
        payload[8] = (byte)c.Asc.Length;
        c.Asc.CopyTo(payload, 9);
        return payload;
    }

    private static AudioCfgMessage DecodeAudioCfg(byte[] p)
    {
        if (p.Length < 10) throw new InvalidDataException("AUDIO_CFG 载荷过短（codec+sampleRate+channels+bitrateKbps+ascLen+asc≥1B）");
        byte codec = p[0];
        if (codec != ProtocolConsts.Audio.CodecAacLc)
            throw new InvalidDataException($"AUDIO_CFG codec {codec} 未收录（当前仅 AAC-LC=1）");
        int ascLen = p[8];
        if (ascLen < 1 || ascLen > ProtocolConsts.Audio.MaxAscBytes)
            throw new InvalidDataException($"AUDIO_CFG ascLen {ascLen} 越界（1..{ProtocolConsts.Audio.MaxAscBytes}）");
        if (p.Length != 9 + ascLen)
            throw new InvalidDataException($"AUDIO_CFG 载荷长度 {p.Length} ≠ 期望 {9 + ascLen}");
        byte channels = p[5];
        if (channels is < 1 or > 2)
            throw new InvalidDataException($"AUDIO_CFG channels {channels} 越界（1..2）");
        var asc = new byte[ascLen];
        Buffer.BlockCopy(p, 9, asc, 0, ascLen);
        return new AudioCfgMessage(
            codec,
            (int)BinaryPrimitives.ReadUInt32LittleEndian(p.AsSpan(1)),
            channels,
            BinaryPrimitives.ReadUInt16LittleEndian(p.AsSpan(6)),
            asc);
    }

    /// <summary>AUDIO_DATA 编码：[flags=0][data ≤4095B]；空数据帧无意义（连续流靠发送节奏维持）。</summary>
    private static byte[] EncodeAudioData(AudioDataMessage d)
    {
        if (d.Data.Length == 0 || d.Data.Length > ProtocolConsts.Audio.MaxDataBytes)
            throw new InvalidOperationException($"AUDIO_DATA 数据 {d.Data.Length} 字节越界（1..{ProtocolConsts.Audio.MaxDataBytes}）");
        var payload = new byte[1 + d.Data.Length];
        payload[0] = 0x00; // flags 保留位恒 0
        d.Data.CopyTo(payload, 1);
        return payload;
    }

    private static ProtocolMessage DecodeAudioData(byte[] p)
    {
        if (p.Length < 2) throw new InvalidDataException("AUDIO_DATA 载荷过短（flags+数据≥1B）");
        if (p[0] != 0x00) throw new InvalidDataException($"AUDIO_DATA flags 保留位非 0: 0x{p[0]:X2}");
        return new AudioDataMessage(p.AsSpan(1).ToArray());
    }

    private static ProtocolMessage DecodeAudioReq(byte[] p)
    {
        if (p.Length != 1) throw new InvalidDataException($"载荷长度 {p.Length} ≠ 期望 1");
        return p[0] switch
        {
            0x00 => new AudioReqMessage(On: false),
            0x01 => new AudioReqMessage(On: true),
            _ => throw new InvalidDataException($"AUDIO_REQ on 值非法: 0x{p[0]:X2}（仅 0/1）"),
        };
    }

    private static byte[] EncodeAudioStat(AudioStatMessage s)
    {
        var payload = new byte[6];
        BinaryPrimitives.WriteUInt16LittleEndian(payload.AsSpan(0), (ushort)s.BufferedMs);
        BinaryPrimitives.WriteUInt16LittleEndian(payload.AsSpan(2), (ushort)s.UnderrunCount);
        BinaryPrimitives.WriteUInt16LittleEndian(payload.AsSpan(4), (ushort)s.DroppedFrames);
        return payload;
    }

    /// <summary>
    /// MIC_CFG 编码：[codec][sampleRate:u32 LE][channels][bitrateKbps:u16 LE][ascLen][asc]
    /// （协议 v1.10/0.33.0；布局与 AUDIO_CFG 相同、方向相反）。
    /// </summary>
    private static byte[] EncodeMicCfg(MicCfgMessage c)
    {
        if (c.Codec != ProtocolConsts.Mic.CodecAacLc)
            throw new InvalidOperationException($"MIC_CFG codec {c.Codec} 未收录（当前仅 AAC-LC=1）");
        if (c.Asc.Length == 0 || c.Asc.Length > ProtocolConsts.Mic.MaxAscBytes)
            throw new InvalidOperationException($"MIC_CFG asc {c.Asc.Length} 字节越界（1..{ProtocolConsts.Mic.MaxAscBytes}）");
        if (c.SampleRate <= 0) throw new InvalidOperationException("MIC_CFG sampleRate 必须为正");
        if (c.Channels is < 1 or > 2)
            throw new InvalidOperationException($"MIC_CFG channels {c.Channels} 越界（1..2）");
        var payload = new byte[9 + c.Asc.Length];
        payload[0] = c.Codec;
        BinaryPrimitives.WriteUInt32LittleEndian(payload.AsSpan(1), (uint)c.SampleRate);
        payload[5] = c.Channels;
        BinaryPrimitives.WriteUInt16LittleEndian(payload.AsSpan(6), c.BitrateKbps);
        payload[8] = (byte)c.Asc.Length;
        c.Asc.CopyTo(payload, 9);
        return payload;
    }

    private static MicCfgMessage DecodeMicCfg(byte[] p)
    {
        if (p.Length < 10) throw new InvalidDataException("MIC_CFG 载荷过短（codec+sampleRate+channels+bitrateKbps+ascLen+asc≥1B）");
        byte codec = p[0];
        if (codec != ProtocolConsts.Mic.CodecAacLc)
            throw new InvalidDataException($"MIC_CFG codec {codec} 未收录（当前仅 AAC-LC=1）");
        int ascLen = p[8];
        if (ascLen < 1 || ascLen > ProtocolConsts.Mic.MaxAscBytes)
            throw new InvalidDataException($"MIC_CFG ascLen {ascLen} 越界（1..{ProtocolConsts.Mic.MaxAscBytes}）");
        if (p.Length != 9 + ascLen)
            throw new InvalidDataException($"MIC_CFG 载荷长度 {p.Length} ≠ 期望 {9 + ascLen}");
        byte channels = p[5];
        if (channels is < 1 or > 2)
            throw new InvalidDataException($"MIC_CFG channels {channels} 越界（1..2）");
        int sampleRate = (int)BinaryPrimitives.ReadUInt32LittleEndian(p.AsSpan(1));
        if (sampleRate <= 0) throw new InvalidDataException("MIC_CFG sampleRate 必须为正");
        var asc = new byte[ascLen];
        Buffer.BlockCopy(p, 9, asc, 0, ascLen);
        return new MicCfgMessage(
            codec,
            sampleRate,
            channels,
            BinaryPrimitives.ReadUInt16LittleEndian(p.AsSpan(6)),
            asc);
    }

    /// <summary>MIC_DATA 编码：[flags=0][data ≤4095B]。</summary>
    private static byte[] EncodeMicData(MicDataMessage d)
    {
        if (d.Data.Length == 0 || d.Data.Length > ProtocolConsts.Mic.MaxDataBytes)
            throw new InvalidOperationException($"MIC_DATA 数据 {d.Data.Length} 字节越界（1..{ProtocolConsts.Mic.MaxDataBytes}）");
        var payload = new byte[1 + d.Data.Length];
        payload[0] = 0x00;
        d.Data.CopyTo(payload, 1);
        return payload;
    }

    private static MicDataMessage DecodeMicData(byte[] p)
    {
        if (p.Length < 2) throw new InvalidDataException("MIC_DATA 载荷过短（flags+数据≥1B）");
        if (p[0] != 0x00) throw new InvalidDataException($"MIC_DATA flags 保留位非 0: 0x{p[0]:X2}");
        return new MicDataMessage(p.AsSpan(1).ToArray());
    }

    private static MicReqMessage DecodeMicReq(byte[] p)
    {
        if (p.Length != 1) throw new InvalidDataException($"载荷长度 {p.Length} ≠ 期望 1");
        return p[0] switch
        {
            0x00 => new MicReqMessage(On: false),
            0x01 => new MicReqMessage(On: true),
            _ => throw new InvalidDataException($"MIC_REQ on 值非法: 0x{p[0]:X2}（仅 0/1）"),
        };
    }

    private static byte[] EncodeMicStat(MicStatMessage s)
    {
        var payload = new byte[6];
        BinaryPrimitives.WriteUInt16LittleEndian(payload.AsSpan(0), (ushort)s.BufferedMs);
        BinaryPrimitives.WriteUInt16LittleEndian(payload.AsSpan(2), (ushort)s.UnderrunCount);
        BinaryPrimitives.WriteUInt16LittleEndian(payload.AsSpan(4), (ushort)s.DroppedFrames);
        return payload;
    }

    // ---------- FOLDER_*（协议 v1.11/0.36.0，docs/protocol.md §4） ----------

    /// <summary>FOLDER_SYNC 编码：[count][root×(id:16B|flags|nameLen|name|pathLen:u16|path|itemCount:u16)]。</summary>
    private static byte[] EncodeFolderSync(FolderSyncMessage s)
    {
        int count = s.Roots.Count;
        if (count > ProtocolConsts.Folder.MaxRoots)
            throw new InvalidOperationException($"FOLDER_SYNC 条目数 {count} 越界（≤{ProtocolConsts.Folder.MaxRoots}）");
        using var ms = new MemoryStream();
        ms.WriteByte((byte)count);
        foreach (var root in s.Roots)
        {
            var id = HexTo16(root.Id, "FOLDER_SYNC rootId");
            var name = System.Text.Encoding.UTF8.GetBytes(root.Name ?? "");
            var path = System.Text.Encoding.UTF8.GetBytes(root.Path ?? "");
            if (name.Length > ProtocolConsts.Folder.RootNameMaxBytes)
                throw new InvalidOperationException($"FOLDER_SYNC 名称 {name.Length} 字节超上限 {ProtocolConsts.Folder.RootNameMaxBytes}");
            if (path.Length > ProtocolConsts.Folder.RootPathMaxBytes)
                throw new InvalidOperationException($"FOLDER_SYNC 路径 {path.Length} 字节超上限 {ProtocolConsts.Folder.RootPathMaxBytes}");
            if (root.ItemCount is < 0 or > ushort.MaxValue)
                throw new InvalidOperationException($"FOLDER_SYNC itemCount {root.ItemCount} 越界（0..65535）");
            ms.Write(id);
            ms.WriteByte(root.Available ? ProtocolConsts.Folder.RootFlagAvailable : (byte)0);
            ms.WriteByte((byte)name.Length);
            ms.Write(name);
            WriteU16(ms, (ushort)path.Length);
            ms.Write(path);
            WriteU16(ms, (ushort)root.ItemCount);
        }
        return ms.ToArray();
    }

    private static FolderSyncMessage DecodeFolderSync(byte[] p)
    {
        if (p.Length < 1) throw new InvalidDataException("FOLDER_SYNC 载荷缺少 count");
        int count = p[0];
        if (count > ProtocolConsts.Folder.MaxRoots)
            throw new InvalidDataException($"FOLDER_SYNC 条目数 {count} 越界（≤{ProtocolConsts.Folder.MaxRoots}）");
        var roots = new List<FolderRootInfo>(count);
        int i = 1;
        for (int n = 0; n < count; n++)
        {
            if (p.Length - i < ProtocolConsts.Folder.RootIdBytes + 2)
                throw new InvalidDataException($"FOLDER_SYNC 条目 {n} 截断（id/flags/nameLen）");
            var id = BytesToHex(p, i, ProtocolConsts.Folder.RootIdBytes);
            i += ProtocolConsts.Folder.RootIdBytes;
            byte flags = p[i++];
            if ((flags & ~ProtocolConsts.Folder.RootFlagAvailable) != 0)
                throw new InvalidDataException($"FOLDER_SYNC 条目 {n} flags 保留位非 0: 0x{flags:X2}");
            int nameLen = p[i++];
            if (nameLen > ProtocolConsts.Folder.RootNameMaxBytes)
                throw new InvalidDataException($"FOLDER_SYNC 条目 {n} nameLen {nameLen} 超上限 {ProtocolConsts.Folder.RootNameMaxBytes}");
            if (p.Length - i < nameLen)
                throw new InvalidDataException($"FOLDER_SYNC 条目 {n} name 截断");
            var name = System.Text.Encoding.UTF8.GetString(p, i, nameLen);
            i += nameLen;
            if (p.Length - i < 2)
                throw new InvalidDataException($"FOLDER_SYNC 条目 {n} 缺少 pathLen");
            int pathLen = BinaryPrimitives.ReadUInt16LittleEndian(p.AsSpan(i));
            i += 2;
            if (pathLen > ProtocolConsts.Folder.RootPathMaxBytes)
                throw new InvalidDataException($"FOLDER_SYNC 条目 {n} pathLen {pathLen} 超上限 {ProtocolConsts.Folder.RootPathMaxBytes}");
            if (p.Length - i < pathLen)
                throw new InvalidDataException($"FOLDER_SYNC 条目 {n} path 截断");
            var path = System.Text.Encoding.UTF8.GetString(p, i, pathLen);
            i += pathLen;
            if (p.Length - i < 2)
                throw new InvalidDataException($"FOLDER_SYNC 条目 {n} 缺少 itemCount");
            int itemCount = BinaryPrimitives.ReadUInt16LittleEndian(p.AsSpan(i));
            i += 2;
            roots.Add(new FolderRootInfo(
                id,
                (flags & ProtocolConsts.Folder.RootFlagAvailable) != 0,
                name, path, itemCount));
        }
        if (i != p.Length)
            throw new InvalidDataException($"FOLDER_SYNC 载荷尾部多余 {p.Length - i} 字节");
        return new FolderSyncMessage(roots);
    }

    /// <summary>FOLDER_LIST_REQ 编码：[reqId:u16][rootId:16B][startIndex:u16][pathLen:u16][relPath]。</summary>
    private static byte[] EncodeFolderListRequest(FolderListRequestMessage r)
    {
        var path = EncodeRelPath(r.RelativePath, "FOLDER_LIST_REQ");
        using var ms = new MemoryStream();
        WriteU16(ms, r.ReqId);
        ms.Write(HexTo16(r.RootId, "FOLDER_LIST_REQ rootId"));
        WriteU16(ms, r.StartIndex);
        WriteU16(ms, (ushort)path.Length);
        ms.Write(path);
        return ms.ToArray();
    }

    private static FolderListRequestMessage DecodeFolderListRequest(byte[] p)
    {
        int fixedLen = 2 + ProtocolConsts.Folder.RootIdBytes + 2 + 2;
        if (p.Length < fixedLen) throw new InvalidDataException("FOLDER_LIST_REQ 载荷过短");
        int pathLen = BinaryPrimitives.ReadUInt16LittleEndian(p.AsSpan(2 + ProtocolConsts.Folder.RootIdBytes + 2));
        if (pathLen > ProtocolConsts.Folder.MaxRelPathBytes)
            throw new InvalidDataException($"FOLDER_LIST_REQ pathLen {pathLen} 超上限 {ProtocolConsts.Folder.MaxRelPathBytes}");
        if (p.Length != fixedLen + pathLen)
            throw new InvalidDataException($"FOLDER_LIST_REQ 载荷长度 {p.Length} ≠ 期望 {fixedLen + pathLen}");
        return new FolderListRequestMessage(
            BinaryPrimitives.ReadUInt16LittleEndian(p),
            BytesToHex(p, 2, ProtocolConsts.Folder.RootIdBytes),
            BinaryPrimitives.ReadUInt16LittleEndian(p.AsSpan(2 + ProtocolConsts.Folder.RootIdBytes)),
            System.Text.Encoding.UTF8.GetString(p, fixedLen, pathLen));
    }

    /// <summary>FOLDER_LIST 编码：26B header + entry×(nameLen|name|flags|size:u64|mtime:u32|thumbId:16B)。</summary>
    private static byte[] EncodeFolderList(FolderListMessage l)
    {
        int count = l.Entries.Count;
        if (count > ProtocolConsts.Folder.MaxEntriesPerFrame)
            throw new InvalidOperationException($"FOLDER_LIST 条目数 {count} 超上限 {ProtocolConsts.Folder.MaxEntriesPerFrame}");
        if (!ProtocolConsts.Folder.ListResult.IsValid(l.Result))
            throw new InvalidOperationException($"FOLDER_LIST result {l.Result} 越界（0..4）");
        if ((l.Flags & ~ProtocolConsts.Folder.ListFlagTruncated) != 0)
            throw new InvalidOperationException($"FOLDER_LIST flags 保留位非 0: 0x{l.Flags:X2}");
        if (l.Total > ProtocolConsts.Folder.MaxEntries)
            throw new InvalidOperationException($"FOLDER_LIST total {l.Total} 超上限 {ProtocolConsts.Folder.MaxEntries}");
        using var ms = new MemoryStream();
        WriteU16(ms, l.ReqId);
        ms.Write(HexTo16(l.RootId, "FOLDER_LIST rootId"));
        WriteU16(ms, l.StartIndex);
        WriteU16(ms, l.Total);
        WriteU16(ms, (ushort)count);
        ms.WriteByte(l.Result);
        ms.WriteByte(l.Flags);
        foreach (var entry in l.Entries)
        {
            var name = System.Text.Encoding.UTF8.GetBytes(entry.Name ?? "");
            if (name.Length < 1 || name.Length > ProtocolConsts.Folder.EntryNameMaxBytes)
                throw new InvalidOperationException($"FOLDER_LIST 名称 {name.Length} 字节越界（1..{ProtocolConsts.Folder.EntryNameMaxBytes}）");
            if ((entry.Flags & ~(ProtocolConsts.Folder.EntryFlagDir | ProtocolConsts.Folder.EntryFlagThumb
                                 | ProtocolConsts.Folder.EntryFlagPreviewImage | ProtocolConsts.Folder.EntryFlagPreviewText)) != 0)
                throw new InvalidOperationException($"FOLDER_LIST 条目 flags 保留位非 0: 0x{entry.Flags:X2}");
            ms.WriteByte((byte)name.Length);
            ms.Write(name);
            ms.WriteByte(entry.Flags);
            WriteU64(ms, entry.Size);
            WriteU32(ms, entry.Mtime);
            ms.Write(HexTo16(entry.ThumbId, "FOLDER_LIST thumbId"));
        }
        var payload = ms.ToArray();
        if (payload.Length > ProtocolConsts.MaxPayloadSize)
            throw new InvalidOperationException($"FOLDER_LIST payload {payload.Length} 超上限 {ProtocolConsts.MaxPayloadSize}");
        return payload;
    }

    private static FolderListMessage DecodeFolderList(byte[] p)
    {
        const int headerLen = 2 + ProtocolConsts.Folder.RootIdBytes + 2 + 2 + 2 + 1 + 1;
        if (p.Length < headerLen) throw new InvalidDataException("FOLDER_LIST 载荷过短");
        int count = BinaryPrimitives.ReadUInt16LittleEndian(p.AsSpan(2 + ProtocolConsts.Folder.RootIdBytes + 2 + 2));
        if (count > ProtocolConsts.Folder.MaxEntriesPerFrame)
            throw new InvalidDataException($"FOLDER_LIST 条目数 {count} 超上限 {ProtocolConsts.Folder.MaxEntriesPerFrame}");
        byte result = p[headerLen - 2];
        byte flags = p[headerLen - 1];
        if (!ProtocolConsts.Folder.ListResult.IsValid(result))
            throw new InvalidDataException($"FOLDER_LIST result {result} 越界（0..4）");
        if ((flags & ~ProtocolConsts.Folder.ListFlagTruncated) != 0)
            throw new InvalidDataException($"FOLDER_LIST flags 保留位非 0: 0x{flags:X2}");
        int total = BinaryPrimitives.ReadUInt16LittleEndian(p.AsSpan(2 + ProtocolConsts.Folder.RootIdBytes + 2));
        if (total > ProtocolConsts.Folder.MaxEntries)
            throw new InvalidDataException($"FOLDER_LIST total {total} 超上限 {ProtocolConsts.Folder.MaxEntries}");
        var entries = new List<FolderEntryInfo>(count);
        int i = headerLen;
        for (int n = 0; n < count; n++)
        {
            if (p.Length - i < 1) throw new InvalidDataException($"FOLDER_LIST 条目 {n} 缺少 nameLen");
            int nameLen = p[i++];
            if (nameLen < 1 || nameLen > ProtocolConsts.Folder.EntryNameMaxBytes)
                throw new InvalidDataException(
                    $"FOLDER_LIST 条目 {n} nameLen {nameLen} 越界（1..{ProtocolConsts.Folder.EntryNameMaxBytes}）");
            int fixedEntry = 1 + 8 + 4 + ProtocolConsts.Folder.ThumbIdBytes;
            if (p.Length - i < nameLen + fixedEntry)
                throw new InvalidDataException($"FOLDER_LIST 条目 {n} 截断");
            var name = System.Text.Encoding.UTF8.GetString(p, i, nameLen);
            i += nameLen;
            byte entryFlags = p[i++];
            const byte allowed = ProtocolConsts.Folder.EntryFlagDir | ProtocolConsts.Folder.EntryFlagThumb
                                 | ProtocolConsts.Folder.EntryFlagPreviewImage | ProtocolConsts.Folder.EntryFlagPreviewText;
            if ((entryFlags & ~allowed) != 0)
                throw new InvalidDataException($"FOLDER_LIST 条目 {n} flags 保留位非 0: 0x{entryFlags:X2}");
            ulong size = BinaryPrimitives.ReadUInt64LittleEndian(p.AsSpan(i));
            i += 8;
            uint mtime = BinaryPrimitives.ReadUInt32LittleEndian(p.AsSpan(i));
            i += 4;
            var thumbId = BytesToHex(p, i, ProtocolConsts.Folder.ThumbIdBytes);
            i += ProtocolConsts.Folder.ThumbIdBytes;
            entries.Add(new FolderEntryInfo(name, entryFlags, size, mtime, thumbId));
        }
        if (i != p.Length)
            throw new InvalidDataException($"FOLDER_LIST 载荷尾部多余 {p.Length - i} 字节");
        return new FolderListMessage(
            BinaryPrimitives.ReadUInt16LittleEndian(p),
            BytesToHex(p, 2, ProtocolConsts.Folder.RootIdBytes),
            BinaryPrimitives.ReadUInt16LittleEndian(p.AsSpan(2 + ProtocolConsts.Folder.RootIdBytes)),
            (ushort)total,
            result, flags, entries);
    }

    /// <summary>FOLDER_ACTION 编码：[reqId:u16][rootId:16B][action:u8][pathLen:u16][relPath]。</summary>
    private static byte[] EncodeFolderAction(FolderActionMessage a)
    {
        if (!ProtocolConsts.Folder.Action.IsValidRequest(a.Action))
            throw new InvalidOperationException($"FOLDER_ACTION action {a.Action} 越界（1..4）");
        var path = EncodeRelPath(a.RelativePath, "FOLDER_ACTION");
        using var ms = new MemoryStream();
        WriteU16(ms, a.ReqId);
        ms.Write(HexTo16(a.RootId, "FOLDER_ACTION rootId"));
        ms.WriteByte(a.Action);
        WriteU16(ms, (ushort)path.Length);
        ms.Write(path);
        return ms.ToArray();
    }

    private static FolderActionMessage DecodeFolderAction(byte[] p)
    {
        int fixedLen = 2 + ProtocolConsts.Folder.RootIdBytes + 1 + 2;
        if (p.Length < fixedLen) throw new InvalidDataException("FOLDER_ACTION 载荷过短");
        byte action = p[2 + ProtocolConsts.Folder.RootIdBytes];
        if (!ProtocolConsts.Folder.Action.IsValidRequest(action))
            throw new InvalidDataException($"FOLDER_ACTION action {action} 越界（1..4）");
        int pathLenAt = 2 + ProtocolConsts.Folder.RootIdBytes + 1;
        int pathLen = BinaryPrimitives.ReadUInt16LittleEndian(p.AsSpan(pathLenAt));
        if (pathLen > ProtocolConsts.Folder.MaxRelPathBytes)
            throw new InvalidDataException(
                $"FOLDER_ACTION pathLen {pathLen} 超上限 {ProtocolConsts.Folder.MaxRelPathBytes}");
        if (p.Length != fixedLen + pathLen)
            throw new InvalidDataException($"FOLDER_ACTION 载荷长度 {p.Length} ≠ 期望 {fixedLen + pathLen}");
        return new FolderActionMessage(
            BinaryPrimitives.ReadUInt16LittleEndian(p),
            BytesToHex(p, 2, ProtocolConsts.Folder.RootIdBytes),
            action,
            System.Text.Encoding.UTF8.GetString(p, fixedLen, pathLen));
    }

    /// <summary>FOLDER_RESULT 编码：[reqId:u16][action:u8][result:u8]。</summary>
    private static byte[] EncodeFolderResult(FolderResultMessage r)
    {
        if (!ProtocolConsts.Folder.Action.IsValidResultAction(r.Action))
            throw new InvalidOperationException($"FOLDER_RESULT action {r.Action} 越界（1..5）");
        if (!ProtocolConsts.Folder.Result.IsValid(r.Result))
            throw new InvalidOperationException($"FOLDER_RESULT result {r.Result} 越界（0..6）");
        return [ (byte)(r.ReqId & 0xFF), (byte)(r.ReqId >> 8), r.Action, r.Result ];
    }

    private static FolderResultMessage DecodeFolderResult(byte[] p)
    {
        if (p.Length != 4) throw new InvalidDataException($"FOLDER_RESULT 载荷长度 {p.Length} ≠ 期望 4");
        byte action = p[2];
        byte result = p[3];
        if (!ProtocolConsts.Folder.Action.IsValidResultAction(action))
            throw new InvalidDataException($"FOLDER_RESULT action {action} 越界（1..5）");
        if (!ProtocolConsts.Folder.Result.IsValid(result))
            throw new InvalidDataException($"FOLDER_RESULT result {result} 越界（0..6）");
        return new FolderResultMessage(
            BinaryPrimitives.ReadUInt16LittleEndian(p), action, result);
    }

    /// <summary>FOLDER_THUMB 编码：[thumbId:16B][flags][data ≤4079B]；flags bit0=FIN。</summary>
    private static byte[] EncodeFolderThumb(FolderThumbMessage t)
    {
        if (t.Data.Length < 1 || t.Data.Length > ProtocolConsts.Folder.ThumbChunkDataBytes)
            throw new InvalidOperationException(
                $"FOLDER_THUMB 数据块 {t.Data.Length} 字节越界（1..{ProtocolConsts.Folder.ThumbChunkDataBytes}）");
        var payload = new byte[ProtocolConsts.Folder.ThumbIdBytes + 1 + t.Data.Length];
        HexTo16(t.ThumbId, "FOLDER_THUMB thumbId").CopyTo(payload, 0);
        payload[ProtocolConsts.Folder.ThumbIdBytes] = t.Fin ? (byte)0x01 : (byte)0x00;
        t.Data.CopyTo(payload, ProtocolConsts.Folder.ThumbIdBytes + 1);
        return payload;
    }

    private static FolderThumbMessage DecodeFolderThumb(byte[] p)
    {
        if (p.Length < ProtocolConsts.Folder.ThumbIdBytes + 1)
            throw new InvalidDataException("FOLDER_THUMB 载荷过短");
        byte flags = p[ProtocolConsts.Folder.ThumbIdBytes];
        if ((flags & ~0x01) != 0)
            throw new InvalidDataException($"FOLDER_THUMB flags 保留位非 0: 0x{flags:X2}");
        return new FolderThumbMessage(
            BytesToHex(p, 0, ProtocolConsts.Folder.ThumbIdBytes),
            (flags & 0x01) != 0,
            p.AsSpan(ProtocolConsts.Folder.ThumbIdBytes + 1).ToArray());
    }

    /// <summary>FOLDER_PREVIEW_REQ 编码：[reqId][rootId:16B][kind:u8][pathLen:u16][relPath]。</summary>
    private static byte[] EncodeFolderPreviewRequest(FolderPreviewRequestMessage r)
    {
        if (!ProtocolConsts.Folder.PreviewKind.IsValid(r.Kind))
            throw new InvalidOperationException($"FOLDER_PREVIEW_REQ kind {r.Kind} 越界（1..2）");
        var path = EncodeRelPath(r.RelativePath, "FOLDER_PREVIEW_REQ");
        using var ms = new MemoryStream();
        WriteU16(ms, r.ReqId);
        ms.Write(HexTo16(r.RootId, "FOLDER_PREVIEW_REQ rootId"));
        ms.WriteByte(r.Kind);
        WriteU16(ms, (ushort)path.Length);
        ms.Write(path);
        return ms.ToArray();
    }

    private static FolderPreviewRequestMessage DecodeFolderPreviewRequest(byte[] p)
    {
        int fixedLen = 2 + ProtocolConsts.Folder.RootIdBytes + 1 + 2;
        if (p.Length < fixedLen) throw new InvalidDataException("FOLDER_PREVIEW_REQ 载荷过短");
        byte kind = p[2 + ProtocolConsts.Folder.RootIdBytes];
        if (!ProtocolConsts.Folder.PreviewKind.IsValid(kind))
            throw new InvalidDataException($"FOLDER_PREVIEW_REQ kind {kind} 越界（1..2）");
        int pathLenAt = 2 + ProtocolConsts.Folder.RootIdBytes + 1;
        int pathLen = BinaryPrimitives.ReadUInt16LittleEndian(p.AsSpan(pathLenAt));
        if (pathLen > ProtocolConsts.Folder.MaxRelPathBytes)
            throw new InvalidDataException(
                $"FOLDER_PREVIEW_REQ pathLen {pathLen} 超上限 {ProtocolConsts.Folder.MaxRelPathBytes}");
        if (p.Length != fixedLen + pathLen)
            throw new InvalidDataException($"FOLDER_PREVIEW_REQ 载荷长度 {p.Length} ≠ 期望 {fixedLen + pathLen}");
        return new FolderPreviewRequestMessage(
            BinaryPrimitives.ReadUInt16LittleEndian(p),
            BytesToHex(p, 2, ProtocolConsts.Folder.RootIdBytes),
            kind,
            System.Text.Encoding.UTF8.GetString(p, fixedLen, pathLen));
    }

    /// <summary>FOLDER_PREVIEW 编码：[reqId][kind][total:u32][flags][data ≤4088B]；flags bit0=FIN/bit1=TRUNCATED。</summary>
    private static byte[] EncodeFolderPreview(FolderPreviewMessage m)
    {
        if (!ProtocolConsts.Folder.PreviewKind.IsValid(m.Kind))
            throw new InvalidOperationException($"FOLDER_PREVIEW kind {m.Kind} 越界（1..2）");
        int maxTotal = m.Kind == ProtocolConsts.Folder.PreviewKind.Image
            ? ProtocolConsts.Folder.MaxPreviewImageBytes
            : ProtocolConsts.Folder.MaxPreviewTextBytes;
        if (m.Total < 1 || m.Total > maxTotal)
            throw new InvalidOperationException($"FOLDER_PREVIEW total {m.Total} 越界（1..{maxTotal}）");
        if (m.Data.Length < 1 || m.Data.Length > ProtocolConsts.Folder.PreviewChunkDataBytes)
            throw new InvalidOperationException(
                $"FOLDER_PREVIEW 数据块 {m.Data.Length} 字节越界（1..{ProtocolConsts.Folder.PreviewChunkDataBytes}）");
        if (m.Data.Length > m.Total)
            throw new InvalidOperationException($"FOLDER_PREVIEW 数据块 {m.Data.Length} > total {m.Total}");
        byte flags = (byte)((m.Fin ? ProtocolConsts.Folder.PreviewFlagFin : 0)
                            | (m.Truncated ? ProtocolConsts.Folder.PreviewFlagTruncated : 0));
        var payload = new byte[8 + m.Data.Length];
        BinaryPrimitives.WriteUInt16LittleEndian(payload.AsSpan(0), m.ReqId);
        payload[2] = m.Kind;
        BinaryPrimitives.WriteUInt32LittleEndian(payload.AsSpan(3), (uint)m.Total);
        payload[7] = flags;
        m.Data.CopyTo(payload, 8);
        return payload;
    }

    private static FolderPreviewMessage DecodeFolderPreview(byte[] p)
    {
        if (p.Length < 8) throw new InvalidDataException("FOLDER_PREVIEW 载荷过短");
        byte kind = p[2];
        if (!ProtocolConsts.Folder.PreviewKind.IsValid(kind))
            throw new InvalidDataException($"FOLDER_PREVIEW kind {kind} 越界（1..2）");
        int total = (int)BinaryPrimitives.ReadUInt32LittleEndian(p.AsSpan(3));
        int maxTotal = kind == ProtocolConsts.Folder.PreviewKind.Image
            ? ProtocolConsts.Folder.MaxPreviewImageBytes
            : ProtocolConsts.Folder.MaxPreviewTextBytes;
        if (total < 1 || total > maxTotal)
            throw new InvalidDataException($"FOLDER_PREVIEW total {total} 越界（1..{maxTotal}）");
        byte flags = p[7];
        if ((flags & ~(ProtocolConsts.Folder.PreviewFlagFin | ProtocolConsts.Folder.PreviewFlagTruncated)) != 0)
            throw new InvalidDataException($"FOLDER_PREVIEW flags 保留位非 0: 0x{flags:X2}");
        int dataLen = p.Length - 8;
        if (dataLen < 1 || dataLen > ProtocolConsts.Folder.PreviewChunkDataBytes)
            throw new InvalidDataException(
                $"FOLDER_PREVIEW 数据块 {dataLen} 字节越界（1..{ProtocolConsts.Folder.PreviewChunkDataBytes}）");
        if (dataLen > total)
            throw new InvalidDataException($"FOLDER_PREVIEW 数据块 {dataLen} > total {total}");
        return new FolderPreviewMessage(
            BinaryPrimitives.ReadUInt16LittleEndian(p),
            kind, total,
            (flags & ProtocolConsts.Folder.PreviewFlagFin) != 0,
            (flags & ProtocolConsts.Folder.PreviewFlagTruncated) != 0,
            p.AsSpan(8).ToArray());
    }

    private static byte[] EncodeRelPath(string? relPath, string what)
    {
        var bytes = System.Text.Encoding.UTF8.GetBytes(relPath ?? "");
        if (bytes.Length > ProtocolConsts.Folder.MaxRelPathBytes)
            throw new InvalidOperationException(
                $"{what} 相对路径 {bytes.Length} 字节超上限 {ProtocolConsts.Folder.MaxRelPathBytes}");
        return bytes;
    }

    private static void WriteU16(Stream s, ushort value)
    {
        Span<byte> buffer = stackalloc byte[2];
        BinaryPrimitives.WriteUInt16LittleEndian(buffer, value);
        s.Write(buffer);
    }

    private static void WriteU32(Stream s, uint value)
    {
        Span<byte> buffer = stackalloc byte[4];
        BinaryPrimitives.WriteUInt32LittleEndian(buffer, value);
        s.Write(buffer);
    }

    private static void WriteU64(Stream s, ulong value)
    {
        Span<byte> buffer = stackalloc byte[8];
        BinaryPrimitives.WriteUInt64LittleEndian(buffer, value);
        s.Write(buffer);
    }

    /// <summary>
    /// TASKBAR_SYNC 编码：[count][item×(id:u64][state][iconId:16B][titleLen][title UTF-8]]
    /// （协议 v1.6/0.24.0）。条目数/iconId/标题/state 越界均为编码异常。
    /// </summary>
    private static byte[] EncodeTaskbarSync(TaskbarSyncMessage s)
    {
        int count = s.Items.Count;
        if (count > ProtocolConsts.Taskbar.MaxItems)
            throw new InvalidOperationException($"TASKBAR_SYNC 条目数 {count} 越界（≤{ProtocolConsts.Taskbar.MaxItems}）");
        using var ms = new MemoryStream();
        ms.WriteByte((byte)count);
        var idBytes = new byte[8];
        foreach (var item in s.Items)
        {
            var title = System.Text.Encoding.UTF8.GetBytes(item.Title);
            if (title.Length > ProtocolConsts.Taskbar.TitleMaxBytes)
                throw new InvalidOperationException($"TASKBAR_SYNC 标题 {title.Length} 字节超上限 {ProtocolConsts.Taskbar.TitleMaxBytes}");
            if (!ProtocolConsts.Taskbar.ItemState.IsValid(item.State))
                throw new InvalidOperationException($"TASKBAR_SYNC state {item.State} 越界（0..3）");
            var icon = HexTo16(item.IconId, "TASKBAR_SYNC iconId");
            BinaryPrimitives.WriteUInt64LittleEndian(idBytes, (ulong)item.Id);
            ms.Write(idBytes);
            ms.WriteByte(item.State);
            ms.Write(icon);
            ms.WriteByte((byte)title.Length);
            ms.Write(title);
        }
        return ms.ToArray();
    }

    private static TaskbarSyncMessage DecodeTaskbarSync(byte[] p)
    {
        if (p.Length < 1) throw new InvalidDataException("TASKBAR_SYNC 载荷缺少 count");
        int count = p[0];
        if (count > ProtocolConsts.Taskbar.MaxItems)
            throw new InvalidDataException($"TASKBAR_SYNC 条目数 {count} 越界（≤{ProtocolConsts.Taskbar.MaxItems}）");
        var items = new TaskbarItemInfo[count];
        const int fixedLen = 8 + 1 + ProtocolConsts.Taskbar.IconIdBytes + 1;
        int i = 1;
        for (int n = 0; n < count; n++)
        {
            if (p.Length - i < fixedLen) throw new InvalidDataException($"TASKBAR_SYNC 条目 {n} 截断");
            long id = (long)BinaryPrimitives.ReadUInt64LittleEndian(p.AsSpan(i));
            i += 8;
            byte state = p[i];
            i += 1;
            if (!ProtocolConsts.Taskbar.ItemState.IsValid(state))
                throw new InvalidDataException($"TASKBAR_SYNC state {state} 越界（0..3）");
            var iconId = BytesToHex(p, i, ProtocolConsts.Taskbar.IconIdBytes);
            i += ProtocolConsts.Taskbar.IconIdBytes;
            int titleLen = p[i];
            i += 1;
            if (p.Length - i < titleLen) throw new InvalidDataException($"TASKBAR_SYNC 条目 {n} 标题截断");
            var title = System.Text.Encoding.UTF8.GetString(p, i, titleLen);
            i += titleLen;
            items[n] = new TaskbarItemInfo(id, state, iconId, title);
        }
        if (i != p.Length)
            throw new InvalidDataException($"TASKBAR_SYNC 载荷尾部多余 {p.Length - i} 字节");
        return new TaskbarSyncMessage(items);
    }

    /// <summary>TASKBAR_ACTION 编码：[id:u64 LE][action:u8]，action 值域 1..3 越界即编码异常。</summary>
    private static byte[] EncodeTaskbarAction(TaskbarActionMessage a)
    {
        if (!ProtocolConsts.Taskbar.Action.IsValid(a.Action))
            throw new InvalidOperationException($"TASKBAR_ACTION action {a.Action} 越界（1..3）");
        var payload = new byte[9];
        BinaryPrimitives.WriteUInt64LittleEndian(payload, (ulong)a.Id);
        payload[8] = a.Action;
        return payload;
    }

    private static TaskbarActionMessage DecodeTaskbarAction(byte[] p)
    {
        RequireLen(p, 9, new TaskbarActionMessage(0, 0));
        byte action = p[8];
        if (!ProtocolConsts.Taskbar.Action.IsValid(action))
            throw new InvalidDataException($"TASKBAR_ACTION action {action} 越界（1..3）");
        return new TaskbarActionMessage((long)BinaryPrimitives.ReadUInt64LittleEndian(p), action);
    }

    /// <summary>TASKBAR_ICON 编码：[iconId:16B][flags][data ≤4079B]（flags bit0=FIN）。</summary>
    private static byte[] EncodeTaskbarIcon(TaskbarIconMessage i)
    {
        if (i.Data.Length > ProtocolConsts.Taskbar.MaxChunkDataBytes)
            throw new InvalidOperationException($"TASKBAR_ICON 数据块 {i.Data.Length} 字节超上限 {ProtocolConsts.Taskbar.MaxChunkDataBytes}");
        var payload = new byte[ProtocolConsts.Taskbar.IconIdBytes + 1 + i.Data.Length];
        HexTo16(i.IconId, "TASKBAR_ICON iconId").CopyTo(payload, 0);
        payload[ProtocolConsts.Taskbar.IconIdBytes] = i.Fin ? (byte)0x01 : (byte)0x00;
        i.Data.CopyTo(payload, ProtocolConsts.Taskbar.IconIdBytes + 1);
        return payload;
    }

    private static TaskbarIconMessage DecodeTaskbarIcon(byte[] p)
    {
        if (p.Length < ProtocolConsts.Taskbar.IconIdBytes + 1)
            throw new InvalidDataException("TASKBAR_ICON 载荷过短");
        var iconId = BytesToHex(p, 0, ProtocolConsts.Taskbar.IconIdBytes);
        bool fin = (p[ProtocolConsts.Taskbar.IconIdBytes] & 0x01) != 0;
        return new TaskbarIconMessage(iconId, fin, p.AsSpan(ProtocolConsts.Taskbar.IconIdBytes + 1).ToArray());
    }

    // ---------- iconId 16B ↔ 32 位小写 hex（双端缓存键统一小写） ----------

    private const string HexChars = "0123456789abcdef";

    private static string BytesToHex(byte[] bytes, int offset, int count)
    {
        var sb = new System.Text.StringBuilder(count * 2);
        for (int i = 0; i < count; i++)
        {
            byte b = bytes[offset + i];
            sb.Append(HexChars[(b >> 4) & 0x0F]);
            sb.Append(HexChars[b & 0x0F]);
        }
        return sb.ToString();
    }

    private static string BytesToHex(byte[] bytes) => BytesToHex(bytes, 0, bytes.Length);

    private static byte[] HexTo16(string hex, string what)
    {
        if (hex.Length != ProtocolConsts.Taskbar.IconIdBytes * 2)
            throw new InvalidOperationException($"{what} 必须是 {ProtocolConsts.Taskbar.IconIdBytes * 2} 位 hex，实际 {hex.Length} 位");
        var outBytes = new byte[ProtocolConsts.Taskbar.IconIdBytes];
        for (int i = 0; i < outBytes.Length; i++)
        {
            outBytes[i] = (byte)((HexValue(hex[i * 2], what) << 4) | HexValue(hex[i * 2 + 1], what));
        }
        return outBytes;
    }

    private static int HexValue(char c, string what) => c switch
    {
        >= '0' and <= '9' => c - '0',
        >= 'a' and <= 'f' => c - 'a' + 10,
        >= 'A' and <= 'F' => c - 'A' + 10,
        _ => throw new InvalidOperationException($"{what} 含非法 hex 字符 '{c}'"),
    };
}
