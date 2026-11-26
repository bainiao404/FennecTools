using System.Collections.ObjectModel;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Runtime.CompilerServices;
using System.Windows;
using System.Windows.Input;
using System.Windows.Threading;
using Application = System.Windows.Application;
using MessageBox = System.Windows.MessageBox;
using MessageBoxResult = System.Windows.MessageBoxResult;
using OpenFileDialog = Microsoft.Win32.OpenFileDialog;
using SimpleTouch.Core;
using SimpleTouch.Core.Clipboard;
using SimpleTouch.Core.Config;
using SimpleTouch.Core.FileTransfer;
using SimpleTouch.Core.Folders;
using SimpleTouch.Core.Net;
using SimpleTouch.Core.Protocol;
using SimpleTouch.Host;
using SimpleTouch.Platform.Windows;
using SimpleTouch.Platform.Windows.Audio;

namespace SimpleTouch.Agent.Ui.ViewModels;

/// <summary>极简 MVVM 基础件（零外部包约定）。</summary>
public abstract class ObservableObject : INotifyPropertyChanged
{
    public event PropertyChangedEventHandler? PropertyChanged;

    protected void Raise([CallerMemberName] string? name = null) =>
        PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(name));

    protected bool Set<T>(ref T field, T value, [CallerMemberName] string? name = null)
    {
        if (EqualityComparer<T>.Default.Equals(field, value)) return false;
        field = value;
        Raise(name);
        return true;
    }
}

public sealed class RelayCommand : ICommand
{
    private readonly Action _execute;
    private readonly Func<bool>? _canExecute;

    public RelayCommand(Action execute, Func<bool>? canExecute = null)
    {
        _execute = execute;
        _canExecute = canExecute;
    }

    /// <summary>
    /// 经 CommandManager 自动重查 CanExecute（焦点/输入变化触发）。
    /// M4.5 复盘：手写普通事件只在绑定时刻评估一次，「启动连接」按钮因此卡死禁用态。
    /// </summary>
    public event EventHandler? CanExecuteChanged
    {
        add { CommandManager.RequerySuggested += value; }
        remove { CommandManager.RequerySuggested -= value; }
    }

    public bool CanExecute(object? parameter) => _canExecute?.Invoke() ?? true;
    public void Execute(object? parameter) => _execute();
}

/// <summary>设置页只读快捷键行。</summary>
public sealed record HotkeyRow(string IdHex, string Name, string Vk, string Mods, string HoldMs);

/// <summary>文件页互传历史行（0.8.0）。</summary>
public sealed record FileHistoryRow(string Time, string Direction, string FileName, string Size, string Result);

/// <summary>0.36.0 共享文件夹列表行（PC 端配置，手机画布只读）。</summary>
public sealed record SharedFolderRow(string Id, string Name, string Path, string Status);

/// <summary>剪贴板推送记录行（0.30.0 PC 剪贴板页；按 Seq 原位更新同一行状态）。</summary>
public sealed record ClipboardPushRow(long Seq, string Time, string Kind, string Size, string State, string Detail);

/// <summary>0.37.0 局域网已配对设备行。</summary>
public sealed record LanDeviceRow(string DeviceId, string Name, string PairedAt, string LastSeen);

/// <summary>
/// 主窗口 VM：连接/设置/日志三页数据 + AgentHost 生命周期。
/// AgentHost 事件在 socket/线程池线程触发，统一经 Dispatcher 切回 UI。
/// </summary>
/// <summary>0.37.0 P6：连接方式下拉项（ToString 供 UIA/下拉文本）。</summary>
public sealed record ConnectionModeOption(string Value, string Label)
{
    public override string ToString() => Label;
}

public sealed class MainViewModel : ObservableObject
{
    private static readonly string ConfigDir = Path.Combine(AppContext.BaseDirectory, "config");

    private AgentHost? _host;
    private readonly Dispatcher _dispatcher;
    private AgentState _state = AgentState.Idle;
    private AgentState _lastNotifyState = AgentState.Idle;

    /// <summary>托盘气泡通知请求（标题/正文/是否错误）。</summary>
    public event Action<string, string, bool>? TrayNotify;

    // 连接页
    public ObservableCollection<string> Devices { get; } = new();
    private string _selectedDevice = "";
    public string SelectedDevice { get => _selectedDevice; set { Set(ref _selectedDevice, value); Raise(nameof(StartHint)); } }
    private string _statusText = "未启动";
    public string StatusText { get => _statusText; private set => Set(ref _statusText, value); }
    private string _peerText = "—";
    public string PeerText { get => _peerText; private set => Set(ref _peerText, value); }
    private string _capsText = "—";
    public string CapsText { get => _capsText; private set => Set(ref _capsText, value); }
    public string StartHint => SelectedConnectionMode.Value == "lan"
        ? "仅局域网模式（无需蓝牙设备）"
        : string.IsNullOrWhiteSpace(SelectedDevice) ? "请先选择设备" : SelectedDevice;
    public bool IsBusy => _state is AgentState.Connecting or AgentState.Connected or AgentState.Reconnecting;

    // ---- 0.37.0 P6 连接方式（auto/bt/lan；下次启动生效） ----

    public IReadOnlyList<ConnectionModeOption> ConnectionModes { get; } =
    [
        new("auto", "自动（优先局域网）"),
        new("bt", "仅蓝牙"),
        new("lan", "仅局域网"),
    ];

    private ConnectionModeOption _selectedConnectionMode = null!;
    public ConnectionModeOption SelectedConnectionMode
    {
        get => _selectedConnectionMode;
        set
        {
            if (!Set(ref _selectedConnectionMode, value)) return;
            if (_host is not null) _host.SetConnectionMode(value.Value);
            else { _localSettings.ConnectionMode = value.Value; _localSettings.Save(_settingsPath); }
            Raise(nameof(StartHint));
            Raise(nameof(ConnectionModeHint));
            CommandManager.InvalidateRequerySuggested();
        }
    }

    public string ConnectionModeHint => SelectedConnectionMode.Value == "lan"
        ? "仅局域网模式无需选择蓝牙设备；启动后 PC 监听 TCP，等待手机连接。"
        : "连接方式变更在下次「启动连接」时生效；当前会话不受影响。";

    // ---- 0.37.0 局域网直连（PC 作为服务端） ----

    private bool _lanServerEnabled;
    /// <summary>局域网服务开关（即时生效/落盘）。</summary>
    public bool LanServerEnabled
    {
        get => _lanServerEnabled;
        set
        {
            if (!Set(ref _lanServerEnabled, value)) return;
            if (_host is not null) _host.SetLanServerEnabled(value);
            else { _localSettings.LanServerEnabled = value; _localSettings.Save(_settingsPath); }
            RefreshLan();
        }
    }

    private string _lanPairCodeEdit = "";
    /// <summary>配对码编辑框（PC 用户自定义；保存后手机首次配对输入）。</summary>
    public string LanPairCodeEdit
    {
        get => _lanPairCodeEdit;
        set => Set(ref _lanPairCodeEdit, value);
    }

    private string _lanPortEdit = "";
    /// <summary>监听端口编辑框（默认 47821；应用后重启监听）。</summary>
    public string LanPortEdit
    {
        get => _lanPortEdit;
        set => Set(ref _lanPortEdit, value);
    }

    private string _lanStatusText = "未启动";
    public string LanStatusText { get => _lanStatusText; private set => Set(ref _lanStatusText, value); }

    private string _lanAddressesText = "—";
    /// <summary>本机局域网地址（手机手动配对时输入）。</summary>
    public string LanAddressesText { get => _lanAddressesText; private set => Set(ref _lanAddressesText, value); }

    private string _lanHintText = "";
    public string LanHintText { get => _lanHintText; private set => Set(ref _lanHintText, value); }

    private string _lanDiscoveryStatusText = "";
    /// <summary>0.37.0 P4：UDP 发现服务状态（监听中/已关闭/端口占用）。</summary>
    public string LanDiscoveryStatusText { get => _lanDiscoveryStatusText; private set => Set(ref _lanDiscoveryStatusText, value); }

    private string _firewallStatusText = "未检查";
    /// <summary>0.37.0 P6：TCP 47821 / UDP 47820 防火墙规则状态。</summary>
    public string FirewallStatusText { get => _firewallStatusText; private set => Set(ref _firewallStatusText, value); }

    public ObservableCollection<LanDeviceRow> LanPairedDevices { get; } = new();

    private LanDeviceRow? _selectedLanDevice;
    public LanDeviceRow? SelectedLanDevice
    {
        get => _selectedLanDevice;
        set
        {
            if (!Set(ref _selectedLanDevice, value)) return;
            CommandManager.InvalidateRequerySuggested();
        }
    }

    private bool _lanDiscoveryEnabled;
    public bool LanDiscoveryEnabled
    {
        get => _lanDiscoveryEnabled;
        set
        {
            if (!Set(ref _lanDiscoveryEnabled, value)) return;
            if (_host is not null) _host.SetLanDiscoveryEnabled(value);
            else { _localSettings.LanDiscoveryEnabled = value; _localSettings.Save(_settingsPath); }
            RefreshLan();
        }
    }

    public RelayCommand SaveLanPairCodeCommand { get; }
    public RelayCommand RegenerateLanPairCodeCommand { get; }
    public RelayCommand ApplyLanPortCommand { get; }
    public RelayCommand ForgetLanDeviceCommand { get; }
    public RelayCommand ResetLanPairedDevicesCommand { get; }
    public RelayCommand AddFirewallRuleCommand { get; }
    public RelayCommand RemoveFirewallRuleCommand { get; }
    public RelayCommand RefreshFirewallCommand { get; }
    public RelayCommand CopyFirewallCommandsCommand { get; }

    /// <summary>0.29.0 标题栏状态点语义（样式按 connected/connecting/reconnecting/idle 上色）。</summary>
    public string StatusKind => _state switch
    {
        AgentState.Connected => "connected",
        AgentState.Connecting => "connecting",
        AgentState.Reconnecting => "reconnecting",
        _ => "idle",
    };

    // ---- 0.29.0 页面栏（左侧导航，200dp ↔ 64dp） ----

    private bool _isNavCollapsed;
    /// <summary>页面栏折叠状态；改动即时落盘（与会话中的 host 共用同一 settings.json）。</summary>
    public bool IsNavCollapsed
    {
        get => _isNavCollapsed;
        set
        {
            if (!Set(ref _isNavCollapsed, value)) return;
            Raise(nameof(NavWidth));
            if (_host is not null) _host.SetNavCollapsed(value);
            else { _localSettings.NavCollapsed = value; _localSettings.Save(_settingsPath); }
        }
    }

    /// <summary>页面栏宽度（dp）。折叠 64 / 展开 200；模板直接绑定 Border.Width，免转换器。</summary>
    public double NavWidth => _isNavCollapsed ? 64 : 200;

    // 设置页
    private double _moveScale = 1.0;
    public double MoveScale
    {
        get => _moveScale;
        set
        {
            if (!Set(ref _moveScale, Math.Round(value, 2))) return;
            if (_host is not null) _host.SetMoveScale((float)value);
            else { _localSettings.MoveScale = (float)value; _localSettings.Save(_settingsPath); }
        }
    }
    public ObservableCollection<HotkeyRow> Hotkeys { get; } = new();

    // 文件页（0.8.0 文件互传）
    private static string DefaultSaveDir =>
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "Downloads", "SimpleTouch");

    private FileTransferProgress? _lastTransfer;
    private string _fileTransferText = "暂无传输";
    public string FileTransferText { get => _fileTransferText; private set => Set(ref _fileTransferText, value); }
    private double _fileProgress;
    public double FileProgress { get => _fileProgress; private set => Set(ref _fileProgress, value); }
    public bool FileIsBusy => _lastTransfer is { State: FileTransferState.WaitingAccept or FileTransferState.Active };
    private bool _peerSupportsFile;
    public bool PeerSupportsFile { get => _peerSupportsFile; private set => Set(ref _peerSupportsFile, value); }

    private string _fileSaveDir = "";
    public string FileSaveDir
    {
        get => _fileSaveDir;
        set
        {
            if (!Set(ref _fileSaveDir, value)) return;
            if (_host is not null) _host.SetFileSaveDir(value);
            else { _localSettings.FileSaveDir = value; _localSettings.Save(_settingsPath); }
        }
    }

    /// <summary>互传历史（终态追加，最新在前；UI 进程内保留最近 100 条，跨重连保留）。</summary>
    public ObservableCollection<FileHistoryRow> FileHistory { get; } = new();

    // ===== 0.36.0 文件页「共享文件夹」 =====

    /// <summary>手机画布可浏览的共享文件夹（PC 端唯一配置源；最多 8 个）。</summary>
    public ObservableCollection<SharedFolderRow> SharedFolders { get; } = new();

    private SharedFolderRow? _selectedSharedFolder;
    public SharedFolderRow? SelectedSharedFolder
    {
        get => _selectedSharedFolder;
        set
        {
            if (!Set(ref _selectedSharedFolder, value)) return;
            CommandManager.InvalidateRequerySuggested();
        }
    }

    private bool _folderAllowOpenExecutable;
    /// <summary>允许手机端打开可执行/脚本文件（默认关；改动即时落盘）。</summary>
    public bool FolderAllowOpenExecutable
    {
        get => _folderAllowOpenExecutable;
        set
        {
            if (!Set(ref _folderAllowOpenExecutable, value)) return;
            if (_host is not null) _host.SetFolderAllowOpenExecutable(value);
            else { _localSettings.FolderAllowOpenExecutable = value; _localSettings.Save(_settingsPath); }
        }
    }

    // ===== 0.30.0 剪贴板页 =====

    /// <summary>推送记录（最新在前；同一推送状态变化时原位更新，最多 50 条）。</summary>
    public ObservableCollection<ClipboardPushRow> ClipboardPushes { get; } = new();

    private bool _clipboardTextEnabled = true;
    /// <summary>文本同步开关（改动即时生效并落盘）。</summary>
    public bool ClipboardTextEnabled
    {
        get => _clipboardTextEnabled;
        set
        {
            if (!Set(ref _clipboardTextEnabled, value)) return;
            if (_host is not null) _host.SetClipboardTextEnabled(value);
            else { _localSettings.ClipboardTextEnabled = value; _localSettings.Save(_settingsPath); }
            Raise(nameof(ClipboardSwitchesText));
        }
    }

    private bool _clipboardImageEnabled = true;
    /// <summary>图片同步开关（对端无 CLIPBOARD_IMAGE caps 时仍不会推送）。</summary>
    public bool ClipboardImageEnabled
    {
        get => _clipboardImageEnabled;
        set
        {
            if (!Set(ref _clipboardImageEnabled, value)) return;
            if (_host is not null) _host.SetClipboardImageEnabled(value);
            else { _localSettings.ClipboardImageEnabled = value; _localSettings.Save(_settingsPath); }
            Raise(nameof(ClipboardSwitchesText));
        }
    }

    private bool _clipboardPushOnConnect = true;
    /// <summary>连接建立后补推当前 PC 剪贴板。</summary>
    public bool ClipboardPushOnConnect
    {
        get => _clipboardPushOnConnect;
        set
        {
            if (!Set(ref _clipboardPushOnConnect, value)) return;
            if (_host is not null) _host.SetClipboardPushOnConnect(value);
            else { _localSettings.ClipboardPushOnConnect = value; _localSettings.Save(_settingsPath); }
            Raise(nameof(ClipboardSwitchesText));
        }
    }

    private int _clipboardImageMaxKb = 2048;
    /// <summary>图片推送字节上限（KB）。</summary>
    public int ClipboardImageMaxKb
    {
        get => _clipboardImageMaxKb;
        set
        {
            var clamped = Math.Clamp(value, 512, 4096);
            if (!Set(ref _clipboardImageMaxKb, clamped)) return;
            if (_host is not null) _host.SetClipboardImageMaxKb(clamped);
            else { _localSettings.ClipboardImageMaxKb = clamped; _localSettings.Save(_settingsPath); }
            Raise(nameof(ClipboardSwitchesText));
        }
    }
    public int[] ClipboardImageMaxChoices { get; } = { 512, 1024, 2048, 4096 };

    /// <summary>开关摘要（页面顶部状态行）。</summary>
    public string ClipboardSwitchesText =>
        $"文本{(ClipboardTextEnabled ? "开" : "关")} · 图片{(ClipboardImageEnabled ? $"开（≤{ClipboardImageMaxKb}KB）" : "关")} · "
        + $"连接补推{(ClipboardPushOnConnect ? "开" : "关")}";

    private string _clipboardMonitorText = "监听未启动";
    /// <summary>监听方式 + 对端能力（1s 定时刷新，host 无事件出口）。</summary>
    public string ClipboardMonitorText { get => _clipboardMonitorText; private set => Set(ref _clipboardMonitorText, value); }

    private string _clipboardCurrentText = "—";
    /// <summary>当前 PC 剪贴板内容摘要（1s 刷新：文本字符数 / 图片尺寸与大小 / 无内容）。</summary>
    public string ClipboardCurrentText { get => _clipboardCurrentText; private set => Set(ref _clipboardCurrentText, value); }

    private string _clipboardPeerText = "—";
    /// <summary>对端剪贴板能力行（握手后更新）。</summary>
    public string ClipboardPeerText { get => _clipboardPeerText; private set => Set(ref _clipboardPeerText, value); }

    // 音频镜像（0.26.0 设置页区块）
    private int _audioBitrateKbps = 128;
    public int AudioBitrateKbps
    {
        get => _audioBitrateKbps;
        set
        {
            var clamped = Math.Clamp(value, 96, 256);
            if (!Set(ref _audioBitrateKbps, clamped)) return;
            if (_host is not null) _host.SetAudioBitrate(clamped);
            else { _localSettings.AudioBitrateKbps = clamped; _localSettings.Save(_settingsPath); }
        }
    }
    public int[] AudioBitrateChoices { get; } = { 96, 128, 192, 256 };

    // ---- 0.28.0 驱动模式（设置页） ----

    /// <summary>自动识别选项在下拉中的显示名（值为 null → 关键词识别）。</summary>
    public const string AutoDetectLabel = "（自动识别虚拟声卡）";

    private bool _audioDriverMode;
    /// <summary>驱动模式开关（false=镜像）。切换前首次会弹风险确认。</summary>
    public bool AudioDriverMode
    {
        get => _audioDriverMode;
        set
        {
            if (!Set(ref _audioDriverMode, value)) return;
            Raise(nameof(AudioModeLabel));
            ApplyAudioDriverMode(value);
        }
    }

    public string AudioModeLabel => _audioDriverMode ? "驱动模式" : "镜像模式";

    /// <summary>虚拟声卡下拉项（首项=自动识别）。</summary>
    public ObservableCollection<AudioEndpointOption> AudioVirtualDeviceOptions { get; } = new();

    private AudioEndpointOption? _audioVirtualDevice;
    public AudioEndpointOption? AudioVirtualDevice
    {
        get => _audioVirtualDevice;
        set
        {
            if (!Set(ref _audioVirtualDevice, value)) return;
            var id = value?.Id;
            if (_host is not null && !_host.SetAudioDriverDeviceId(id))
            {
                MessageBox.Show("该音频端点已不存在，保持原设置。", "SimpleTouch", MessageBoxButton.OK, MessageBoxImage.Warning);
            }
            else if (_host is null)
            {
                _localSettings.AudioDriverDeviceId = id ?? "";
                _localSettings.Save(_settingsPath);
            }
        }
    }

    private string _audioDriverStatusText = "—";
    public string AudioDriverStatusText { get => _audioDriverStatusText; private set => Set(ref _audioDriverStatusText, value); }

    private string _audioStatusText = "—";
    public string AudioStatusText { get => _audioStatusText; private set => Set(ref _audioStatusText, value); }

    /// <summary>音频状态行刷新（1s 定时器；host 流送状态/帧率无事件出口，轮询最简）。</summary>
    private void RefreshAudioStatus()
    {
        var host = _host;
        if (host is null)
        {
            AudioStatusText = "未启动";
            AudioDriverStatusText = "—";
            return;
        }
        if (!AudioStreamService.IsAvailable)
        {
            AudioStatusText = "不可用（Windows 缺 Media Foundation，N 版需装 Media Feature Pack）";
            AudioDriverStatusText = "不可用";
            return;
        }

        var rate = host.Audio.LastFrameRate;
        if (_audioDriverMode)
        {
            var streaming = host.Audio.IsStreaming;
            var applied = host.Audio.Router.AppliedVirtualEndpoint?.DisplayName;
            AudioStatusText = streaming
                ? $"驱动模式流送中 · {(applied ?? "虚拟声卡")} · {rate} 帧/s · {host.Audio.BitrateKbps}kbps"
                : $"驱动模式 · {host.Audio.BitrateKbps}kbps（手机端「音频输出」页开启）";
        }
        else
        {
            AudioStatusText = host.Audio.IsStreaming
                ? $"镜像流送中 · {rate} 帧/s · {host.Audio.BitrateKbps}kbps"
                : $"镜像模式 · {host.Audio.BitrateKbps}kbps（手机端「音频输出」页开启）";
        }

        var (ok, reason) = host.ProbeAudioDriverMode();
        AudioDriverStatusText = ok
            ? $"可用：{reason}"
            : $"不可用：{reason}";
    }

    /// <summary>刷新虚拟声卡下拉（含自动识别项；保留当前选择）。</summary>
    private void ReloadAudioVirtualDevices()
    {
        var endpoints = _host is not null ? _host.ListAudioEndpoints() : AudioEndpointManager.ListRenderEndpoints();
        _dispatcher.BeginInvoke(() =>
        {
            var currentId = _audioVirtualDevice?.Id;
            AudioVirtualDeviceOptions.Clear();
            AudioVirtualDeviceOptions.Add(new AudioEndpointOption(null, AutoDetectLabel));
            foreach (var e in endpoints.Where(e => e.SuspectedVirtual).Concat(endpoints.Where(e => !e.SuspectedVirtual)))
                AudioVirtualDeviceOptions.Add(new AudioEndpointOption(e.Id, e.DisplayName + (e.SuspectedVirtual ? " · 虚拟" : "")));
            // 保留原选择：优先按 id，其次设置里的持久值，最后自动识别
            var wantedId = currentId ?? _localSettings.AudioDriverDeviceId;
            _audioVirtualDevice = AudioVirtualDeviceOptions.FirstOrDefault(o => o.Id == wantedId) ?? AudioVirtualDeviceOptions[0];
            Raise(nameof(AudioVirtualDevice));
        });
    }

    /// <summary>驱动模式切换（含首次风险确认；失败回滚 UI 开关）。</summary>
    private void ApplyAudioDriverMode(bool enable)
    {
        var host = _host;
        if (!enable)
        {
            if (host is not null)
            {
                try { host.SetAudioOutputMode(AudioOutputMode.Mirror); }
                catch (Exception ex) { Log.Error($"切换镜像模式失败: {ex.Message}"); }
            }
            else
            {
                _localSettings.AudioOutputMode = "mirror";
                _localSettings.Save(_settingsPath);
            }
            RefreshAudioStatus();
            return;
        }

        if (!_localSettings.AudioDriverConfirmed)
        {
            var answer = MessageBox.Show(
                "驱动模式会把 Windows 的默认播放设备切换到虚拟声卡（如 VB-CABLE），\n" +
                "本机扬声器将不再出声，系统全部声音只经手机播放。\n\n" +
                "• 停止音频 / 断开连接 / 退出 Agent 时会自动还原默认播放设备\n" +
                "• 音频延迟仍由蓝牙链路决定（约 200–350ms），驱动模式不降低延迟\n\n" +
                "确定启用吗？",
                "启用驱动模式", MessageBoxButton.OKCancel, MessageBoxImage.Warning);
            if (answer != MessageBoxResult.OK)
            {
                _audioDriverMode = false;
                Raise(nameof(AudioDriverMode));
                Raise(nameof(AudioModeLabel));
                return;
            }
        }

        try
        {
            if (host is not null)
            {
                host.SetAudioOutputMode(AudioOutputMode.Driver);
                host.MarkAudioDriverConfirmed();
            }
            else
            {
                _localSettings.AudioOutputMode = "driver";
                _localSettings.Save(_settingsPath);
            }
        }
        catch (AudioRouteException ex)
        {
            MessageBox.Show($"无法启用驱动模式：\n{ex.Message}\n\n已保持镜像模式。", "SimpleTouch",
                MessageBoxButton.OK, MessageBoxImage.Warning);
            _audioDriverMode = false;
            Raise(nameof(AudioDriverMode));
            Raise(nameof(AudioModeLabel));
        }
        RefreshAudioStatus();
    }

    /// <summary>立即还原系统默认输出（异常自救）。</summary>
    private void RestoreAudioRoute()
    {
        try
        {
            var ok = _host?.RestoreAudioRoute() ?? false;
            MessageBox.Show(ok ? "已还原系统默认播放设备。" : "当前未接管系统默认输出（无需还原）。",
                "SimpleTouch", MessageBoxButton.OK, MessageBoxImage.Information);
        }
        catch (Exception ex)
        {
            MessageBox.Show($"还原失败：{ex.Message}", "SimpleTouch", MessageBoxButton.OK, MessageBoxImage.Error);
        }
        RefreshAudioStatus();
    }

    // ---- 0.33.0 麦克风输入（设置页） ----

    private bool _micTakeoverEnabled;
    /// <summary>自动接管系统默认录音设备（默认关；首次勾选弹风险确认）。</summary>
    public bool MicTakeoverEnabled
    {
        get => _micTakeoverEnabled;
        set
        {
            if (!Set(ref _micTakeoverEnabled, value)) return;
            if (value && !_localSettings.MicTakeoverConfirmed)
            {
                var answer = MessageBox.Show(
                    "开启后，手机开麦时 Agent 会把 Windows 默认录音设备切换到虚拟声卡录音端点\n" +
                    "（如 CABLE Output），所有使用默认麦克风的应用都会收到手机声音。\n\n" +
                    "• 停止麦克风 / 断开连接 / 退出 Agent 时会自动还原\n" +
                    "• 不改系统默认播放设备；关闭本开关则需在软件里手动选择 CABLE Output\n\n" +
                    "确定开启自动接管吗？",
                    "启用麦克风默认录音接管", MessageBoxButton.OKCancel, MessageBoxImage.Warning);
                if (answer != MessageBoxResult.OK)
                {
                    _micTakeoverEnabled = false;
                    Raise(nameof(MicTakeoverEnabled));
                    return;
                }
            }
            var confirmed = value;
            if (_host is not null) _host.SetMicAutoTakeover(value, confirmed);
            else
            {
                _localSettings.MicAutoTakeover = value;
                if (confirmed) _localSettings.MicTakeoverConfirmed = true;
                _localSettings.Save(_settingsPath);
            }
            RefreshMicStatus();
        }
    }

    /// <summary>麦克风写入端点下拉（首项=自动识别）。</summary>
    public ObservableCollection<AudioEndpointOption> MicRenderDeviceOptions { get; } = new();

    private AudioEndpointOption? _micRenderDevice;
    public AudioEndpointOption? MicRenderDevice
    {
        get => _micRenderDevice;
        set
        {
            if (!Set(ref _micRenderDevice, value)) return;
            var id = value?.Id;
            if (_host is not null && !_host.SetMicRenderDeviceId(id))
                MessageBox.Show("该渲染端点已不存在，保持原设置。", "SimpleTouch",
                    MessageBoxButton.OK, MessageBoxImage.Warning);
            else if (_host is null)
            {
                _localSettings.MicRenderDeviceId = id ?? "";
                _localSettings.Save(_settingsPath);
            }
            RefreshMicStatus();
        }
    }

    /// <summary>麦克风应用录音端点下拉（首项=按名称自动配对）。</summary>
    public ObservableCollection<AudioEndpointOption> MicCaptureDeviceOptions { get; } = new();

    private AudioEndpointOption? _micCaptureDevice;
    public AudioEndpointOption? MicCaptureDevice
    {
        get => _micCaptureDevice;
        set
        {
            if (!Set(ref _micCaptureDevice, value)) return;
            var id = value?.Id;
            if (_host is not null && !_host.SetMicCaptureDeviceId(id))
                MessageBox.Show("该录音端点已不存在，保持原设置。", "SimpleTouch",
                    MessageBoxButton.OK, MessageBoxImage.Warning);
            else if (_host is null)
            {
                _localSettings.MicCaptureDeviceId = id ?? "";
                _localSettings.Save(_settingsPath);
            }
            RefreshMicStatus();
        }
    }

    private string _micStatusText = "—";
    /// <summary>麦克风状态行（1s 轮询：就绪端点对/接收中帧率缓冲）。</summary>
    public string MicStatusText { get => _micStatusText; private set => Set(ref _micStatusText, value); }

    private string _micTakeoverStatusText = "—";
    public string MicTakeoverStatusText { get => _micTakeoverStatusText; private set => Set(ref _micTakeoverStatusText, value); }

    private void RefreshMicStatus()
    {
        var host = _host;
        if (host is null)
        {
            MicStatusText = "未启动";
            MicTakeoverStatusText = "—";
            return;
        }
        if (!MicStreamService.DecoderAvailable)
        {
            MicStatusText = "不可用（Windows 缺 Media Foundation AAC 解码器，N 版需装 Media Feature Pack）";
            MicTakeoverStatusText = "不可用";
            return;
        }
        var (ok, reason) = host.ProbeMic();
        if (host.Mic.IsStreaming)
        {
            MicStatusText = $"接收中 · {host.Mic.LastFrameRate} 帧/s · 缓冲 {host.Mic.LastBufferedMs}ms" +
                            $" · 欠载 {host.Mic.UnderrunCount} / 丢弃 {host.Mic.DroppedFrames}";
        }
        else
        {
            MicStatusText = ok ? $"就绪：{reason}" : $"不可用：{reason}";
        }
        MicTakeoverStatusText = host.Mic.Router.IsApplied
            ? "已接管默认录音（停止/断线自动还原）"
            : MicTakeoverEnabled
                ? "自动接管已启用（手机开麦时切换默认录音）"
                : "自动接管未启用：软件中手动选择虚拟录音端点";
    }

    /// <summary>刷新麦克风渲染/录音端点下拉（保留当前选择）。</summary>
    private void ReloadMicDevices()
    {
        var renders = _host is not null ? _host.ListAudioEndpoints() : AudioEndpointManager.ListRenderEndpoints();
        var captures = _host is not null ? _host.ListMicCaptureEndpoints() : AudioEndpointManager.ListCaptureEndpoints();
        _dispatcher.BeginInvoke(() =>
        {
            var wantedRender = _micRenderDevice?.Id ?? _localSettings.MicRenderDeviceId;
            MicRenderDeviceOptions.Clear();
            MicRenderDeviceOptions.Add(new AudioEndpointOption(null, AutoDetectLabel));
            foreach (var e in renders.Where(e => e.SuspectedVirtual).Concat(renders.Where(e => !e.SuspectedVirtual)))
                MicRenderDeviceOptions.Add(new AudioEndpointOption(e.Id, e.DisplayName + (e.SuspectedVirtual ? " · 虚拟" : "")));
            _micRenderDevice = MicRenderDeviceOptions.FirstOrDefault(o => o.Id == wantedRender) ?? MicRenderDeviceOptions[0];
            Raise(nameof(MicRenderDevice));

            var wantedCapture = _micCaptureDevice?.Id ?? _localSettings.MicCaptureDeviceId;
            MicCaptureDeviceOptions.Clear();
            MicCaptureDeviceOptions.Add(new AudioEndpointOption(null, "（按渲染端点自动配对）"));
            foreach (var e in captures.Where(e => e.SuspectedVirtual).Concat(captures.Where(e => !e.SuspectedVirtual)))
                MicCaptureDeviceOptions.Add(new AudioEndpointOption(e.Id, e.DisplayName + (e.SuspectedVirtual ? " · 虚拟" : "")));
            _micCaptureDevice = MicCaptureDeviceOptions.FirstOrDefault(o => o.Id == wantedCapture) ?? MicCaptureDeviceOptions[0];
            Raise(nameof(MicCaptureDevice));
            RefreshMicStatus();
        });
    }

    /// <summary>立即还原系统默认录音（异常自救）。</summary>
    private void RestoreMicRoute()
    {
        try
        {
            var ok = _host?.RestoreMicRoute() ?? false;
            MessageBox.Show(ok ? "已还原系统默认录音设备。" : "当前未接管默认录音（无需还原）。",
                "SimpleTouch", MessageBoxButton.OK, MessageBoxImage.Information);
        }
        catch (Exception ex)
        {
            MessageBox.Show($"还原失败：{ex.Message}", "SimpleTouch", MessageBoxButton.OK, MessageBoxImage.Error);
        }
        RefreshMicStatus();
    }

    /// <summary>虚拟声卡下拉项（null id = 自动识别）。</summary>
    public sealed record AudioEndpointOption(string? Id, string DisplayName);

    // 日志页
    public ObservableCollection<string> LogLines { get; } = new();

    public RelayCommand StartCommand { get; }
    public RelayCommand StopCommand { get; }
    public RelayCommand RefreshDevicesCommand { get; }
    public RelayCommand ReloadHotkeysCommand { get; }
    public RelayCommand OpenConfigFolderCommand { get; }
    public RelayCommand DiagnoseCommand { get; }
    public RelayCommand RepairCommand { get; }
    public RelayCommand SendFileCommand { get; }
    public RelayCommand CancelTransferCommand { get; }
    public RelayCommand BrowseSaveDirCommand { get; }
    /// <summary>0.36.0：共享文件夹增删改/打开（PC 唯一配置源，最多 8 个）。</summary>
    public RelayCommand AddSharedFolderCommand { get; }
    public RelayCommand RenameSharedFolderCommand { get; }
    public RelayCommand RemoveSharedFolderCommand { get; }
    public RelayCommand OpenSharedFolderCommand { get; }
    public RelayCommand RefreshSharedFoldersCommand { get; }
    /// <summary>0.28.0 驱动模式：立即还原系统默认输出（异常自救）。</summary>
    public RelayCommand RestoreAudioRouteCommand { get; }
    /// <summary>0.28.0 驱动模式：刷新虚拟声卡下拉。</summary>
    public RelayCommand RefreshAudioDevicesCommand { get; }
    /// <summary>0.33.0 麦克风：立即还原系统默认录音（异常自救）。</summary>
    public RelayCommand RestoreMicRouteCommand { get; }
    /// <summary>0.33.0 麦克风：刷新渲染/录音端点下拉。</summary>
    public RelayCommand RefreshMicDevicesCommand { get; }
    /// <summary>0.29.0：切换页面栏折叠/展开。</summary>
    public RelayCommand ToggleNavCommand { get; }

    /// <summary>0.30.0：立即推送当前 PC 剪贴板到手机。</summary>
    public RelayCommand PushClipboardNowCommand { get; }

    private readonly AgentSettings _localSettings;
    private readonly string _settingsPath;

    public MainViewModel()
    {
        _dispatcher = Application.Current.Dispatcher;
        _settingsPath = Path.Combine(ConfigDir, "settings.json");
        _localSettings = AgentSettings.LoadOrCreate(_settingsPath);
        _moveScale = _localSettings.MoveScale;
        _isNavCollapsed = _localSettings.NavCollapsed;

        Log.Emitted += line => _ = _dispatcher.BeginInvoke(() => AppendLog(line));

        StartCommand = new RelayCommand(Start, () => !IsBusy &&
            (!string.IsNullOrWhiteSpace(SelectedDevice) || SelectedConnectionMode.Value == "lan"));
        StopCommand = new RelayCommand(Stop, () => IsBusy);
        RefreshDevicesCommand = new RelayCommand(RefreshDevices, () => !IsBusy);
        ReloadHotkeysCommand = new RelayCommand(ReloadHotkeys);
        OpenConfigFolderCommand = new RelayCommand(OpenConfigFolder);
        DiagnoseCommand = new RelayCommand(Diagnose, () => !IsBusy);
        RepairCommand = new RelayCommand(Repair, () => !IsBusy);
        SendFileCommand = new RelayCommand(SendFile, () => _state == AgentState.Connected && PeerSupportsFile && !FileIsBusy);
        CancelTransferCommand = new RelayCommand(CancelTransfer, () => FileIsBusy);
        BrowseSaveDirCommand = new RelayCommand(BrowseSaveDir);
        AddSharedFolderCommand = new RelayCommand(AddSharedFolder, () => SharedFolders.Count < 8);
        RenameSharedFolderCommand = new RelayCommand(RenameSharedFolder, () => SelectedSharedFolder is not null);
        RemoveSharedFolderCommand = new RelayCommand(RemoveSharedFolder, () => SelectedSharedFolder is not null);
        OpenSharedFolderCommand = new RelayCommand(OpenSharedFolder, () => SelectedSharedFolder is not null);
        RefreshSharedFoldersCommand = new RelayCommand(ReloadSharedFolders);
        RestoreAudioRouteCommand = new RelayCommand(RestoreAudioRoute);
        RefreshAudioDevicesCommand = new RelayCommand(ReloadAudioVirtualDevices);
        RestoreMicRouteCommand = new RelayCommand(RestoreMicRoute);
        RefreshMicDevicesCommand = new RelayCommand(ReloadMicDevices);
        ToggleNavCommand = new RelayCommand(() => IsNavCollapsed = !IsNavCollapsed);
        PushClipboardNowCommand = new RelayCommand(PushClipboardNow, () => _state == AgentState.Connected);
        SaveLanPairCodeCommand = new RelayCommand(SaveLanPairCode);
        RegenerateLanPairCodeCommand = new RelayCommand(RegenerateLanPairCode);
        ApplyLanPortCommand = new RelayCommand(ApplyLanPort);
        ForgetLanDeviceCommand = new RelayCommand(ForgetLanDevice, () => SelectedLanDevice is not null);
        ResetLanPairedDevicesCommand = new RelayCommand(ResetLanPairedDevices, () => LanPairedDevices.Count > 0);
        AddFirewallRuleCommand = new RelayCommand(AddFirewallRules);
        RemoveFirewallRuleCommand = new RelayCommand(RemoveFirewallRules);
        RefreshFirewallCommand = new RelayCommand(RefreshFirewall);
        CopyFirewallCommandsCommand = new RelayCommand(CopyFirewallCommands);

        _selectedDevice = _localSettings.DeviceName;
        _selectedConnectionMode = ConnectionModes.FirstOrDefault(m => m.Value == _localSettings.ConnectionMode)
                                  ?? ConnectionModes[0];
        _fileSaveDir = string.IsNullOrWhiteSpace(_localSettings.FileSaveDir) ? DefaultSaveDir : _localSettings.FileSaveDir;
        _audioBitrateKbps = Math.Clamp(_localSettings.AudioBitrateKbps, 96, 256);
        // 0.36.0 共享文件夹回显（配置唯一源=PC；手机端只读）
        _folderAllowOpenExecutable = _localSettings.FolderAllowOpenExecutable;
        ReloadSharedFolders();
        // 0.30.0 剪贴板开关回显（真正生效在 host 构造/Attach 时）
        _clipboardTextEnabled = _localSettings.ClipboardTextEnabled;
        _clipboardImageEnabled = _localSettings.ClipboardImageEnabled;
        _clipboardPushOnConnect = _localSettings.ClipboardPushOnConnect;
        _clipboardImageMaxKb = Math.Clamp(_localSettings.ClipboardImageMaxKb, 512, 4096);
        // 0.28.0：恢复上次选择的输出模式与虚拟设备（不触发切换——只回显设置；真正 Apply 在连接后）
        _audioDriverMode = string.Equals(_localSettings.AudioOutputMode, "driver", StringComparison.OrdinalIgnoreCase);
        // 0.33.0 麦克风：回显自动接管开关；端点下拉随后刷新
        _micTakeoverEnabled = _localSettings.MicAutoTakeover;
        // 0.37.0 局域网直连回显
        _lanServerEnabled = _localSettings.LanServerEnabled;
        _lanPairCodeEdit = _localSettings.LanPairCode;
        _lanPortEdit = _localSettings.LanPort.ToString();
        _lanDiscoveryEnabled = _localSettings.LanDiscoveryEnabled;
        ReloadHotkeys();
        _ = RefreshDevicesAsync();
        ReloadAudioVirtualDevices();
        ReloadMicDevices();
        AppendLog("SimpleTouch Agent UI 已就绪（托盘常驻，关闭窗口不退出）");
        if (_audioDriverMode)
            AppendLog("音频输出模式: 驱动（连接后手机开启音频时接管系统默认输出；停止/断开自动还原）");

        // 音频状态行 1s 轮询刷新（0.26.0；AudioStreamService.IsAvailable 探测首个访问略耗 ~ms，定时器内无感）
        var audioTimer = new System.Windows.Threading.DispatcherTimer { Interval = TimeSpan.FromSeconds(1) };
        audioTimer.Tick += (_, _) => { RefreshAudioStatus(); RefreshMicStatus(); };
        audioTimer.Start();
        RefreshAudioStatus();
        RefreshMicStatus();

        // 0.30.0 剪贴板状态行 1s 刷新（监听方式/当前内容摘要；host 无事件出口）
        var clipboardTimer = new System.Windows.Threading.DispatcherTimer { Interval = TimeSpan.FromSeconds(1) };
        clipboardTimer.Tick += (_, _) => RefreshClipboardStatus();
        clipboardTimer.Start();
        RefreshClipboardStatus();
        RefreshLan();
        RefreshFirewall();
    }

    // ===== 连接管理 =====

    private async Task RefreshDevicesAsync()
    {
        try
        {
            var names = await DeviceScanner.ListPairedDeviceNamesAsync();
            _ = _dispatcher.BeginInvoke(() =>
            {
                // 仅局域网模式：把已配对局域网设备名并入下拉（无蓝牙设备也可启动）
                var merged = names
                    .Concat(_localSettings.LanPairedDevices.Select(d => d.Name))
                    .Where(n => !string.IsNullOrWhiteSpace(n))
                    .Distinct(StringComparer.OrdinalIgnoreCase)
                    .ToList();
                Devices.Clear();
                foreach (var n in merged) Devices.Add(n);
                if (SelectedDevice is "" || !merged.Contains(SelectedDevice, StringComparer.OrdinalIgnoreCase))
                {
                    SelectedDevice = merged.Count > 0 ? merged[0] : "";
                }
                Raise(nameof(StartHint));
            });
        }
        catch (Exception ex)
        {
            Log.Error($"枚举已配对设备失败: {ex.Message}");
        }
    }

    private void RefreshDevices() => _ = RefreshDevicesAsync();

    private void Start()
    {
        if (IsBusy) return;
        if (string.IsNullOrWhiteSpace(SelectedDevice) && SelectedConnectionMode.Value != "lan") return;
        var device = SelectedDevice;
        var host = new AgentHost(device, ConfigDir);
        _host = host;
        host.StateChanged += (state, text) => _ = _dispatcher.BeginInvoke(() => OnStateChanged(state, text));
        host.PeerChanged += peer => _ = _dispatcher.BeginInvoke(() => OnPeerChanged(peer));
        host.TransferUpdated += p => _ = _dispatcher.BeginInvoke(() => OnTransferUpdated(p));
        // 0.30.0：剪贴板推送记录（触发方可能是事件线程/推送线程，统一切回 UI）
        host.ClipboardRecordChanged += r => _ = _dispatcher.BeginInvoke(() => OnClipboardRecord(r));
        // 0.37.0：局域网服务状态/设备簿变化
        host.LanChanged += () => _ = _dispatcher.BeginInvoke(RefreshLan);
        // 新 host 的剪贴板开关要跟随当前 UI 值（host 构造时读的是 settings.json，可能与内存态不一致）
        host.SetClipboardTextEnabled(ClipboardTextEnabled);
        host.SetClipboardImageEnabled(ClipboardImageEnabled);
        host.SetClipboardPushOnConnect(ClipboardPushOnConnect);
        host.SetClipboardImageMaxKb(ClipboardImageMaxKb);
        // 0.36.0：共享文件夹配置跟随 UI 内存态（host 构造时读 settings.json；此处兜底）
        host.SetSharedFolders(_localSettings.SharedFolders);
        host.SetFolderAllowOpenExecutable(FolderAllowOpenExecutable);
        // 0.33.0 麦克风设置跟随当前 UI 值（host 构造时读 settings.json）。
        // 下拉尚未刷新（null）时不要用 null 覆盖已持久化的指定端点；首项对象 Id=null 才表示自动识别。
        if (MicRenderDevice is not null) host.SetMicRenderDeviceId(MicRenderDevice.Id);
        if (MicCaptureDevice is not null) host.SetMicCaptureDeviceId(MicCaptureDevice.Id);
        host.SetMicAutoTakeover(MicTakeoverEnabled, false);
        host.RememberDevice(device);
        // 宿主随重连循环结束（Stop/取消）自释放；实例不可复用，下次 Start 新建
        _ = Task.Run(() => host.RunAsync(CancellationToken.None))
              .ContinueWith(_ => host.DisposeAsync(), TaskScheduler.Default);
        Log.Info($"[UI] 启动连接: {device}");
        RefreshLan();
    }

    private void Stop()
    {
        var host = _host;
        if (host is null) return;
        _host = null;
        Log.Info("[UI] 请求停止连接");
        host.Stop();
        _ = DisposeHostAsync(host);
        OnStateChanged(AgentState.Stopped, "已停止");
        OnPeerChanged(null);
        RefreshLan();
    }

    private static async Task DisposeHostAsync(AgentHost host)
    {
        try { await host.DisposeAsync(); } catch { /* 后台循环自行退出 */ }
    }

    // ===== 0.37.0 局域网直连 =====

    private void RefreshLan()
    {
        var host = _host;
        if (host is null)
        {
            _lanServerEnabled = _localSettings.LanServerEnabled;
            Raise(nameof(LanServerEnabled));
            LanStatusText = _localSettings.LanServerEnabled ? "未启动（启动连接后监听）" : "已关闭";
            var addresses = SimpleTouch.Core.Net.LanAddresses.GetLanIpv4();
            LanAddressesText = addresses.Count == 0
                ? "—"
                : string.Join(" / ", addresses.Select(a => $"{a}:{_localSettings.LanPort}"));
            LanPairCodeEdit = _localSettings.LanPairCode;
            LanPortEdit = _localSettings.LanPort.ToString();
            _lanDiscoveryEnabled = _localSettings.LanDiscoveryEnabled;
            Raise(nameof(LanDiscoveryEnabled));
            LanDiscoveryStatusText = _localSettings.LanDiscoveryEnabled
                ? "未启动（启动连接后监听）"
                : "已关闭";
            LanHintText = "手机首次配对时输入此配对码；配对成功后令牌自动保存。";
            RefreshLanRows(_localSettings.LanPairedDevices);
            return;
        }

        _lanServerEnabled = host.LanServerEnabled;
        Raise(nameof(LanServerEnabled));
        LanStatusText = host.LanStatusText;
        var hostAddresses = host.LanIpAddresses;
        LanAddressesText = hostAddresses.Count == 0
            ? "—"
            : string.Join(" / ", hostAddresses.Select(a => $"{a}:{host.LanPort}"));
        LanPairCodeEdit = host.LanPairCode;
        LanPortEdit = host.LanPort.ToString();
        _lanDiscoveryEnabled = host.Settings.LanDiscoveryEnabled;
        Raise(nameof(LanDiscoveryEnabled));
        LanDiscoveryStatusText = host.LanDiscoveryStatusText;
        LanHintText = host.LanListening
            ? "手机首次配对时输入此配对码；配对成功后令牌自动保存。"
            : "服务未监听：检查「启动连接」或端口占用。";
        RefreshLanRows(host.LanPairedDevices);
    }

    private void RefreshLanRows(IReadOnlyList<LanPairedDevice> devices)
    {
        LanPairedDevices.Clear();
        foreach (var d in devices)
        {
            LanPairedDevices.Add(new LanDeviceRow(
                d.DeviceId, d.Name, FormatLanTime(d.PairedAt), FormatLanTime(d.LastSeenAt)));
        }
        CommandManager.InvalidateRequerySuggested();
    }

    private static string FormatLanTime(long unixMs) =>
        unixMs <= 0 ? "—" : DateTimeOffset.FromUnixTimeMilliseconds(unixMs).LocalDateTime.ToString("MM-dd HH:mm");

    // ---- 0.37.0 P6 防火墙助手 ----

    private void RefreshFirewall()
    {
        _ = Task.Run(() =>
        {
            var status = WindowsFirewall.Query();
            _ = _dispatcher.BeginInvoke(() => FirewallStatusText = status.Display);
        });
    }

    private void AddFirewallRules()
    {
        if (WindowsFirewall.IsAdministrator())
        {
            var ok = WindowsFirewall.AddRules(out var message);
            FirewallStatusText = WindowsFirewall.Query().Display;
            MessageBox.Show(message, "SimpleTouch 防火墙", MessageBoxButton.OK,
                ok ? MessageBoxImage.Information : MessageBoxImage.Warning);
            return;
        }
        var started = WindowsFirewall.RequestElevatedAdd();
        MessageBox.Show(
            started ? "已请求管理员权限。请在 UAC 窗口确认，完成后点「刷新状态」。" : "未能启动提权（UAC 被取消或不可用）。",
            "SimpleTouch 防火墙", MessageBoxButton.OK,
            started ? MessageBoxImage.Information : MessageBoxImage.Warning);
        if (started) RefreshFirewallLater();
    }

    private void RemoveFirewallRules()
    {
        if (WindowsFirewall.IsAdministrator())
        {
            var ok = WindowsFirewall.RemoveRules(out var message);
            FirewallStatusText = WindowsFirewall.Query().Display;
            MessageBox.Show(message, "SimpleTouch 防火墙", MessageBoxButton.OK,
                ok ? MessageBoxImage.Information : MessageBoxImage.Warning);
            return;
        }
        var started = WindowsFirewall.RequestElevatedRemove();
        MessageBox.Show(
            started ? "已请求管理员权限。请在 UAC 窗口确认，完成后点「刷新状态」。" : "未能启动提权（UAC 被取消或不可用）。",
            "SimpleTouch 防火墙", MessageBoxButton.OK,
            started ? MessageBoxImage.Information : MessageBoxImage.Warning);
        if (started) RefreshFirewallLater();
    }

    private void RefreshFirewallLater()
    {
        var timer = new DispatcherTimer { Interval = TimeSpan.FromSeconds(2) };
        timer.Tick += (_, _) =>
        {
            timer.Stop();
            RefreshFirewall();
        };
        timer.Start();
    }

    private void CopyFirewallCommands()
    {
        try
        {
            System.Windows.Clipboard.SetText(WindowsFirewall.ManualCommands());
            MessageBox.Show("已复制两条 netsh 命令（管理员命令提示符中执行）。", "SimpleTouch 防火墙",
                MessageBoxButton.OK, MessageBoxImage.Information);
        }
        catch (Exception ex)
        {
            MessageBox.Show($"复制失败: {ex.Message}", "SimpleTouch 防火墙",
                MessageBoxButton.OK, MessageBoxImage.Warning);
        }
    }

    private void SaveLanPairCode()
    {
        var code = LanPairCodeEdit.Trim();
        if (!LanPairingCode.IsValid(code))
        {
            MessageBox.Show("配对码需 6–32 位 ASCII 字母/数字（区分大小写）。", "SimpleTouch",
                MessageBoxButton.OK, MessageBoxImage.Warning);
            return;
        }
        if (_host is not null) _host.SetLanPairCode(code);
        else { _localSettings.LanPairCode = code; _localSettings.Save(_settingsPath); }
        RefreshLan();
    }

    private void RegenerateLanPairCode()
    {
        var code = LanPairingCode.Generate();
        if (_host is not null) _host.SetLanPairCode(code);
        else { _localSettings.LanPairCode = code; _localSettings.Save(_settingsPath); }
        LanPairCodeEdit = code;
        RefreshLan();
    }

    private void ApplyLanPort()
    {
        if (!int.TryParse(LanPortEdit.Trim(), out var port) || port is < 1 or > 65535)
        {
            MessageBox.Show("端口需为 1–65535。", "SimpleTouch",
                MessageBoxButton.OK, MessageBoxImage.Warning);
            return;
        }
        if (_host is not null) _host.SetLanPort(port);
        else { _localSettings.LanPort = port; _localSettings.Save(_settingsPath); }
        RefreshLan();
    }

    private void ForgetLanDevice()
    {
        var selected = SelectedLanDevice;
        if (selected is null) return;
        if (_host is not null) _host.ForgetLanDevice(selected.DeviceId);
        else
        {
            _localSettings.LanPairedDevices =
                _localSettings.LanPairedDevices.Where(d => d.DeviceId != selected.DeviceId).ToList();
            _localSettings.Save(_settingsPath);
        }
        RefreshLan();
    }

    private void ResetLanPairedDevices()
    {
        if (MessageBox.Show("移除全部局域网已配对设备？手机需要重新输入配对码。", "SimpleTouch",
                MessageBoxButton.YesNo, MessageBoxImage.Warning) != MessageBoxResult.Yes) return;
        if (_host is not null) _host.ResetLanPairedDevices();
        else { _localSettings.LanPairedDevices = []; _localSettings.Save(_settingsPath); }
        RefreshLan();
    }

    private void OnStateChanged(AgentState state, string text)
    {
        _state = state;
        StatusText = text;
        Raise(nameof(IsBusy)); // CanExecute 经 CommandManager 自动重查
        Raise(nameof(StatusKind));
        if (state is not AgentState.Connected) PeerSupportsFile = false;
        CommandManager.InvalidateRequerySuggested();
        // 托盘气泡仅在状态转移时提示，退避循环内的重复状态不刷屏
        if (state == _lastNotifyState) return;
        switch (state)
        {
            case AgentState.Connected:
                TrayNotify?.Invoke("SimpleTouch", "设备已连接", false);
                break;
            case AgentState.Reconnecting when _lastNotifyState is AgentState.Connected or AgentState.Connecting:
                TrayNotify?.Invoke("SimpleTouch", "连接断开，正在自动重连…", true);
                break;
            case AgentState.Stopped:
                TrayNotify?.Invoke("SimpleTouch", "连接已停止", false);
                break;
        }
        _lastNotifyState = state;
    }

    private void OnPeerChanged(PeerInfo? peer)
    {
        if (peer is null)
        {
            PeerText = "—";
            CapsText = "—";
            ClipboardPeerText = "—";
            return;
        }
        PeerText = $"{peer.Name}（协议 v{peer.Version}）";
        // caps 门控展示（与 Android 侧惯例一致）：按能力点亮
        var c = peer.Caps;
        CapsText = string.Join("  ", new[]
        {
            $"文本直注 {((c & ProtocolConsts.CapsBits.TextInject) != 0 ? "✓" : "✗")}",
            $"剪贴板 {((c & ProtocolConsts.CapsBits.Clipboard) != 0 ? "✓" : "✗")}",
            $"宏 {((c & ProtocolConsts.CapsBits.Macros) != 0 ? "✓" : "✗")}",
            $"媒体键 {((c & ProtocolConsts.CapsBits.Consumer) != 0 ? "✓" : "✗")}",
            $"文件互传 {((c & ProtocolConsts.CapsBits.File) != 0 ? "✓" : "✗")}",
            $"快捷粘贴 {((c & ProtocolConsts.CapsBits.ClipboardPaste) != 0 ? "✓" : "✗")}",
        });
        PeerSupportsFile = (c & ProtocolConsts.CapsBits.File) != 0;
        // 0.30.0：图片同步以对端 caps.CLIPBOARD_IMAGE 门控（旧 APK 无此位 → 不推图）
        // 0.31.0：快捷粘贴以对端 caps.CLIPBOARD_PASTE 展示（旧 APK 不会发起）
        var textOk = (c & ProtocolConsts.CapsBits.Clipboard) != 0;
        var imageOk = (c & ProtocolConsts.CapsBits.ClipboardImage) != 0;
        var pasteOk = (c & ProtocolConsts.CapsBits.ClipboardPaste) != 0;
        ClipboardPeerText = $"对端剪贴板: 文本 {(textOk ? "✓" : "✗")} · 图片 {(imageOk ? "✓" : "✗")}"
                            + $" · 快捷粘贴 {(pasteOk ? "✓" : "✗")}"
                            + (imageOk ? "" : "（旧版 App 不支持图片同步）")
                            + (pasteOk ? "" : "（旧版 App 不支持快捷粘贴）");
        CommandManager.InvalidateRequerySuggested();
    }

    // ===== 诊断 / 修复（输出经 Log.Emitted 落入日志页） =====

    private void Diagnose()
    {
        var device = SelectedDevice;
        _ = Task.Run(async () =>
        {
            Log.Info($"[UI] 运行诊断: {device}");
            try { await DeviceDiagnostics.DumpAsync(device, ProtocolConsts.RfcommServiceUuid, CancellationToken.None); }
            catch (Exception ex) { Log.Error($"诊断失败: {ex.Message}"); }
        });
    }

    private void Repair()
    {
        var device = SelectedDevice;
        if (MessageBoxResult.OK != MessageBox.Show(
                "重新配对流程：① 平板端先删除本机配对（如未删）② 保持平板蓝牙设置页打开 ③ App 保持监听中。\n\n确认开始？（期间平板会弹出配对确认）",
                "SimpleTouch 重新配对", MessageBoxButton.OKCancel, MessageBoxImage.Information))
        {
            return;
        }
        _ = Task.Run(async () =>
        {
            Log.Info("[UI] 开始重新配对流程");
            try
            {
                var ok = await RepairFlow.RunAsync(device, CancellationToken.None);
                Log.Info(ok ? "重新配对成功，SimpleTouch 服务已进入配对缓存" : "重新配对未能缓存 SimpleTouch 服务");
            }
            catch (Exception ex)
            {
                Log.Error($"重新配对失败: {ex.Message}");
            }
        });
    }

    // ===== 文件互传（0.8.0）=====

    private void SendFile()
    {
        var host = _host;
        if (host is null || _state != AgentState.Connected) return;
        // 文件选择框须在 UI（STA）线程弹出，后续传输在后台跑
        var dialog = new OpenFileDialog { Title = "选择要发送到手机的文件", Filter = "所有文件|*.*" };
        if (dialog.ShowDialog() != true) return;
        var path = dialog.FileName;
        _ = Task.Run(async () =>
        {
            try
            {
                Log.Info($"[UI] 发送文件: {path}");
                await host.SendFileAsync(path); // 终态经 TransferUpdated 呈现
            }
            catch (Exception ex)
            {
                Log.Error($"[UI] 发送失败: {ex.Message}");
            }
        });
    }

    private void CancelTransfer()
    {
        var host = _host;
        if (host is null) return;
        Log.Info("[UI] 请求取消文件传输");
        host.CancelFileTransfer();
    }

    private void BrowseSaveDir()
    {
        using var dialog = new System.Windows.Forms.FolderBrowserDialog
        {
            Description = "选择手机发来文件的保存目录",
            ShowNewFolderButton = true,
        };
        if (dialog.ShowDialog() != System.Windows.Forms.DialogResult.OK) return;
        FileSaveDir = dialog.SelectedPath;
        Log.Info($"[UI] 文件接收保存目录: {FileSaveDir}");
    }

    // ===== 0.36.0 共享文件夹（PC 唯一配置源；手机端只读） =====

    /// <summary>按当前内存配置重建列表（可用性状态实时探测）。</summary>
    private void ReloadSharedFolders()
    {
        var previousId = SelectedSharedFolder?.Id;
        SharedFolders.Clear();
        foreach (var folder in _localSettings.SharedFolders)
            SharedFolders.Add(ToRow(folder));
        SelectedSharedFolder = SharedFolders.FirstOrDefault(r => r.Id == previousId)
                               ?? SharedFolders.FirstOrDefault();
        CommandManager.InvalidateRequerySuggested();
    }

    private static SharedFolderRow ToRow(SharedFolderSetting folder) => new(
        folder.Id, folder.Name, folder.Path,
        Directory.Exists(folder.Path) ? "可用" : "目录不可用");

    /// <summary>统一落点：清洗 → 内存/磁盘（连接中走 host 即时推送 SYNC）→ 列表刷新。</summary>
    private void ApplySharedFolders(List<SharedFolderSetting> items)
    {
        var sanitized = FolderConfigSanitizer.Sanitize(items);
        _localSettings.SharedFolders = sanitized;
        if (_host is not null) _host.SetSharedFolders(sanitized);
        else _localSettings.Save(_settingsPath);
        ReloadSharedFolders();
    }

    private void AddSharedFolder()
    {
        if (SharedFolders.Count >= 8)
        {
            MessageBox.Show("最多配置 8 个共享文件夹。", "共享文件夹", MessageBoxButton.OK, MessageBoxImage.Information);
            return;
        }
        using var dialog = new System.Windows.Forms.FolderBrowserDialog
        {
            Description = "选择要在手机画布上显示的 PC 文件夹（只读）",
            ShowNewFolderButton = true,
        };
        if (dialog.ShowDialog() != System.Windows.Forms.DialogResult.OK) return;
        var path = FolderIdentity.NormalizeRootPath(dialog.SelectedPath);
        if (_localSettings.SharedFolders.Any(f => string.Equals(
                FolderIdentity.NormalizeRootPath(f.Path), path, StringComparison.OrdinalIgnoreCase)))
        {
            MessageBox.Show("该目录已在共享列表中。", "共享文件夹", MessageBoxButton.OK, MessageBoxImage.Information);
            return;
        }
        string name;
        try { name = new DirectoryInfo(path).Name; } catch { name = path; }
        if (string.IsNullOrWhiteSpace(name)) name = path;
        var list = _localSettings.SharedFolders
            .Select(f => new SharedFolderSetting { Id = f.Id, Name = f.Name, Path = f.Path })
            .ToList();
        list.Add(new SharedFolderSetting { Path = path, Name = name });
        ApplySharedFolders(list);
        Log.Info($"[UI] 共享文件夹添加: {path}");
    }

    private void RenameSharedFolder()
    {
        var row = SelectedSharedFolder;
        if (row is null) return;
        var name = PromptText("重命名共享文件夹", "手机端显示名称（为空则使用目录名）", row.Name);
        if (name is null) return;
        var list = _localSettings.SharedFolders
            .Select(f => new SharedFolderSetting
            {
                Id = f.Id,
                Name = f.Id == row.Id ? name.Trim() : f.Name,
                Path = f.Path,
            })
            .ToList();
        ApplySharedFolders(list);
        Log.Info($"[UI] 共享文件夹重命名: {row.Path} → {name.Trim()}");
    }

    private void RemoveSharedFolder()
    {
        var row = SelectedSharedFolder;
        if (row is null) return;
        if (MessageBox.Show($"从共享列表中移除「{row.Name}」？\n（不会删除 PC 上的目录）", "共享文件夹",
                MessageBoxButton.YesNo, MessageBoxImage.Question) != MessageBoxResult.Yes)
            return;
        var list = _localSettings.SharedFolders
            .Where(f => f.Id != row.Id)
            .Select(f => new SharedFolderSetting { Id = f.Id, Name = f.Name, Path = f.Path })
            .ToList();
        ApplySharedFolders(list);
        Log.Info($"[UI] 共享文件夹移除: {row.Path}");
    }

    private void OpenSharedFolder()
    {
        var row = SelectedSharedFolder;
        if (row is null) return;
        if (!Directory.Exists(row.Path))
        {
            MessageBox.Show("目录不存在（磁盘可能已移除）。", "共享文件夹", MessageBoxButton.OK, MessageBoxImage.Warning);
            return;
        }
        try
        {
            Process.Start(new ProcessStartInfo("explorer.exe", $"\"{row.Path}\"") { UseShellExecute = true });
        }
        catch (Exception ex)
        {
            MessageBox.Show($"打开目录失败：{ex.Message}", "共享文件夹", MessageBoxButton.OK, MessageBoxImage.Warning);
        }
    }

    /// <summary>轻量文本输入对话框（零外部包；共享文件夹重命名用）。取消/关闭返回 null。</summary>
    private static string? PromptText(string title, string label, string initial)
    {
        var dialog = new Window
        {
            Title = title,
            Width = 440,
            Height = 180,
            WindowStartupLocation = WindowStartupLocation.CenterOwner,
            ResizeMode = ResizeMode.NoResize,
            ShowInTaskbar = false,
        };
        if (Application.Current?.MainWindow is { IsVisible: true } owner) dialog.Owner = owner;
        var panel = new System.Windows.Controls.StackPanel { Margin = new Thickness(16) };
        panel.Children.Add(new System.Windows.Controls.TextBlock
        {
            Text = label,
            Margin = new Thickness(0, 0, 0, 7),
            TextWrapping = TextWrapping.Wrap,
        });
        var box = new System.Windows.Controls.TextBox { Text = initial };
        panel.Children.Add(box);
        var buttons = new System.Windows.Controls.StackPanel
        {
            Orientation = System.Windows.Controls.Orientation.Horizontal,
            HorizontalAlignment = System.Windows.HorizontalAlignment.Right,
            Margin = new Thickness(0, 14, 0, 0),
        };
        var ok = new System.Windows.Controls.Button
        {
            Content = "确定", IsDefault = true, MinWidth = 80, Margin = new Thickness(0, 0, 8, 0),
        };
        var cancel = new System.Windows.Controls.Button { Content = "取消", IsCancel = true, MinWidth = 80 };
        ok.Click += (_, _) => dialog.DialogResult = true;
        cancel.Click += (_, _) => dialog.DialogResult = false;
        buttons.Children.Add(ok);
        buttons.Children.Add(cancel);
        panel.Children.Add(buttons);
        dialog.Content = panel;
        dialog.Loaded += (_, _) => { box.Focus(); box.SelectAll(); };
        return dialog.ShowDialog() == true ? box.Text : null;
    }

    private void OnTransferUpdated(FileTransferProgress p)
    {
        _lastTransfer = p;
        FileProgress = p.TotalBytes > 0 ? Math.Min(100.0, 100.0 * p.BytesDone / p.TotalBytes) : 0;
        var direction = p.Direction == FileTransferDirection.Send ? "发送到手机" : "从手机接收";
        var stateText = p.State switch
        {
            FileTransferState.WaitingAccept => "等待对端应答…",
            FileTransferState.Active => "传输中",
            FileTransferState.Completed => "完成 ✓（SHA-256 校验通过）",
            FileTransferState.Failed => $"失败 ✗（{p.Error}）",
            FileTransferState.Cancelled => $"已取消（{p.Error}）",
            _ => p.State.ToString(),
        };
        FileTransferText = $"[{direction}] {p.FileName} — {stateText} {FormatBytes(p.BytesDone)}/{FormatBytes(p.TotalBytes)}";
        Raise(nameof(FileIsBusy));
        CommandManager.InvalidateRequerySuggested();

        // 终态：历史行 + 气泡（窗口可能收在托盘）
        switch (p.State)
        {
            case FileTransferState.Completed:
                FileHistory.Insert(0, new FileHistoryRow(
                    DateTime.Now.ToString("HH:mm:ss"),
                    p.Direction == FileTransferDirection.Send ? "发出" : "收到",
                    p.FileName,
                    FormatBytes(p.TotalBytes),
                    "完成 ✓"));
                while (FileHistory.Count > 100) FileHistory.RemoveAt(FileHistory.Count - 1);
                TrayNotify?.Invoke("文件互传", $"{(p.Direction == FileTransferDirection.Send ? "已发送" : "已接收")}: {p.FileName}", false);
                break;
            case FileTransferState.Failed or FileTransferState.Cancelled:
                FileHistory.Insert(0, new FileHistoryRow(
                    DateTime.Now.ToString("HH:mm:ss"),
                    p.Direction == FileTransferDirection.Send ? "发出" : "收到",
                    p.FileName,
                    FormatBytes(p.TotalBytes),
                    $"{(p.State == FileTransferState.Failed ? "失败" : "取消")}（{p.Error}）"));
                while (FileHistory.Count > 100) FileHistory.RemoveAt(FileHistory.Count - 1);
                TrayNotify?.Invoke("文件互传", $"{p.FileName} 传输未完成: {p.Error}", true);
                break;
        }
    }

    private static string FormatBytes(long bytes) => bytes switch
    {
        >= 1 << 20 => $"{bytes / (double)(1 << 20):0.##} MB",
        >= 1 << 10 => $"{bytes / (double)(1 << 10):0.#} KB",
        _ => $"{bytes} B",
    };

    // ===== 0.30.0 剪贴板页 =====

    private void OnClipboardRecord(ClipboardPushRecord r)
    {
        var kind = r.Kind == ClipboardKind.Image ? "图片" : "文本";
        var size = r.Kind == ClipboardKind.Image
            ? $"{r.Width}×{r.Height} · {FormatBytes(r.ImageBytes)}"
            : $"{r.TextChars} 字符";
        var state = r.State switch
        {
            ClipboardPushState.Pending => "待发送",
            ClipboardPushState.Sent => "已发出（等确认）",
            ClipboardPushState.Delivered => "已送达 ✓",
            ClipboardPushState.Failed => "失败 ✗",
            _ => r.State.ToString(),
        };
        var row = new ClipboardPushRow(r.Seq, r.Time.ToString("HH:mm:ss"), kind, size, state, r.Detail ?? "");
        // 同一推送（同 Seq）状态变化 → 原位替换，避免表格里重复行
        var existing = ClipboardPushes.FirstOrDefault(x => x.Seq == r.Seq);
        if (existing is not null)
        {
            ClipboardPushes[ClipboardPushes.IndexOf(existing)] = row;
            return;
        }
        ClipboardPushes.Insert(0, row);
        while (ClipboardPushes.Count > ClipboardSyncService.MaxRecords)
            ClipboardPushes.RemoveAt(ClipboardPushes.Count - 1);
    }

    private void PushClipboardNow()
    {
        var host = _host;
        if (host is null) return;
        if (!host.PushClipboardNow())
            Log.Warn("[UI] 立即推送跳过：当前 PC 剪贴板无文本/图片");
        else
            Log.Info("[UI] 请求立即推送当前剪贴板");
    }

    /// <summary>剪贴板状态行刷新（1s 定时器）：监听方式 + 当前内容摘要 + 对端能力。</summary>
    private void RefreshClipboardStatus()
    {
        var host = _host;
        if (host is null)
        {
            ClipboardMonitorText = "监听未启动（未连接）";
            ClipboardCurrentText = "—";
            return;
        }
        ClipboardMonitorText = host.ClipboardMonitorMode switch
        {
            "event" => "监听方式: 事件驱动（WM_CLIPBOARDUPDATE，延迟 <100ms）",
            "poll" => "监听方式: 降级轮询 250ms（消息窗口创建失败）",
            _ => "监听方式: 未启动",
        };
        try
        {
            // 读当前剪贴板摘要（经 host 的同一个 WindowsClipboard 实例；不另建实例——
            // WindowsClipboard 的 WndProc 分发是进程级静态挂接，多实例会互相顶掉）
            var snapshot = host.ReadClipboardSnapshot();
            ClipboardCurrentText = snapshot.Kind switch
            {
                ClipboardKind.Text => $"当前剪贴板: 文本 {snapshot.Text?.Length ?? 0} 字符",
                ClipboardKind.Image => $"当前剪贴板: 图片 {snapshot.Width}×{snapshot.Height} · {FormatBytes(snapshot.Png?.Length ?? 0)}",
                _ => "当前剪贴板: 无文本/图片内容",
            };
        }
        catch
        {
            // 剪贴板被占用等瞬时失败：保留上次摘要
        }
    }

    // ===== 设置页 =====

    private void ReloadHotkeys()
    {
        _host?.ReloadHotkeys();
        try
        {
            var map = HotkeyMap.LoadOrCreate(Path.Combine(ConfigDir, "hotkeys.json"));
            Hotkeys.Clear();
            foreach (var (id, def) in map.OrderBy(kv => kv.Key))
                Hotkeys.Add(new HotkeyRow(
                    $"0x{id:X4}",
                    def.Name,
                    $"0x{def.Vk:X2}",
                    ModsText(def.Mods),
                    $"{def.HoldMs}ms"));
        }
        catch (Exception ex)
        {
            Log.Error($"hotkeys.json 读取失败: {ex.Message}");
        }
    }

    private static string ModsText(byte mods)
    {
        if (mods == 0) return "—";
        var parts = new List<string>();
        if ((mods & ProtocolConsts.KeyMods.Shift) != 0) parts.Add("Shift");
        if ((mods & ProtocolConsts.KeyMods.Ctrl) != 0) parts.Add("Ctrl");
        if ((mods & ProtocolConsts.KeyMods.Alt) != 0) parts.Add("Alt");
        if ((mods & ProtocolConsts.KeyMods.Meta) != 0) parts.Add("Win");
        return string.Join("+", parts);
    }

    private void OpenConfigFolder()
    {
        Directory.CreateDirectory(ConfigDir);
        Process.Start("explorer.exe", ConfigDir);
    }

    // ===== 日志页 =====

    private void AppendLog(string line)
    {
        LogLines.Add(line);
        while (LogLines.Count > 1000) LogLines.RemoveAt(0);
    }
}
