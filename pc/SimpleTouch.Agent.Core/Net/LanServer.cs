using System.Net;
using System.Net.Sockets;
using SimpleTouch.Core.Protocol;

namespace SimpleTouch.Core.Net;

/// <summary>已认证的局域网会话链路（由上层接管线，P5 接入 AgentHost 会话仲裁）。</summary>
public sealed record LanSessionLink(
    TcpTransport Transport,
    string DeviceId,
    string DeviceName,
    bool Pairing,
    byte[]? IssuedToken);

public sealed record LanServerStatus(bool Listening, int Port, string? Error);

/// <summary>
/// 局域网 TCP Server（PC 侧，协议 v1.12/0.37.0）：
/// TcpListener（默认 47821）→ 每连接认证前导（<see cref="LanAuth.ServerHandshakeAsync"/>）→
/// 成功则创建 <see cref="TcpTransport"/> 并经 <see cref="LinkAuthenticated"/> 交给上层。
/// 认证并发 ≤2；失败回 STL0+code；认证前导超时 5s。
/// </summary>
public sealed class LanServer : IAsyncDisposable
{
    private const int AuthTimeoutMs = 5000;

    private readonly int _requestedPort;
    private readonly IPAddress _bindAddress;
    private readonly LanAuthServerOptions _authOptions;
    private readonly SemaphoreSlim _authGate = new(2, 2);

    private TcpListener? _listener;
    private CancellationTokenSource? _cts;
    private Task? _acceptTask;

    /// <summary>认证成功（事件在后台线程触发；订阅方接管 Transport 生命周期）。</summary>
    public event Action<LanSessionLink>? LinkAuthenticated;

    public event Action<LanServerStatus>? StatusChanged;

    public int Port { get; private set; }
    public bool IsListening => _listener is not null;

    public LanServer(int port, LanAuthServerOptions authOptions, IPAddress? bindAddress = null)
    {
        _requestedPort = port;
        _authOptions = authOptions;
        _bindAddress = bindAddress ?? IPAddress.Any;
    }

    public void Start()
    {
        if (_listener is not null) return;
        var listener = new TcpListener(_bindAddress, _requestedPort);
        listener.Start();
        _listener = listener;
        Port = ((IPEndPoint)listener.LocalEndpoint).Port;
        _cts = new CancellationTokenSource();
        var token = _cts.Token;
        _acceptTask = Task.Run(() => AcceptLoopAsync(token), CancellationToken.None);
        Log.Info($"局域网服务: 监听 {_bindAddress}:{Port}");
        StatusChanged?.Invoke(new LanServerStatus(true, Port, null));
    }

    private async Task AcceptLoopAsync(CancellationToken ct)
    {
        var listener = _listener;
        if (listener is null) return;
        while (!ct.IsCancellationRequested)
        {
            TcpClient client;
            try
            {
                client = await listener.AcceptTcpClientAsync(ct).ConfigureAwait(false);
            }
            catch (OperationCanceledException)
            {
                break;
            }
            catch (ObjectDisposedException)
            {
                break;
            }
            catch (SocketException ex)
            {
                if (ct.IsCancellationRequested) break;
                Log.Warn($"局域网 accept 失败: {ex.Message}");
                StatusChanged?.Invoke(new LanServerStatus(true, Port, ex.Message));
                continue;
            }

            _ = HandleClientAsync(client, ct);
        }
    }

    private async Task HandleClientAsync(TcpClient client, CancellationToken ct)
    {
        TcpTransport? transport = null;
        try
        {
            client.NoDelay = true;
            var remote = client.Client.RemoteEndPoint as IPEndPoint;

            await _authGate.WaitAsync(ct).ConfigureAwait(false);
            LanAuthServerResult result;
            try
            {
                using var timeout = CancellationTokenSource.CreateLinkedTokenSource(ct);
                timeout.CancelAfter(AuthTimeoutMs);
                result = await LanAuth.ServerHandshakeAsync(
                    client.GetStream(), _authOptions, remote, timeout.Token).ConfigureAwait(false);
            }
            finally
            {
                _authGate.Release();
            }

            if (!result.Success)
            {
                Log.Warn($"局域网认证拒绝: code={result.Error} {result.FailureReason} remote={remote}");
                client.Dispose();
                return;
            }

            transport = new TcpTransport(client, $"{result.DeviceName} @ {remote}");
            var link = new LanSessionLink(
                transport, result.DeviceId, result.DeviceName, result.Pairing, result.IssuedToken);
            var handler = LinkAuthenticated;
            if (handler is null)
            {
                Log.Warn("局域网认证成功但无订阅方，关闭链路");
                await transport.DisposeAsync().ConfigureAwait(false);
                return;
            }

            Log.Info($"局域网认证成功: device={result.DeviceName} id={result.DeviceId[..8]}… " +
                     $"mode={(result.Pairing ? "pairing" : "token")}");
            try
            {
                handler(link);
                transport = null; // 所有权移交订阅方
            }
            catch (Exception ex)
            {
                Log.Error($"局域网 LinkAuthenticated 处理异常: {ex}");
                if (transport is not null) await transport.DisposeAsync().ConfigureAwait(false);
                transport = null;
            }
        }
        catch (OperationCanceledException)
        {
            client.Dispose();
        }
        catch (Exception ex)
        {
            Log.Warn($"局域网友好失败: {(string.IsNullOrWhiteSpace(ex.Message) ? ex.GetType().Name : ex.Message)}");
            if (transport is not null) await transport.DisposeAsync().ConfigureAwait(false);
            else client.Dispose();
        }
    }

    /// <summary>停止监听（幂等）；已认证会话由订阅方负责关闭。</summary>
    public void Stop()
    {
        if (_listener is null) return;
        try { _cts?.Cancel(); } catch (ObjectDisposedException) { /* 已释放 */ }
        try { _listener.Stop(); } catch (SocketException) { /* 已关闭 */ }
        _listener = null;
        Log.Info("局域网服务: 已停止监听");
        StatusChanged?.Invoke(new LanServerStatus(false, Port, null));
    }

    public async ValueTask DisposeAsync()
    {
        Stop();
        var task = _acceptTask;
        _acceptTask = null;
        if (task is not null)
        {
            try { await task.ConfigureAwait(false); } catch { /* 停止路径 */ }
        }
        _cts?.Dispose();
        _cts = null;
        _authGate.Dispose();
    }
}