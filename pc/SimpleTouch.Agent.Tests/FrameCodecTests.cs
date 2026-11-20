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
}
