using SimpleTouch.Core;
using SimpleTouch.Core.Clipboard;
using SimpleTouch.Core.Config;
using SimpleTouch.Core.FileTransfer;
using SimpleTouch.Core.Folders;
using SimpleTouch.Core.Net;
using SimpleTouch.Core.Protocol;
using SimpleTouch.Platform.Windows;
using SimpleTouch.Platform.Windows.Audio;
using SimpleTouch.Platform.Windows.Folders;

namespace SimpleTouch.Host;

/// <summary>Agent 连接状态机（M4.5 UI 展示用）。Reconnecting 时 <see cref="Attempt"/> 为已失败次数。</summary>
public enum AgentState
{
    Idle,
    Connecting,
    Connected,
    Reconnecting,
    Stopped,
}

/// <summary>握手完成后的对端信息。</summary>
public sealed record PeerInfo(string Name, int Version, int Caps);

/// <summary>
/// Agent 内核服务（M4.5 自控制台宿主解耦）：断线退避重连循环 + 会话事件处理。
/// 事件可能在 socket/线程池线程触发，UI 层需自行切回 UI 线程（Dispatcher）。
/// 注入器/配置/剪贴板跨会话复用（原控制台行为）；<see cref="Stop"/> 后不可重启（新建实例）。
/// </summary>
public sealed class AgentHost : IAsyncDisposable
{
    /// <summary>基础握手 caps（--ping/--send 模式与事件循环共用，无手柄位；0.24.0 起含 TASKBAR 静态位；
    /// 0.30.0 起含 CLIPBOARD_IMAGE 静态位；0.31.0 起含 CLIPBOARD_PASTE 静态位；0.37.0 起含 LAN 静态位）。</summary>
    public const int BaseHandshakeCaps = ProtocolConsts.CapsBits.TextInject | ProtocolConsts.CapsBits.Clipboard
                                       | ProtocolConsts.CapsBits.Macros | ProtocolConsts.CapsBits.Consumer
                                       | ProtocolConsts.CapsBits.CustomKeys | ProtocolConsts.CapsBits.File
                                       | ProtocolConsts.CapsBits.Taskbar
                                       | ProtocolConsts.CapsBits.ClipboardImage
                                       | ProtocolConsts.CapsBits.ClipboardPaste
                                       | ProtocolConsts.CapsBits.Folder
                                       | ProtocolConsts.CapsBits.Lan;

    /// <summary>
    /// 本机握手 caps：基础位 + GAMEPAD/GAMEPAD_BTN/GAMEPAD_AXIS 位（0.21.0/0.22.0/0.23.0）
    /// ——仅当 ViGEmBus 驱动就绪时置位（动态能力，未装驱动的 PC 握手无此位、手机端手柄入口灰显降级）；
    /// + AUDIO 位（0.26.0）——仅当 MF AAC 编码器可用时置位（Windows N 版缺 Media Foundation → 无此位）。
    /// </summary>
    public int HandshakeCaps => BaseHandshakeCaps
                              | (_injector.GamepadAvailable
                                  ? ProtocolConsts.CapsBits.Gamepad | ProtocolConsts.CapsBits.GamepadBtn
                                  | ProtocolConsts.CapsBits.GamepadAxis
                                  : 0)
                              | (AudioStreamService.IsAvailable ? ProtocolConsts.CapsBits.Audio : 0)
                              | (MicStreamService.IsAvailable(Settings.MicRenderDeviceId, Settings.MicCaptureDeviceId)
                                  ? ProtocolConsts.CapsBits.Mic
                                  : 0);

    /// <summary>点按 down/up 目标按住时长（M1 验收报告建议 40–60ms）；设 55 补偿 Thread.Sleep ~15ms 定时器粒度。</summary>
    private const int TapGapMs = 55;

    /// <summary>HOTKEY_KEYS 单步 TapKey 保持时长（同 hotkeys.json holdMs 缺省值）。</summary>
    private const int HotkeyKeysHoldMs = 30;

    /// <summary>HOTKEY_KEYS 键序步间间隔（BT 合并小帧兜底：到达间隔语义在 PC 注入侧保证）。</summary>
    private const int HotkeyKeysStepGapMs = 50;

    private readonly WindowsInputInjector _injector = new();
    private readonly WindowsClipboard _clipboard = new();

    /// <summary>0.30.0 剪贴板推送服务（串行队列：文本+图片同源发出，避免分帧交错）。</summary>
    private readonly ClipboardSyncService _clipboardSync;

    /// <summary>0.24.0 任务栏镜像服务（跨会话复用；快照/目标表随会话清空重发）。</summary>
    private readonly WindowsTaskbarService _taskbar = new();

    /// <summary>0.26.0 音频镜像服务（跨会话复用；流送循环随会话启停，文件互传带宽互斥）。
    /// 0.28.0：驱动模式路由编排并入同一服务（接管/还原系统默认输出）。</summary>
    private readonly AudioStreamService _audio;

    /// <summary>0.28.0 驱动模式路由状态文件（崩溃自恢复依据）。</summary>
    private readonly string _routeStatePath;

    /// <summary>0.33.0 手机麦克风输入服务（跨会话复用；解码渲染循环随会话启停）。</summary>
    private readonly MicStreamService _mic;

    /// <summary>0.33.0 麦克风默认录音接管状态文件（崩溃自恢复依据）。</summary>
    private readonly string _micRouteStatePath;

    private readonly CancellationTokenSource _stopCts = new();
    private readonly string _settingsPath;

    /// <summary>volatile：热键映射可经 <see cref="ReloadHotkeys"/> 热替换。</summary>
    private volatile Dictionary<ushort, HotkeyPresetDef> _hotkeys;
    private ProtocolSession? _currentSession;

    // ---------- 0.37.0 P5：双源会话仲裁 ----------
    private readonly object _sessionLock = new();
    private readonly SessionArbiter _arbiter = new();
    private readonly SemaphoreSlim _lanSessionGate = new(1, 1);
    private CancellationTokenSource? _btSessionCts;
    private TaskCompletionSource _btAttemptEnded = CompletedTcs();
    private CancellationTokenSource? _lanSessionCts;
    private object? _lanSessionGeneration;
    private bool _btPaused;
    private SessionLinkKind? _currentKind;
    private CancellationToken _runToken = CancellationToken.None;

    /// <summary>volatile：当前会话的文件互传状态机（随会话重建，防跨会话污染）。</summary>
    private volatile FileTransferManager? _currentFileTransfer;

    /// <summary>volatile：当前会话的共享文件夹服务（0.36.0；随会话重建，worker 随会话结束释放）。</summary>
    private volatile WindowsFolderService? _currentFolders;

    // ---------- 0.37.0 局域网 TCP 服务（P3：配对/设备簿；P5 接会话仲裁） ----------
    private readonly LanDeviceBook _lanDevices;
    private readonly LanAuthLimiter _lanLimiter = new();
    private readonly object _lanGate = new();
    private LanServer? _lanServer;
    private string? _lanError;
    private LanDiscoveryResponder? _lanDiscovery;
    private string? _lanDiscoveryError;
    private readonly object _lanDiscoveryLogGate = new();
    private readonly Dictionary<string, string> _lanDiscoveryLogged = new(StringComparer.Ordinal);

    public string DeviceName { get; }
    public AgentSettings Settings { get; }
    public string SettingsPath => _settingsPath;
    public string HotkeysPath { get; }
    public AgentState State { get; private set; } = AgentState.Idle;
    public int Attempt { get; private set; }
    public PeerInfo? Peer { get; private set; }
    public int HotkeyCount => _hotkeys.Count;

    /// <summary>状态变化（含人类可读状态行；console 宿主可忽略）。</summary>
    public event Action<AgentState, string>? StateChanged;
    /// <summary>握手完成/会话结束。</summary>
    public event Action<PeerInfo?>? PeerChanged;
    /// <summary>文件互传进度/终态（接收方向在接收线程触发，UI 需自行切线程）。</summary>
    public event Action<FileTransferProgress>? TransferUpdated;

    /// <summary>剪贴板推送记录新增/状态变化（0.30.0，UI 剪贴板页绑定；线程由触发方决定）。</summary>
    public event Action<ClipboardPushRecord>? ClipboardRecordChanged;

    /// <summary>0.30.0 剪贴板推送服务（UI 剪贴板页读 Records/开关）。</summary>
    public ClipboardSyncService ClipboardSync => _clipboardSync;

    /// <summary>0.37.0：局域网服务状态/配对簿/配对码变化（UI 刷新；线程由触发方决定）。</summary>
    public event Action? LanChanged;

    public bool LanServerEnabled => Settings.LanServerEnabled;
    public int LanPort => Settings.LanPort;
    public string LanPairCode => Settings.LanPairCode;
    public bool LanListening => _lanServer?.IsListening == true;
    public string? LanError => _lanError;
    public string LanStatusText => LanListening ? $"监听中 :{LanPort}" : _lanError ?? "未启动";
    public bool LanConnected { get { lock (_sessionLock) return _arbiter.LanActive; } }
    public string? LanConnectedDeviceId { get { lock (_sessionLock) return _arbiter.LanDeviceId; } }
    public bool LanDiscoveryEnabled => Settings.LanDiscoveryEnabled;
    public bool LanDiscoveryListening => _lanDiscovery?.IsListening == true;
    public string? LanDiscoveryError => _lanDiscoveryError;
    public string LanDiscoveryStatusText => LanDiscoveryListening
        ? $"监听中 :{ProtocolConsts.Lan.DiscoveryPort}"
        : !Settings.LanDiscoveryEnabled
            ? "已关闭"
            : _lanDiscoveryError ?? "未启动";
    public IReadOnlyList<LanPairedDevice> LanPairedDevices => _lanDevices.Snapshot();
    public IReadOnlyList<string> LanIpAddresses => SimpleTouch.Core.Net.LanAddresses.GetLanIpv4();

    /// <summary>剪贴板监听方式："event"/"poll"/"off"（UI 展示）。</summary>
    public string ClipboardMonitorMode => _clipboard.MonitorMode;

    public AgentHost(string deviceName, string? configDir = null)
    {
        DeviceName = deviceName;
        var dir = configDir ?? Path.Combine(AppContext.BaseDirectory, "config");
        _settingsPath = Path.Combine(dir, "settings.json");
        HotkeysPath = Path.Combine(dir, "hotkeys.json");
        _routeStatePath = Path.Combine(dir, "audio-route-state.json");
        _micRouteStatePath = Path.Combine(dir, "mic-route-state.json");
        Settings = AgentSettings.LoadOrCreate(_settingsPath);
        _hotkeys = HotkeyMap.LoadOrCreate(HotkeysPath);
        _lanDevices = new LanDeviceBook(Settings.LanPairedDevices);
        _lanServer = CreateLanServer();
        Log.Info($"局域网服务: 端口 {Settings.LanPort}，" +
                 $"配对码 {(LanPairingCode.IsValid(Settings.LanPairCode) ? "已设置" : "未设置")}，" +
                 $"已配对 {_lanDevices.Count}");
        _audio = new AudioStreamService(_routeStatePath);
        _mic = new MicStreamService(_micRouteStatePath);
        _mic.PreferredRenderId = Settings.MicRenderDeviceId;
        _mic.PreferredCaptureId = Settings.MicCaptureDeviceId;
        _mic.AutoTakeover = Settings.MicAutoTakeover;
        // 双向回环防护装配（§6.4）
        _mic.AudioStreamingProvider = () => _audio.IsStreaming;
        _mic.AudioCaptureEndpointProvider = () => _audio.CurrentCaptureEndpointId;
        _audio.MicConflictChecker = endpointId =>
            _mic.IsStreaming &&
            string.Equals(_mic.RenderEndpointId, endpointId, StringComparison.OrdinalIgnoreCase);
        // 0.33.0：上次进程被杀遗留的默认录音接管 → 启动即还原（防默认麦克风停在虚拟端点）
        _mic.RecoverStaleRoute();
        Log.Info($"配置: hotkeys.json {_hotkeys.Count} 项预设, moveScale={Settings.MoveScale:0.##}");
        Log.Info(_injector.GamepadAvailable
            ? "手柄注入: ViGEmBus 就绪（握手将含 GAMEPAD 位）"
            : "手柄注入: 不可用（未安装 ViGEmBus 驱动，手柄按键降级灰显）");
        _audio.SetBitrate(Settings.AudioBitrateKbps);
        Log.Info(AudioStreamService.IsAvailable
            ? $"音频镜像: MF AAC 编码器就绪（握手将含 AUDIO 位，码率 {_audio.BitrateKbps}kbps）"
            : "音频镜像: 不可用（Windows 缺 Media Foundation，N 版需装 Media Feature Pack；手机端灰显降级）");

        // 0.33.0 麦克风输入：解码器 + 虚拟声卡端点对
        if (!MicStreamService.DecoderAvailable)
        {
            Log.Info("麦克风输入: 不可用（Windows 缺 Media Foundation AAC 解码器；手机端灰显降级）");
        }
        else
        {
            var (micPair, micReason) = MicStreamService.ResolveEndpoints(
                Settings.MicRenderDeviceId, Settings.MicCaptureDeviceId);
            Log.Info(micPair is not null
                ? $"麦克风输入: 就绪（渲染 {micPair.Render.DisplayName} / 应用录音侧 {micPair.Capture.DisplayName}；" +
                  $"默认录音接管 {(Settings.MicAutoTakeover ? "已启用" : "未启用（手动选择虚拟录音端点）")}）"
                : $"麦克风输入: 不可用（{micReason}；手机端灰显降级）");
        }

        // 0.28.0 驱动模式：上次进程被杀导致默认输出仍停在虚拟声卡 → 启动即还原（防 PC 无声）
        _audio.Router.RecoverStaleRoute();
        _audio.SetOutputMode(ParseOutputMode(Settings.AudioOutputMode), Settings.AudioDriverDeviceId);
        if (ParseOutputMode(Settings.AudioOutputMode) == AudioOutputMode.Driver)
        {
            var (driverOk, driverReason) = _audio.Router.ProbeAvailability(Settings.AudioDriverDeviceId);
            Log.Info(driverOk
                ? $"音频驱动模式: 就绪（虚拟声卡 {driverReason}；开启音频时接管系统默认输出，停止/断开自动还原）"
                : $"音频驱动模式: 不可用（{driverReason}）——将回退镜像模式（默认端点采集）");
        }

        // 0.8.0 文件互传：清理上次进程退出残留的半成品（优雅断线已清理，此处兜底进程被杀场景）
        try
        {
            var saveDir = ResolveFileSaveDir();
            if (Directory.Exists(saveDir))
            {
                foreach (var leftover in Directory.GetFiles(saveDir, "*.stpart"))
                {
                    File.Delete(leftover);
                    Log.Info($"清理上次残留半成品: {leftover}");
                }
            }
        }
        catch (Exception ex)
        {
            Log.Warn($"半成品清理失败: {ex.Message}");
        }

        // 0.30.0 剪贴板：事件驱动监听（WM_CLIPBOARDUPDATE，失败降级 250ms 轮询）+ 文本/图片统一串行推送。
        // 服务在构造期创建（跨会话复用）；断线期间入队项被丢弃，重连后由 OnSessionStarted 补推当前内容。
        _clipboardSync = new ClipboardSyncService(
            readClipboard: _clipboard.ReadContent,
            send: (message, ct) =>
            {
                var session = _currentSession ?? throw new InvalidOperationException("会话已断开");
                return session.SendAsync(message, ct);
            },
            busyNotify: busy => _audio.OnClipboardBusy(busy))
        {
            TextEnabled = Settings.ClipboardTextEnabled,
            ImageEnabled = Settings.ClipboardImageEnabled,
            PushOnConnect = Settings.ClipboardPushOnConnect,
            ImageMaxKb = Settings.ClipboardImageMaxKb,
        };
        _clipboardSync.RecordChanged += record => ClipboardRecordChanged?.Invoke(record);
        _clipboard.StartMonitoring();
        _clipboard.ContentChanged += snapshot => _clipboardSync.OnClipboardChanged(snapshot);
        Log.Info($"剪贴板同步: 文本{(Settings.ClipboardTextEnabled ? "开" : "关")} / "
               + $"图片{(Settings.ClipboardImageEnabled ? $"开（≤{Settings.ClipboardImageMaxKb}KB）" : "关")} / "
               + $"连接补推{(Settings.ClipboardPushOnConnect ? "开" : "关")}");

        // 0.24.0 任务栏镜像：轮询线程启动 + 快照 diff 变化推送（会话快照 guard 同剪贴板防回推）
        _taskbar.Start();
        _taskbar.SnapshotChanged += snapshot =>
        {
            var session = _currentSession;
            if (session is null) return;
            Log.Info($"TASKBAR_SYNC count={snapshot.Count}");
            _ = session.SendAsync(new TaskbarSyncMessage(snapshot), CancellationToken.None);
        };
    }

    // ---------- 0.37.0 局域网服务（P3：配对/设备簿/LAN_INFO；P5 接会话仲裁） ----------

    private LanServer CreateLanServer()
    {
        var options = new LanAuthServerOptions(
            Convert.FromHexString(Settings.LanPcId),
            Environment.MachineName,
            () => Settings.LanPairCode,
            _lanDevices,
            () => { lock (_sessionLock) return _arbiter.LanActive ? _arbiter.LanDeviceId : null; },
            _lanLimiter);
        var server = new LanServer(Settings.LanPort, options);
        server.LinkAuthenticated += OnLanLinkAuthenticated;
        server.StatusChanged += status =>
        {
            _lanError = status.Listening ? null : status.Error;
            LanChanged?.Invoke();
            SendLanInfoIfSession();
        };
        return server;
    }

    private LanDiscoveryResponder CreateLanDiscovery()
    {
        var responder = new LanDiscoveryResponder(
            Convert.FromHexString(Settings.LanPcId),
            Environment.MachineName,
            () => new LanDiscoveryResponderState(
                _lanServer?.IsListening == true,
                LanPairingCode.IsValid(Settings.LanPairCode),
                (ushort)(_lanServer?.Port ?? Settings.LanPort)),
            deviceId => _lanDevices.TryGet(deviceId) is not null);
        responder.Answered += OnLanDiscoveryAnswered;
        return responder;
    }

    /// <summary>发现查询日志节流：同来源同配对状态只记一次，避免 60s 周期扫描刷屏。</summary>
    private void OnLanDiscoveryAnswered(LanDiscoveryAnswer answer)
    {
        var source = answer.Source.ToString();
        var state = answer.ClientKnown ? "已配对" : "未配对";
        lock (_lanDiscoveryLogGate)
        {
            if (_lanDiscoveryLogged.TryGetValue(source, out var previous) && previous == state) return;
            _lanDiscoveryLogged[source] = state;
        }
        Log.Info($"发现查询 ← {source}（{answer.DeviceName}，{state}）→ 已应答");
    }

    private void StartLanDiscoveryResponder()
    {
        if (!Settings.LanDiscoveryEnabled || Settings.ConnectionMode == "bt") return;
        if (_lanServer?.IsListening != true) return;
        try
        {
            _lanDiscovery ??= CreateLanDiscovery();
            if (!_lanDiscovery.IsListening) _lanDiscovery.Start();
            _lanDiscoveryError = null;
            Log.Info($"局域网发现服务: 监听 0.0.0.0:{_lanDiscovery.Port}");
        }
        catch (Exception ex)
        {
            _lanDiscoveryError = ex.Message;
            Log.Error($"局域网发现服务启动失败: {ex.Message}");
        }
    }

    private void StopLanDiscoveryResponder()
    {
        try { _lanDiscovery?.Stop(); }
        catch (Exception ex) { Log.Warn($"局域网发现服务停止失败: {ex.Message}"); }
        _lanDiscovery = null;
        _lanDiscoveryError = null;
    }

    private void StartLanServer()
    {
        if (!Settings.LanServerEnabled || Settings.ConnectionMode == "bt") return;
        try
        {
            _lanServer ??= CreateLanServer();
            if (!_lanServer.IsListening) _lanServer.Start();
            _lanError = null;
            StartLanDiscoveryResponder();
        }
        catch (Exception ex)
        {
            _lanError = ex.Message;
            Log.Error($"局域网服务启动失败: {ex.Message}");
        }
        LanChanged?.Invoke();
        SendLanInfoIfSession();
    }

    private void StopLanServer()
    {
        StopLanDiscoveryResponder();
        try { _lanServer?.Stop(); }
        catch (Exception ex) { Log.Warn($"局域网服务停止失败: {ex.Message}"); }
        _lanError = null;
        LanChanged?.Invoke();
        SendLanInfoIfSession();
    }

    /// <summary>
    /// 局域网链路认证成功：写设备簿后交给 P5 双源仲裁（局域网抢占蓝牙）。
    /// </summary>
    private void OnLanLinkAuthenticated(LanSessionLink link)
    {
        SaveLanDevices();
        Log.Info($"局域网链路认证: device={link.DeviceName} id={link.DeviceId[..8]}… " +
                 $"mode={(link.Pairing ? "pairing" : "token")}");
        if (link.Pairing)
        {
            // 首次配对=仅认证（手机 LanClient.authenticate 随后关闭）；业务会话由后续 token 连接建立
            Log.Info("局域网配对完成（仅认证，不进入业务会话）");
            _ = link.Transport.DisposeAsync();
            return;
        }
        var token = _runToken;
        if (_stopCts.IsCancellationRequested || token.IsCancellationRequested)
        {
            _ = link.Transport.DisposeAsync();
            return;
        }
        _ = HandleLanLinkAsync(link, token);
    }

    private void SaveLanDevices()
    {
        lock (_lanGate)
        {
            Settings.LanPairedDevices = _lanDevices.Snapshot().ToList();
            Settings.Save(_settingsPath);
        }
        LanChanged?.Invoke();
    }

    /// <summary>蓝牙会话内下发 LAN_INFO（地址/端口/pcId/配对状态；对端无 caps.LAN 时跳过）。</summary>
    private void SendLanInfo(ProtocolSession session)
    {
        if ((session.PeerCaps & ProtocolConsts.CapsBits.Lan) == 0) return;
        var listening = _lanServer?.IsListening == true;
        var addresses = listening
            ? SimpleTouch.Core.Net.LanAddresses.GetLanIpv4()
            : Array.Empty<string>();
        if (addresses.Count == 0) listening = false;
        var pairing = LanPairingCode.IsValid(Settings.LanPairCode);
        var flags = (byte)(listening
            ? ProtocolConsts.Lan.FlagListening | (pairing ? ProtocolConsts.Lan.FlagPairingEnabled : 0)
            : 0);
        var port = (ushort)(listening ? _lanServer!.Port : 0);
        var message = new LanInfoMessage(
            flags, port, Settings.LanPcId, Environment.MachineName,
            listening ? addresses : Array.Empty<string>());
        _ = session.SendAsync(message, CancellationToken.None);
    }

    private void SendLanInfoIfSession()
    {
        var session = _currentSession;
        if (session is null) return;
        try { SendLanInfo(session); }
        catch (Exception ex) { Log.Warn($"LAN_INFO 发送失败: {ex.Message}"); }
    }

    public void SetLanServerEnabled(bool enabled)
    {
        if (Settings.LanServerEnabled == enabled) return;
        Settings.LanServerEnabled = enabled;
        lock (_lanGate) Settings.Save(_settingsPath);
        if (enabled) StartLanServer(); else StopLanServer();
        LanChanged?.Invoke();
        Log.Info($"局域网服务: {(enabled ? "已启用" : "已关闭")}");
    }

    public bool SetLanPort(int port)
    {
        port = Math.Clamp(port, 1, 65535);
        if (port == Settings.LanPort) return true;
        Settings.LanPort = port;
        lock (_lanGate) Settings.Save(_settingsPath);

        var wasListening = _lanServer?.IsListening == true;
        var old = _lanServer;
        StopLanDiscoveryResponder();
        _lanServer = null;
        if (old is not null)
        {
            try { old.Stop(); } catch { /* 已停止 */ }
            _ = old.DisposeAsync();
        }
        _lanServer = CreateLanServer();
        if (wasListening) StartLanServer();
        LanChanged?.Invoke();
        Log.Info($"局域网端口调整为 {port}");
        return true;
    }

    public bool SetLanPairCode(string code)
    {
        if (!LanPairingCode.IsValid(code)) return false;
        if (code == Settings.LanPairCode) return true;
        Settings.LanPairCode = code;
        lock (_lanGate) Settings.Save(_settingsPath);
        LanChanged?.Invoke();
        SendLanInfoIfSession();
        Log.Info("局域网配对码已更新");
        return true;
    }

    public string RegenerateLanPairCode()
    {
        var code = LanPairingCode.Generate();
        SetLanPairCode(code);
        return code;
    }

    public bool ForgetLanDevice(string deviceId)
    {
        var removed = _lanDevices.Remove(deviceId);
        if (removed)
        {
            SaveLanDevices();
            Log.Info($"局域网配对已移除: {deviceId}");
        }
        return removed;
    }

    public void ResetLanPairedDevices()
    {
        _lanDevices.Clear();
        SaveLanDevices();
        Log.Info("局域网配对已全部重置");
    }

    /// <summary>连接方式（auto/bt/lan）：只落盘，下次 RunAsync 启动时生效。</summary>
    public bool SetConnectionMode(string mode)
    {
        if (mode is not ("auto" or "bt" or "lan")) return false;
        if (Settings.ConnectionMode == mode) return true;
        Settings.ConnectionMode = mode;
        lock (_lanGate) Settings.Save(_settingsPath);
        LanChanged?.Invoke();
        Log.Info($"连接方式已设为 {mode}（下次启动生效）");
        return true;
    }

    public void SetLanDiscoveryEnabled(bool enabled)
    {
        if (Settings.LanDiscoveryEnabled == enabled) return;
        Settings.LanDiscoveryEnabled = enabled;
        lock (_lanGate) Settings.Save(_settingsPath);
        if (enabled)
        {
            if (_lanServer?.IsListening == true) StartLanDiscoveryResponder();
        }
        else
        {
            StopLanDiscoveryResponder();
        }
        LanChanged?.Invoke();
        Log.Info($"局域网主动发现: {(enabled ? "已启用" : "已关闭")}");
    }

    /// <summary>持久重连循环：蓝牙连接/退避 + 局域网已认证链路（P5 双源仲裁）。</summary>
    public async Task RunAsync(CancellationToken ct)
    {
        using var linked = CancellationTokenSource.CreateLinkedTokenSource(ct, _stopCts.Token);
        var token = linked.Token;
        _runToken = token;
        var attempt = 0;
        StartLanServer();
        try
        {
            if (Settings.ConnectionMode == "lan")
            {
                // 仅局域网模式：不启动蓝牙循环；State 保持 Busy 让 UI「断开」可用
                SetState(AgentState.Connecting,
                    $"局域网监听中 :{Settings.LanPort}，等待手机连接…");
                await Task.Delay(Timeout.InfiniteTimeSpan, token);
            }
            while (!token.IsCancellationRequested)
            {
                if (IsLanActive() || IsBtPaused())
                {
                    await Task.Delay(250, token);
                    continue;
                }

                var attemptEnded = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
                _btAttemptEnded = attemptEnded;
                var btCts = CancellationTokenSource.CreateLinkedTokenSource(token);
                _btSessionCts = btCts;
                var began = false;
                try
                {
                    SetState(attempt == 0 ? AgentState.Connecting : AgentState.Reconnecting,
                        attempt == 0 ? $"正在连接 {DeviceName}…" : $"第 {attempt + 1} 次尝试连接 {DeviceName}…");

                    await using var transport = await WinRfcommTransport.ConnectAsync(
                        DeviceName, ProtocolConsts.RfcommServiceUuid, btCts.Token);
                    await using var session = new ProtocolSession(transport);
                    await transport.StartReceivingAsync();
                    session.Disconnected += ex => Log.Warn($"连接断开: {ex?.Message ?? "对端正常关闭"}");

                    if (!await session.HandshakeAsync("SimpleTouch.PC", HandshakeCaps, sendReady: true, btCts.Token))
                        throw new InvalidOperationException("握手失败（版本不兼容或 5s 内未收到对端 HELLO）");

                    bool becameActive;
                    lock (_sessionLock)
                    {
                        becameActive = !_btPaused && _arbiter.TryBeginBluetooth();
                        if (becameActive)
                        {
                            began = true;
                            _currentKind = SessionLinkKind.Bluetooth;
                        }
                    }
                    if (!becameActive)
                    {
                        Log.Info("蓝牙会话建立前检测到局域网优先，放弃本次蓝牙会话");
                        continue;
                    }

                    Log.Info($"握手完成: peer={session.PeerName} ver={session.PeerVersion} caps=0x{session.PeerCaps:X}" +
                             (attempt > 0 ? "（断线重连成功）" : ""));
                    attempt = 0;
                    Attempt = 0;
                    await RunActiveSessionAsync(session, SessionLinkKind.Bluetooth, btCts.Token);
                }
                catch (OperationCanceledException) when (token.IsCancellationRequested)
                {
                    throw;
                }
                catch (OperationCanceledException)
                {
                    Log.Info("蓝牙尝试/会话被局域网切换取消");
                }
                catch (Exception ex)
                {
                    // SocketException 等异常 Message 可能为空串，补类型名保证日志可读
                    var reason = string.IsNullOrWhiteSpace(ex.Message) ? ex.GetType().Name : ex.Message;
                    if (IsLanActive() || IsBtPaused())
                    {
                        Log.Info($"蓝牙连接失败（局域网优先中）: {reason}");
                    }
                    else
                    {
                        attempt++;
                        Attempt = attempt;
                        Log.Error($"连接失败: {reason}");
                        var delayMs = BackoffDelayMs(attempt);
                        SetState(AgentState.Reconnecting, $"连接失败（{reason}）；{delayMs / 1000.0:0.#}s 后第 {attempt + 1} 次重试");
                        Log.Info($"{delayMs / 1000.0:0.#}s 后自动重试（Ctrl+C 退出）");
                        await Task.Delay(delayMs, token);
                    }
                }
                finally
                {
                    if (began)
                    {
                        lock (_sessionLock)
                        {
                            _arbiter.End(SessionLinkKind.Bluetooth);
                            if (_currentKind == SessionLinkKind.Bluetooth) _currentKind = null;
                        }
                    }
                    _btSessionCts = null;
                    attemptEnded.TrySetResult();
                    btCts.Dispose();
                }
            }
        }
        catch (OperationCanceledException)
        {
            // Stop()/外部取消：正常退出路径
        }
        finally
        {
            _runToken = CancellationToken.None;
        }
        SetState(AgentState.Stopped, "已停止");
    }

    private bool IsLanActive()
    {
        lock (_sessionLock) return _arbiter.LanActive;
    }

    private bool IsBtPaused()
    {
        lock (_sessionLock) return _btPaused;
    }

    /// <summary>
    /// 局域网已认证链路接入（P5）：预占仲裁 → 向蓝牙会话发 BYE(5) 并取消 →
    /// 等待蓝牙清理（≤2 s）→ 串行运行局域网会话；新链路可替换旧局域网会话。
    /// </summary>
    private async Task HandleLanLinkAsync(LanSessionLink link, CancellationToken token)
    {
        var generation = new object();
        CancellationTokenSource? oldLanCts;
        CancellationTokenSource? btCts;
        ProtocolSession? btSession;
        TaskCompletionSource? btEnded;
        lock (_sessionLock)
        {
            _arbiter.BeginLan(link.DeviceId);
            _btPaused = true;
            _lanSessionGeneration = generation;
            oldLanCts = _lanSessionCts;
            _lanSessionCts = null;
            btCts = _btSessionCts;
            btSession = _currentKind == SessionLinkKind.Bluetooth ? _currentSession : null;
            btEnded = _currentKind == SessionLinkKind.Bluetooth ? _btAttemptEnded : null;
        }

        oldLanCts?.Cancel();
        if (btCts is not null)
        {
            if (btSession is not null)
            {
                try
                {
                    await btSession.SendAsync(
                        new ByeMessage(ProtocolConsts.ByeReason.TransportSwitch),
                        CancellationToken.None);
                    Log.Info("已向蓝牙会话发送 BYE(5)（局域网切换）");
                }
                catch { /* 链路可能已断开 */ }
            }
            btCts.Cancel();
        }
        if (btEnded is not null && !btEnded.Task.IsCompleted)
        {
            try
            {
                await btEnded.Task.WaitAsync(TimeSpan.FromSeconds(2), token);
            }
            catch (TimeoutException)
            {
                Log.Warn("等待蓝牙会话结束超时（2s），继续局域网会话");
            }
        }

        var cts = CancellationTokenSource.CreateLinkedTokenSource(token);
        var gateEntered = false;
        var linkOwned = true;
        try
        {
            await _lanSessionGate.WaitAsync(token);
            gateEntered = true;
            lock (_sessionLock)
            {
                if (_lanSessionGeneration == generation) _lanSessionCts = cts;
            }
            if (cts.IsCancellationRequested)
            {
                Log.Info("局域网链路已被更新的连接替换");
                return;
            }
            linkOwned = false; // RunLanSessionAsync 的 await using 负责释放
            await RunLanSessionAsync(link, generation, cts, token);
        }
        catch (OperationCanceledException)
        {
            Log.Info("局域网接入等待被取消");
        }
        catch (Exception ex)
        {
            Log.Error($"局域网会话异常: {ex}");
        }
        finally
        {
            if (linkOwned)
            {
                try { await link.Transport.DisposeAsync(); } catch { /* 已关闭 */ }
            }
            if (gateEntered) _lanSessionGate.Release();
            bool currentGeneration;
            lock (_sessionLock)
            {
                currentGeneration = _lanSessionGeneration == generation;
                if (currentGeneration)
                {
                    if (ReferenceEquals(_lanSessionCts, cts)) _lanSessionCts = null;
                    _arbiter.End(SessionLinkKind.Lan);
                    if (_currentKind == SessionLinkKind.Lan) _currentKind = null;
                    _btPaused = false;
                }
            }
            cts.Dispose();
            if (currentGeneration && !token.IsCancellationRequested)
            {
                Log.Info("回退蓝牙（局域网会话结束，恢复 PC→手机 RFCOMM 重连）");
                if (State == AgentState.Connected)
                    SetState(AgentState.Reconnecting, "局域网断开，等待局域网重连/蓝牙兜底…");
            }
        }
    }

    /// <summary>运行一条已认证局域网链路的协议会话（握手→心跳→业务循环）。</summary>
    private async Task RunLanSessionAsync(
        LanSessionLink link,
        object generation,
        CancellationTokenSource sessionCts,
        CancellationToken token)
    {
        await using var transport = link.Transport;
        await using var session = new ProtocolSession(transport);
        await transport.StartReceivingAsync();
        session.Disconnected += ex => Log.Warn($"局域网连接断开: {ex?.Message ?? "对端正常关闭"}");

        try
        {
            if (!await session.HandshakeAsync("SimpleTouch.PC", HandshakeCaps, sendReady: true, sessionCts.Token))
            {
                Log.Warn("局域网握手失败（版本不兼容或 5s 超时）");
                return;
            }
            lock (_sessionLock)
            {
                if (_lanSessionGeneration != generation)
                {
                    Log.Info("局域网链路已被更新的连接替换（握手后）");
                    return;
                }
                _currentKind = SessionLinkKind.Lan;
            }
            Log.Info($"局域网握手完成: peer={session.PeerName} ver={session.PeerVersion} caps=0x{session.PeerCaps:X}");

            using var heartbeatCts = CancellationTokenSource.CreateLinkedTokenSource(sessionCts.Token);
            var heartbeat = RunLanHeartbeatAsync(session, heartbeatCts.Token, sessionCts);
            try
            {
                await RunActiveSessionAsync(session, SessionLinkKind.Lan, sessionCts.Token);
            }
            finally
            {
                heartbeatCts.Cancel();
                try { await heartbeat; } catch { /* 正常取消 */ }
            }
            Log.Info("局域网会话结束");
        }
        catch (OperationCanceledException)
        {
            Log.Info("局域网会话已取消");
        }
    }

    /// <summary>
    /// 局域网心跳（协议 §6.4）：每 5 s PING，任意入站刷新；&gt;15 s 无入站关闭会话。
    /// PONG 时间戳用于 RTT 汇总（每 6 次 ≈30 s 记一行）。
    /// </summary>
    private async Task RunLanHeartbeatAsync(
        ProtocolSession session,
        CancellationToken ct,
        CancellationTokenSource sessionCts)
    {
        long lastRx = Environment.TickCount64;
        var rtts = new List<long>();
        session.MessageReceived += message =>
        {
            Interlocked.Exchange(ref lastRx, Environment.TickCount64);
            if (message is PongMessage pong)
            {
                var rtt = Environment.TickCount64 - pong.Timestamp;
                if (rtt is >= 0 and <= 60_000)
                {
                    lock (rtts) rtts.Add(rtt);
                }
            }
        };

        try
        {
            while (!ct.IsCancellationRequested)
            {
                await Task.Delay(5000, ct);
                var now = Environment.TickCount64;
                if (now - Interlocked.Read(ref lastRx) > 15_000)
                {
                    Log.Warn("局域网心跳超时（>15s 无入站），关闭会话");
                    sessionCts.Cancel();
                    break;
                }
                try
                {
                    await session.SendAsync(new PingMessage(now), ct);
                }
                catch (OperationCanceledException)
                {
                    throw;
                }
                catch (Exception ex)
                {
                    Log.Warn($"局域网心跳发送失败: {ex.Message}");
                }

                long[] samples;
                lock (rtts)
                {
                    if (rtts.Count < 6) continue;
                    samples = rtts.ToArray();
                    rtts.Clear();
                }
                Log.Info($"局域网心跳 RTT avg={samples.Average():F0}ms " +
                         $"min={samples.Min()}ms max={samples.Max()}ms（{samples.Length} 次）");
            }
        }
        catch (OperationCanceledException)
        {
            // 会话结束/服务停止
        }
    }

    /// <summary>会话建立后的公共装配（BT/LAN 共用）：Peer/状态/业务钩子/事件循环/清理。</summary>
    private async Task RunActiveSessionAsync(
        ProtocolSession session,
        SessionLinkKind kind,
        CancellationToken ct)
    {
        lock (_sessionLock)
        {
            _currentSession = session;
            _currentKind = kind;
        }
        Peer = new PeerInfo(session.PeerName ?? "?", session.PeerVersion, session.PeerCaps);
        PeerChanged?.Invoke(Peer);
        var transportLabel = kind == SessionLinkKind.Lan ? "局域网" : "蓝牙";
        Log.Info($"连接通道:{transportLabel}");
        SetState(AgentState.Connected, kind == SessionLinkKind.Lan
            ? $"已连接: {Peer.Name}（局域网）"
            : $"已连接: {Peer.Name}");
        if (kind == SessionLinkKind.Bluetooth) SendLanInfo(session);
        // 0.24.0 任务栏：会话建立即清 diff 基线 → 下轮轮询强制全量重发（断线期间变化不丢）
        _taskbar.OnSessionStarted();
        // 0.30.0 剪贴板：记录对端 caps，并按设置补推当前 PC 剪贴板
        _clipboardSync.OnSessionStarted(session.PeerCaps);
        // 0.26.0 音频：会话建立（断线自动停流，重连后手机重新发 REQ 开启——会话级开关不持久）
        _audio.OnSessionStarted(session);
        // 0.33.0 麦克风：会话建立（断线自动停流并还原默认录音；重连不自动开麦）
        _mic.OnSessionStarted(session);
        try
        {
            await RunSessionAsync(session, ct);
        }
        finally
        {
            EndSessionHooks(session);
        }
    }

    /// <summary>会话结束清理（一次一个活动会话；由仲裁保证串行）。</summary>
    private void EndSessionHooks(ProtocolSession session)
    {
        bool current;
        lock (_sessionLock)
        {
            current = ReferenceEquals(_currentSession, session);
            if (current)
            {
                _currentSession = null;
                _currentKind = null;
            }
        }
        // 0.8.0：断线重置文件互传状态并清理半成品（协议 §4 FILE_* 清理规则）
        _currentFileTransfer?.Abort("连接断开");
        _currentFileTransfer = null;
        // 0.36.0：文件夹 worker 停止、缩略图身份映射释放
        _currentFolders?.OnSessionEnded();
        _currentFolders = null;
        // 0.24.0：任务栏快照基线与 id 目标表清空（重连强制重发，陈旧 hwnd 不可动作）
        _taskbar.OnSessionEnded();
        // 0.26.0：音频流停止（不发 STOP 帧——链路已断；重连后由手机重新 REQ）
        _audio.OnSessionEnded();
        // 0.33.0：麦克风流停止 + 还原默认录音（不发帧）
        _mic.OnSessionEnded();
        // 0.30.0：剪贴板待发队列清空，未完成图片推送记为失败
        _clipboardSync.OnSessionEnded();
        if (current)
        {
            Peer = null;
            PeerChanged?.Invoke(null);
        }
    }

    private static TaskCompletionSource CompletedTcs()
    {
        var tcs = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        tcs.SetResult();
        return tcs;
    }

    /// <summary>停止重连循环（幂等）。宿主实例随之不可复用。</summary>
    public void Stop() => _stopCts.Cancel();

    /// <summary>重载 hotkeys.json（UI「重新加载」入口；失败保留旧表并记日志）。</summary>
    public void ReloadHotkeys()
    {
        try
        {
            _hotkeys = HotkeyMap.LoadOrCreate(HotkeysPath);
            Log.Info($"hotkeys.json 已重载（{_hotkeys.Count} 项预设）");
        }
        catch (Exception ex)
        {
            Log.Error($"hotkeys.json 重载失败，保留旧表: {ex.Message}");
        }
    }

    /// <summary>调整指针灵敏度并落盘（UI 设置页入口；会话中即时生效）。</summary>
    public void SetMoveScale(float scale)
    {
        Settings.MoveScale = Math.Clamp(scale, 0.1f, 3f);
        Settings.Save(_settingsPath);
        Log.Info($"moveScale 调整为 {Settings.MoveScale:0.##} 并落盘");
    }

    /// <summary>记住默认设备并落盘（UI/CLI 下次启动的默认值）。</summary>
    public void RememberDevice(string deviceName)
    {
        if (string.IsNullOrWhiteSpace(deviceName) || deviceName == Settings.DeviceName) return;
        Settings.DeviceName = deviceName;
        Settings.Save(_settingsPath);
    }

    /// <summary>0.29.0：记住页面栏折叠状态并落盘（会话中须经 host 的 Settings 实例写，避免双写打架）。</summary>
    public void SetNavCollapsed(bool collapsed)
    {
        if (collapsed == Settings.NavCollapsed) return;
        Settings.NavCollapsed = collapsed;
        Settings.Save(_settingsPath);
    }

    /// <summary>调整文件接收保存目录并落盘（UI 设置页入口）。</summary>
    public void SetFileSaveDir(string dir)
    {
        if (string.IsNullOrWhiteSpace(dir) || dir == Settings.FileSaveDir) return;
        Settings.FileSaveDir = dir;
        Settings.Save(_settingsPath);
        Log.Info($"文件保存目录已调整: {dir}");
    }

    /// <summary>0.36.0：当前共享文件夹配置（UI 回显；手机端只读）。</summary>
    public IReadOnlyList<SharedFolderSetting> SharedFolders => Settings.SharedFolders;

    /// <summary>
    /// 0.36.0：整体替换共享文件夹配置并落盘；已连接时立即重推 FOLDER_SYNC。
    /// 输入先经 FolderConfigSanitizer（去重/上限/规范化/补 rootId）。
    /// </summary>
    public void SetSharedFolders(IEnumerable<SharedFolderSetting>? folders)
    {
        Settings.SharedFolders = FolderConfigSanitizer.Sanitize(folders);
        Settings.Save(_settingsPath);
        Log.Info($"共享文件夹已更新（{Settings.SharedFolders.Count} 个）");
        _currentFolders?.NotifyRootsChanged();
    }

    /// <summary>0.36.0：允许手机端打开可执行/脚本文件（默认关；UI 设置卡片入口）。</summary>
    public bool FolderAllowOpenExecutable => Settings.FolderAllowOpenExecutable;

    public void SetFolderAllowOpenExecutable(bool allow)
    {
        if (allow == Settings.FolderAllowOpenExecutable) return;
        Settings.FolderAllowOpenExecutable = allow;
        Settings.Save(_settingsPath);
        Log.Info($"允许手机打开可执行文件: {(allow ? "开" : "关")}");
    }

    /// <summary>调整音频镜像编码码率并落盘（UI 设置页入口；对下一次启动的流生效）。</summary>
    public void SetAudioBitrate(int kbps)
    {
        if (kbps == Settings.AudioBitrateKbps) return;
        Settings.AudioBitrateKbps = Math.Clamp(kbps, 96, 256);
        Settings.Save(_settingsPath);
        _audio.SetBitrate(Settings.AudioBitrateKbps);
        Log.Info($"音频码率调整为 {Settings.AudioBitrateKbps}kbps 并落盘（对下一次流启动生效）");
    }

    /// <summary>音频镜像服务状态（UI 设置页展示：IsStreaming/LastFrameRate/BitrateKbps）。</summary>
    public AudioStreamService Audio => _audio;

    /// <summary>0.33.0 麦克风输入服务（UI 设置页展示/配置；帧入口经 HandleRequest/Cfg/Data）。</summary>
    public MicStreamService Mic => _mic;

    // ---------- 0.28.0 驱动模式（UI/CLI 入口） ----------

    /// <summary>settings 里的模式字符串 → 枚举（未知值按镜像处理）。</summary>
    public static AudioOutputMode ParseOutputMode(string? value) => AudioOutputModes.Parse(value);

    /// <summary>枚举 → settings 字符串。</summary>
    public static string ToModeString(AudioOutputMode mode) => AudioOutputModes.ToSettingsValue(mode);

    /// <summary>当前输出模式（settings 持久化值）。</summary>
    public AudioOutputMode OutputMode => ParseOutputMode(Settings.AudioOutputMode);

    /// <summary>
    /// 切换音频输出模式并落盘（设置页入口；会话流送中立即生效）。
    /// 驱动模式在虚拟声卡缺失时不写盘（避免把不可用配置存下来），抛 <see cref="AudioRouteException"/>。
    /// </summary>
    public void SetAudioOutputMode(AudioOutputMode mode)
    {
        if (mode == AudioOutputMode.Driver)
        {
            var (ok, reason) = _audio.Router.ProbeAvailability(Settings.AudioDriverDeviceId);
            if (!ok) throw new AudioRouteException(reason);
            Log.Info($"音频驱动模式已启用（虚拟声卡 {reason}）");
        }
        var changed = OutputMode != mode;
        Settings.AudioOutputMode = ToModeString(mode);
        Settings.Save(_settingsPath);
        _audio.SetOutputMode(mode, Settings.AudioDriverDeviceId);
        if (changed) Log.Info($"音频输出模式 → {(mode == AudioOutputMode.Driver ? "驱动（系统默认输出接管）" : "镜像（PC 扬声器照常出声）")}");
    }

    /// <summary>驱动模式虚拟声卡 id（留空=自动识别）。返回是否落盘成功。</summary>
    public bool SetAudioDriverDeviceId(string? deviceId)
    {
        var normalized = deviceId ?? "";
        if (normalized == Settings.AudioDriverDeviceId) return true;
        if (!string.IsNullOrWhiteSpace(normalized) && AudioEndpointManager.FindById(normalized) is null)
        {
            Log.Warn($"指定音频端点不存在: {normalized}");
            return false;
        }
        Settings.AudioDriverDeviceId = normalized;
        Settings.Save(_settingsPath);
        _audio.SetOutputMode(OutputMode, Settings.AudioDriverDeviceId);
        Log.Info(string.IsNullOrWhiteSpace(normalized)
            ? "驱动模式虚拟声卡: 恢复自动识别"
            : $"驱动模式虚拟声卡: 指定 {AudioEndpointManager.FindById(normalized)?.DisplayName}");
        return true;
    }

    /// <summary>标记驱动模式风险提示已确认（首次切换弹窗用）。</summary>
    public void MarkAudioDriverConfirmed()
    {
        if (Settings.AudioDriverConfirmed) return;
        Settings.AudioDriverConfirmed = true;
        Settings.Save(_settingsPath);
    }

    /// <summary>渲染端点列表（设置页下拉；本机枚举）。</summary>
    public List<AudioEndpointInfo> ListAudioEndpoints() => AudioEndpointManager.ListRenderEndpoints();

    // ---------- 0.33.0 麦克风输入（UI/CLI 入口） ----------

    /// <summary>麦克风写入端点（虚拟声卡播放侧）id（留空=自动识别）。返回是否落盘成功。</summary>
    public bool SetMicRenderDeviceId(string? deviceId)
    {
        var normalized = deviceId ?? "";
        if (normalized == Settings.MicRenderDeviceId) return true;
        if (!string.IsNullOrWhiteSpace(normalized) && AudioEndpointManager.FindById(normalized) is null)
        {
            Log.Warn($"指定麦克风渲染端点不存在: {normalized}");
            return false;
        }
        Settings.MicRenderDeviceId = normalized;
        Settings.Save(_settingsPath);
        _mic.PreferredRenderId = normalized;
        Log.Info(string.IsNullOrWhiteSpace(normalized)
            ? "麦克风虚拟声卡: 恢复自动识别"
            : $"麦克风虚拟声卡: 指定 {AudioEndpointManager.FindById(normalized)?.DisplayName}");
        return true;
    }

    /// <summary>麦克风应用录音端点 id（留空=按名称自动配对）。返回是否落盘成功。</summary>
    public bool SetMicCaptureDeviceId(string? deviceId)
    {
        var normalized = deviceId ?? "";
        if (normalized == Settings.MicCaptureDeviceId) return true;
        if (!string.IsNullOrWhiteSpace(normalized) && AudioEndpointManager.FindCaptureById(normalized) is null)
        {
            Log.Warn($"指定麦克风录音端点不存在: {normalized}");
            return false;
        }
        Settings.MicCaptureDeviceId = normalized;
        Settings.Save(_settingsPath);
        _mic.PreferredCaptureId = normalized;
        Log.Info(string.IsNullOrWhiteSpace(normalized)
            ? "麦克风录音端点: 恢复自动配对"
            : $"麦克风录音端点: 指定 {AudioEndpointManager.FindCaptureById(normalized)?.DisplayName}");
        return true;
    }

    /// <summary>自动接管默认录音开关（含首次风险确认标记）。</summary>
    public void SetMicAutoTakeover(bool enabled, bool confirmed)
    {
        Settings.MicAutoTakeover = enabled;
        if (enabled && confirmed) Settings.MicTakeoverConfirmed = true;
        Settings.Save(_settingsPath);
        _mic.AutoTakeover = enabled;
        Log.Info($"麦克风默认录音接管: {(enabled ? "已启用" : "已关闭")}");
    }

    /// <summary>立即还原系统默认录音（异常自救；先试内存态，再试崩溃遗留状态文件）。</summary>
    public bool RestoreMicRoute() => _mic.Router.Restore() || _mic.Router.RecoverStaleRoute();

    /// <summary>麦克风可用性/端点对（设置页状态行）。</summary>
    public (bool Available, string Reason) ProbeMic()
    {
        if (!MicStreamService.DecoderAvailable)
            return (false, "Windows 缺 Media Foundation AAC 解码器（N 版需装 Media Feature Pack）");
        var (pair, reason) = MicStreamService.ResolveEndpoints(Settings.MicRenderDeviceId, Settings.MicCaptureDeviceId);
        return pair is not null
            ? (true, $"渲染 {pair.Render.DisplayName} / 应用录音侧 {pair.Capture.DisplayName}")
            : (false, reason);
    }

    /// <summary>录音端点列表（设置页下拉；本机枚举）。</summary>
    public List<AudioEndpointInfo> ListMicCaptureEndpoints() => AudioEndpointManager.ListCaptureEndpoints();

    /// <summary>当前默认渲染端点 id（状态行/CLI 断言用）。</summary>
    public string? GetDefaultAudioEndpointId() => AudioEndpointManager.GetDefaultRenderId();

    /// <summary>立即还原系统默认输出（异常自救按钮）。返回是否切换成功。</summary>
    public bool RestoreAudioRoute()
    {
        var ok = _audio.Router.Restore();
        if (!ok) Log.Info("立即还原：当前未接管系统默认输出（无需还原）");
        return ok;
    }

    /// <summary>驱动模式能力预检（UI 状态行；不改变系统状态）。</summary>
    public (bool Available, string Reason) ProbeAudioDriverMode() =>
        _audio.Router.ProbeAvailability(Settings.AudioDriverDeviceId);

    /// <summary>生效的文件保存目录（settings 留空时回退 下载\SimpleTouch）。</summary>
    public string ResolveFileSaveDir() =>
        string.IsNullOrWhiteSpace(Settings.FileSaveDir)
            ? Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "Downloads", "SimpleTouch")
            : Settings.FileSaveDir;

    /// <summary>发送文件到手机（会话中才可用）。返回最终进度快照（终态）。</summary>
    public Task<FileTransferProgress> SendFileAsync(string path, CancellationToken ct = default)
    {
        var manager = _currentFileTransfer ?? throw new InvalidOperationException("未连接（文件互传需要活动会话）");
        return manager.SendFileAsync(path, ct);
    }

    /// <summary>取消当前文件传输（双向；无进行中传输时为空操作）。</summary>
    public void CancelFileTransfer() => _currentFileTransfer?.Cancel();

    // 单个会话：消息处理 + 吞吐统计，直到断开/BYE/取消才返回
    private async Task RunSessionAsync(ProtocolSession session, CancellationToken ct)
    {
        // M3 TEXT/CLIPBOARD_SET 分帧重组缓冲（仅接收线程访问；随会话重建，防止跨会话污染）
        var pendingText = new List<byte>();
        var pendingClipboard = new List<byte>();

        // 0.8.0 文件互传：每会话一个状态机（同上跨会话隔离原则）；保存目录走 Settings 实时解析
        var fileTransfer = new FileTransferManager(session, ResolveFileSaveDir);
        fileTransfer.TransferUpdated += p =>
        {
            TransferUpdated?.Invoke(p);
            // 0.26.0 带宽互斥：互传进行中（等待应答/传输中）音频自动挂起，结束自动恢复（STOP SUSPENDED + 重发 CFG）
            _audio.OnFileTransferBusy(p.State is FileTransferState.WaitingAccept or FileTransferState.Active);
        };
        _currentFileTransfer = fileTransfer;

        // 0.36.0 共享文件夹：每会话一个服务（worker 随会话结束释放）；会话建立即推全量 FOLDER_SYNC
        var folders = new WindowsFolderService(
            rootsProvider: () => Settings.SharedFolders,
            send: message => session.SendAsync(message, CancellationToken.None),
            sendFile: path => fileTransfer.SendFileAsync(path),
            transferBusy: () => fileTransfer.IsBusy,
            allowExecutable: () => Settings.FolderAllowOpenExecutable);
        _currentFolders = folders;
        folders.OnSessionStarted();

        // 0.31.0 快捷粘贴：每会话一个接收器（半包状态随会话隔离）；写入/注入走内部串行任务链
        var pasteReceiver = new ClipboardPasteReceiver(
            setText: _clipboard.SetText,
            setImage: _clipboard.SetImage,
            paste: () => _injector.TapKey(
                ClipboardPasteReceiver.VkV, ProtocolConsts.KeyMods.Ctrl, ClipboardPasteReceiver.PasteHoldMs),
            ack: (id, result) => _ = SendPasteAckAsync(session, id, result),
            // 防回环：程序化写剪贴板前登记文本内容/图片指纹，监听随后的事件不再回推手机
            noteEcho: _clipboardSync.NotePhonePushedContent);

        var exitTcs = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        long moveCount = 0;
        long axisCount = 0;
        long lastButtonDownTicks = 0;
        byte lastDownBtn = 0xFF;
        session.Disconnected += _ =>
        {
            // 摇杆按住型语义（0.14.0）：断开时抬起全部仍按住的键，防按键永久卡在按下态
            _injector.ReleaseAllKeys();
            // GAMEPAD_BTN 按住式手柄键（0.22.0）：断开时复位虚拟手柄全部按下态（同上防卡键/卡轴）
            _injector.ReleaseAllGamepad();
            exitTcs.TrySetResult();
        };
        session.MessageReceived += m =>
        {
            switch (m)
            {
                case MouseMoveMessage mv:
                    var dx = Math.Clamp((int)Math.Round(mv.Dx * Settings.MoveScale), short.MinValue, short.MaxValue);
                    var dy = Math.Clamp((int)Math.Round(mv.Dy * Settings.MoveScale), short.MinValue, short.MaxValue);
                    _injector.MouseMove((short)dx, (short)dy);
                    Interlocked.Increment(ref moveCount);
                    break;
                case MouseButtonMessage b:
                    // 点按间隙兜底：手机端发送侧的 45ms 间隙会被 BT 链路合并（实测同毫秒到达），
                    // 注入前补足到 ~45ms 按住时长，避免极快 down/up 被应用吞掉（M1 已知问题 #2）
                    if (b.Action == ProtocolConsts.PressAction.Down)
                    {
                        lastDownBtn = b.Button;
                        lastButtonDownTicks = Environment.TickCount64;
                    }
                    else if (b.Button == lastDownBtn)
                    {
                        var sinceDown = Environment.TickCount64 - lastButtonDownTicks;
                        if (sinceDown < TapGapMs) Thread.Sleep((int)(TapGapMs - sinceDown));
                    }
                    _injector.MouseButton(b.Button, b.Action == ProtocolConsts.PressAction.Down);
                    Log.Info($"BUTTON btn={b.Button} action={b.Action}");
                    break;
                case MouseScrollMessage s:
                    _injector.MouseScroll(s.Dx, s.Dy);
                    Log.Info($"SCROLL dx={s.Dx} dy={s.Dy}");
                    break;
                case KeyMessage k:
                    _injector.KeyPress(k.Code, k.Action == ProtocolConsts.PressAction.Down, k.Mods);
                    if (k.Action == ProtocolConsts.PressAction.Down)
                        Log.Info($"KEY code=0x{k.Code:X2} mods=0x{k.Mods:X2}");
                    break;
                case TextMessage t:
                    pendingText.AddRange(t.Data);
                    if (t.Fin)
                    {
                        var text = System.Text.Encoding.UTF8.GetString(pendingText.ToArray());
                        pendingText.Clear();
                        Log.Info($"TEXT 直注 {text.Length} 字符");
                        // 多字符注入耗时（逐码元 SendInput），放线程池避免拖慢接收线程
                        _ = Task.Run(() => _injector.Text(text));
                    }
                    break;
                case ClipboardSetMessage c:
                    pendingClipboard.AddRange(c.Data);
                    if (c.Fin)
                    {
                        var clipText = System.Text.Encoding.UTF8.GetString(pendingClipboard.ToArray());
                        pendingClipboard.Clear();
                        // 防回环：服务内加锁记录（修掉 0.29.x 的裸字段跨线程读写）
                        _clipboardSync.NotePhonePushedText(clipText);
                        Log.Info($"CLIPBOARD_SET ← 手机 ({clipText.Length} 字符) → 写入 PC 剪贴板");
                        _ = Task.Run(() => _clipboard.SetText(clipText));
                    }
                    break;
                case ClipboardImageAckMessage ack:
                    _clipboardSync.OnImageAck(ack.Id, ack.Result);
                    break;
                case ClipboardPasteMessage paste:
                    // 0.31.0 快捷粘贴：接收器内部累积→串行写剪贴板→Ctrl+V→ACK（不阻塞接收线程）
                    pasteReceiver.HandleFrame(paste);
                    break;
                case HotkeyMessage h:
                    var hotkeys = _hotkeys;
                    if (hotkeys.TryGetValue(h.PresetId, out var preset))
                    {
                        Log.Info($"HOTKEY presetId={h.PresetId} → {preset.Name} (vk=0x{preset.Vk:X2} mods=0x{preset.Mods:X2})");
                        // TapKey 内部阻塞 holdMs，放线程池避免拖慢接收线程（PONG/后续事件）
                        _ = Task.Run(() => _injector.TapKey(preset.Vk, preset.Mods, preset.HoldMs));
                    }
                    else
                    {
                        Log.Warn($"HOTKEY 未知 presetId={h.PresetId}，已忽略（兼容规则）");
                    }
                    break;
                case HotkeyKeysMessage k:
                    var steps = k.Steps;
                    Log.Info($"HOTKEY_KEYS count={steps.Count} [{string.Join(" → ", steps.Select(s => $"mods=0x{s.Mods:X2} vk=0x{s.Vk:X2}"))}]");
                    // 键序=宏：逐步完整按下-抬起，步间 50ms（协议 v1.1）；整体放线程池避免拖慢接收线程
                    _ = Task.Run(() =>
                    {
                        for (int i = 0; i < steps.Count; i++)
                        {
                            _injector.TapKey(steps[i].Vk, steps[i].Mods, HotkeyKeysHoldMs);
                            if (i < steps.Count - 1) Thread.Sleep(HotkeyKeysStepGapMs);
                        }
                    });
                    break;
                case GamepadTapMessage g:
                    Log.Info($"GAMEPAD_TAP button=0x{g.Button:X2}");
                    // TapGamepad 内部阻塞 holdMs（虚拟手柄 down→up 合成）；放线程池避免拖慢接收线程，
                    // 注入器内部串行化防连发吞步（同 HOTKEY→TapKey 机制，协议 v1.3/0.21.0）
                    _ = Task.Run(() => _injector.TapGamepad(g.Button));
                    break;
                case GamepadBtnMessage gb:
                    Log.Info($"GAMEPAD_BTN button=0x{gb.Button:X2} action={(gb.Down ? "DOWN" : "UP")}");
                    // 按住式按下/抬起为瞬时注入（无合成保持）且 down/up 顺序必须保持——内联执行
                    // 不入线程池（与 TAP 相反，协议 v1.4/0.22.0）；注入器跟踪按下集合供断线复位
                    _injector.GamepadBtn(gb.Button, gb.Down);
                    break;
                case GamepadAxisMessage ga:
                    // 轴状态帧高频（发送侧已 16ms 合并限频 ≤62.5 帧/s）且瞬时注入——内联执行；
                    // 不逐帧记日志（对齐 MOUSE_MOVE 先例，读回断言走 XInputGetState，协议 v1.5/0.23.0）
                    _injector.GamepadAxis(ga.X, ga.Y);
                    Interlocked.Increment(ref axisCount);
                    break;
                case FileOfferMessage or FileAcceptMessage or FileDataMessage or FileCancelMessage or FileResultMessage:
                    fileTransfer.HandleFrame(m);
                    break;
                case AudioReqMessage ar:
                    // 音频镜像启停（0.26.0）：校验对端 caps 后由服务启停（CFG/DATA/STOP 由服务发送）
                    Log.Info($"AUDIO_REQ on={ar.On}");
                    _audio.HandleRequest(ar.On);
                    break;
                case AudioStatMessage stat:
                    // 播放缓冲状态回报（0.26.0）：仅诊断，每秒一次
                    Log.Info($"AUDIO_STAT buffered={stat.BufferedMs}ms underrun={stat.UnderrunCount} drop={stat.DroppedFrames}");
                    break;
                case MicReqMessage mr:
                    Log.Info($"MIC_REQ on={mr.On}");
                    _mic.HandleRequest(mr.On);
                    break;
                case MicCfgMessage mc:
                    _mic.HandleCfg(mc);
                    break;
                case MicDataMessage md:
                    _mic.HandleData(md);
                    break;
                case MicStatMessage or MicStopMessage:
                    // 仅 PC→手机方向（本侧发送），收到即忽略
                    break;
                case TaskbarActionMessage ta:
                    // 任务栏动作（0.24.0）：瞬时语义（激活/最小化/关闭/启动）内联执行不入线程池；
                    // id 合法性与目标类型由 service 校验（陈旧 id 忽略记日志）
                    Log.Info($"TASKBAR_ACTION id=0x{ta.Id:X} action={ta.Action switch { 1 => "ACTIVATE", 2 => "CLOSE", 3 => "LAUNCH", _ => ta.Action.ToString() }}");
                    _taskbar.HandleAction(ta.Id, ta.Action);
                    break;
                case TaskbarIconRequestMessage tr:
                    // 图标拉取（0.24.0 拉取模式）：内联应答保证同一图标的分帧不与其他图标交错；
                    // GetIconPng 内部有内存缓存（失败缓存空数组防每秒重复提取），分帧按 4079B/帧
                    var png = _taskbar.GetIconPng(tr.IconId);
                    if (png is { Length: > 0 })
                    {
                        Log.Info($"TASKBAR_ICON req={tr.IconId[..8]}… bytes={png.Length}");
                        SendTaskbarIcon(session, tr.IconId, png);
                    }
                    else
                    {
                        Log.Warn($"TASKBAR_ICON req={tr.IconId[..8]}… 提取失败，手机端渲染占位");
                    }
                    break;
                case ByeMessage:
                    exitTcs.TrySetResult();
                    break;
                case LanInfoRequestMessage:
                    // 0.37.0 手机请求刷新局域网端点（PC 仅经 Bluetooth 会话应答）
                    SendLanInfo(session);
                    break;
                case LanInfoMessage:
                    // 仅 PC→手机方向（本侧发送），收到即忽略
                    break;
                case FolderListRequestMessage fl:
                    folders.HandleListRequest(fl);
                    break;
                case FolderActionMessage fa:
                    folders.HandleAction(fa);
                    break;
                case FolderThumbRequestMessage ft:
                    folders.HandleThumbRequest(ft);
                    break;
                case FolderPreviewRequestMessage fp:
                    folders.HandlePreviewRequest(fp);
                    break;
                case FolderSyncMessage or FolderListMessage or FolderResultMessage
                    or FolderThumbMessage or FolderPreviewMessage:
                    // 仅 PC→手机方向（本侧发送），收到即忽略
                    break;
            }
        };
        Log.Info("事件循环已启动——触摸板/快捷键/文本/剪贴板就绪（断开后自动重连，Ctrl+C 退出）");
        _ = Task.Run(async () =>
        {
            while (!ct.IsCancellationRequested && !exitTcs.Task.IsCompleted)
            {
                try { await Task.Delay(5000, ct); } catch (OperationCanceledException) { break; }
                var n = Interlocked.Exchange(ref moveCount, 0);
                var ax = Interlocked.Exchange(ref axisCount, 0);
                var audioRate = _audio.LastFrameRate;
                Log.Info($"吞吐: {n / 5.0:F0} move/s, 轴 {ax / 5.0:F0} 帧/s" +
                         (audioRate > 0 ? $", 音频 {audioRate} 帧/s" : ""));
            }
        });
        await exitTcs.Task.WaitAsync(ct);
        Log.Info("会话结束");
        bool stillCurrent;
        lock (_sessionLock) stillCurrent = ReferenceEquals(_currentSession, session);
        if (stillCurrent)
        {
            try
            {
                await session.SendAsync(
                    new ByeMessage(ProtocolConsts.ByeReason.Normal),
                    CancellationToken.None);
            }
            catch { /* 传输已断开 */ }
        }
    }

    /// <summary>TASKBAR_ICON 分帧发送（0.24.0）：[iconId 16B][flags][data ≤4079B]，末帧 FIN；顺序发送不交错。</summary>
    private static void SendTaskbarIcon(ProtocolSession session, string iconId, byte[] png)
    {
        const int chunk = ProtocolConsts.Taskbar.MaxChunkDataBytes;
        for (var offset = 0; offset < png.Length; offset += chunk)
        {
            var data = png.AsSpan(offset, Math.Min(chunk, png.Length - offset)).ToArray();
            var fin = offset + chunk >= png.Length;
            _ = session.SendAsync(new TaskbarIconMessage(iconId, fin, data), CancellationToken.None);
        }
    }

    /// <summary>CLIPBOARD_PASTE_ACK 回发（0.31.0）：单帧；链路断开时记日志，不影响本机剪贴板写入结果。</summary>
    private static async Task SendPasteAckAsync(ProtocolSession session, uint id, byte result)
    {
        try
        {
            await session.SendAsync(new ClipboardPasteAckMessage(id, result), CancellationToken.None).ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            Log.Warn($"CLIPBOARD_PASTE_ACK id={id} result={result} 回发失败: {ex.Message}");
        }
    }

    private void SetState(AgentState state, string statusText)
    {
        State = state;
        Log.Info($"[状态] {statusText}");
        StateChanged?.Invoke(state, statusText);
    }

    /// <summary>断线重连退避：1s→2s→4s→8s→15s，之后 30s 封顶。</summary>
    internal static int BackoffDelayMs(int failedAttempt) => failedAttempt switch
    {
        1 => 1_000,
        2 => 2_000,
        3 => 4_000,
        4 => 8_000,
        5 => 15_000,
        _ => 30_000,
    };

    public async ValueTask DisposeAsync()
    {
        _stopCts.Cancel();
        try { _btSessionCts?.Cancel(); } catch (ObjectDisposedException) { }
        try { _lanSessionCts?.Cancel(); } catch (ObjectDisposedException) { }
        _clipboard.Dispose();
        await _clipboardSync.DisposeAsync();
        _currentFolders?.OnSessionEnded();
        _currentFolders = null;
        _taskbar.Dispose();
        _audio.Dispose();
        _mic.Dispose();
        StopLanDiscoveryResponder();
        var lan = _lanServer;
        _lanServer = null;
        if (lan is not null)
        {
            try { await lan.DisposeAsync(); } catch { /* 停止路径 */ }
        }
        _stopCts.Dispose();
    }

    // ---------- 0.30.0 剪贴板设置（UI 剪贴板页入口） ----------

    /// <summary>文本同步开关并落盘（会话中即时生效）。</summary>
    public void SetClipboardTextEnabled(bool enabled)
    {
        Settings.ClipboardTextEnabled = enabled;
        _clipboardSync.TextEnabled = enabled;
        Settings.Save(_settingsPath);
        Log.Info($"剪贴板文本同步{(enabled ? "已开启" : "已关闭")}并落盘");
    }

    /// <summary>图片同步开关并落盘（对端无 caps.CLIPBOARD_IMAGE 时仍不会推送）。</summary>
    public void SetClipboardImageEnabled(bool enabled)
    {
        Settings.ClipboardImageEnabled = enabled;
        _clipboardSync.ImageEnabled = enabled;
        Settings.Save(_settingsPath);
        Log.Info($"剪贴板图片同步{(enabled ? "已开启" : "已关闭")}并落盘");
    }

    /// <summary>连接时补推当前剪贴板开关并落盘。</summary>
    public void SetClipboardPushOnConnect(bool enabled)
    {
        Settings.ClipboardPushOnConnect = enabled;
        _clipboardSync.PushOnConnect = enabled;
        Settings.Save(_settingsPath);
        Log.Info($"剪贴板连接补推{(enabled ? "已开启" : "已关闭")}并落盘");
    }

    /// <summary>图片推送字节上限（KB，钳制 512..4096）并落盘。</summary>
    public void SetClipboardImageMaxKb(int kb)
    {
        var clamped = Math.Clamp(kb, 512, 4096);
        Settings.ClipboardImageMaxKb = clamped;
        _clipboardSync.ImageMaxKb = clamped;
        Settings.Save(_settingsPath);
        Log.Info($"剪贴板图片上限调整为 {clamped}KB 并落盘");
    }

    /// <summary>立即推送当前 PC 剪贴板（UI 剪贴板页按钮）；返回 false 表示剪贴板无内容或未连接。</summary>
    public bool PushClipboardNow() => _clipboardSync.PushNow();

    /// <summary>读取当前 PC 剪贴板快照（UI 状态行摘要用；只读，不启动监听）。</summary>
    public ClipboardSnapshot ReadClipboardSnapshot() => _clipboard.ReadContent();
}
