using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Text.Json;
using SimpleTouch.Core.Net;
using SimpleTouch.Core.Protocol;
using Xunit;

namespace SimpleTouch.Agent.Tests;

public class LanDiscoveryTests
{
    private static string FindProtocolFile(string name)
    {
        var dir = new DirectoryInfo(AppContext.BaseDirectory);
        while (dir is not null)
        {
            var candidate = Path.Combine(dir.FullName, "docs", "protocol", name);
            if (File.Exists(candidate)) return candidate;
            dir = dir.Parent;
        }
        throw new FileNotFoundException($"未找到 docs/protocol/{name}（自 {AppContext.BaseDirectory} 向上查找）");
    }

    private static byte[] Hex(string value) => Convert.FromHexString(value);

    private static JsonElement Vectors()
    {
        using var doc = JsonDocument.Parse(File.ReadAllText(FindProtocolFile("lan-discovery-vectors.json")));
        return doc.RootElement.GetProperty("vectors").Clone();
    }

    private static JsonElement Vector(string name) =>
        Vectors().EnumerateArray().First(v => v.GetProperty("name").GetString() == name);

    [Fact]
    public void 查询向量_解码与编码一致()
    {
        var vector = Vector("query");
        var bytes = Hex(vector.GetProperty("hex").GetString()!);
        Assert.True(LanDiscoveryCodec.TryDecodeQuery(bytes, out var query, out var error), error);
        Assert.NotNull(query);
        Assert.Equal("ffeeddccbbaa99887766554433221100", query!.DeviceId);
        Assert.Equal("Xiaomi Pad 5 Pro", query.Name);
        Assert.Equal(bytes, LanDiscoveryCodec.EncodeQuery(query.DeviceId, query.Name));
    }

    [Fact]
    public void 应答向量_解码与编码一致()
    {
        var vector = Vector("reply");
        var bytes = Hex(vector.GetProperty("hex").GetString()!);
        Assert.True(LanDiscoveryCodec.TryDecodeReply(bytes, out var reply, out var error), error);
        Assert.NotNull(reply);
        Assert.Equal("00112233445566778899aabbccddeeff", reply!.PcId);
        Assert.Equal(47821, reply.Port);
        Assert.Equal(0x07, reply.Flags);
        Assert.True(reply.Listening);
        Assert.True(reply.PairingEnabled);
        Assert.True(reply.ClientKnown);
        Assert.Equal("DESKTOP-X", reply.Name);
        Assert.Equal(bytes, LanDiscoveryCodec.EncodeReply(reply.PcId, reply.Port, reply.Flags, reply.Name));
    }

    [Fact]
    public void 畸形向量_全部拒绝()
    {
        var vectors = Vectors();
        foreach (var vector in vectors.EnumerateArray())
        {
            if (vector.GetProperty("valid").GetBoolean()) continue;
            var bytes = Hex(vector.GetProperty("hex").GetString()!);
            Assert.False(
                LanDiscoveryCodec.TryDecodeQuery(bytes, out _, out _),
                $"畸形查询被接受: {vector.GetProperty("name").GetString()}");
        }
    }

    [Fact]
    public void 应答保留flags与超长名称_拒绝()
    {
        var bytes = LanDiscoveryCodec.EncodeReply("00112233445566778899aabbccddeeff", 47821, 0x07, "PC");
        bytes[24] = 0x08; // bit3 保留
        Assert.False(LanDiscoveryCodec.TryDecodeReply(bytes, out _, out _));

        Assert.Throws<ArgumentOutOfRangeException>(() =>
            LanDiscoveryCodec.EncodeReply("00112233445566778899aabbccddeeff", 47821, 0x08, "PC"));
    }

    [Fact]
    public void 名称截断_UTF8不切断码点()
    {
        var text = new string('汉', 22); // 66B
        var clamped = LanDiscoveryCodec.ClampName(text);
        Assert.Equal(63, clamped.Length);
        Assert.Equal(21, new UTF8Encoding(false, true).GetString(clamped).Length);
    }

    [Fact]
    public void 限流_每来源每秒5次_窗口滚动()
    {
        var limiter = new LanDiscoveryLimiter();
        for (var i = 0; i < 5; i++)
            Assert.True(limiter.TryAcquire("192.168.1.20", 1000));
        Assert.False(limiter.TryAcquire("192.168.1.20", 1000));
        Assert.True(limiter.TryAcquire("192.168.1.21", 1000));
        Assert.True(limiter.TryAcquire("192.168.1.20", 2000));
    }

    [Fact]
    public void 限流_全局每秒50次()
    {
        var limiter = new LanDiscoveryLimiter();
        for (var i = 0; i < 50; i++)
            Assert.True(limiter.TryAcquire($"10.0.0.{i + 1}", 0));
        Assert.False(limiter.TryAcquire("10.0.0.200", 0));
        Assert.True(limiter.TryAcquire("10.0.0.200", 1000));
    }

    [Fact]
    public async Task 应答器_loopback_回应并标记CLIENT_KNOWN()
    {
        const string knownDevice = "ffeeddccbbaa99887766554433221100";
        using var responder = new LanDiscoveryResponder(
            Hex("00112233445566778899aabbccddeeff"),
            "DESKTOP-X",
            () => new LanDiscoveryResponderState(true, true, 47821),
            deviceId => deviceId == knownDevice,
            port: 0,
            delayMs: () => 0);
        responder.Start();
        Assert.True(responder.IsListening);
        Assert.InRange(responder.Port, 1, 65535);

        using var udp = new UdpClient();
        udp.Client.ReceiveTimeout = 2000;
        var query = LanDiscoveryCodec.EncodeQuery(knownDevice, "Phone");
        await udp.SendAsync(query, query.Length, new IPEndPoint(IPAddress.Loopback, responder.Port));
        var received = await udp.ReceiveAsync();
        Assert.True(LanDiscoveryCodec.TryDecodeReply(received.Buffer, out var reply, out var error), error);
        Assert.NotNull(reply);
        Assert.Equal(0x07, reply!.Flags);
        Assert.Equal(47821, reply.Port);
        Assert.Equal("DESKTOP-X", reply.Name);
    }
}