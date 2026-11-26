using System.Net;
using System.Net.Sockets;
using SimpleTouch.Core.Protocol;

namespace SimpleTouch.Core.Net;

/// <summary>发现应答所需的当前服务状态（TCP 监听/配对开关/端口）。</summary>
public sealed record LanDiscoveryResponderState(bool Listening, bool PairingEnabled, ushort Port);

/// <summary>已应答的发现查询（AgentHost 用于节流日志）。</summary>
public sealed record LanDiscoveryAnswer(IPAddress Source, string DeviceId, string DeviceName, bool ClientKnown);

/// <summary>
/// PC UDP 主动发现应答器（协议 v1.12 §1.2，端口 47820）：
/// 接收手机广播查询 → 查设备簿得 CLIENT_KNOWN → 随机延迟 0–120ms 单播应答。
/// 限流每来源 5/s、全局 50/s；非法报文静默丢弃；随局域网服务启停。
/// </summary>
public sealed class LanDiscoveryResponder : IDisposable
{
    public const int MaxDelayMs = 120;

    private readonly byte[] _pcId;
    private readonly string _name;
    private readonly Func<LanDiscoveryResponderState> _state;
    private readonly Func<string, bool> _isClientKnown;
    private readonly LanDiscoveryLimiter _limiter;
    private readonly Func<int> _delayMs;
    private readonly int _requestedPort;

    private Socket? _socket;
    private CancellationTokenSource? _cts;
    private Task? _loop;

    /// <summary>实际绑定端口（构造传 0 时为系统分配，单测用）。</summary>
    public int Port { get; private set; }
    public bool IsListening => _socket is not null;
    public string? LastError { get; private set; }

    public event Action<LanDiscoveryAnswer>? Answered;

    public LanDiscoveryResponder(
        byte[] pcId,
        string name,
        Func<LanDiscoveryResponderState> state,
        Func<string, bool> isClientKnown,
        int port = ProtocolConsts.Lan.DiscoveryPort,
        LanDiscoveryLimiter? limiter = null,
        Func<int>? delayMs = null)
    {
        if (pcId.Length != ProtocolConsts.Lan.PcIdBytes)
            throw new ArgumentException("pcId 必须 16 字节", nameof(pcId));
        _pcId = pcId.ToArray();
        _name = name;
        _state = state;
        _isClientKnown = isClientKnown;
        _requestedPort = port;
        _limiter = limiter ?? new LanDiscoveryLimiter();
        _delayMs = delayMs ?? (() => Random.Shared.Next(0, MaxDelayMs + 1));
    }

    /// <summary>绑定 UDP 端口并启动接收循环；绑定失败抛 SocketException（AgentHost 记状态）。</summary>
    public void Start()
    {
        if (_socket is not null) return;
        var socket = new Socket(AddressFamily.InterNetwork, SocketType.Dgram, ProtocolType.Udp);
        try
        {
            socket.Bind(new IPEndPoint(IPAddress.Any, _requestedPort));
        }
        catch
        {
            socket.Dispose();
            throw;
        }
        _socket = socket;
        Port = ((IPEndPoint)socket.LocalEndPoint!).Port;
        LastError = null;
        _cts = new CancellationTokenSource();
        var token = _cts.Token;
        _loop = Task.Run(() => ReceiveLoopAsync(socket, token), CancellationToken.None);
    }

    private async Task ReceiveLoopAsync(Socket socket, CancellationToken ct)
    {
        var buffer = new byte[512];
        EndPoint any = new IPEndPoint(IPAddress.Any, 0);
        while (!ct.IsCancellationRequested)
        {
            SocketReceiveFromResult result;
            try
            {
                result = await socket.ReceiveFromAsync(buffer, SocketFlags.None, any, ct).ConfigureAwait(false);
            }
            catch (OperationCanceledException) { break; }
            catch (ObjectDisposedException) { break; }
            catch (SocketException ex)
            {
                if (ct.IsCancellationRequested) break;
                LastError = ex.Message;
                continue;
            }

            if (result.ReceivedBytes <= 0) continue;
            var remote = (IPEndPoint)result.RemoteEndPoint;
            var data = buffer.AsSpan(0, result.ReceivedBytes);
            if (!LanDiscoveryCodec.TryDecodeQuery(data, out var query, out _) || query is null) continue;
            if (!_limiter.TryAcquire(remote.Address.ToString(), Environment.TickCount64)) continue;

            var state = _state();
            var flags = (byte)((state.Listening ? ProtocolConsts.Lan.FlagListening : 0)
                               | (state.PairingEnabled ? ProtocolConsts.Lan.FlagPairingEnabled : 0)
                               | (_isClientKnown(query.DeviceId) ? ProtocolConsts.Lan.FlagClientKnown : 0));
            var reply = LanDiscoveryCodec.EncodeReply(
                Convert.ToHexString(_pcId).ToLowerInvariant(),
                state.Port,
                flags,
                _name);
            var answer = new LanDiscoveryAnswer(
                remote.Address,
                query.DeviceId,
                query.Name,
                (flags & ProtocolConsts.Lan.FlagClientKnown) != 0);
            _ = SendReplyAsync(socket, reply, remote, answer, ct);
        }
    }

    private async Task SendReplyAsync(
        Socket socket,
        byte[] reply,
        IPEndPoint remote,
        LanDiscoveryAnswer answer,
        CancellationToken ct)
    {
        try
        {
            var delay = Math.Clamp(_delayMs(), 0, MaxDelayMs);
            if (delay > 0) await Task.Delay(delay, ct).ConfigureAwait(false);
            await socket.SendToAsync(reply, SocketFlags.None, remote, ct).ConfigureAwait(false);
            Answered?.Invoke(answer);
        }
        catch (OperationCanceledException) { /* 服务停止 */ }
        catch (ObjectDisposedException) { /* 服务停止 */ }
        catch (SocketException ex) { LastError = ex.Message; }
    }

    public void Stop()
    {
        var cts = _cts;
        var socket = _socket;
        _cts = null;
        _socket = null;
        try { cts?.Cancel(); } catch (ObjectDisposedException) { }
        try { socket?.Close(); } catch (ObjectDisposedException) { }
        cts?.Dispose();
        _loop = null;
    }

    public void Dispose() => Stop();
}