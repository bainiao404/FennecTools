using System.Text.Json;
using SimpleTouch.Core;

namespace SimpleTouch.Platform.Windows.Audio;

/// <summary>音频输出路由模式（PC 端设置页选择；手机端不感知，协议 v1.7 零变更）。</summary>
public enum AudioOutputMode
{
    /// <summary>镜像模式（0.26.0 默认）：采集默认渲染端点混音，PC 扬声器照常出声。</summary>
    Mirror = 0,

    /// <summary>驱动模式（0.28.0）：把系统默认输出切到第三方虚拟声卡，PC 扬声器静音，声音只走手机。</summary>
    Driver = 1,
}

/// <summary>驱动模式路由失败（带可读原因，供 UI 状态行与 AUDIO_STOP(2) 日志）。</summary>
public sealed class AudioRouteException(string message) : Exception(message);

/// <summary>输出模式与 settings 字符串的互转（纯函数；未知值一律按镜像处理，旧配置零扰动）。</summary>
public static class AudioOutputModes
{
    public const string MirrorValue = "mirror";
    public const string DriverValue = "driver";

    public static AudioOutputMode Parse(string? value) =>
        string.Equals(value, DriverValue, StringComparison.OrdinalIgnoreCase)
            ? AudioOutputMode.Driver
            : AudioOutputMode.Mirror;

    public static string ToSettingsValue(AudioOutputMode mode) =>
        mode == AudioOutputMode.Driver ? DriverValue : MirrorValue;
}

/// <summary>路由状态持久化快照（崩溃自恢复依据）。</summary>
public sealed class AudioRouteState
{
    public bool Applied { get; set; }
    public string PreviousDeviceId { get; set; } = "";
    public string PreviousDeviceName { get; set; } = "";
    public string VirtualDeviceId { get; set; } = "";
    public string VirtualDeviceName { get; set; } = "";
    public DateTime AppliedAt { get; set; }

    private static readonly JsonSerializerOptions JsonOpts = new() { WriteIndented = true };

    public static AudioRouteState? LoadOrNull(string path)
    {
        try
        {
            if (!File.Exists(path)) return null;
            var state = JsonSerializer.Deserialize<AudioRouteState>(File.ReadAllText(path), JsonOpts);
            // 损坏/半写文件容忍：字段缺失按未应用处理（绝不因状态文件导致启动失败）
            if (state is null || !state.Applied || string.IsNullOrWhiteSpace(state.VirtualDeviceId)) return null;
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
            Log.Warn($"删除路由状态文件失败: {ex.Message}");
        }
    }
}

/// <summary>
/// 0.28.0 驱动模式路由编排：接管系统默认渲染端点到虚拟声卡 / 还原 / 崩溃自恢复。
///
/// 三态设计（防止「PC 一直静音」）：
/// ① 接管前写 route-state.json（previous/virtual 双 id + applied=true）——进程被杀也能在下次启动复原；
/// ② 还原时**只在当前默认仍是虚拟端点时**切回（用户中途手动改了默认设备 → 不抢回，只清理状态文件）；
/// ③ 文件互传挂起（SUSPENDED）**不**还原（临时暂停；还原会让 PC 扬声器突然出声）；
///    只有 REQ(off)/会话结束/退出/异常/模式改动才还原。
///
/// 决策逻辑全部抽为纯静态函数（<see cref="ShouldRestore"/> / <see cref="ShouldRecover"/> / …），
/// 纯逻辑单测无需真实音频硬件。
/// </summary>
public sealed class AudioOutputRouter
{
    private readonly string _statePath;
    private readonly object _gate = new();
    private AudioRouteState? _active; // 内存态（本次进程已接管）

    public AudioOutputRouter(string statePath)
    {
        _statePath = statePath;
    }

    /// <summary>当前是否处于「已接管系统默认输出」状态（UI/日志用）。</summary>
    public bool IsApplied
    {
        get { lock (_gate) { return _active?.Applied == true; } }
    }

    /// <summary>当前接管的虚拟端点（未接管返回 null）。</summary>
    public AudioEndpointInfo? AppliedVirtualEndpoint
    {
        get { lock (_gate) { return _appliedEndpoint; } }
    }

    private AudioEndpointInfo? _appliedEndpoint;

    /// <summary>本次进程最近一次路由错误（UI 状态行展示；成功后清空）。</summary>
    public string? LastError { get; private set; }

    /// <summary>
    /// 应用路由模式，返回**采集端点 id**（null = 用系统默认端点，即镜像模式语义）。
    /// 驱动模式失败抛 <see cref="AudioRouteException"/>（调用方回 AUDIO_STOP(2)）。
    /// </summary>
    public string? Apply(AudioOutputMode mode, string? preferredVirtualId)
    {
        lock (_gate)
        {
            if (mode == AudioOutputMode.Mirror)
            {
                LastError = null;
                return null;
            }

            var endpoints = AudioEndpointManager.ListRenderEndpoints();
            var virtualEndpoint = AudioEndpointManager.SelectVirtualEndpoint(endpoints, preferredVirtualId)
                                 ?? throw new AudioRouteException("未检测到虚拟声卡（请安装 VB-CABLE / Virtual Audio Cable / VoiceMeeter，或在设置页手动指定设备）");

            var currentDefaultId = AudioEndpointManager.GetDefaultRenderId();
            var currentDefault = endpoints.FirstOrDefault(e => e.Id == currentDefaultId);

            if (string.Equals(currentDefaultId, virtualEndpoint.Id, StringComparison.OrdinalIgnoreCase))
            {
                // 已经是虚拟端点（用户本来就选它）：不写状态文件——退出时不该把用户的默认改成别的
                _appliedEndpoint = virtualEndpoint;
                _active = new AudioRouteState
                {
                    Applied = true,
                    PreviousDeviceId = "", // 空 = 无需还原
                    VirtualDeviceId = virtualEndpoint.Id,
                    VirtualDeviceName = virtualEndpoint.DisplayName,
                    AppliedAt = DateTime.Now,
                };
                LastError = null;
                Log.Info($"驱动模式: 系统默认输出已是虚拟声卡 {virtualEndpoint.DisplayName}，无需切换");
                return virtualEndpoint.Id;
            }

            var state = new AudioRouteState
            {
                Applied = true,
                PreviousDeviceId = currentDefaultId ?? "",
                PreviousDeviceName = currentDefault?.DisplayName ?? "",
                VirtualDeviceId = virtualEndpoint.Id,
                VirtualDeviceName = virtualEndpoint.DisplayName,
                AppliedAt = DateTime.Now,
            };
            // 先落盘再切换：切换后进程若被杀，下次启动仍能自恢复
            state.Save(_statePath);

            if (!AudioEndpointManager.TrySetDefaultRender(virtualEndpoint.Id))
            {
                AudioRouteState.Delete(_statePath);
                LastError = "切换默认输出失败（未公开的系统接口不可用）";
                throw new AudioRouteException(LastError);
            }

            _active = state;
            _appliedEndpoint = virtualEndpoint;
            LastError = null;
            Log.Info($"驱动模式: 默认输出 → {virtualEndpoint.DisplayName}（原: {(string.IsNullOrEmpty(state.PreviousDeviceName) ? state.PreviousDeviceId : state.PreviousDeviceName)}）");
            return virtualEndpoint.Id;
        }
    }

    /// <summary>还原默认输出（幂等；未接管直接返回）。返回是否真的切换了系统默认设备。</summary>
    public bool Restore()
    {
        lock (_gate)
        {
            var state = _active;
            _active = null;
            _appliedEndpoint = null;
            if (state is null || string.IsNullOrWhiteSpace(state.PreviousDeviceId)) return false;

            var currentDefaultId = AudioEndpointManager.GetDefaultRenderId();
            if (!ShouldRestore(currentDefaultId, state))
            {
                Log.Info("驱动模式: 当前默认输出已不是虚拟声卡（用户已手动改动），只清理状态文件");
                AudioRouteState.Delete(_statePath);
                return false;
            }

            var ok = AudioEndpointManager.TrySetDefaultRender(state.PreviousDeviceId);
            if (ok)
            {
                AudioRouteState.Delete(_statePath);
                Log.Info($"驱动模式: 已还原默认输出 → {(string.IsNullOrEmpty(state.PreviousDeviceName) ? state.PreviousDeviceId : state.PreviousDeviceName)}");
            }
            else
            {
                // 保留状态文件：下次启动/手动「立即还原」再试
                Log.Warn("驱动模式: 还原默认输出失败（状态文件保留，重启 Agent 或点「立即还原」重试）");
            }
            return ok;
        }
    }

    /// <summary>
    /// 崩溃自恢复（Agent 启动期调用）：上次进程留下 applied 状态 → 若当前默认仍是虚拟端点则还原，
    /// 否则只清理文件。返回是否执行了还原切换。
    /// </summary>
    public bool RecoverStaleRoute()
    {
        var state = AudioRouteState.LoadOrNull(_statePath);
        if (state is null) return false;

        var currentDefaultId = AudioEndpointManager.GetDefaultRenderId();
        if (!ShouldRecover(currentDefaultId, state))
        {
            AudioRouteState.Delete(_statePath);
            Log.Info("驱动模式: 上次接管状态已过期（默认输出已被改动），已清理状态文件");
            return false;
        }

        if (string.IsNullOrWhiteSpace(state.PreviousDeviceId))
        {
            // 接管时默认本来就是虚拟端点：无可还原，直接清理
            AudioRouteState.Delete(_statePath);
            return false;
        }

        var ok = AudioEndpointManager.TrySetDefaultRender(state.PreviousDeviceId);
        if (ok)
        {
            AudioRouteState.Delete(_statePath);
            Log.Info($"驱动模式: 检测到上次驱动模式未恢复，已还原默认输出 → {(string.IsNullOrEmpty(state.PreviousDeviceName) ? state.PreviousDeviceId : state.PreviousDeviceName)}");
        }
        else
        {
            Log.Warn("驱动模式: 上次接管的自恢复切换失败（状态文件保留，可点「立即还原」或手动在声音设置中改回）");
        }
        return ok;
    }

    /// <summary>驱动模式可用性预检（UI 状态行/握手日志用；不改变任何系统状态）。</summary>
    public (bool Available, string Reason) ProbeAvailability(string? preferredVirtualId)
    {
        try
        {
            var endpoints = AudioEndpointManager.ListRenderEndpoints();
            var virtualEndpoint = AudioEndpointManager.SelectVirtualEndpoint(endpoints, preferredVirtualId);
            if (virtualEndpoint is null)
                return (false, "未检测到虚拟声卡（需安装 VB-CABLE / Virtual Audio Cable / VoiceMeeter）");
            var muted = AudioEndpointManager.IsMuted(virtualEndpoint.Id);
            return (true, muted
                ? $"{virtualEndpoint.DisplayName}（⚠️ 该设备当前被静音，手机将无声）"
                : virtualEndpoint.DisplayName);
        }
        catch (Exception ex)
        {
            return (false, $"端点探测失败: {ex.Message}");
        }
    }

    // ---------- 纯决策函数（单测主入口） ----------

    /// <summary>是否需要还原：当前默认仍是我们接管的虚拟端点才切回（不抢用户手动改动）。</summary>
    public static bool ShouldRestore(string? currentDefaultId, AudioRouteState state)
    {
        if (state is null || !state.Applied) return false;
        if (string.IsNullOrWhiteSpace(state.PreviousDeviceId)) return false;
        return string.Equals(currentDefaultId, state.VirtualDeviceId, StringComparison.OrdinalIgnoreCase);
    }

    /// <summary>崩溃自恢复是否该动手：与 <see cref="ShouldRestore"/> 同判据（语义分开便于日志/测试表述）。</summary>
    public static bool ShouldRecover(string? currentDefaultId, AudioRouteState state) =>
        ShouldRestore(currentDefaultId, state);

    /// <summary>
    /// 驱动模式下是否需要切换默认端点：已是虚拟端点则无需切换（用 captureEndpoint 语义直接采集）。
    /// </summary>
    public static bool NeedsDefaultSwitch(string? currentDefaultId, string virtualDeviceId) =>
        !string.Equals(currentDefaultId, virtualDeviceId, StringComparison.OrdinalIgnoreCase);
}