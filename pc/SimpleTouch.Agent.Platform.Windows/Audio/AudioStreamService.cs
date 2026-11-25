using System.Diagnostics;
using System.Runtime.InteropServices;
using SimpleTouch.Core;
using SimpleTouch.Core.Protocol;

namespace SimpleTouch.Platform.Windows.Audio;

/// <summary>
/// 0.26.0 音频镜像服务（协议 v1.7 AUDIO_*，docs/protocol.md §4）：WASAPI loopback 采集默认渲染端点混音
/// → Media Foundation AAC-LC 编码 → RFCOMM 推流到手机播放（镜像模式：本机扬声器照常出声）。
///
/// 线程模型（同 WindowsTaskbarService 惯例）：HandleRequest/暂停恢复在会话接收线程调用，仅做状态翻转；
/// 采集→编码→发送在单一 async 流（Task.Run）上跑，`await session.SendAsync` 逐帧发送
/// （发送速度由 transport 的 _sendGate 串行化天然限速——FILE_DATA 同背压语义，协议 §4）。
///
/// COM 互操作全部手写（零外部 NuGet，项目约束）：接口 IID 与 vtable 方法序均从本机 SDK idl
/// 提取核对（Mfobjects.idl/Mftransform.idl/Audioclient.idl/mmdeviceapi.idl，经验 #54③）；
/// ASC（AudioSpecificConfig）从编码参数确定性推导（SDK 头无 MF_MT_AAC_AUDIO_SPECIFIC_DATA GUID）。
///
/// 生命周期：OnSessionStarted/OnSessionEnded（同 _taskbar 模式）+ 会话断开自动停流；
/// 文件互传带宽互斥：OnFileTransferBusy(true)→停流+发 STOP(SUSPENDED)，结束后自动重发 CFG 恢复。
/// </summary>
public sealed class AudioStreamService : IDisposable
{
    private static readonly Lazy<bool> AvailableLazy = new(ProbeAvailable);

    /// <summary>PC 端能否提供音频镜像（MF AAC 编码器就绪；Windows N 版缺 Media Foundation → false）。</summary>
    public static bool IsAvailable => AvailableLazy.Value;

    /// <summary>当前是否正在流送（UI 状态展示用）。</summary>
    public bool IsStreaming => _streamCts is not null;

    /// <summary>最近 1s 实际发送的 AAC 数据帧率（UI 状态展示用；未流送=0）。</summary>
    public int LastFrameRate { get; private set; }

    /// <summary>编码码率 kbps（96/128/192/256；UI 设置页可改，仅影响下一次启动的流）。</summary>
    public int BitrateKbps { get; private set; } = 128;

    private ProtocolSession? _session;
    private CancellationTokenSource? _streamCts;
    private readonly object _gate = new();
    private bool _fileBusy; // 大块传输进行中（文件互传 / 0.30.0 剪贴板图片）：REQ on 静默拒绝，等结束自动恢复
    /// <summary>大块传输结束后是否需要开流：① 传输开始时正在流送（被挂起）② 传输期间收到 REQ on。</summary>
    private bool _resumeAfterBusy;

    /// <summary>0.28.0 路由编排（镜像=默认端点采集；驱动=接管默认输出到虚拟声卡）。</summary>
    private readonly AudioOutputRouter _router;
    private AudioOutputMode _mode = AudioOutputMode.Mirror;
    private string? _preferredVirtualId;
    /// <summary>停流时是否还原路由（互传挂起为 false——避免 PC 扬声器突然出声）。</summary>
    private bool _restoreRouteOnExit;

    public AudioStreamService(string routeStatePath)
    {
        _router = new AudioOutputRouter(routeStatePath);
    }

    /// <summary>路由状态（UI 设置页展示接管状态/失败原因）。</summary>
    public AudioOutputRouter Router => _router;

    /// <summary>0.33.0：当前流送实际采集的端点 id（麦克风回环防护用；未流送 null）。</summary>
    public string? CurrentCaptureEndpointId => _currentCaptureEndpointId;

    private volatile string? _currentCaptureEndpointId;

    /// <summary>
    /// 0.33.0 麦克风回环防护（AgentHost 装配）：给定本流将采集的端点 id，返回 true 表示
    /// 麦克风正在写入同一虚拟声卡（继续会形成回环啸叫）→ 拒绝开流。
    /// </summary>
    public Func<string?, bool>? MicConflictChecker { get; set; }

    /// <summary>当前输出模式。</summary>
    public AudioOutputMode OutputMode => _mode;

    /// <summary>
    /// 设置输出模式与虚拟设备偏好（0.28.0，设置页入口）。会话流送中立即生效（停流→切模式→重启流），
    /// 开关本身仍由手机 AUDIO_REQ 控制：重启只在原本就在流送时发生。
    /// </summary>
    public void SetOutputMode(AudioOutputMode mode, string? preferredVirtualId)
    {
        lock (_gate)
        {
            var wasStreaming = _streamCts is not null;
            if (wasStreaming)
            {
                Log.Info($"音频输出模式切换（{(mode == AudioOutputMode.Driver ? "驱动" : "镜像")}）→ 中断当前流");
                StopStream(restoreRoute: true);
                // 同步还原（不能依赖旧流的异步 finally：新流必须在「原始默认端点」上重新做模式判定，
                // 否则驱动→驱动换设备时会误判「已是虚拟端点」而丢失原设备 id）
                _router.Restore();
            }
            _mode = mode;
            _preferredVirtualId = preferredVirtualId;
            if (wasStreaming && _session is not null && !_fileBusy)
            {
                StartStream(_session);
            }
        }
    }

    public void SetBitrate(int kbps)
    {
        BitrateKbps = Math.Clamp(kbps, 96, 256);
    }

    /// <summary>会话建立（AgentHost 握手成功后调用；同 _taskbar.OnSessionStarted 模式）。</summary>
    public void OnSessionStarted(ProtocolSession session) => _session = session;

    /// <summary>会话结束（AgentHost finally 调用）：停流不发帧（链路已断）+ 还原默认输出。</summary>
    public void OnSessionEnded()
    {
        lock (_gate)
        {
            StopStream(restoreRoute: true);
            _session = null;
            _fileBusy = false;
            _resumeAfterBusy = false;
            LastFrameRate = 0;
        }
    }

    /// <summary>AUDIO_REQ 处理（会话接收线程；on=手机请求开启/关闭）。</summary>
    public void HandleRequest(bool on)
    {
        lock (_gate)
        {
            if (on)
            {
                if (_fileBusy)
                {
                    // 大块传输（文件互传/剪贴板图片）期间暂不能开流：记下「手机想要音频」，
                    // 传输结束后自动开流（否则手机的 REQ 会被静默吞掉，用户需再点一次）
                    _resumeAfterBusy = true;
                    Log.Info("AUDIO_REQ on=1 但大块传输进行中，挂起至传输结束");
                    SendStop(AudioConsts.StopReasonSuspended);
                    return;
                }
                if (_streamCts is not null) return; // 已在流送（重复 REQ 幂等）
                var session = _session;
                if (session is null)
                {
                    Log.Warn("AUDIO_REQ on=1 但无活动会话，忽略");
                    return;
                }
                StartStream(session);
            }
            else
            {
                // 手机主动关：不需要 STOP 回执（手机状态机已在关闭路径）；驱动模式需还原默认输出
                _resumeAfterBusy = false; // 明确关闭 → 传输结束后也不自动开流
                StopStream(restoreRoute: true);
                Log.Info("AUDIO_REQ on=0 → 已停止音频流");
            }
        }
    }

    /// <summary>文件互传带宽互斥（AgentHost 挂 TransferUpdated）：busy=true 挂起，false 自动恢复。</summary>
    public void OnFileTransferBusy(bool busy) => SetBulkBusy(busy, "文件互传");

    /// <summary>
    /// 0.30.0：剪贴板图片传输带宽互斥（同文件互传机制——停流 + AUDIO_STOP(SUSPENDED)，结束后自动恢复）。
    /// </summary>
    public void OnClipboardBusy(bool busy) => SetBulkBusy(busy, "剪贴板图片");

    private void SetBulkBusy(bool busy, string what)
    {
        lock (_gate)
        {
            if (busy == _fileBusy) return;
            _fileBusy = busy;
            if (busy && _streamCts is not null)
            {
                // 挂起**不**还原默认输出：只是暂时停流，恢复后继续驱动路由
                StopStream(restoreRoute: false);
                _resumeAfterBusy = true; // 传输结束后恢复（手机没关闭音频）
                Log.Info($"{what}开始 → 音频流挂起（AUDIO_STOP SUSPENDED）");
                SendStop(AudioConsts.StopReasonSuspended);
            }
            else if (busy)
            {
                // 本就没在流送：什么都不做。_resumeAfterBusy 由 REQ on 路径按需置位——
                // 不能在此无条件置位，否则传输结束后会凭空给手机开流（0.30.0 实测踩坑）
            }
            else if (_resumeAfterBusy && _session is not null && _streamCts is null)
            {
                _resumeAfterBusy = false;
                Log.Info($"{what}结束 → 自动恢复音频流");
                StartStream(_session);
            }
            else
            {
                _resumeAfterBusy = false;
            }
        }
    }

    private void StartStream(ProtocolSession session)
    {
        var cts = new CancellationTokenSource();
        _streamCts = cts;
        _restoreRouteOnExit = false;
        _ = Task.Run(async () => await StreamLoopAsync(session, cts, cts.Token));
    }

    /// <param name="restoreRoute">true = 停流后还原系统默认输出（驱动模式接管过的情形）。</param>
    private void StopStream(bool restoreRoute)
    {
        if (_streamCts is null)
        {
            if (restoreRoute) _router.Restore();
            return;
        }
        _restoreRouteOnExit = restoreRoute;
        _streamCts.Cancel();
        _streamCts = null; // 流送循环 finally 以 token 自检退出，状态以 _streamCts 为唯一事实
        LastFrameRate = 0;
        // 0.33.0 修复：显式停流时循环 finally 因 _streamCts 已置 null 而 isCurrent=false，
        // 原实现只靠 finally 还原 → 驱动模式「停止音频」不还原默认输出（E2E 麦克风冲突场景抓出）。
        // 这里同步还原（幂等：循环 finally 若判定异常退出也会再试一次）。
        if (restoreRoute) _router.Restore();
    }

    private void SendStop(byte reason)
    {
        var session = _session;
        if (session is null) return;
        _ = session.SendAsync(new AudioStopMessage(reason), CancellationToken.None);
    }

    public void Dispose()
    {
        lock (_gate)
        {
            StopStream(restoreRoute: true);
            _router.Restore(); // 双保险（流未启动但已接管的情形）
        }
    }

    // ---------- 静态探测（握手 caps 决策）----------

    private static bool ProbeAvailable()
    {
        try
        {
            AudioInterop.CoInitializeExQuiet();
            AudioInterop.CheckHr(AudioInterop.MFStartup(AudioInterop.MfVersion, AudioInterop.MfStartupFull));
            try
            {
                AudioInterop.CheckHr(AudioInterop.MFTEnumEx(
                    AudioInterop.MftCategoryAudioEncoder, AudioInterop.MftEnumFlagAll,
                    IntPtr.Zero, IntPtr.Zero, out var arrayPtr, out var count));
                return count > 0;
            }
            finally
            {
                AudioInterop.MFShutdown();
            }
        }
        catch (Exception)
        {
            return false; // 无 MF（N 版）/无编码器 → 不置 AUDIO caps 位，手机端灰显降级
        }
    }

    // ---------- 流送主循环（单一 async 流）----------

    private async Task StreamLoopAsync(ProtocolSession session, CancellationTokenSource cts, CancellationToken token)
    {
        try
        {
            AudioInterop.CoInitializeExQuiet();
            AudioInterop.CheckHr(AudioInterop.MFStartup(AudioInterop.MfVersion, AudioInterop.MfStartupFull));
            try
            {
                await StreamCoreAsync(session, token);
            }
            finally
            {
                AudioInterop.MFShutdown();
            }
        }
        catch (OperationCanceledException)
        {
            // 停流（手机关闭/文件互传互斥/会话结束）：正常退出路径
        }
        catch (Exception ex)
        {
            Log.Error($"音频流异常: {ex.Message}");
            SendStop(AudioConsts.StopReasonFailed);
        }
        finally
        {
            bool restore;
            lock (_gate)
            {
                // 只有本流仍是当前流时才做收尾（已重启新流的情形由新流接管路由状态）
                var isCurrent = _streamCts == cts;
                if (isCurrent) _streamCts = null;
                // 显式还原（REQ off / 会话结束 / 模式切换）优先；
                // 否则异常/采集失败退出时若仍处于接管态也还原（互传挂起除外——那要保持路由）
                restore = isCurrent
                          && (_restoreRouteOnExit
                              || (_mode == AudioOutputMode.Driver && _router.IsApplied && !_fileBusy));
                if (isCurrent) _restoreRouteOnExit = false;
                LastFrameRate = 0;
                _currentCaptureEndpointId = null;
            }
            // 驱动模式接管过默认输出 → 流结束即还原（互传挂起路径已在 StopStream 置 false）
            if (restore) _router.Restore();
        }
    }

    private async Task StreamCoreAsync(ProtocolSession session, CancellationToken token)
    {
        // 0.33.0 回环防护（先于路由接管判定，避免切了默认输出才发现冲突）：
        // 麦克风写入的虚拟声卡若正是本流将采集的端点 → 手机听到自己的麦克风
        var conflictProbe = _mode == AudioOutputMode.Driver
            ? AudioEndpointManager.SelectVirtualEndpoint(
                AudioEndpointManager.ListRenderEndpoints(), _preferredVirtualId)?.Id
            : AudioEndpointManager.GetDefaultRenderId();
        if (conflictProbe is not null && MicConflictChecker?.Invoke(conflictProbe) == true)
        {
            throw new AudioRouteException("麦克风正在使用该虚拟声卡，继续采集会形成回环；请先停止手机麦克风");
        }

        // 0.28.0：先按模式应用路由（驱动模式可能切换系统默认输出），再决定采集哪个端点
        var endpointId = _router.Apply(_mode, _preferredVirtualId);
        _currentCaptureEndpointId = endpointId ?? AudioEndpointManager.GetDefaultRenderId();
        using var capture = new WasapiLoopbackCapture(endpointId);
        using var encoder = new AacEncoder(capture.SampleRate, capture.Channels, BitrateKbps);
        var asc = AacEncoder.BuildAsc(capture.SampleRate, capture.Channels);
        await session.SendAsync(
            new AudioCfgMessage(AudioConsts.CodecAacLc, capture.SampleRate, (byte)capture.Channels, (ushort)BitrateKbps, asc),
            token);
        if (_mode == AudioOutputMode.Driver)
        {
            var name = _router.AppliedVirtualEndpoint?.DisplayName ?? "(默认已是虚拟声卡)";
            Log.Info($"AUDIO 流启动（驱动模式 → {name}）: {capture.SampleRate}Hz {capture.Channels}ch {BitrateKbps}kbps asc={asc.Length}B");
        }
        else
        {
            Log.Info($"AUDIO 流启动: {capture.SampleRate}Hz {capture.Channels}ch {BitrateKbps}kbps asc={asc.Length}B " +
                     $"(帧 {AudioInterop.AacFrameSamples} 样本≈{1000.0 * AudioInterop.AacFrameSamples / capture.SampleRate:0.#}ms)");
        }
        capture.Start();
        encoder.NotifyBeginStreaming();

        var ch = capture.Channels;
        var need = AudioInterop.AacFrameSamples * ch; // 环形缓冲单帧需求（short 数）
        var ring = new PcmRing(Math.Max(need * 12, need * 2));
        var frame = new short[need];
        var frameTicks = Stopwatch.Frequency * AudioInterop.AacFrameSamples / capture.SampleRate;
        var nextDue = Stopwatch.GetTimestamp();
        var lastStatAt = Stopwatch.GetTimestamp();
        var sentFrames = 0L;
        long statFrames = 0;

        while (!token.IsCancellationRequested)
        {
            capture.DrainInto(ring);

            // 环形缓冲超限（链路卡顿后追赶溢出）：丢最旧，保 2 帧余量（静音缺口可接受）
            if (ring.Count > ring.Capacity - need * 2)
            {
                ring.DropOldest(ring.Count - need * 2);
                Log.Warn("音频采集缓冲溢出（链路拥塞），丢弃积压保实时");
            }

            // 组一帧：不足补零（端点静音/启动阶段保活，防手机缓冲耗尽）
            ring.Read(frame, need);

            foreach (var aacFrame in encoder.Encode(frame, need))
            {
                await session.SendAsync(new AudioDataMessage(aacFrame), token);
                sentFrames++;
                statFrames++;
            }

            // 每秒统计（LastFrameRate 供 UI；日志合并到 5s 吞吐行外的独立行）
            var now = Stopwatch.GetTimestamp();
            if (now - lastStatAt >= Stopwatch.Frequency)
            {
                LastFrameRate = (int)(statFrames * Stopwatch.Frequency / (now - lastStatAt));
                lastStatAt = now;
                statFrames = 0;
            }

            // 实时节拍：不足补齐到下个周期；落后过多（>50ms）重新对时防突发
            nextDue += frameTicks;
            var late = now - nextDue;
            if (late > frameTicks * 3)
            {
                Log.Warn("音频发送落后于实时 >1 帧（链路拥塞），重新对时");
                nextDue = now;
            }
            var delayTicks = nextDue - Stopwatch.GetTimestamp();
            if (delayTicks > 0)
            {
                var ms = (int)(delayTicks * 1000 / Stopwatch.Frequency);
                await Task.Delay(Math.Max(1, ms), token);
            }
        }

        Log.Info($"AUDIO 流停止: 共发送 {sentFrames} 帧");
        _ = sentFrames;
    }
}

/// <summary>协议常量别名（避免散落魔法数）。</summary>
internal static class AudioConsts
{
    public const byte CodecAacLc = ProtocolConsts.Audio.CodecAacLc;
    public const byte StopReasonFailed = ProtocolConsts.Audio.StopReason.Failed;
    public const byte StopReasonSuspended = ProtocolConsts.Audio.StopReason.Suspended;
}

/// <summary>short 环形缓冲（单写单读；采集线程与发送流共用一个流，无锁）。</summary>
internal sealed class PcmRing
{
    private readonly short[] _buf;
    private int _head; // 读位置
    private int _count;

    public PcmRing(int capacity) => _buf = new short[capacity];
    public int Capacity => _buf.Length;
    public int Count => _count;

    public void Push(short[] data, int n)
    {
        for (var i = 0; i < n; i++)
        {
            _buf[(_head + _count) % _buf.Length] = data[i];
            _count++;
        }
    }

    /// <summary>取 count 个样本到 dst；不足部分补零（保活静音帧）。</summary>
    public void Read(short[] dst, int count)
    {
        var n = Math.Min(count, _count);
        for (var i = 0; i < n; i++)
        {
            dst[i] = _buf[_head];
            _head = (_head + 1) % _buf.Length;
        }
        _count -= n;
        for (var i = n; i < count; i++) dst[i] = 0;
    }

    public void DropOldest(int n)
    {
        var d = Math.Min(n, _count);
        _head = (_head + d) % _buf.Length;
        _count -= d;
    }
}
