using System.Runtime.InteropServices;
using SimpleTouch.Core;

namespace SimpleTouch.Platform.Windows.Audio;

/// <summary>渲染端点快照（驱动模式 UI/日志用）。</summary>
public sealed record AudioEndpointInfo(
    string Id,
    string FriendlyName,
    string InterfaceName,
    bool IsDefault,
    bool SuspectedVirtual)
{
    /// <summary>下拉/日志展示名：友好名（接口名）——同名不同设备时便于区分。</summary>
    public string DisplayName =>
        string.IsNullOrWhiteSpace(InterfaceName) || FriendlyName.Contains(InterfaceName, StringComparison.OrdinalIgnoreCase)
            ? FriendlyName
            : $"{FriendlyName} ({InterfaceName})";
}

/// <summary>
/// 0.28.0 驱动模式端点管理（纯用户态 COM，零提权、零安装）：
/// 枚举渲染端点 + 识别第三方虚拟声卡 + 读/写系统默认渲染端点 + 静音检测。
///
/// 默认端点切换依赖**未公开** <see cref="IPolicyConfig"/>（CLSID_PolicyConfigClient, AudioSes.dll）。
/// 0.28.0 Phase 0 探针（pc/tools/policy_probe）实证：QI 成功、三角色 SetDefaultEndpoint 均 hr=0、
/// 复读默认端点生效、虚拟端点 loopback 有数据。⚠️ 未公开接口可能随 Windows 版本变化——所有失败
/// 一律降级为「驱动模式不可用」，镜像模式（默认端点 loopback 采集）零影响。
///
/// 识别判据（与 Phase 0 探针一致）：FriendlyName + InterfaceName 关键词匹配
/// （VB-CABLE 渲染侧名为 "CABLE Input"）；用户显式指定的 deviceId 优先且仍存在才采用。
/// </summary>
public static class AudioEndpointManager
{
    /// <summary>虚拟声卡关键词（大小写无关；覆盖 VB-CABLE / VoiceMeeter / Virtual Audio Cable）。</summary>
    private static readonly string[] VirtualKeywords =
    [
        "cable input",          // VB-CABLE / VB-CABLE A+B（渲染侧名 CABLE Input / CABLE In 16ch）
        "vb-audio",
        "voicemeeter",
        "virtual audio cable",
        "vac ",
    ];

    /// <summary>枚举全部活动渲染端点（含是否当前默认、是否疑似虚拟声卡）。</summary>
    public static List<AudioEndpointInfo> ListRenderEndpoints()
    {
        AudioInterop.CoInitializeExQuiet();
        var result = new List<AudioEndpointInfo>();
        var defaultId = GetDefaultRenderId();
        var enumerator = (IMMDeviceEnumerator)new MMDeviceEnumeratorComClass();
        try
        {
            enumerator.EnumAudioEndpoints(EndpointConsts.EDataRender, EndpointConsts.DeviceStateActive, out var colPtr);
            if (colPtr == IntPtr.Zero) return result;
            try
            {
                var collection = (IMMDeviceCollection)Marshal.GetObjectForIUnknown(colPtr);
                try
                {
                    collection.GetCount(out var count);
                    for (var i = 0u; i < count; i++)
                    {
                        collection.Item(i, out var devPtr);
                        if (devPtr == IntPtr.Zero) continue;
                        var device = (IMMDevice)Marshal.GetObjectForIUnknown(devPtr);
                        Marshal.Release(devPtr);
                        try
                        {
                            var id = ReadDeviceId(device);
                            if (string.IsNullOrEmpty(id)) continue;
                            var friendly = ReadPropertyString(device, EndpointConsts.DeviceFriendlyName);
                            var iface = ReadPropertyString(device, EndpointConsts.DeviceInterfaceFriendlyName);
                            result.Add(new AudioEndpointInfo(
                                id, friendly, iface,
                                IsDefault: id == defaultId,
                                SuspectedVirtual: IsVirtualDeviceName(friendly, iface)));
                        }
                        finally
                        {
                            AudioInterop.SafeRelease(device);
                        }
                    }
                }
                finally
                {
                    AudioInterop.SafeRelease(collection);
                }
            }
            finally
            {
                Marshal.Release(colPtr);
            }
        }
        finally
        {
            AudioInterop.SafeRelease(enumerator);
        }
        return result;
    }

    /// <summary>当前默认渲染端点 id（eConsole 角色；Windows 声音设置界面同源）。失败返回 null。</summary>
    public static string? GetDefaultRenderId()
    {
        AudioInterop.CoInitializeExQuiet();
        var enumerator = (IMMDeviceEnumerator)new MMDeviceEnumeratorComClass();
        try
        {
            enumerator.GetDefaultAudioEndpoint(EndpointConsts.EDataRender, EndpointConsts.ERoleConsole, out var device);
            if (device is null) return null;
            try
            {
                var id = ReadDeviceId(device);
                return string.IsNullOrEmpty(id) ? null : id;
            }
            finally
            {
                AudioInterop.SafeRelease(device);
            }
        }
        catch (Exception)
        {
            return null;
        }
        finally
        {
            AudioInterop.SafeRelease(enumerator);
        }
    }

    /// <summary>按 id 查端点（端点已移除/禁用返回 null）。</summary>
    public static AudioEndpointInfo? FindById(string? id)
    {
        if (string.IsNullOrWhiteSpace(id)) return null;
        return ListRenderEndpoints().FirstOrDefault(e => string.Equals(e.Id, id, StringComparison.OrdinalIgnoreCase));
    }

    /// <summary>
    /// 切换系统默认渲染端点（eConsole/eMultimedia/eCommunications 三角色全设，等同声音设置面板行为）。
    /// 返回 false 表示未公开接口不可用或调用失败（调用方需复读 <see cref="GetDefaultRenderId"/> 自证）。
    ///
    /// ⚠️ 0.28.0 E2E 抓出的真 bug：早期实现走 GetIUnknownForObject + QueryInterface +
    /// GetObjectForIUnknown，随后 <c>SafeRelease(comClass)</c>（FinalReleaseComObject）会把**同一身份**
    /// 的 RCW 整体作废 → 后续 SetDefaultEndpoint 抛「COM object that has been separated from its
    /// underlying RCW」。正确做法：RCW 直接 cast 到 ComImport 接口（CLR 内部 QI），收尾只用
    /// 非 final 的 ReleaseComObject。Phase 0 探针因只做裸 QI + 非 final 释放而未暴露此差异。
    /// </summary>
    public static bool TrySetDefaultRender(string endpointId)
    {
        if (string.IsNullOrWhiteSpace(endpointId)) return false;
        AudioInterop.CoInitializeExQuiet();
        object? comObject = null;
        try
        {
            comObject = new PolicyConfigClientComClass();
            // RCW → ComImport 接口：CLR 内部做 QI（不支持则抛 InvalidCastException，由 catch 归为不可用）
            var policy = comObject as IPolicyConfig;
            if (policy is null) return false;

            // 任一角色失败即视为整体失败（三角色不一致会让「默认设备」表现分裂）
            policy.SetDefaultEndpoint(endpointId, EndpointConsts.ERoleConsole);
            policy.SetDefaultEndpoint(endpointId, EndpointConsts.ERoleMultimedia);
            policy.SetDefaultEndpoint(endpointId, EndpointConsts.ERoleCommunications);
            return string.Equals(GetDefaultRenderId(), endpointId, StringComparison.OrdinalIgnoreCase);
        }
        catch (Exception ex)
        {
            Log.Warn($"切换默认渲染端点失败: {ex.Message}");
            return false;
        }
        finally
        {
            // 非 final 释放（FinalReleaseComObject 会连同一身份的接口引用一起作废）
            if (comObject is not null)
            {
                try { Marshal.ReleaseComObject(comObject); } catch (Exception) { /* 已释放 */ }
            }
        }
    }

    /// <summary>端点是否被静音（虚拟声卡被静音 → 手机无声，需告警）。读取失败按未静音处理。</summary>
    public static bool IsMuted(string? endpointId)
    {
        if (string.IsNullOrWhiteSpace(endpointId)) return false;
        AudioInterop.CoInitializeExQuiet();
        var enumerator = (IMMDeviceEnumerator)new MMDeviceEnumeratorComClass();
        try
        {
            enumerator.GetDevice(endpointId, out var device);
            if (device is null) return false;
            try
            {
                var iidVolume = typeof(IAudioEndpointVolume).GUID;
                device.Activate(ref iidVolume, EndpointConsts.ClsctxAll, IntPtr.Zero, out var volPtr);
                if (volPtr == IntPtr.Zero) return false;
                try
                {
                    var volume = Marshal.GetObjectForIUnknown(volPtr) as IAudioEndpointVolume;
                    if (volume is null) return false;
                    volume.GetMute(out var muted);
                    return muted;
                }
                finally
                {
                    Marshal.Release(volPtr);
                }
            }
            finally
            {
                AudioInterop.SafeRelease(device);
            }
        }
        catch (Exception)
        {
            return false;
        }
        finally
        {
            AudioInterop.SafeRelease(enumerator);
        }
    }

    /// <summary>
    /// 虚拟声卡识别（纯函数，单测主入口）：FriendlyName + InterfaceName 关键词匹配，大小写无关。
    /// 不用「虚拟」等泛词以免误判 Realtek 的 "Virtual" 驱动特性；关键词均为具体产品名/端口名。
    /// </summary>
    public static bool IsVirtualDeviceName(string friendlyName, string interfaceName)
    {
        if (string.IsNullOrEmpty(friendlyName) && string.IsNullOrEmpty(interfaceName)) return false;
        var haystack = $"{friendlyName}\u0000{interfaceName}".ToLowerInvariant();
        foreach (var keyword in VirtualKeywords)
        {
            if (haystack.Contains(keyword, StringComparison.Ordinal)) return true;
        }
        return false;
    }

    /// <summary>
    /// 选出驱动模式目标端点（纯函数，单测主入口）：
    /// ① 用户指定 id 仍存在于端点列表 → 用它（尊重用户选择，即使名字不含关键词）；
    /// ② 否则取第一个疑似虚拟端点；
    /// ③ 都没有 → null（驱动模式不可用）。
    /// </summary>
    public static AudioEndpointInfo? SelectVirtualEndpoint(
        IEnumerable<AudioEndpointInfo> endpoints,
        string? preferredId)
    {
        var list = endpoints as IReadOnlyList<AudioEndpointInfo> ?? endpoints.ToList();
        if (!string.IsNullOrWhiteSpace(preferredId))
        {
            var preferred = list.FirstOrDefault(e =>
                string.Equals(e.Id, preferredId, StringComparison.OrdinalIgnoreCase));
            if (preferred is not null) return preferred;
            // 指定 id 已失效：静默回退关键词识别（Agent 日志另记）
        }
        return list.FirstOrDefault(e => e.SuspectedVirtual);
    }

    private static string ReadDeviceId(IMMDevice device)
    {
        device.GetId(out var idPtr);
        if (idPtr == IntPtr.Zero) return "";
        try
        {
            return Marshal.PtrToStringUni(idPtr) ?? "";
        }
        finally
        {
            Marshal.FreeCoTaskMem(idPtr);
        }
    }

    /// <summary>读端点字符串属性（PROPVARIANT VT_LPWSTR；非字符串/失败返回空串）。</summary>
    private static string ReadPropertyString(IMMDevice device, PropertyKey key)
    {
        device.OpenPropertyStore(EndpointConsts.StgmRead, out var storePtr);
        if (storePtr == IntPtr.Zero) return "";
        IPropertyStore? store = null;
        var pv = IntPtr.Zero;
        try
        {
            store = Marshal.GetObjectForIUnknown(storePtr) as IPropertyStore;
            if (store is null) return "";
            pv = Marshal.AllocHGlobal(64); // PROPVARIANT x64 = 24B，留足余量
            for (var i = 0; i < 64; i++) Marshal.WriteByte(pv, i, 0);
            store.GetValue(ref key, pv);
            var vt = Marshal.ReadInt16(pv, 0);
            if (vt != EndpointConsts.PropVariantTypeLpwstr) return "";
            var strPtr = Marshal.ReadIntPtr(pv, 8);
            return strPtr == IntPtr.Zero ? "" : Marshal.PtrToStringUni(strPtr) ?? "";
        }
        catch (Exception)
        {
            return "";
        }
        finally
        {
            if (pv != IntPtr.Zero)
            {
                AudioInterop.PropVariantClear(pv);
                Marshal.FreeHGlobal(pv);
            }
            AudioInterop.SafeRelease(store);
            Marshal.Release(storePtr);
        }
    }
}