using System.Diagnostics;
using SimpleTouch.Core;
using SimpleTouch.Core.Protocol;

namespace SimpleTouch.Platform.Windows.Audio;

/// <summary>麦克风交付端点对（渲染=手机音频写入的虚拟声卡播放端点；录音=应用取麦克风的端点）。</summary>
public sealed record MicDeliveryEndpoints(AudioEndpointInfo Render, AudioEndpointInfo Capture);

/// <summary>
/// 0.33.0 手机麦克风输入服务（协议 v1.10 MIC_*，docs/protocol.md §4）：
/// 手机 AAC 流 → Media Foundation AAC 解码 → WASAPI 渲染到虚拟声卡播放端点（CABLE Input）
/// → 应用从对应录音端点（CABLE Output）取到手机麦克风。可选自动接管系统默认录音设备。
///
/// 线程模型（同 AudioStreamService 惯例）：HandleRequest/HandleCfg/HandleData 在会话接收线程，
/// 只做状态翻转/入队；解码+渲染在单一 async 流（Task.Run）上跑；MIC_DATA 进有界队列
/// （容量 32 帧≈680ms，满则丢最旧）绝不无界堆积；MIC_STAT 每秒 SendAsync 回报渲染缓冲诊断。
///
/// 与音频镜像的回环防护（§6.4）：若音频流送正在采集的端点 == 本服务渲染端点（例如驱动模式
/// 把系统声音写入同一张 CABLE Input），立即 MIC_STOP(4) 拒绝启动（否则手机听到自己的麦克风）。
/// </summary>
public sealed class MicStreamService : IDisposable
{
    private const int QueueCapacity = 32;          // AAC 帧数 ≈680ms
    private const int TargetBufferMs = 100;        // 抖动缓冲目标液位
    private const int MaxBufferMs = 180;           // 硬上限（超出丢最旧编码帧）
    private const int LoopSleepMs = 5;

    private readonly MicInputRouter _router;
    private readonly object _gate = new();
    private readonly Queue<byte[]> _queue = new();

    private ProtocolSession? _session;
    private CancellationTokenSource? _streamCts;
    private Timer? _cfgTimer;
    private bool _armed;
    private bool _active;
    private MicDeliveryEndpoints? _endpoints;

    private long _dropped;
    private long _underruns;
    private int _frameRate;
    private int _bufferedMs;
    private string? _lastFailure;

    /// <summary>用户设置的虚拟声卡渲染端点 id（空=自动识别）。</summary>
    public string? PreferredRenderId { get; set; }

    /// <summary>用户手动指定的录音端点 id（空=按渲染端点名称自动配对）。</summary>
    public string? PreferredCaptureId { get; set; }

    /// <summary>是否自动切换系统默认录音设备（PC 设置页开关，默认关）。</summary>
    public bool AutoTakeover { get; set; }

    /// <summary>音频流送状态提供者（回环防护；AgentHost 装配）。</summary>
    public Func<bool>? AudioStreamingProvider { get; set; }

    /// <summary>音频流送当前采集端点 id 提供者（回环防护）。</summary>
    public Func<string?>? AudioCaptureEndpointProvider { get; set; }

    public MicStreamService(string routeStatePath)
    {
        _router = new MicInputRouter(routeStatePath);
    }

    public MicInputRouter Router => _router;

    public bool IsStreaming
    {
        get { lock (_gate) { return _active; } }
    }

    /// <summary>当前（或最近一次）渲染端点 id（AgentHost 反向冲突守卫用）。</summary>
    public string? RenderEndpointId { get; private set; }

    /// <summary>当前（或最近一次）录音端点 id（UI 展示）。</summary>
    public string? CaptureEndpointId { get; private set; }

    public int LastFrameRate
    {
        get { lock (_gate) { return _frameRate; } }
    }

    public int LastBufferedMs
    {
        get { lock (_gate) { return _bufferedMs; } }
    }

    public long DroppedFrames
    {
        get { lock (_gate) { return _dropped; } }
    }

    public long UnderrunCount
    {
        get { lock (_gate) { return _underruns; } }
    }

    public string? LastFailure
    {
        get { lock (_gate) { return _lastFailure; } }
    }

    // ---------- 能力探测（握手 caps / UI 状态） ----------

    /// <summary>解析「虚拟声卡渲染端点 + 对应录音端点」；失败返回可读原因。</summary>
    public static (MicDeliveryEndpoints? Endpoints, string Reason) ResolveEndpoints(
        string? preferredRenderId, string? preferredCaptureId)
    {
        try
        {
            var renders = AudioEndpointManager.ListRenderEndpoints();
            var render = AudioEndpointManager.SelectVirtualEndpoint(renders, preferredRenderId);
            if (render is null)
                return (null, "未检测到虚拟声卡（请安装 VB-CABLE / Virtual Audio Cable / VoiceMeeter）");
            var captures = AudioEndpointManager.ListCaptureEndpoints();
            var capture = AudioEndpointManager.SelectCaptureEndpoint(render, captures, preferredCaptureId);
            if (capture is null)
                return (null, $"未找到与「{render.DisplayName}」配对的录音端点（CABLE Output 是否禁用？）");
            return (new MicDeliveryEndpoints(render, capture), "");
        }
        catch (Exception ex)
        {
            return (null, $"端点探测失败: {ex.Message}");
        }
    }

    /// <summary>MF AAC 解码器是否可用（Windows N 版缺 Media Foundation → false）。</summary>
    public static bool DecoderAvailable => AacDecoder.IsAvailable;

    /// <summary>握手 caps bit13 判据：MF AAC 解码器可用 + 端点对可解析。</summary>
    public static bool IsAvailable(string? preferredRenderId, string? preferredCaptureId) =>
        AacDecoder.IsAvailable && ResolveEndpoints(preferredRenderId, preferredCaptureId).Endpoints is not null;

    // ---------- 会话生命周期 ----------

    public void OnSessionStarted(ProtocolSession session)
    {
        lock (_gate)
        {
            _session = session;
            _lastFailure = null;
        }
    }

    /// <summary>会话结束：停流 + 还原默认录音（不发帧，链路已断）。</summary>
    public void OnSessionEnded()
    {
        lock (_gate)
        {
            StopStreamLocked(restoreRoute: true);
            _session = null;
            ResetCountersLocked();
        }
    }

    /// <summary>启动期崩溃自恢复：上次进程遗留的默认录音接管。</summary>
    public void RecoverStaleRoute() => _router.RecoverStaleRoute();

    // ---------- 帧入口（会话接收线程） ----------

    public void HandleRequest(bool on)
    {
        lock (_gate)
        {
            if (on)
            {
                var session = _session;
                if (session is null)
                {
                    Log.Warn("MIC_REQ on=1 但无活动会话，忽略");
                    return;
                }
                if ((session.PeerCaps & ProtocolConsts.CapsBits.Mic) == 0)
                {
                    Log.Warn("MIC_REQ on=1 但对端未声明 caps.mic（旧版 App），拒绝");
                    SendStop(ProtocolConsts.Mic.StopReason.Failed);
                    return;
                }
                if (_streamCts is not null || _armed) return; // 幂等

                var (endpoints, reason) =
                    ResolveEndpoints(PreferredRenderId, PreferredCaptureId);
                if (endpoints is null)
                {
                    Log.Warn($"MIC_REQ on=1 无法启动: {reason}");
                    _lastFailure = reason;
                    SendStop(ProtocolConsts.Mic.StopReason.Failed);
                    return;
                }

                // 回环防护：音频流送正在采集的端点 == 本服务要写入的端点
                var audioCapture = AudioCaptureEndpointProvider?.Invoke();
                if (AudioStreamingProvider?.Invoke() == true &&
                    !string.IsNullOrEmpty(audioCapture) &&
                    string.Equals(audioCapture, endpoints.Render.Id, StringComparison.OrdinalIgnoreCase))
                {
                    Log.Warn($"MIC_REQ 拒绝：音频镜像/驱动模式正在采集 {endpoints.Render.DisplayName}，继续写入会形成回环");
                    _lastFailure = "端点冲突（音频流送占用同一虚拟声卡）";
                    SendStop(ProtocolConsts.Mic.StopReason.Conflict);
                    return;
                }

                _endpoints = endpoints;
                _active = true;
                RenderEndpointId = endpoints.Render.Id;
                CaptureEndpointId = endpoints.Capture.Id;
                _armed = true;
                _endpoints = endpoints;
                _lastFailure = null;
                ResetCountersLocked();
                lock (_queue) _queue.Clear();
                CancelCfgTimerLocked();
                _cfgTimer = new Timer(_ => OnCfgTimeout(), null,
                    ProtocolConsts.Mic.CfgTimeoutMs, Timeout.Infinite);
                Log.Info($"MIC_REQ on=1 → 接收就绪（渲染 {endpoints.Render.DisplayName} / 录音 {endpoints.Capture.DisplayName}）");
            }
            else
            {
                StopStreamLocked(restoreRoute: true);
                Log.Info("MIC_REQ on=0 → 已停止麦克风");
            }
        }
    }

    public void HandleCfg(MicCfgMessage cfg)
    {
        lock (_gate)
        {
            if (!_armed)
            {
                Log.Warn("MIC_CFG 在未请求状态到达，忽略");
                return;
            }
            if (_streamCts is not null) return; // 重复 CFG 幂等
            if (cfg.Codec != ProtocolConsts.Mic.CodecAacLc ||
                cfg.SampleRate is < 8000 or > 48000 ||
                cfg.Channels is < 1 or > 2 ||
                cfg.Asc.Length is < 1 or > ProtocolConsts.Mic.MaxAscBytes)
            {
                Log.Warn($"MIC_CFG 参数非法 codec={cfg.Codec} sr={cfg.SampleRate} ch={cfg.Channels} asc={cfg.Asc.Length}");
                _lastFailure = "手机音频参数非法";
                StopStreamLocked(restoreRoute: true);
                SendStop(ProtocolConsts.Mic.StopReason.Failed);
                return;
            }

            _armed = false;
            CancelCfgTimerLocked();
            var cts = new CancellationTokenSource();
            _streamCts = cts;
            var endpoints = _endpoints!;
            Log.Info($"MIC_CFG codec={cfg.Codec} sr={cfg.SampleRate} ch={cfg.Channels} kbps={cfg.BitrateKbps} asc={cfg.Asc.Length}B");
            _ = Task.Run(async () => await RenderLoopAsync(endpoints, cfg, cts, cts.Token));
        }
    }

    public void HandleData(MicDataMessage data)
    {
        lock (_gate)
        {
            if (_streamCts is null) return; // CFG 前/停流后数据丢弃
            lock (_queue)
            {
                if (_queue.Count >= QueueCapacity)
                {
                    _queue.Dequeue();
                    _dropped++;
                }
                _queue.Enqueue(data.Data);
            }
        }
    }

    private void OnCfgTimeout()
    {
        lock (_gate)
        {
            if (!_armed) return;
            _armed = false;
            _lastFailure = "等待 MIC_CFG 超时";
            Log.Warn("MIC_CFG 等待超时（3s），停止麦克风接收");
            StopStreamLocked(restoreRoute: true);
            SendStop(ProtocolConsts.Mic.StopReason.Failed);
        }
    }

    // ---------- 解码+渲染主循环 ----------

    private async Task RenderLoopAsync(
        MicDeliveryEndpoints endpoints, MicCfgMessage cfg, CancellationTokenSource cts, CancellationToken token)
    {
        var startedAt = Stopwatch.GetTimestamp();
        try
        {
            AudioInterop.CoInitializeExQuiet();
            AudioInterop.CheckHr(AudioInterop.MFStartup(AudioInterop.MfVersion, AudioInterop.MfStartupFull));
            try
            {
                using var decoder = new AacDecoder(cfg.Asc, cfg.SampleRate, cfg.Channels);
                decoder.NotifyBeginStreaming();
                using var render = new WasapiRenderClient(endpoints.Render.Id, cfg.SampleRate, cfg.Channels);
                render.Start();

                if (AutoTakeover)
                {
                    try
                    {
                        _router.Apply(endpoints.Capture);
                    }
                    catch (MicRouteException ex)
                    {
                        // 接管失败不阻断流送：应用仍可手动选择虚拟录音端点
                        Log.Warn($"麦克风: 默认录音接管失败（继续流送）: {ex.Message}");
                    }
                }
                else
                {
                    Log.Info("麦克风: 自动接管默认录音未启用（应用需手动选择虚拟录音端点）");
                }

                Log.Info($"MIC 流启动: {cfg.SampleRate}Hz {cfg.Channels}ch → {endpoints.Render.DisplayName} " +
                         $"（录音侧 {endpoints.Capture.DisplayName}）");

                var frameMs = Math.Max(1, 1000 * AudioInterop.AacFrameSamples / cfg.SampleRate);
                short[]? pendingPcm = null;
                var pendingOffset = 0;
                var inUnderrun = false;
                var lastStatAt = Stopwatch.GetTimestamp();
                long statFrames = 0;
                long statDecoded = 0;
                long sentFrames = 0;

                while (!token.IsCancellationRequested)
                {
                    // 1) 续写上一轮未写完的 PCM（WASAPI 缓冲满时的部分写）
                    if (pendingPcm is not null)
                    {
                        pendingOffset += render.Write(pendingPcm, pendingPcm.Length, pendingOffset);
                        if (pendingOffset >= pendingPcm.Length)
                        {
                            pendingPcm = null;
                            pendingOffset = 0;
                        }
                    }

                    var padding = render.PaddingMs;

                    // 2) 积压上限：按「已写入待播 + 队列」估算，超限丢最旧编码帧（解码前丢弃省 CPU）
                    var queued = 0;
                    lock (_queue) queued = _queue.Count;
                    if (padding + queued * frameMs > MaxBufferMs)
                    {
                        var drop = 0;
                        lock (_queue)
                        {
                            while (_queue.Count > 0 && padding + _queue.Count * frameMs > MaxBufferMs)
                            {
                                _queue.Dequeue();
                                drop++;
                            }
                        }
                        if (drop > 0)
                        {
                            _dropped += drop;
                            Log.Warn($"麦克风积压超限，丢弃 {drop} 个最旧编码帧（累计 {_dropped}）");
                        }
                    }

                    // 3) 低于目标液位则解码一帧并写入
                    var wroteData = false;
                    if (pendingPcm is null && padding < TargetBufferMs)
                    {
                        byte[]? data = null;
                        lock (_queue)
                        {
                            if (_queue.Count > 0) data = _queue.Dequeue();
                        }
                        if (data is not null)
                        {
                            foreach (var chunk in decoder.Decode(data))
                            {
                                if (chunk.Length < 2) continue;
                                var samples = new short[chunk.Length / 2];
                                Buffer.BlockCopy(chunk, 0, samples, 0, chunk.Length - (chunk.Length % 2));
                                var written = render.Write(samples, samples.Length);
                                if (written < samples.Length)
                                {
                                    pendingPcm = samples;
                                    pendingOffset = written;
                                    break;
                                }
                                wroteData = true;
                            }
                            sentFrames++;
                            statFrames++;
                            statDecoded++;
                        }
                    }

                    // 4) 喂不饱就补静音（保活防欠载顿音），并计欠载上升沿（跳过启动 300ms 稳定期）
                    if (!wroteData && pendingPcm is null && render.PaddingMs == 0)
                    {
                        render.WriteSilence(480);
                        var elapsedMs = (Stopwatch.GetTimestamp() - startedAt) * 1000 / Stopwatch.Frequency;
                        if (elapsedMs > 300 && !inUnderrun)
                        {
                            inUnderrun = true;
                            _underruns++;
                        }
                    }
                    else if (wroteData)
                    {
                        inUnderrun = false;
                    }

                    // 5) 每秒 STAT + 帧率统计
                    var now = Stopwatch.GetTimestamp();
                    if (now - lastStatAt >= Stopwatch.Frequency)
                    {
                        var elapsed = now - lastStatAt;
                        var rate = (int)(statFrames * Stopwatch.Frequency / elapsed);
                        statFrames = 0;
                        lastStatAt = now;
                        var buffered = render.PaddingMs;
                        lock (_gate)
                        {
                            _frameRate = rate;
                            _bufferedMs = buffered;
                        }
                        int statQueued;
                        lock (_queue) statQueued = _queue.Count;
                        Log.Info($"MIC 诊断: padding={buffered}ms queue={statQueued} 解码={statDecoded}/s 丢弃={_dropped} 欠载={_underruns}");
                        statDecoded = 0;
                        var s = _session;
                        if (s is not null)
                        {
                            try
                            {
                                await s.SendAsync(new MicStatMessage(
                                    buffered, (int)Math.Min(_underruns, ushort.MaxValue),
                                    (int)Math.Min(_dropped, ushort.MaxValue)), token).ConfigureAwait(false);
                            }
                            catch (OperationCanceledException)
                            {
                                break;
                            }
                            catch (Exception ex)
                            {
                                Log.Warn($"MIC_STAT 发送失败: {ex.Message}");
                            }
                        }
                    }

                    await Task.Delay(pendingPcm is null ? LoopSleepMs : 2, token).ConfigureAwait(false);
                }
                Log.Info($"MIC 流停止: 解码 {sentFrames} 帧（缓冲 {render.PaddingMs}ms）");
            }
            finally
            {
                AudioInterop.MFShutdown();
            }
        }
        catch (OperationCanceledException)
        {
            // 停流/断线：正常退出
        }
        catch (Exception ex)
        {
            _lastFailure = ex.Message;
            Log.Error($"麦克风流异常: {ex.Message}");
            SendStop(ProtocolConsts.Mic.StopReason.Failed);
        }
        finally
        {
            bool isCurrent;
            lock (_gate)
            {
                isCurrent = _streamCts == cts;
                if (isCurrent) { _streamCts = null; _active = false; }
                _frameRate = 0;
                _bufferedMs = 0;
                lock (_queue) _queue.Clear();
                CancelCfgTimerLocked();
            }
            // 停流即还原默认录音（接管过才动手；幂等）
            if (isCurrent) _router.Restore();
        }
    }

    // ---------- 内部工具 ----------

    private void StopStreamLocked(bool restoreRoute)
    {
        _armed = false;
        _active = false;
        CancelCfgTimerLocked();
        var cts = _streamCts;
        if (cts is not null)
        {
            _streamCts = null;
            cts.Cancel();
        }
        lock (_queue) _queue.Clear();
        if (restoreRoute) _router.Restore();
        _frameRate = 0;
        _bufferedMs = 0;
    }

    private void CancelCfgTimerLocked()
    {
        _cfgTimer?.Dispose();
        _cfgTimer = null;
    }

    private void ResetCountersLocked()
    {
        _dropped = 0;
        _underruns = 0;
        _frameRate = 0;
        _bufferedMs = 0;
    }

    private void SendStop(byte reason)
    {
        var s = _session;
        if (s is null) return;
        _ = s.SendAsync(new MicStopMessage(reason), CancellationToken.None);
    }

    public void Dispose()
    {
        lock (_gate)
        {
            StopStreamLocked(restoreRoute: true);
            _router.Restore();
        }
    }
}