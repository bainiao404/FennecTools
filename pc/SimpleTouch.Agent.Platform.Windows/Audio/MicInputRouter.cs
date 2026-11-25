using System.Text.Json;
using SimpleTouch.Core;

namespace SimpleTouch.Platform.Windows.Audio;

/// <summary>麦克风默认录音接管失败（带可读原因，供手机 MIC_STOP(2) 日志与 PC UI 状态行）。</summary>
public sealed class MicRouteException(string message) : Exception(message);

/// <summary>0.33.0 麦克风默认录音路由状态（崩溃自恢复依据；与 AudioRouteState 同模式、录音侧）。</summary>
public sealed class MicRouteState
{
    public bool Applied { get; set; }
    public string PreviousCaptureId { get; set; } = "";
    public string PreviousCaptureName { get; set; } = "";
    public string VirtualCaptureId { get; set; } = "";
    public string VirtualCaptureName { get; set; } = "";
    public DateTime AppliedAt { get; set; }

    private static readonly JsonSerializerOptions JsonOpts = new() { WriteIndented = true };

    public static MicRouteState? LoadOrNull(string path)
    {
        try
        {
            if (!File.Exists(path)) return null;
            var state = JsonSerializer.Deserialize<MicRouteState>(File.ReadAllText(path), JsonOpts);
            if (state is null || !state.Applied || string.IsNullOrWhiteSpace(state.VirtualCaptureId)) return null;
            return state;
        }
        catch (Exception)
        {
            return null;
        }
    }

    public void Save(string path)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        File.WriteAllText(path, JsonSerializer.Serialize(this, JsonOpts));
    }

    public static void Delete(string path)
    {
        try
        {
            if (File.Exists(path)) File.Delete(path);
        }
        catch (Exception ex)
        {
            Log.Warn($"删除麦克风路由状态文件失败: {ex.Message}");
        }
    }
}

/// <summary>
/// 0.33.0 麦克风默认录音设备接管编排（复刻 AudioOutputRouter 三态设计）：
/// ① 接管前写 route-state-mic.json（previous/virtual 双 id + applied=true）——进程被杀可自恢复；
/// ② 还原只在当前默认仍是虚拟录音端点时切回（用户中途手动改动 → 不抢回，只清状态文件）；
/// ③ 停流/断线/退出/异常都还原；崩溃后启动期 RecoverStaleRoute 复原。
/// 决策逻辑抽为纯静态函数供单测。**接管失败不阻断流送**（应用仍可手动选虚拟录音端点）。
/// </summary>
public sealed class MicInputRouter
{
    private readonly string _statePath;
    private readonly object _gate = new();
    private MicRouteState? _active;
    private AudioEndpointInfo? _appliedEndpoint;

    public MicInputRouter(string statePath) => _statePath = statePath;

    public bool IsApplied
    {
        get { lock (_gate) { return _active?.Applied == true; } }
    }

    public AudioEndpointInfo? AppliedEndpoint
    {
        get { lock (_gate) { return _appliedEndpoint; } }
    }

    public string? LastError { get; private set; }

    /// <summary>
    /// 接管系统默认录音设备到虚拟录音端点。返回 false = 未切换（如已是该端点或接口不可用）；
    /// 接口不可用/切换失败抛 <see cref="MicRouteException"/>，但调用方应继续流送并提示手动选择。
    /// </summary>
    public bool Apply(AudioEndpointInfo captureEndpoint)
    {
        lock (_gate)
        {
            var currentDefaultId = AudioEndpointManager.GetDefaultCaptureId();
            if (string.Equals(currentDefaultId, captureEndpoint.Id, StringComparison.OrdinalIgnoreCase))
            {
                // 默认本来就是虚拟录音端点：不写状态文件（退出时不能改用户配置）
                _appliedEndpoint = captureEndpoint;
                _active = new MicRouteState
                {
                    Applied = true,
                    PreviousCaptureId = "",
                    VirtualCaptureId = captureEndpoint.Id,
                    VirtualCaptureName = captureEndpoint.DisplayName,
                    AppliedAt = DateTime.Now,
                };
                LastError = null;
                Log.Info($"麦克风: 系统默认录音已是虚拟端点 {captureEndpoint.DisplayName}，无需切换");
                return false;
            }

            var state = new MicRouteState
            {
                Applied = true,
                PreviousCaptureId = currentDefaultId ?? "",
                VirtualCaptureId = captureEndpoint.Id,
                VirtualCaptureName = captureEndpoint.DisplayName,
                AppliedAt = DateTime.Now,
            };
            // 先落盘再切换（崩溃自恢复）
            state.Save(_statePath);

            if (!AudioEndpointManager.TrySetDefaultCapture(captureEndpoint.Id))
            {
                MicRouteState.Delete(_statePath);
                LastError = "切换默认录音设备失败（未公开的系统接口不可用）";
                throw new MicRouteException(LastError);
            }

            _active = state;
            _appliedEndpoint = captureEndpoint;
            LastError = null;
            Log.Info($"麦克风: 默认录音 → {captureEndpoint.DisplayName}");
            return true;
        }
    }

    /// <summary>还原默认录音（幂等）。返回是否真的切换了系统默认设备。</summary>
    public bool Restore()
    {
        lock (_gate)
        {
            var state = _active;
            _active = null;
            _appliedEndpoint = null;
            if (state is null || string.IsNullOrWhiteSpace(state.PreviousCaptureId)) return false;

            var currentDefaultId = AudioEndpointManager.GetDefaultCaptureId();
            if (!ShouldRestore(currentDefaultId, state))
            {
                Log.Info("麦克风: 当前默认录音已不是虚拟端点（用户已手动改动），只清理状态文件");
                MicRouteState.Delete(_statePath);
                return false;
            }

            var ok = AudioEndpointManager.TrySetDefaultCapture(state.PreviousCaptureId);
            if (ok)
            {
                MicRouteState.Delete(_statePath);
                Log.Info("麦克风: 已还原默认录音设备");
            }
            else
            {
                Log.Warn("麦克风: 还原默认录音失败（状态文件保留，重启 Agent 或点「立即还原」重试）");
            }
            return ok;
        }
    }

    /// <summary>崩溃自恢复（Agent 启动期调用）。</summary>
    public bool RecoverStaleRoute()
    {
        var state = MicRouteState.LoadOrNull(_statePath);
        if (state is null) return false;

        var currentDefaultId = AudioEndpointManager.GetDefaultCaptureId();
        if (!ShouldRecover(currentDefaultId, state))
        {
            MicRouteState.Delete(_statePath);
            Log.Info("麦克风: 上次接管状态已过期（默认录音已被改动），已清理状态文件");
            return false;
        }
        if (string.IsNullOrWhiteSpace(state.PreviousCaptureId))
        {
            MicRouteState.Delete(_statePath);
            return false;
        }

        var ok = AudioEndpointManager.TrySetDefaultCapture(state.PreviousCaptureId);
        if (ok)
        {
            MicRouteState.Delete(_statePath);
            Log.Info("麦克风: 检测到上次接管未恢复，已还原默认录音设备");
        }
        else
        {
            Log.Warn("麦克风: 上次接管自恢复切换失败（状态文件保留，可手动在声音设置中改回）");
        }
        return ok;
    }

    // ---------- 纯决策函数（单测主入口） ----------

    public static bool ShouldRestore(string? currentDefaultId, MicRouteState state)
    {
        if (state is null || !state.Applied) return false;
        if (string.IsNullOrWhiteSpace(state.PreviousCaptureId)) return false;
        return string.Equals(currentDefaultId, state.VirtualCaptureId, StringComparison.OrdinalIgnoreCase);
    }

    public static bool ShouldRecover(string? currentDefaultId, MicRouteState state) =>
        ShouldRestore(currentDefaultId, state);
}