using System.Net;
using System.Net.Sockets;
using SimpleTouch.Core.Net;
using SimpleTouch.Core.Protocol;
using Xunit;

namespace SimpleTouch.Agent.Tests;

public class LanServerTests
{
    private static readonly byte[] PcId = Convert.FromHexString("00112233445566778899aabbccddeeff");
    private static readonly byte[] DeviceId = Convert.FromHexString("ffeeddccbbaa99887766554433221100");
    private const string PcName = "DESKTOP-X";
    private const string DeviceName = "Xiaomi Pad 5 Pro";
    private const string PairCode = "AB12CD34";

    private sealed class Harness : IAsyncDisposable
    {
        public LanDeviceBook Book { get; } = new();
        public string? ActiveDeviceId { get; set; }
        public string? PairingCode { get; set; } = PairCode;
        public TaskCompletionSource<LanSessionLink> Link { get; private set; } = NewTcs();
        public LanServer Server { get; }

        public Harness()
        {
            var options = new LanAuthServerOptions(
                PcId, PcName, () => PairingCode, Book, () => ActiveDeviceId, new LanAuthLimiter());
            Server = new LanServer(0, options, IPAddress.Loopback);
            Server.LinkAuthenticated += link => Link.TrySetResult(link);
            Server.Start();
        }

        public void ResetLink() => Link = NewTcs();

        public async ValueTask DisposeAsync() => await Server.DisposeAsync();

        private static TaskCompletionSource<LanSessionLink> NewTcs() =>
            new(TaskCreationOptions.RunContinuationsAsynchronously);
    }

    private static async Task<(TcpClient Client, LanAuthClientResult Result)> ConnectAsync(
        Harness h, byte[] deviceId, string name, byte[]? token = null, string? code = null,
        string? expectedPcId = null, CancellationToken ct = default)
    {
        var client = new TcpClient();
        await client.ConnectAsync(IPAddress.Loopback, h.Server.Port, ct);
        var result = await LanAuth.ClientHandshakeAsync(
            client.GetStream(),
            new LanAuthClientOptions(deviceId, name, token, code, expectedPcId),
            ct);
        return (client, result);
    }

    [Fact]
    public async Task 配对后令牌重连()
    {
        await using var h = new Harness();
        var (client1, pairResult) = await ConnectAsync(h, DeviceId, DeviceName, code: PairCode);
        Assert.True(pairResult.TokenIssued);
        Assert.NotNull(pairResult.Token);
        Assert.Equal(32, pairResult.Token!.Length);
        Assert.Equal(Convert.ToHexString(PcId).ToLowerInvariant(), pairResult.PcId);

        var link1 = await h.Link.Task.WaitAsync(TimeSpan.FromSeconds(3));
        Assert.Equal(Convert.ToHexString(DeviceId).ToLowerInvariant(), link1.DeviceId);
        Assert.True(link1.Pairing);
        Assert.Equal(1, h.Book.Count);
        await link1.Transport.DisposeAsync();
        client1.Dispose();

        h.ResetLink();
        var (client2, tokenResult) = await ConnectAsync(h, DeviceId, DeviceName, pairResult.Token);
        Assert.False(tokenResult.TokenIssued);
        Assert.Null(tokenResult.Token);
        var link2 = await h.Link.Task.WaitAsync(TimeSpan.FromSeconds(3));
        Assert.False(link2.Pairing);
        await link2.Transport.DisposeAsync();
        client2.Dispose();
    }

    [Fact]
    public async Task 错误配对码_code1()
    {
        await using var h = new Harness();
        var ex = await Assert.ThrowsAsync<LanAuthException>(() =>
            ConnectAsync(h, DeviceId, DeviceName, code: "WRONG123"));
        Assert.Equal(ProtocolConsts.Lan.AuthError.AuthFailed, ex.Code);
    }

    [Fact]
    public async Task 配对未启用_code2()
    {
        await using var h = new Harness { PairingCode = null };
        var ex = await Assert.ThrowsAsync<LanAuthException>(() =>
            ConnectAsync(h, DeviceId, DeviceName, code: PairCode));
        Assert.Equal(ProtocolConsts.Lan.AuthError.PairingDisabled, ex.Code);
    }

    [Fact]
    public async Task PC忙_code4()
    {
        await using var h = new Harness { ActiveDeviceId = "00112233445566778899aabbccddeeff" };
        var ex = await Assert.ThrowsAsync<LanAuthException>(() =>
            ConnectAsync(h, DeviceId, DeviceName, code: PairCode));
        Assert.Equal(ProtocolConsts.Lan.AuthError.Busy, ex.Code);
    }

    [Fact]
    public async Task 五次错误配对码后限流_code3()
    {
        await using var h = new Harness();
        for (var i = 0; i < LanAuthLimiter.MaxFailures; i++)
        {
            var ex = await Assert.ThrowsAsync<LanAuthException>(() =>
                ConnectAsync(h, DeviceId, DeviceName, code: "WRONG123"));
            Assert.Equal(ProtocolConsts.Lan.AuthError.AuthFailed, ex.Code);
        }

        var limited = await Assert.ThrowsAsync<LanAuthException>(() =>
            ConnectAsync(h, DeviceId, DeviceName, code: "WRONG123"));
        Assert.Equal(ProtocolConsts.Lan.AuthError.RateLimited, limited.Code);
    }

    [Fact]
    public async Task 认证后帧流双向()
    {
        await using var h = new Harness();
        var (client, result) = await ConnectAsync(h, DeviceId, DeviceName, code: PairCode);
        Assert.True(result.TokenIssued);
        var link = await h.Link.Task.WaitAsync(TimeSpan.FromSeconds(3));
        var transport = link.Transport;
        var received = new TaskCompletionSource<ParsedFrame>(TaskCreationOptions.RunContinuationsAsynchronously);
        transport.FrameReceived += f => received.TrySetResult(f);
        await transport.StartReceivingAsync();

        var helloFrame = FrameCodec.Encode(new HelloMessage(1, 0x0F, DeviceName), 0x11);
        await client.GetStream().WriteAsync(helloFrame);
        var frame = await received.Task.WaitAsync(TimeSpan.FromSeconds(3));
        var hello = Assert.IsType<HelloMessage>(frame.Message);
        Assert.Equal(DeviceName, hello.Name);

        await transport.SendFrameAsync(ProtocolConsts.MsgType.Pong, 0x12, BitConverter.GetBytes(123L));
        var reader = new FrameReader(client.GetStream());
        var pongFrame = await reader.ReadFrameAsync();
        var pong = Assert.IsType<PongMessage>(pongFrame!.Message);
        Assert.Equal(123L, pong.Timestamp);

        await transport.DisposeAsync();
        client.Dispose();
    }
}