using SimpleTouch.Core.Net;
using Xunit;

namespace SimpleTouch.Agent.Tests;

public class LanDeviceBookTests
{
    private static byte[] Token(byte fill) => Enumerable.Repeat(fill, 32).ToArray();

    [Fact]
    public void 上限8_LRU淘汰最久未见()
    {
        var book = new LanDeviceBook();
        for (var i = 0; i < LanDeviceBook.MaxDevices; i++)
            book.AddOrUpdate($"device{i}", $"D{i}", Token((byte)i), 100 + i);

        book.AddOrUpdate("new", "New", Token(0xEE), 200);
        Assert.Equal(LanDeviceBook.MaxDevices, book.Count);
        Assert.Null(book.TryGet("device0"));
        Assert.NotNull(book.TryGet("new"));
        Assert.NotNull(book.TryGet("device1"));
    }

    [Fact]
    public void Touch刷新顺序_快照最新在前()
    {
        var book = new LanDeviceBook();
        book.AddOrUpdate("a", "A", Token(1), 100);
        book.AddOrUpdate("b", "B", Token(2), 200);
        book.Touch("a", 300);
        var snapshot = book.Snapshot();
        Assert.Equal("a", snapshot[0].DeviceId);
        Assert.Equal("b", snapshot[1].DeviceId);
    }

    [Fact]
    public void TryGet返回副本_外部修改不影响簿()
    {
        var book = new LanDeviceBook();
        var token = Token(7);
        book.AddOrUpdate("a", "A", token, 100);
        token[0] = 0xFF;
        var got = book.TryGet("a");
        Assert.NotNull(got);
        Assert.Equal(7, got!.Token[0]);
        got.Token[0] = 0xAA;
        Assert.Equal(7, book.TryGet("a")!.Token[0]);
    }

    [Fact]
    public void Remove_移除设备()
    {
        var book = new LanDeviceBook();
        book.AddOrUpdate("a", "A", Token(1), 100);
        Assert.True(book.Remove("a"));
        Assert.False(book.Remove("a"));
        Assert.Null(book.TryGet("a"));
    }

    [Fact]
    public void AddOrUpdate已有设备_保留PairedAt()
    {
        var book = new LanDeviceBook();
        book.AddOrUpdate("a", "A", Token(1), 100);
        book.AddOrUpdate("a", "A2", Token(2), 200);
        var got = book.TryGet("a");
        Assert.NotNull(got);
        Assert.Equal("A2", got!.Name);
        Assert.Equal(100, got.PairedAt);
        Assert.Equal(200, got.LastSeenAt);
    }
}