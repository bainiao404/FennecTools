using SimpleTouch.Core;
using SimpleTouch.Core.Protocol;
using Xunit;

namespace SimpleTouch.Agent.Tests;

public class ProtocolSessionTests
{
    private sealed class FakeTransport : ITransport
    {
        public event Action<ParsedFrame>? FrameReceived;
        public event Action<Exception?>? Disconnected { add { } remove { } }

        public Task ConnectAsync(CancellationToken ct = default) => Task.CompletedTask;
        public Task StartReceivingAsync(CancellationToken ct = default) => Task.CompletedTask;

        public Task SendFrameAsync(byte type, byte seq, ReadOnlyMemory<byte> payload, CancellationToken ct = default)
            => Task.CompletedTask;

        public ValueTask DisposeAsync() => ValueTask.CompletedTask;

        public void Raise(ProtocolMessage message) => FrameReceived?.Invoke(new ParsedFrame(1, message));
    }

    [Fact]
    public async Task 对端HELLO先于握手调用_仍可完成()
    {
        // 局域网链路建立后手机立即发 HELLO，PC 可能因蓝牙收尾稍后才调用 HandshakeAsync
        var transport = new FakeTransport();
        await using var session = new ProtocolSession(transport);
        transport.Raise(new HelloMessage(1, 0xFFFF, "Phone"));

        var ok = await session.HandshakeAsync("SimpleTouch.PC", 0xFFFF, sendReady: false);

        Assert.True(ok);
        Assert.Equal("Phone", session.PeerName);
        Assert.Equal(1, session.PeerVersion);
        Assert.Equal(0xFFFF, session.PeerCaps);
    }
}