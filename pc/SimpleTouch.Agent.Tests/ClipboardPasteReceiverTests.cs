using System.Text;
using SimpleTouch.Core;
using SimpleTouch.Core.Clipboard;
using SimpleTouch.Core.Protocol;
using Xunit;

namespace SimpleTouch.Agent.Tests;

/// <summary>
/// CLIPBOARD_PASTE 接收器（0.31.0，协议 v1.9）：分帧累积、latest-wins、长度校验、
/// 写剪贴板 → Ctrl+V 顺序、ACK 结果码、文本/图片防回环登记。
/// </summary>
public class ClipboardPasteReceiverTests
{
    /// <summary>用回调捕获接收器行为（不依赖真实剪贴板/注入器/链路）。</summary>
    private sealed class Harness
    {
        public readonly List<string> Events = new();
        public readonly List<(uint Id, byte Result)> Acks = new();
        public string? Text;
        public byte[]? Png;
        public ClipboardSnapshot? Echo;
        public ClipboardImageWriteResult ImageResult = ClipboardImageWriteResult.Ok;
        public bool ThrowOnSetText;
        public ClipboardPasteReceiver Receiver { get; }

        public Harness()
        {
            Receiver = new ClipboardPasteReceiver(
                setText: text =>
                {
                    Events.Add("setText");
                    Text = text;
                    if (ThrowOnSetText) throw new InvalidOperationException("模拟写入失败");
                },
                setImage: png =>
                {
                    Events.Add("setImage");
                    Png = png;
                    return ImageResult;
                },
                paste: () => Events.Add("paste"),
                ack: (id, result) =>
                {
                    Events.Add("ack");
                    Acks.Add((id, result));
                },
                noteEcho: snapshot =>
                {
                    Events.Add("note");
                    Echo = snapshot;
                });
        }
    }

    private static byte[] Utf8(string s) => Encoding.UTF8.GetBytes(s);

    private static ClipboardPasteMessage TextFrame(
        uint id, string text, int total, bool fin) =>
        new(id, ProtocolConsts.ClipboardPaste.KindText, total, fin, Utf8(text));

    private static ClipboardPasteMessage ImageFrame(
        uint id, byte[] png, bool fin) =>
        new(id, ProtocolConsts.ClipboardPaste.KindImage, png.Length, fin, png);

    [Fact]
    public async Task 文本单帧_写剪贴板后注入CTRLV并回ACK0()
    {
        var h = new Harness();
        h.Receiver.HandleFrame(TextFrame(1, "hello", 5, fin: true));
        await h.Receiver.WhenIdleAsync();

        Assert.Equal("hello", h.Text);
        Assert.Equal(new[] { "note", "setText", "paste", "ack" }, h.Events);
        Assert.Equal(new[] { (1u, ProtocolConsts.ClipboardPaste.Result.Ok) }, h.Acks);
        Assert.Equal(ClipboardKind.Text, h.Echo!.Kind);
        Assert.Equal("hello", h.Echo.Text);
    }

    [Fact]
    public async Task 文本多帧_仅FIN后提交一次()
    {
        var h = new Harness();
        h.Receiver.HandleFrame(TextFrame(2, "hel", 5, fin: false));
        Assert.Empty(h.Events);
        h.Receiver.HandleFrame(TextFrame(2, "lo", 5, fin: true));
        await h.Receiver.WhenIdleAsync();

        Assert.Equal("hello", h.Text);
        Assert.Equal(new[] { (2u, ProtocolConsts.ClipboardPaste.Result.Ok) }, h.Acks);
        Assert.Single(h.Events, e => e == "setText");
    }

    [Fact]
    public async Task 累计长度不符_回ACK2且不写剪贴板()
    {
        var h = new Harness();
        h.Receiver.HandleFrame(TextFrame(3, "hello", 6, fin: true)); // total=6 实际 5
        await h.Receiver.WhenIdleAsync();

        Assert.Null(h.Text);
        Assert.DoesNotContain("setText", h.Events);
        Assert.DoesNotContain("paste", h.Events);
        Assert.Equal(new[] { (3u, ProtocolConsts.ClipboardPaste.Result.Dropped) }, h.Acks);
    }

    [Fact]
    public async Task 累计超过total_回ACK2并丢弃半包()
    {
        var h = new Harness();
        h.Receiver.HandleFrame(TextFrame(4, "hello", 3, fin: false));
        await h.Receiver.WhenIdleAsync();

        Assert.Null(h.Text);
        Assert.Equal(new[] { (4u, ProtocolConsts.ClipboardPaste.Result.Dropped) }, h.Acks);
    }

    [Fact]
    public async Task 新id取代未完成旧id_旧回ACK4新正常执行()
    {
        var h = new Harness();
        h.Receiver.HandleFrame(TextFrame(5, "old", 6, fin: false));
        h.Receiver.HandleFrame(TextFrame(6, "new", 3, fin: true));
        await h.Receiver.WhenIdleAsync();

        Assert.Equal("new", h.Text);
        Assert.Equal(
            new[]
            {
                (5u, ProtocolConsts.ClipboardPaste.Result.Superseded),
                (6u, ProtocolConsts.ClipboardPaste.Result.Ok),
            },
            h.Acks);
    }

    [Fact]
    public async Task 同一id的kind或total变化_回ACK2()
    {
        var h = new Harness();
        h.Receiver.HandleFrame(TextFrame(7, "a", 10, fin: false));
        // total 从 10 变 11
        h.Receiver.HandleFrame(new ClipboardPasteMessage(
            7u, ProtocolConsts.ClipboardPaste.KindText, 11, true, Utf8("b")));
        await h.Receiver.WhenIdleAsync();

        Assert.Equal(new[] { (7u, ProtocolConsts.ClipboardPaste.Result.Dropped) }, h.Acks);
        Assert.Null(h.Text);
    }

    [Fact]
    public async Task 图片成功_写图片在前注入在后_ACK0()
    {
        var h = new Harness();
        var png = Convert.FromHexString("89504E470D0A1A0A00000000");
        h.Receiver.HandleFrame(ImageFrame(8, png, fin: true));
        await h.Receiver.WhenIdleAsync();

        Assert.Equal(png, h.Png);
        Assert.Equal(new[] { "note", "setImage", "paste", "ack" }, h.Events);
        Assert.Equal(new[] { (8u, ProtocolConsts.ClipboardPaste.Result.Ok) }, h.Acks);
        Assert.Equal(ClipboardKind.Image, h.Echo!.Kind);
        Assert.Equal(png, h.Echo.Png);
    }

    [Fact]
    public async Task 图片解码失败_ACK3且不注入()
    {
        var h = new Harness { ImageResult = ClipboardImageWriteResult.DecodeFailed };
        h.Receiver.HandleFrame(ImageFrame(9, [0x00], fin: true));
        await h.Receiver.WhenIdleAsync();

        Assert.DoesNotContain("paste", h.Events);
        Assert.Equal(new[] { (9u, ProtocolConsts.ClipboardPaste.Result.DecodeFailed) }, h.Acks);
    }

    [Fact]
    public async Task 图片系统写入失败_ACK1且不注入()
    {
        var h = new Harness { ImageResult = ClipboardImageWriteResult.WriteFailed };
        h.Receiver.HandleFrame(ImageFrame(10, [0x00], fin: true));
        await h.Receiver.WhenIdleAsync();

        Assert.DoesNotContain("paste", h.Events);
        Assert.Equal(new[] { (10u, ProtocolConsts.ClipboardPaste.Result.WriteFailed) }, h.Acks);
    }

    [Fact]
    public async Task 文本写入抛异常_ACK1且不注入()
    {
        var h = new Harness { ThrowOnSetText = true };
        h.Receiver.HandleFrame(TextFrame(11, "x", 1, fin: true));
        await h.Receiver.WhenIdleAsync();

        Assert.DoesNotContain("paste", h.Events);
        Assert.Equal(new[] { (11u, ProtocolConsts.ClipboardPaste.Result.WriteFailed) }, h.Acks);
    }

    [Fact]
    public async Task 连续两次请求_串行按序应用()
    {
        var h = new Harness();
        h.Receiver.HandleFrame(TextFrame(12, "first", 5, fin: true));
        h.Receiver.HandleFrame(TextFrame(13, "second", 6, fin: true));
        await h.Receiver.WhenIdleAsync();

        Assert.Equal("second", h.Text); // 最终值为后一次
        Assert.Equal(2, h.Acks.Count);
        Assert.Equal(12u, h.Acks[0].Id);
        Assert.Equal(13u, h.Acks[1].Id);
        // 事件序：两次 note→setText→paste→ack 完整串行，不交错
        Assert.Equal(
            new[] { "note", "setText", "paste", "ack", "note", "setText", "paste", "ack" },
            h.Events);
    }
}