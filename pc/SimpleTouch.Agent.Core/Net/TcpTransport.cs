using System.Buffers.Binary;
using System.Net.Sockets;
using SimpleTouch.Core.Protocol;

namespace SimpleTouch.Core.Net;

/// <summary>
/// ITransport 的 server-accepted TCP 实现（协议 v1.12/0.37.0，PC = TCP Server）：
/// 认证已由 <see cref="LanServer"/> 在连接前完成；本类只负责帧流读写。
/// 读循环复用既有 <see cref="FrameReader"/>（Stream 版）。
/// </summary>
public sealed class TcpTransport : ITransport
{
    private readonly TcpClient _client;
    private readonly NetworkStream _stream;
    private readonly SemaphoreSlim _sendGate = new(1, 1);
    private readonly CancellationTokenSource _cts = new();
    private readonly string _description;
    private int _disposed;

    public event Action<ParsedFrame>? FrameReceived;
    public event Action<Exception?>? Disconnected;

    public string Description => _description;

    public TcpTransport(TcpClient client, string description)
    {
        _client = client;
        _description = description;
        _client.NoDelay = true;
        try
        {
            _client.Client.SetSocketOption(SocketOptionLevel.Socket, SocketOptionName.KeepAlive, true);
        }
        catch (SocketException)
        {
            // 某些平台/已关闭 socket 上 keepalive 设置失败不影响数据流
        }
        _stream = _client.GetStream();
    }

    public Task ConnectAsync(CancellationToken ct = default) => Task.CompletedTask;

    public Task StartReceivingAsync(CancellationToken ct = default)
    {
        _ = Task.Run(() => ReceiveLoopAsync(ct), CancellationToken.None);
        return Task.CompletedTask;
    }

    public async Task SendFrameAsync(byte type, byte seq, ReadOnlyMemory<byte> payload, CancellationToken ct = default)
    {
        var frame = new byte[ProtocolConsts.FrameHeaderSize + payload.Length];
        BinaryPrimitives.WriteUInt16LittleEndian(frame, (ushort)payload.Length);
        frame[2] = type;
        frame[3] = seq;
        payload.CopyTo(frame.AsMemory(ProtocolConsts.FrameHeaderSize));

        await _sendGate.WaitAsync(ct).ConfigureAwait(false);
        try
        {
            await _stream.WriteAsync(frame, ct).ConfigureAwait(false);
            await _stream.FlushAsync(ct).ConfigureAwait(false);
        }
        finally
        {
            _sendGate.Release();
        }
    }

    private async Task ReceiveLoopAsync(CancellationToken ct)
    {
        using var linked = CancellationTokenSource.CreateLinkedTokenSource(ct, _cts.Token);
        var reader = new FrameReader(_stream);
        try
        {
            while (!linked.IsCancellationRequested)
            {
                var frame = await reader.ReadFrameAsync(linked.Token).ConfigureAwait(false);
                if (frame is null)
                {
                    Disconnected?.Invoke(null);
                    return;
                }
                FrameReceived?.Invoke(frame);
            }
        }
        catch (OperationCanceledException)
        {
            // Dispose/外部取消：正常关闭路径
        }
        catch (Exception ex)
        {
            Disconnected?.Invoke(ex);
        }
    }

    public async ValueTask DisposeAsync()
    {
        if (Interlocked.Exchange(ref _disposed, 1) != 0) return; // ProtocolSession + 外层可能各释放一次
        _cts.Cancel();
        try { _stream.Dispose(); } catch { /* 已关闭 */ }
        try { _client.Dispose(); } catch { /* 已关闭 */ }
        _sendGate.Dispose();
        _cts.Dispose();
        await Task.CompletedTask;
    }
}