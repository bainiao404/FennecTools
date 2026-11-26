using System.Text.Json;
using SimpleTouch.Core.Protocol;
using Xunit;

namespace SimpleTouch.Agent.Tests;

public sealed record VectorCase(string Name, string Desc, byte[] Bytes);

public static class VectorLoader
{
    /// <summary>从仓库根向上查找 docs/protocol/test-vectors.json（双端同一向量源）。</summary>
    public static string FindVectorsFile()
    {
        var dir = new DirectoryInfo(AppContext.BaseDirectory);
        while (dir is not null)
        {
            var candidate = Path.Combine(dir.FullName, "docs", "protocol", "test-vectors.json");
            if (File.Exists(candidate)) return candidate;
            dir = dir.Parent;
        }
        throw new FileNotFoundException($"未找到 docs/protocol/test-vectors.json（自 {AppContext.BaseDirectory} 向上查找）");
    }

    public static TheoryData<VectorCase> Load()
    {
        using var doc = JsonDocument.Parse(File.ReadAllText(FindVectorsFile()));
        var data = new TheoryData<VectorCase>();
        foreach (var el in doc.RootElement.GetProperty("vectors").EnumerateArray())
        {
            data.Add(new VectorCase(
                el.GetProperty("name").GetString()!,
                el.GetProperty("desc").GetString()!,
                Convert.FromHexString(el.GetProperty("hex").GetString()!)));
        }
        return data;
    }
}

public class FrameCodecTests
{
    public static TheoryData<VectorCase> Vectors => VectorLoader.Load();

    /// <summary>核心断言：解码 → 以相同 seq 重编码 → 与向量逐字节一致（双向证明编解码器符合规范）。</summary>
    [Theory]
    [MemberData(nameof(Vectors))]
    public void 解码与重编码_逐字节一致(VectorCase vector)
    {
        var frame = FrameCodec.Decode(vector.Bytes);
        var reEncoded = FrameCodec.Encode(frame.Message, frame.Seq);
        Assert.Equal(vector.Bytes, reEncoded);
    }

    [Fact]
    public void Hello_字段断言()
    {
        var frame = FrameCodec.Decode(Convert.FromHexString("1800010101000F0000001153696D706C65546F7563682E4167656E74"));
        var hello = Assert.IsType<HelloMessage>(frame.Message);
        Assert.Equal(1, hello.Version);
        Assert.Equal(0x0F, hello.Caps);
        Assert.Equal("SimpleTouch.Agent", hello.Name);
        Assert.Equal(0x01, frame.Seq);
    }

    [Fact]
    public void MouseMove_负数增量()
    {
        var frame = FrameCodec.Decode(Convert.FromHexString("040010040F00E2FF"));
        var mv = Assert.IsType<MouseMoveMessage>(frame.Message);
        Assert.Equal(15, mv.Dx);
        Assert.Equal(-30, mv.Dy);
    }

    [Fact]
    public void Text_中文单帧FIN()
    {
        var frame = FrameCodec.Decode(Convert.FromHexString("0700210801E4BDA0E5A5BD"));
        var text = Assert.IsType<TextMessage>(frame.Message);
        Assert.True(text.Fin);
        Assert.Equal("你好", System.Text.Encoding.UTF8.GetString(text.Data));
    }

    [Fact]
    public void ClipboardSet_中文内容()
    {
        var frame = FrameCodec.Decode(Convert.FromHexString("0A00300C01E589AAE8B4B4E69DBF"));
        var clip = Assert.IsType<ClipboardSetMessage>(frame.Message);
        Assert.True(clip.Fin);
        Assert.Equal("剪贴板", System.Text.Encoding.UTF8.GetString(clip.Data));
    }

    [Fact]
    public void LanInfo_字段断言()
    {
        // flags=0x03 LISTENING|PAIRING_ENABLED, port=47821, pcId=0011…eeff,
        // name=DESKTOP-X, addresses=192.168.1.10 / 10.0.0.5（协议 v1.12/0.37.0）
        var frame = FrameCodec.Decode(Convert.FromHexString(
            "2600513003CDBA00112233445566778899AABBCCDDEEFF094445534B544F502D5802C0A8010A0A000005"));
        var info = Assert.IsType<LanInfoMessage>(frame.Message);
        Assert.Equal(0x03, info.Flags);
        Assert.Equal((ushort)47821, info.Port);
        Assert.Equal("00112233445566778899aabbccddeeff", info.PcId);
        Assert.Equal("DESKTOP-X", info.Name);
        Assert.Equal(new[] { "192.168.1.10", "10.0.0.5" }, info.Addresses);
    }

    [Fact]
    public void LanInfo_未监听_空地址()
    {
        var frame = FrameCodec.Decode(Convert.FromHexString(
            "1E00513100000000112233445566778899AABBCCDDEEFF094445534B544F502D5800"));
        var info = Assert.IsType<LanInfoMessage>(frame.Message);
        Assert.Equal(0, info.Flags);
        Assert.Equal((ushort)0, info.Port);
        Assert.Empty(info.Addresses);
        Assert.Equal("DESKTOP-X", info.Name);
    }

    [Fact]
    public void LanInfoReq_空载荷可重编码()
    {
        var bytes = Convert.FromHexString("00005232");
        var frame = FrameCodec.Decode(bytes);
        Assert.IsType<LanInfoRequestMessage>(frame.Message);
        Assert.Equal(bytes, FrameCodec.Encode(frame.Message, frame.Seq));
    }

    [Fact]
    public void LanInfo_监听中无地址_抛InvalidData()
    {
        // flags=0x01, port=47821, pcId, nameLen=1, name=A, addrCount=0
        var payload = Convert.FromHexString("01CDBA00112233445566778899AABBCCDDEEFF014100");
        var bytes = new byte[4 + payload.Length];
        bytes[0] = (byte)(payload.Length & 0xFF); bytes[1] = (byte)(payload.Length >> 8);
        bytes[2] = 0x51; bytes[3] = 0x01;
        payload.CopyTo(bytes, 4);
        Assert.Throws<InvalidDataException>(() => FrameCodec.Decode(bytes));
    }

    [Fact]
    public void 未知类型_解码为Unknown且可重编码()
    {
        // type=0x7F（规范未定义）payload=2A
        var bytes = Convert.FromHexString("01007F012A");
        var frame = FrameCodec.Decode(bytes);
        var unknown = Assert.IsType<UnknownMessage>(frame.Message);
        Assert.Equal(0x7F, unknown.Type);
        Assert.Equal(bytes, FrameCodec.Encode(unknown, frame.Seq));
    }

    [Fact]
    public void HotkeyKeys_字段断言_两步键序()
    {
        // count=2, Ctrl+S(mods=0x01 vk=0x53) → Ctrl+P(mods=0x01 vk=0x50)
        var frame = FrameCodec.Decode(Convert.FromHexString("050023110201530150"));
        var msg = Assert.IsType<HotkeyKeysMessage>(frame.Message);
        Assert.Equal(2, msg.Steps.Count);
        Assert.Equal(0x01, msg.Steps[0].Mods);
        Assert.Equal(0x53, msg.Steps[0].Vk);
        Assert.Equal(0x01, msg.Steps[1].Mods);
        Assert.Equal(0x50, msg.Steps[1].Vk);
    }

    [Fact]
    public void HotkeyKeys_count为0_抛InvalidData()
    {
        Assert.Throws<InvalidDataException>(() => FrameCodec.Decode(Convert.FromHexString("0100231000")));
    }

    [Fact]
    public void HotkeyKeys_count超上限_抛InvalidData()
    {
        // count=9 但只带 1 步数据（长度亦不符）
        Assert.Throws<InvalidDataException>(() => FrameCodec.Decode(Convert.FromHexString("03002310090152")));
    }

    [Fact]
    public void HotkeyKeys_count超上限且长度齐全_仍抛InvalidData()
    {
        // count=9 + 9 步数据（长度自洽但步数越上限）
        var payload = new byte[1 + 9 * 2];
        payload[0] = 9;
        var bytes = new byte[4 + payload.Length];
        bytes[0] = (byte)(payload.Length & 0xFF); bytes[1] = (byte)(payload.Length >> 8);
        bytes[2] = 0x23; bytes[3] = 0x01;
        payload.CopyTo(bytes, 4);
        Assert.Throws<InvalidDataException>(() => FrameCodec.Decode(bytes));
    }

    [Fact]
    public void HotkeyKeys_空步数表_编码抛InvalidOperation()
    {
        Assert.Throws<InvalidOperationException>(() =>
            FrameCodec.Encode(new HotkeyKeysMessage(Array.Empty<HotkeyStep>()), 1));
    }

    [Fact]
    public void HotkeyKeys_vk超出u8_编码抛InvalidOperation()
    {
        Assert.Throws<InvalidOperationException>(() =>
            FrameCodec.Encode(new HotkeyKeysMessage(new[] { new HotkeyStep(0x01, 0x0100) }), 1));
    }

    [Fact]
    public void HotkeyKeys_8步上限_往返一致()
    {
        var steps = Enumerable.Range(0, 8).Select(i => new HotkeyStep((byte)(i + 1), (ushort)(0x41 + i))).ToList();
        var encoded = FrameCodec.Encode(new HotkeyKeysMessage(steps), 1);
        var frame = FrameCodec.Decode(encoded);
        var roundTrip = Assert.IsType<HotkeyKeysMessage>(frame.Message);
        Assert.Equal(steps, roundTrip.Steps.ToList());
        Assert.Equal(encoded, FrameCodec.Encode(roundTrip, frame.Seq));
    }

    [Fact]
    public void 截断帧_抛InvalidData()
    {
        Assert.Throws<InvalidDataException>(() => FrameCodec.Decode(Convert.FromHexString("080040")));
    }

    [Fact]
    public void GamepadTap_往返一致_全值域()
    {
        for (byte button = ProtocolConsts.GamepadButton.Min; button <= ProtocolConsts.GamepadButton.Max; button++)
        {
            var encoded = FrameCodec.Encode(new GamepadTapMessage(button), 0x2A);
            var frame = FrameCodec.Decode(encoded);
            var tap = Assert.IsType<GamepadTapMessage>(frame.Message);
            Assert.Equal(button, tap.Button);
            Assert.Equal(0x2A, frame.Seq);
            Assert.Equal(encoded, FrameCodec.Encode(tap, frame.Seq));
        }
    }

    [Fact]
    public void GamepadTap_button越下界_抛InvalidData()
    {
        Assert.Throws<InvalidDataException>(() => FrameCodec.Decode(Convert.FromHexString("0100240100")));
    }

    [Fact]
    public void GamepadTap_button越上界_抛InvalidData()
    {
        Assert.Throws<InvalidDataException>(() => FrameCodec.Decode(Convert.FromHexString("0100240211")));
    }

    [Fact]
    public void GamepadTap_button越界_编码抛InvalidOperation()
    {
        Assert.Throws<InvalidOperationException>(() => FrameCodec.Encode(new GamepadTapMessage(0), 1));
        Assert.Throws<InvalidOperationException>(() => FrameCodec.Encode(new GamepadTapMessage(0x11), 1));
    }

    [Fact]
    public void GamepadBtn_往返一致_全值域双态()
    {
        for (byte button = ProtocolConsts.GamepadButton.Min; button <= ProtocolConsts.GamepadButton.Max; button++)
        {
            foreach (var down in new[] { true, false })
            {
                var encoded = FrameCodec.Encode(new GamepadBtnMessage(button, down), 0x2B);
                var frame = FrameCodec.Decode(encoded);
                var btn = Assert.IsType<GamepadBtnMessage>(frame.Message);
                Assert.Equal(button, btn.Button);
                Assert.Equal(down, btn.Down);
                Assert.Equal(0x2B, frame.Seq);
                Assert.Equal(encoded, FrameCodec.Encode(btn, frame.Seq));
            }
        }
    }

    [Fact]
    public void GamepadBtn_向量字段断言()
    {
        var down = FrameCodec.Decode(Convert.FromHexString("020025180101"));
        var btnDown = Assert.IsType<GamepadBtnMessage>(down.Message);
        Assert.Equal(0x01, btnDown.Button);
        Assert.True(btnDown.Down);
        var up = FrameCodec.Decode(Convert.FromHexString("020025190C00"));
        var btnUp = Assert.IsType<GamepadBtnMessage>(up.Message);
        Assert.Equal(0x0C, btnUp.Button);
        Assert.False(btnUp.Down);
    }

    [Theory]
    [InlineData("020025200001")] // button=0x00 越下界
    [InlineData("020025201101")] // button=0x11 越上界
    [InlineData("020025210102")] // down=2 非 0/1
    public void GamepadBtn_非法载荷_抛InvalidData(string hex)
    {
        Assert.Throws<InvalidDataException>(() => FrameCodec.Decode(Convert.FromHexString(hex)));
    }

    [Fact]
    public void GamepadBtn_button越界_编码抛InvalidOperation()
    {
        Assert.Throws<InvalidOperationException>(() => FrameCodec.Encode(new GamepadBtnMessage(0, true), 1));
        Assert.Throws<InvalidOperationException>(() => FrameCodec.Encode(new GamepadBtnMessage(0x11, false), 1));
    }

    [Fact]
    public void GamepadAxis_往返一致_端值与零()
    {
        var cases = new[] { (0, 0), (32767, 0), (0, 32767), (-32768, 0), (0, -32768), (23170, 23170), (-23170, -23170) };
        foreach (var (x, y) in cases)
        {
            var encoded = FrameCodec.Encode(new GamepadAxisMessage((short)x, (short)y), 0x2C);
            var frame = FrameCodec.Decode(encoded);
            var axis = Assert.IsType<GamepadAxisMessage>(frame.Message);
            Assert.Equal((short)x, axis.X);
            Assert.Equal((short)y, axis.Y);
            Assert.Equal(0x2C, frame.Seq);
            Assert.Equal(encoded, FrameCodec.Encode(axis, frame.Seq));
        }
    }

    [Fact]
    public void GamepadAxis_向量字段断言()
    {
        var center = FrameCodec.Decode(Convert.FromHexString("0400261A00000000"));
        var axisCenter = Assert.IsType<GamepadAxisMessage>(center.Message);
        Assert.Equal(0, axisCenter.X);
        Assert.Equal(0, axisCenter.Y);
        var ne = FrameCodec.Decode(Convert.FromHexString("0400261B825A825A"));
        var axisNe = Assert.IsType<GamepadAxisMessage>(ne.Message);
        Assert.Equal(23170, axisNe.X);
        Assert.Equal(23170, axisNe.Y);
    }

    // ---------- TASKBAR_*（0.24.0，协议 v1.6） ----------

    private static TaskbarItemInfo Item(long id, byte state, string iconId, string title) =>
        new(id, state, iconId, title);

    [Fact]
    public void TaskbarSync_往返一致_与向量字段断言()
    {
        var icon = "0123456789abcdef0123456789abcdef";
        var items = new List<TaskbarItemInfo>
        {
            Item(0x00010204, ProtocolConsts.Taskbar.ItemState.Foreground, icon, "Notepad"),
            Item(0x00010205, ProtocolConsts.Taskbar.ItemState.Minimized, icon, "Explorer"),
        };
        var encoded = FrameCodec.Encode(new TaskbarSyncMessage(items), 0x2A);
        var frame = FrameCodec.Decode(encoded);
        var sync = Assert.IsType<TaskbarSyncMessage>(frame.Message);
        Assert.Equal(2, sync.Items.Count);
        Assert.Equal(0x00010204, sync.Items[0].Id);
        Assert.Equal(ProtocolConsts.Taskbar.ItemState.Foreground, sync.Items[0].State);
        Assert.Equal(icon, sync.Items[0].IconId);
        Assert.Equal("Notepad", sync.Items[0].Title);
        Assert.Equal("Explorer", sync.Items[1].Title);
        Assert.Equal(encoded, FrameCodec.Encode(sync, frame.Seq));
        // 与共享向量逐字节一致（Android/PC 同源）
        Assert.Equal(
            Convert.FromHexString("4400272a020402010000000000020123456789abcdef0123456789abcdef074e6f74657061640502010000000000010123456789abcdef0123456789abcdef084578706c6f726572"),
            encoded);
    }

    [Fact]
    public void TaskbarSync_空快照与上限32往返()
    {
        var empty = FrameCodec.Encode(new TaskbarSyncMessage([]), 1);
        Assert.Equal([0x00], empty.AsSpan(4).ToArray());
        var icon = "ab".Repeat(16);
        var full = Enumerable.Range(0, ProtocolConsts.Taskbar.MaxItems)
            .Select(i => Item(i, ProtocolConsts.Taskbar.ItemState.Normal, icon, "T")).ToList();
        var frame = FrameCodec.Decode(FrameCodec.Encode(new TaskbarSyncMessage(full), 1));
        Assert.Equal(ProtocolConsts.Taskbar.MaxItems, Assert.IsType<TaskbarSyncMessage>(frame.Message).Items.Count);
    }

    [Fact]
    public void TaskbarSync_count越界_state越界_编码解码抛()
    {
        var icon = "ab".Repeat(16);
        var tooMany = Enumerable.Range(0, ProtocolConsts.Taskbar.MaxItems + 1)
            .Select(i => Item(i, 0, icon, "T")).ToList();
        Assert.Throws<InvalidOperationException>(() => FrameCodec.Encode(new TaskbarSyncMessage(tooMany), 1));
        Assert.Throws<InvalidDataException>(() => FrameCodec.Decode(Convert.FromHexString("210027ff" + new string('0', 66))));
        // state=4 越界（编码侧校验先抛；解码侧同类越界为 InvalidDataException）
        Assert.Throws<InvalidOperationException>(() =>
            FrameCodec.Encode(new TaskbarSyncMessage([Item(1, 4, icon, "T")]), 1));
    }

    [Fact]
    public void TaskbarAction_往返一致_与向量字段断言()
    {
        var activate = FrameCodec.Encode(new TaskbarActionMessage(0x00010204, ProtocolConsts.Taskbar.Action.Activate), 0x2C);
        Assert.Equal(Convert.FromHexString("0900282c040201000000000001"), activate);
        var frame = FrameCodec.Decode(activate);
        var msg = Assert.IsType<TaskbarActionMessage>(frame.Message);
        Assert.Equal(0x00010204, msg.Id);
        Assert.Equal(ProtocolConsts.Taskbar.Action.Activate, msg.Action);
        Assert.Equal(activate, FrameCodec.Encode(msg, frame.Seq));
        // close/launch 值域与向量
        var launch = FrameCodec.Decode(FrameCodec.Encode(new TaskbarActionMessage(0x1122334455667788, ProtocolConsts.Taskbar.Action.Launch), 1));
        Assert.Equal(ProtocolConsts.Taskbar.Action.Launch, Assert.IsType<TaskbarActionMessage>(launch.Message).Action);
        Assert.Throws<InvalidOperationException>(() => FrameCodec.Encode(new TaskbarActionMessage(1, 0), 1));
        Assert.Throws<InvalidOperationException>(() => FrameCodec.Encode(new TaskbarActionMessage(1, 4), 1));
        Assert.Throws<InvalidDataException>(() => FrameCodec.Decode(Convert.FromHexString("0900282f040201000000000004")));
    }

    [Fact]
    public void TaskbarIcon_往返一致_REQ与分帧FIN() {
        var icon = "0123456789abcdef0123456789abcdef";
        var req = FrameCodec.Encode(new TaskbarIconRequestMessage(icon), 0x2F);
        Assert.Equal(Convert.FromHexString("1000292f" + icon), req);
        var reqFrame = FrameCodec.Decode(req);
        Assert.Equal(icon, Assert.IsType<TaskbarIconRequestMessage>(reqFrame.Message).IconId);

        var data = Convert.FromHexString("89504E470D0A1A0A");
        var single = FrameCodec.Decode(FrameCodec.Encode(new TaskbarIconMessage(icon, Fin: true, data), 1));
        var iconMsg = Assert.IsType<TaskbarIconMessage>(single.Message);
        Assert.True(iconMsg.Fin);
        Assert.Equal(data, iconMsg.Data);
        // 分帧非 FIN
        var chunk = FrameCodec.Decode(FrameCodec.Encode(new TaskbarIconMessage(icon, Fin: false, data), 1));
        Assert.False(Assert.IsType<TaskbarIconMessage>(chunk.Message).Fin);
        // 超上限编码抛
        Assert.Throws<InvalidOperationException>(() =>
            FrameCodec.Encode(new TaskbarIconMessage(icon, true, new byte[ProtocolConsts.Taskbar.MaxChunkDataBytes + 1]), 1));
    }

    [Fact]
    public void TaskbarIcon_req向量逐字节一致()
    {
        var encoded = FrameCodec.Encode(new TaskbarIconRequestMessage("0123456789abcdef0123456789abcdef"), 0x2F);
        Assert.Equal(Convert.FromHexString("1000292f0123456789abcdef0123456789abcdef"), encoded);
    }

    // ---------- CLIPBOARD_IMAGE（0.30.0，协议 v1.8） ----------

    [Fact]
    public void ClipboardImage_向量逐字节一致_单帧与分帧ACK()
    {
        var magic = Convert.FromHexString("89504E470D0A1A0A");
        var single = FrameCodec.Encode(new ClipboardImageMessage(1u, 8, true, magic), 0x3A);
        Assert.Equal(Convert.FromHexString("11003B3A01000000080000000189504E470D0A1A0A"), single);

        var head = Convert.FromHexString("0000000D49484452");
        var first = FrameCodec.Encode(new ClipboardImageMessage(2u, 16, false, head), 0x3B);
        Assert.Equal(Convert.FromHexString("11003B3B0200000010000000000000000D49484452"), first);

        var tail = Convert.FromHexString("49454E44AE426082");
        var fin = FrameCodec.Encode(new ClipboardImageMessage(2u, 16, true, tail), 0x3C);
        Assert.Equal(Convert.FromHexString("11003B3C02000000100000000149454E44AE426082"), fin);

        var ack = FrameCodec.Encode(new ClipboardImageAckMessage(1u, ProtocolConsts.ClipboardImage.Result.Ok), 0x3D);
        Assert.Equal(Convert.FromHexString("05003C3D0100000000"), ack);
    }

    [Fact]
    public void ClipboardImage_往返一致_含边界值()
    {
        var cases = new[]
        {
            new ClipboardImageMessage(1u, 8, true, Convert.FromHexString("89504E470D0A1A0A")),
            new ClipboardImageMessage(2u, 16, false, Convert.FromHexString("0000000D49484452")),
            new ClipboardImageMessage(uint.MaxValue, ProtocolConsts.ClipboardImage.MaxTotalBytes, true, [0x01]),
        };
        foreach (var msg in cases)
        {
            var encoded = FrameCodec.Encode(msg, 0x3A);
            var frame = FrameCodec.Decode(encoded);
            var decoded = Assert.IsType<ClipboardImageMessage>(frame.Message);
            Assert.Equal(msg.Id, decoded.Id);
            Assert.Equal(msg.Total, decoded.Total);
            Assert.Equal(msg.Fin, decoded.Fin);
            Assert.Equal(msg.Data, decoded.Data);
            Assert.Equal(encoded, FrameCodec.Encode(decoded, frame.Seq));
        }
        foreach (var result in new byte[] { 0, 1, 2, 3, 4 })
        {
            var encoded = FrameCodec.Encode(new ClipboardImageAckMessage(7u, result), 1);
            var decoded = Assert.IsType<ClipboardImageAckMessage>(FrameCodec.Decode(encoded).Message);
            Assert.Equal(7u, decoded.Id);
            Assert.Equal(result, decoded.Result);
        }
    }

    [Fact]
    public void ClipboardImage_total越界与数据块超限_编码解码均抛()
    {
        // total=0 / >4MiB 编码抛
        Assert.Throws<InvalidOperationException>(() =>
            FrameCodec.Encode(new ClipboardImageMessage(1u, 0, true, [0x01]), 1));
        Assert.Throws<InvalidOperationException>(() =>
            FrameCodec.Encode(new ClipboardImageMessage(1u, ProtocolConsts.ClipboardImage.MaxTotalBytes + 1, true, [0x01]), 1));
        // 单帧数据超 4087B 编码抛
        Assert.Throws<InvalidOperationException>(() =>
            FrameCodec.Encode(new ClipboardImageMessage(1u, 8, true, new byte[ProtocolConsts.ClipboardImage.MaxChunkDataBytes + 1]), 1));
        // 解码 total=0
        Assert.Throws<InvalidDataException>(() => FrameCodec.Decode(Convert.FromHexString("09003B00060000000000000001")));
        // 解码 total=0x00400001 > 4MiB
        Assert.Throws<InvalidDataException>(() => FrameCodec.Decode(Convert.FromHexString("09003B00060000000100400001")));
        // ACK result 越界（5）
        Assert.Throws<InvalidDataException>(() => FrameCodec.Decode(Convert.FromHexString("05003C100100000005")));
        Assert.Throws<InvalidOperationException>(() => FrameCodec.Encode(new ClipboardImageAckMessage(1u, 5), 1));
    }

    [Fact]
    public void CapsBit11_掩码往返()
    {
        Assert.Equal(0x800, ProtocolConsts.CapsBits.ClipboardImage);
        // bit11 与既有位正交：0x7FF 不含，0x800 / 0xFFFF 含
        Assert.Equal(0, ProtocolConsts.CapsBits.ClipboardImage & 0x7FF);
        Assert.Equal(0x800, ProtocolConsts.CapsBits.ClipboardImage & 0xFFFF);
    }

    // ---------- CLIPBOARD_PASTE（0.31.0，协议 v1.9） ----------

    [Fact]
    public void ClipboardPaste_向量逐字节一致_文本分帧与图片ACK()
    {
        var single = FrameCodec.Encode(
            new ClipboardPasteMessage(1u, ProtocolConsts.ClipboardPaste.KindText, 6, true, System.Text.Encoding.UTF8.GetBytes("你好")), 0x2B);
        Assert.Equal(Convert.FromHexString("10003D2B01000000010600000001E4BDA0E5A5BD"), single);

        var first = FrameCodec.Encode(
            new ClipboardPasteMessage(2u, ProtocolConsts.ClipboardPaste.KindText, 6, false, System.Text.Encoding.UTF8.GetBytes("你")), 0x2C);
        Assert.Equal(Convert.FromHexString("0D003D2C02000000010600000000E4BDA0"), first);

        var fin = FrameCodec.Encode(
            new ClipboardPasteMessage(2u, ProtocolConsts.ClipboardPaste.KindText, 6, true, System.Text.Encoding.UTF8.GetBytes("好")), 0x2D);
        Assert.Equal(Convert.FromHexString("0D003D2D02000000010600000001E5A5BD"), fin);

        var image = FrameCodec.Encode(
            new ClipboardPasteMessage(3u, ProtocolConsts.ClipboardPaste.KindImage, 8, true, Convert.FromHexString("89504E470D0A1A0A")), 0x2E);
        Assert.Equal(Convert.FromHexString("12003D2E0300000002080000000189504E470D0A1A0A"), image);

        var ack = FrameCodec.Encode(new ClipboardPasteAckMessage(1u, ProtocolConsts.ClipboardPaste.Result.Ok), 0x2F);
        Assert.Equal(Convert.FromHexString("05003E2F0100000000"), ack);
    }

    [Fact]
    public void ClipboardPaste_往返一致_含边界值()
    {
        var cases = new[]
        {
            new ClipboardPasteMessage(1u, ProtocolConsts.ClipboardPaste.KindText, 6, true,
                System.Text.Encoding.UTF8.GetBytes("你好")),
            new ClipboardPasteMessage(2u, ProtocolConsts.ClipboardPaste.KindText, 6, false,
                System.Text.Encoding.UTF8.GetBytes("你")),
            new ClipboardPasteMessage(uint.MaxValue, ProtocolConsts.ClipboardPaste.KindText,
                ProtocolConsts.ClipboardPaste.MaxTextBytes, true, [0x01]),
            new ClipboardPasteMessage(3u, ProtocolConsts.ClipboardPaste.KindImage,
                ProtocolConsts.ClipboardPaste.MaxImageBytes, true, [0x89]),
        };
        foreach (var msg in cases)
        {
            var encoded = FrameCodec.Encode(msg, 0x10);
            var frame = FrameCodec.Decode(encoded);
            var decoded = Assert.IsType<ClipboardPasteMessage>(frame.Message);
            Assert.Equal(msg.Id, decoded.Id);
            Assert.Equal(msg.Kind, decoded.Kind);
            Assert.Equal(msg.Total, decoded.Total);
            Assert.Equal(msg.Fin, decoded.Fin);
            Assert.Equal(msg.Data, decoded.Data);
            Assert.Equal(encoded, FrameCodec.Encode(decoded, frame.Seq));
        }
        foreach (var result in new byte[] { 0, 1, 2, 3, 4 })
        {
            var encoded = FrameCodec.Encode(new ClipboardPasteAckMessage(7u, result), 1);
            var decoded = Assert.IsType<ClipboardPasteAckMessage>(FrameCodec.Decode(encoded).Message);
            Assert.Equal(7u, decoded.Id);
            Assert.Equal(result, decoded.Result);
        }
    }

    [Fact]
    public void ClipboardPaste_非法值_编码解码均抛()
    {
        // 编码：id=0 / kind 越界 / total 越界（按 kind）/ data 块超限
        Assert.Throws<InvalidOperationException>(() =>
            FrameCodec.Encode(new ClipboardPasteMessage(0u, ProtocolConsts.ClipboardPaste.KindText, 1, true, [0x01]), 1));
        Assert.Throws<InvalidOperationException>(() =>
            FrameCodec.Encode(new ClipboardPasteMessage(1u, 3, 1, true, [0x01]), 1));
        Assert.Throws<InvalidOperationException>(() =>
            FrameCodec.Encode(new ClipboardPasteMessage(1u, ProtocolConsts.ClipboardPaste.KindText, 0, true, [0x01]), 1));
        Assert.Throws<InvalidOperationException>(() =>
            FrameCodec.Encode(new ClipboardPasteMessage(1u, ProtocolConsts.ClipboardPaste.KindText,
                ProtocolConsts.ClipboardPaste.MaxTextBytes + 1, true, [0x01]), 1));
        Assert.Throws<InvalidOperationException>(() =>
            FrameCodec.Encode(new ClipboardPasteMessage(1u, ProtocolConsts.ClipboardPaste.KindImage,
                ProtocolConsts.ClipboardPaste.MaxImageBytes + 1, true, [0x01]), 1));
        Assert.Throws<InvalidOperationException>(() =>
            FrameCodec.Encode(new ClipboardPasteMessage(1u, ProtocolConsts.ClipboardPaste.KindText, 1, true,
                new byte[ProtocolConsts.ClipboardPaste.MaxChunkDataBytes + 1]), 1));

        // 解码：id=0 / kind=3 / total=0 / 文本 total 超 512KB
        Assert.Throws<InvalidDataException>(() => FrameCodec.Decode(Convert.FromHexString("0B003D0000000000010600000001E4")));
        Assert.Throws<InvalidDataException>(() => FrameCodec.Decode(Convert.FromHexString("0B003D0001000000030600000001E4")));
        Assert.Throws<InvalidDataException>(() => FrameCodec.Decode(Convert.FromHexString("0B003D0001000000010000000001E4")));
        Assert.Throws<InvalidDataException>(() => FrameCodec.Decode(Convert.FromHexString("0B003D0001000000010100080001E4")));
        // ACK result 越界
        Assert.Throws<InvalidDataException>(() => FrameCodec.Decode(Convert.FromHexString("05003E100100000005")));
        Assert.Throws<InvalidOperationException>(() => FrameCodec.Encode(new ClipboardPasteAckMessage(1u, 5), 1));
    }

    [Fact]
    public void CapsBit12_掩码往返()
    {
        Assert.Equal(0x1000, ProtocolConsts.CapsBits.ClipboardPaste);
        // bit12 与既有位正交：0xFFF 不含，0x1000 / 0xFFFF 含
        Assert.Equal(0, ProtocolConsts.CapsBits.ClipboardPaste & 0xFFF);
        Assert.Equal(0x1000, ProtocolConsts.CapsBits.ClipboardPaste & 0xFFFF);
    }
}

file static class StringRepeat
{
    public static string Repeat(this string s, int count) => string.Concat(Enumerable.Repeat(s, count));
}
