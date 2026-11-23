using System.Runtime.InteropServices;
using System.Text;

// 0.28.0 驱动模式 Phase 0 门禁探针（独立本地 COM 声明，零项目引用——探针结论不依赖待验证的生产代码）。
//
// 验证三件事：
//   1. 默认渲染端点枚举 + 友好名/接口名读取（IMMDeviceCollection + IPropertyStore，字符串一律走
//      IntPtr+PtrToStringUni，**不用** [Out] string/char[] —— 经验 #54①）；
//   2. 未公开 IPolicyConfig（CLSID_PolicyConfigClient）能否 QI 成功并真正切换默认渲染端点
//      （候选 IID 逐个 QI 打印 HRESULT，切换后复读默认端点自证 vtable 布局——经验 #54③）；
//   3. 虚拟声卡端点上的 WASAPI loopback 是否真有数据（切默认到 CABLE Input 后播放正弦，
//      统计 GetNextPacketSize 累计帧数）。
//
// 任何一步失败都原样打印，最后无条件还原默认端点（try/finally）。

internal static class Program
{
    private static int Main()
    {
        CoInitializeEx(IntPtr.Zero, CoInitMultithreaded);

        Console.WriteLine("=== 1. 枚举渲染端点 ===");
        var endpoints = EndpointProbe.ListRenderEndpoints();
        foreach (var e in endpoints)
            Console.WriteLine($"  {(e.IsDefault ? "*" : " ")} id={e.Id}\n      friendly=\"{e.FriendlyName}\" iface=\"{e.InterfaceName}\" virtual={e.SuspectedVirtual}");

        var originalDefault = EndpointProbe.GetDefaultRenderId(Role.Console);
        Console.WriteLine($"\n当前默认(eConsole) = {originalDefault}");

        // 目标取「非虚拟」端点（本机当前默认可能已是虚拟电缆——那是用户自己的配置，
        // 若目标与当前默认相同则切换无副作用，无法自证 vtable，故优先切到真实设备）。
        var target = endpoints.FirstOrDefault(e => !e.SuspectedVirtual && e.Id != originalDefault)
                     ?? endpoints.FirstOrDefault(e => e.Id != originalDefault);
        if (target is null)
        {
            Console.WriteLine("!! 只有一个渲染端点，无法做切换自证。");
            return 2;
        }

        Console.WriteLine($"\n目标端点 = {target.FriendlyName} ({target.Id})");

        Console.WriteLine("\n=== 2. PolicyConfigClient QI 探测 ===");
        var policy = PolicyConfigProbe.TryOpen();
        if (policy is null)
        {
            Console.WriteLine("!! PolicyConfigClient 打开失败（无任何候选 IID QI 成功）——驱动模式不可行，停止。");
            return 3;
        }

        Console.WriteLine("\n=== 3. 切换默认端点（CLR 接口派发自证） ===");
        var switched = false;
        try
        {
            switched = PolicyConfigProbe.SetDefault(policy, target.Id);
            Console.WriteLine($"SetDefaultEndpoint 返回 {switched}");
            var afterSet = EndpointProbe.GetDefaultRenderId(Role.Console);
            Console.WriteLine($"切换后默认(eConsole) = {afterSet}  {(afterSet == target.Id ? "✔ 与目标一致（IPolicyConfig 布局确认）" : "✘ 未生效")}");
            if (afterSet != target.Id) return 4;

            Console.WriteLine("\n=== 4. 虚拟端点 loopback 探针（1.5s）===");
            var virtualEndpoint = endpoints.First(e => e.SuspectedVirtual);
            var frames = LoopbackProbe.MeasureFrames(virtualEndpoint.Id, seconds: 1.5);
            Console.WriteLine(frames > 0
                ? $"✔ loopback 收到 {frames} 帧（虚拟端点采集可用）"
                : "✘ loopback 收到 0 帧（虚拟端点 loopback 不可用 → 需改采 capture 侧端点）");
            return frames > 0 ? 0 : 5;
        }
        finally
        {
            if (switched && originalDefault is not null)
            {
                PolicyConfigProbe.SetDefault(policy, originalDefault);
                var restored = EndpointProbe.GetDefaultRenderId(Role.Console);
                Console.WriteLine($"\n还原默认端点 = {restored}  {(restored == originalDefault ? "✔ 已还原" : "✘ 还原失败，请手动检查声音设置")}");
            }
            PolicyConfigProbe.Release(policy);
        }
    }

    private const uint CoInitMultithreaded = 0x0;

    [DllImport("ole32.dll")]
    private static extern int CoInitializeEx(IntPtr reserved, uint coInit);
}

internal enum Role { Console = 0, Multimedia = 1, Communications = 2 }

internal sealed record EndpointInfo(string Id, string FriendlyName, string InterfaceName, bool IsDefault, bool SuspectedVirtual);

// ---------------- 端点枚举 ----------------

[ComImport, Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")]
internal class MMDeviceEnumeratorComClass { }

/// <summary>IMMDeviceEnumerator（mmdeviceapi.h; IID=A95664D2-9614-4F35-A746-DE8DB63617E6）。
/// GetId 用 IntPtr 出参（避开字符串 marshal，经验 #54①）。</summary>
[ComImport, Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
internal interface IMMDeviceEnumeratorProbe
{
    int EnumAudioEndpoints(uint dataFlow, uint stateMask, out IntPtr collection);
    int GetDefaultAudioEndpoint(uint dataFlow, uint role, out IntPtr device);
    int GetDevice([MarshalAs(UnmanagedType.LPWStr)] string id, out IntPtr device);
    int RegisterEndpointNotificationCallback(IntPtr callback);
    int UnregisterEndpointNotificationCallback(IntPtr callback);
}

/// <summary>IMMDeviceCollection（mmdeviceapi.h; IID=0BD7A1BE-7A1A-44DB-8397-CC5392387B5E）。</summary>
[ComImport, Guid("0BD7A1BE-7A1A-44DB-8397-CC5392387B5E"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
internal interface IMMDeviceCollectionProbe
{
    int GetCount(out uint devices);
    int Item(uint index, out IntPtr device);
}

/// <summary>IMMDevice（mmdeviceapi.h; IID=D666063F-1587-4E43-81F1-B948E807363F）。</summary>
[ComImport, Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
internal interface IMMDeviceProbe
{
    int Activate(ref Guid iid, uint clsContext, IntPtr activationParams, out IntPtr iface);
    int OpenPropertyStore(uint access, out IntPtr propertyStore);
    int GetId(out IntPtr id);
    int GetState(out uint state);
}

/// <summary>IPropertyStore（propsys.h; IID=886D8EEB-8CF2-4446-8D02-CDBA1DBDCF99 —— 本机 SDK 核对）。</summary>
[ComImport, Guid("886D8EEB-8CF2-4446-8D02-CDBA1DBDCF99"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
internal interface IPropertyStoreProbe
{
    int GetCount(out uint props);
    int GetAt(uint index, out PropertyKey key);
    int GetValue(ref PropertyKey key, IntPtr pv);
    int SetValue(ref PropertyKey key, IntPtr pv);
    int Commit();
}

[StructLayout(LayoutKind.Sequential)]
internal struct PropertyKey
{
    public Guid FormatId;
    public uint PropertyId;
}

internal static class EndpointProbe
{
    public const uint EDataRender = 0;
    public const uint DeviceStateActive = 0x1;
    public const uint StgmRead = 0;

    // PKEY_Device_FriendlyName（functiondiscoverykeys_devpkey.h: a45c254e-df1c-4efd-8020-67d146a850e0 pid 14）
    private static readonly PropertyKey PkeyDeviceFriendlyName = new() { FormatId = new("a45c254e-df1c-4efd-8020-67d146a850e0"), PropertyId = 14 };
    // PKEY_DeviceInterface_FriendlyName（026e516e-b814-414b-83cd-856d6fef4822 pid 2）
    private static readonly PropertyKey PkeyDeviceInterfaceFriendlyName = new() { FormatId = new("026e516e-b814-414b-83cd-856d6fef4822"), PropertyId = 2 };

    public static List<EndpointInfo> ListRenderEndpoints()
    {
        var result = new List<EndpointInfo>();
        var enumerator = (IMMDeviceEnumeratorProbe)new MMDeviceEnumeratorComClass();
        var defaultId = GetDefaultRenderId(Role.Console);

        var hr = enumerator.EnumAudioEndpoints(EDataRender, DeviceStateActive, out var colPtr);
        if (hr != 0) { Console.WriteLine($"  EnumAudioEndpoints hr=0x{hr:X8}"); return result; }
        var col = (IMMDeviceCollectionProbe)Marshal.GetObjectForIUnknown(colPtr);
        Marshal.Release(colPtr);
        col.GetCount(out var count);
        for (var i = 0u; i < count; i++)
        {
            col.Item(i, out var devPtr);
            var dev = (IMMDeviceProbe)Marshal.GetObjectForIUnknown(devPtr);
            Marshal.Release(devPtr);
            var id = dev.GetId(out var idPtr) == 0 ? Marshal.PtrToStringUni(idPtr) ?? "" : $"<hr {idPtr}>";
            var friendly = ReadString(dev, PkeyDeviceFriendlyName);
            var iface = ReadString(dev, PkeyDeviceInterfaceFriendlyName);
            var isVirtual = VirtualDeviceMatcher.IsSuspectedVirtual(friendly, iface);
            result.Add(new EndpointInfo(id, friendly, iface, id == defaultId, isVirtual));
            Marshal.ReleaseComObject(dev);
        }
        Marshal.ReleaseComObject(col);
        Marshal.ReleaseComObject(enumerator);
        return result;
    }

    public static string? GetDefaultRenderId(Role role)
    {
        var enumerator = (IMMDeviceEnumeratorProbe)new MMDeviceEnumeratorComClass();
        try
        {
            var hr = enumerator.GetDefaultAudioEndpoint(EDataRender, (uint)role, out var devPtr);
            if (hr != 0 || devPtr == IntPtr.Zero) return null;
            var dev = (IMMDeviceProbe)Marshal.GetObjectForIUnknown(devPtr);
            Marshal.Release(devPtr);
            var id = dev.GetId(out var idPtr) == 0 ? Marshal.PtrToStringUni(idPtr) : null;
            Marshal.ReleaseComObject(dev);
            return id;
        }
        finally
        {
            Marshal.ReleaseComObject(enumerator);
        }
    }

    private static string ReadString(IMMDeviceProbe device, PropertyKey key)
    {
        if (device.OpenPropertyStore(StgmRead, out var storePtr) != 0) return "";
        var store = (IPropertyStoreProbe)Marshal.GetObjectForIUnknown(storePtr);
        Marshal.Release(storePtr);
        try
        {
            var pv = Marshal.AllocHGlobal(64);
            try
            {
                for (var i = 0; i < 64; i++) Marshal.WriteByte(pv, i, 0);
                if (store.GetValue(ref key, pv) != 0) return "";
                var vt = Marshal.ReadInt16(pv, 0);
                if (vt != 31 /* VT_LPWSTR */) return $"<vt={vt}>";
                var strPtr = Marshal.ReadIntPtr(pv, 8);
                return strPtr == IntPtr.Zero ? "" : Marshal.PtrToStringUni(strPtr) ?? "";
            }
            finally { Marshal.FreeHGlobal(pv); }
        }
        finally { Marshal.ReleaseComObject(store); }
    }
}

/// <summary>虚拟声卡识别关键词（生产代码 AudioEndpointManager 与此保持一致——探针先验证判据）。</summary>
internal static class VirtualDeviceMatcher
{
    private static readonly string[] Keywords =
    [
        "cable input",       // VB-CABLE（render 侧名叫 CABLE Input）
        "vb-audio",
        "voicemeeter",
        "virtual audio cable",
        "vac ",
    ];

    public static bool IsSuspectedVirtual(string friendlyName, string interfaceName)
    {
        var haystack = $"{friendlyName}\u0000{interfaceName}".ToLowerInvariant();
        return Keywords.Any(k => haystack.Contains(k, StringComparison.Ordinal));
    }
}

// ---------------- IPolicyConfig（未公开） ----------------

/// <summary>
/// CLSID_PolicyConfigClient（AudioSes.dll InProcServer32，本机注册表核对：
/// HKCR\CLSID\{870af99c-171d-4f9e-af0d-e63df40c2bc9} → AudioSes.dll）。
/// 候选 IID 逐个 QI，成功即用；vtable 按 Win7–Win11 通用 12 槽布局声明，
/// SetDefaultEndpoint 后由调用方**复读默认端点自证**（槽位错则不会生效）。
/// </summary>
[ComImport, Guid("870AF99C-171D-4F9E-AF0D-E63DF40C2BC9")]
internal class PolicyConfigClientComClass { }

/// <summary>
/// IPolicyConfig 通用布局（12 槽）：GetMixFormat / GetDeviceFormat / ResetDeviceFormat /
/// SetDeviceFormat / GetProcessingPeriod / SetProcessingPeriod / GetShareMode / SetShareMode /
/// GetPropertyValue / SetPropertyValue / SetDefaultEndpoint / SetEndpointVisibility。
/// 只用最后两槽；其余以 object 占位（仅保序，从不调用）。
/// </summary>
/// <remarks>Guid 仅为满足 CS0596（实际调用走裸 vtable 槽位，不依赖此 IID）。</remarks>
[ComImport, Guid("F8679F50-850A-41CF-9C72-430F290290C8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
internal interface IPolicyConfigProbe
{
    int GetMixFormat([MarshalAs(UnmanagedType.LPWStr)] string deviceId, out IntPtr format);
    int GetDeviceFormat([MarshalAs(UnmanagedType.LPWStr)] string deviceId, int default1, out IntPtr format);
    int ResetDeviceFormat([MarshalAs(UnmanagedType.LPWStr)] string deviceId);
    int SetDeviceFormat([MarshalAs(UnmanagedType.LPWStr)] string deviceId, IntPtr endpointFormat, IntPtr mixFormat);
    int GetProcessingPeriod([MarshalAs(UnmanagedType.LPWStr)] string deviceId, int default1, out long defaultPeriod, out long minimumPeriod);
    int SetProcessingPeriod([MarshalAs(UnmanagedType.LPWStr)] string deviceId, ref long period);
    int GetShareMode([MarshalAs(UnmanagedType.LPWStr)] string deviceId, out IntPtr mode);
    int SetShareMode([MarshalAs(UnmanagedType.LPWStr)] string deviceId, IntPtr mode);
    int GetPropertyValue([MarshalAs(UnmanagedType.LPWStr)] string deviceId, ref PropertyKey key, IntPtr pv);
    int SetPropertyValue([MarshalAs(UnmanagedType.LPWStr)] string deviceId, ref PropertyKey key, IntPtr pv);
    int SetDefaultEndpoint([MarshalAs(UnmanagedType.LPWStr)] string deviceId, Role role);
    int SetEndpointVisibility([MarshalAs(UnmanagedType.LPWStr)] string deviceId, int visible);
}

internal static class PolicyConfigProbe
{
    // 候选 IID（社区长期使用；以 QI 实测为准，不凭记忆定稿——经验 #54③）
    private static readonly (string Name, Guid Iid)[] Candidates =
    [
        ("IPolicyConfig (Win7+)", new("F8679F50-850A-41CF-9C72-430F290290C8")),
        ("IPolicyConfigVista", new("568B9108-44BF-40B4-9006-86AFE5B5A620")),
        ("IPolicyConfig10", new("CA286FC3-91FD-42C3-8E9B-AAE8C0D3B3BF")),
    ];

    public static IPolicyConfigProbe? TryOpen()
    {
        object? comClass;
        try { comClass = new PolicyConfigClientComClass(); }
        catch (Exception ex) { Console.WriteLine($"  PolicyConfigClient 构造失败: {ex.GetType().Name} 0x{ex.HResult:X8}"); return null; }

        var ptr = Marshal.GetIUnknownForObject(comClass);
        try
        {
            foreach (var (name, iid) in Candidates)
            {
                var iidLocal = iid;
                var hr = Marshal.QueryInterface(ptr, ref iidLocal, out var ifacePtr);
                Console.WriteLine($"  QI {name} {{{iid}}} → hr=0x{hr:X8}");
                if (hr != 0 || ifacePtr == IntPtr.Zero) continue;

                // 用该 IID 的 RCW 包装（RCW 的 IID = 该接口 → 可直接 cast 到同名 Guid 的 ComImport 接口）
                var rcw = Marshal.GetObjectForIUnknown(ifacePtr);
                Marshal.Release(ifacePtr);
                if (rcw is IPolicyConfigProbe typed)
                {
                    Console.WriteLine($"  → 选中 {name}（CLR 接口派发）");
                    Marshal.ReleaseComObject(comClass);
                    return typed;
                }
                Marshal.ReleaseComObject(rcw);
                Console.WriteLine($"  → {name} QI 成功但无法映射为 ComImport 接口（IID 不匹配）");
            }
        }
        finally
        {
            Marshal.Release(ptr);
        }

        Console.WriteLine("  !! 所有候选 IID 均不可用");
        Marshal.ReleaseComObject(comClass);
        return null;
    }

    public static bool SetDefault(IPolicyConfigProbe policy, string deviceId)
    {
        var ok = true;
        foreach (var role in new[] { Role.Console, Role.Multimedia, Role.Communications })
        {
            var hr = policy.SetDefaultEndpoint(deviceId, role);
            Console.WriteLine($"  SetDefaultEndpoint(role={(int)role}) hr=0x{hr:X8}");
            if (hr != 0) ok = false;
        }
        return ok;
    }

    public static void Release(IPolicyConfigProbe policy) => Marshal.ReleaseComObject(policy);
}

// ---------------- 虚拟端点 loopback 探针 ----------------

/// <summary>IAudioClient（Audioclient.h; IID=1CB9AD4C-DBFA-4c32-B178-C2F568A703B2）——探针最小声明。</summary>
[ComImport, Guid("1CB9AD4C-DBFA-4C32-B178-C2F568A703B2"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
internal interface IAudioClientProbe
{
    int Initialize(uint shareMode, uint streamFlags, long bufferDuration, long periodicity, IntPtr format, IntPtr sessionGuid);
    int GetBufferSize(out uint bufferFrames);
    int GetStreamLatency(out long latency);
    int GetCurrentPadding(out uint padding);
    int IsFormatSupported(uint shareMode, IntPtr format, out IntPtr closestMatch);
    int GetMixFormat(out IntPtr format);
    int GetDevicePeriod(out long defaultPeriod, out long minimumPeriod);
    int Start();
    int Stop();
    int Reset();
    int SetEventHandle(IntPtr eventHandle);
    int GetService(ref Guid iid, out IntPtr service);
}

/// <summary>IAudioCaptureClient（IID=C8ADBD64-E71E-48a0-A4DE-185C395CD317）。</summary>
[ComImport, Guid("C8ADBD64-E71E-48A0-A4DE-185C395CD317"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
internal interface IAudioCaptureClientProbe
{
    int GetBuffer(out IntPtr data, out uint frames, out uint flags, out long devicePosition, out long qpcPosition);
    int ReleaseBuffer(uint frames);
    int GetNextPacketSize(out uint frames);
}

internal static class LoopbackProbe
{
    private const uint ShareModeShared = 0;
    private const uint StreamFlagsLoopback = 0x00020000;
    private const long BufferDurationHns = 2_000_000;

    /// <summary>在指定渲染端点上开 loopback 采集，期间循环播放 wav，返回累计帧数（0=不可用）。</summary>
    public static ulong MeasureFrames(string endpointId, double seconds)
    {
        IMMDeviceProbe? device = null;
        IAudioClientProbe? client = null;
        IAudioCaptureClientProbe? capture = null;
        IntPtr formatPtr = IntPtr.Zero;
        var soundPlaying = false;
        try
        {
            var enumerator = (IMMDeviceEnumeratorProbe)new MMDeviceEnumeratorComClass();
            if (enumerator.GetDevice(endpointId, out var devPtr) != 0) { Console.WriteLine("  GetDevice 失败"); return 0; }
            device = (IMMDeviceProbe)Marshal.GetObjectForIUnknown(devPtr);
            Marshal.Release(devPtr);

            var iidAudioClient = typeof(IAudioClientProbe).GUID;
            if (device.Activate(ref iidAudioClient, 0x17, IntPtr.Zero, out var clientPtr) != 0) { Console.WriteLine("  Activate 失败"); return 0; }
            client = (IAudioClientProbe)Marshal.GetObjectForIUnknown(clientPtr);
            Marshal.Release(clientPtr);

            client.GetMixFormat(out formatPtr);
            var fmt = Marshal.PtrToStructure<WaveFormatExProbe>(formatPtr);
            Console.WriteLine($"  混音格式 tag=0x{fmt.FormatTag:X4} ch={fmt.Channels} rate={fmt.SamplesPerSec} bits={fmt.BitsPerSample}");

            var hrInit = client.Initialize(ShareModeShared, StreamFlagsLoopback, BufferDurationHns, 0, formatPtr, IntPtr.Zero);
            Console.WriteLine($"  Initialize(loopback) hr=0x{hrInit:X8}");
            if (hrInit != 0) return 0;

            var iidCapture = typeof(IAudioCaptureClientProbe).GUID;
            if (client.GetService(ref iidCapture, out var capPtr) != 0) { Console.WriteLine("  GetService 失败"); return 0; }
            capture = (IAudioCaptureClientProbe)Marshal.GetObjectForIUnknown(capPtr);
            Marshal.Release(capPtr);

            var wav = Path.Combine(AppContext.BaseDirectory, "..", "..", "..", "..", "..", "tools", "e2e_audio_tone.wav");
            wav = Path.GetFullPath(wav);
            if (!File.Exists(wav)) Console.WriteLine($"  !! 找不到测试音频 {wav}（仅统计帧数，可能为 0）");
            soundPlaying = PlaySound(wav, IntPtr.Zero, SndFilename | SndAsync | SndLoop);

            client.Start();
            ulong total = 0;
            var deadline = DateTime.UtcNow.AddSeconds(seconds);
            while (DateTime.UtcNow < deadline)
            {
                while (capture.GetNextPacketSize(out var n) == 0 && n > 0)
                {
                    if (capture.GetBuffer(out _, out var frames, out _, out _, out _) != 0) break;
                    total += frames;
                    capture.ReleaseBuffer(frames);
                }
                Thread.Sleep(10);
            }
            client.Stop();
            return total;
        }
        finally
        {
            if (soundPlaying) PlaySound(null, IntPtr.Zero, SndPurge);
            if (capture is not null) Marshal.ReleaseComObject(capture);
            if (client is not null) { try { client.Stop(); } catch { } Marshal.ReleaseComObject(client); }
            if (device is not null) Marshal.ReleaseComObject(device);
            if (formatPtr != IntPtr.Zero) Marshal.FreeCoTaskMem(formatPtr);
        }
    }

    [StructLayout(LayoutKind.Sequential, Pack = 2)]
    private struct WaveFormatExProbe
    {
        public ushort FormatTag;
        public ushort Channels;
        public uint SamplesPerSec;
        public uint AvgBytesPerSec;
        public ushort BlockAlign;
        public ushort BitsPerSample;
        public ushort ExtraSize;
    }

    private const uint SndAsync = 0x0001;
    private const uint SndLoop = 0x0008;
    private const uint SndFilename = 0x00020000;
    private const uint SndPurge = 0x0040;

    [DllImport("winmm.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern bool PlaySound([MarshalAs(UnmanagedType.LPWStr)] string? name, IntPtr module, uint flags);
}