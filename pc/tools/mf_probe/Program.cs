using System.Runtime.InteropServices;
using System.Text;
using SimpleTouch.Platform.Windows.Audio;

// 0.26.0 IMFSample 探针 v4：隔离「QI 预热」「托管调用」「AacEncoder 完整构造」三层变量。
// 每步先打印再执行。

AudioInterop.CoInitializeExQuiet();
var hrStartup = AudioInterop.MFStartup(AudioInterop.MfVersion, AudioInterop.MfStartupFull);
Console.WriteLine($"MFStartup(FULL) hr=0x{hrStartup:X8}  mfplat={Native.ModPath("mfplat.dll")}");

AudioInterop.MFCreateSample(out var s);
AudioInterop.MFCreateMemoryBuffer(1024, out var b);
AudioInterop.MFCreateMediaType(out var mt);
Console.WriteLine("objects created");

// ---- 1. 预热前：托管 GetCount / GetBufferCount ----
Console.WriteLine("--- 1. 预热前托管调用 ---");
var attrs = (IMFAttributes)s;
Try("GetCount#0", () => { attrs.GetCount(out var c); Console.WriteLine($"  count={c}"); });
Try("GetBufferCount#0", () => { s.GetBufferCount(out var c); Console.WriteLine($"  count={c}"); });
Try("AddBuffer#0(预热前)", () => s.AddBuffer(b));
Try("GetBufferCount#1", () => { s.GetBufferCount(out var c); Console.WriteLine($"  count={c}"); });

// ---- 2. QI 预热 ----
Console.WriteLine("--- 2. QI(IMFAttributes) 预热 ---");
var pS = Marshal.GetComInterfaceForObject(s, typeof(IMFSample));
var pA = Marshal.GetComInterfaceForObject(s, typeof(IMFAttributes));
Console.WriteLine($"pS=0x{pS.ToInt64():X} pA=0x{pA.ToInt64():X} (pS==pA)={pS == pA}");
Try("GetCount#2(预热后)", () => { attrs.GetCount(out var c); Console.WriteLine($"  count={c}"); });

// ---- 3. 属性 dump（GetItemByIndex）----
Console.WriteLine("--- 3. 属性 dump ---");
Try("GetItemByIndex dump", () =>
{
    for (var i = 0u; i < 4; i++)
    {
        var pv = Marshal.AllocHGlobal(64);
        for (var k = 0; k < 16; k++) Marshal.WriteByte(pv, k, 0);
        Guid key = Guid.Empty;
        try { attrs.GetItemByIndex(i, out key, pv); }
        catch (Exception ex) { Console.WriteLine($"  attr[{i}] EX {ex.Message}"); Marshal.FreeHGlobal(pv); break; }
        var vt = Marshal.ReadInt16(pv, 0);
        Console.WriteLine($"  attr[{i}] key={key} vt={vt}");
        Marshal.FreeHGlobal(pv);
    }
});

// ---- 4. 预热后托管 AddBuffer（生产调用形状）----
Console.WriteLine("--- 4. 预热后托管调用 ---");
Try("AddBuffer#2", () => s.AddBuffer(b));
Try("GetBufferCount#3", () => { s.GetBufferCount(out var c); Console.WriteLine($"  count={c}"); });

Try("GetComInterfaceForObject(IMFSample)", () =>
{
    var p = Marshal.GetComInterfaceForObject(s, typeof(IMFSample));
    Console.WriteLine($"  p=0x{p.ToInt64():X}");
});
Try("GetIUnknownForObject", () =>
{
    var p = Marshal.GetIUnknownForObject(s);
    Console.WriteLine($"  p=0x{p.ToInt64():X}");
    Marshal.Release(p);
});
Try("ProcessInput 参数形状(mft ProcessInput 直调)", () =>
{
    // 无 MFT——用已验证的 sample 调用占位 MFT 不现实；此探针仅验证 GetComInterfaceForObject 路径
    var p = Marshal.GetComInterfaceForObject(s, typeof(IMFSample));
    Marshal.Release(p);
});

// ---- 5. AacEncoder 完整构造（生产路径整体复刻）----
Console.WriteLine("--- 5. AacEncoder 完整构造 ---");
AacEncoder? enc = null;
Try("new AacEncoder", () => { enc = new AacEncoder(48000, 2, 128); });
Try("NotifyBeginStreaming", () => enc!.NotifyBeginStreaming());
Try("Encode 1 frame", () =>
{
    var frame = new short[2048];
    var outs = enc!.Encode(frame, frame.Length).ToList();
    Console.WriteLine($"  output frames={outs.Count} firstLen={outs.FirstOrDefault()?.Length ?? 0}");
});
Try("Encode 9 more", () =>
{
    var frame = new short[2048];
    var total = 0;
    for (var i = 0; i < 9; i++) total += enc!.Encode(frame, frame.Length).Count();
    Console.WriteLine($"  total more={total}");
});
enc?.Dispose();

// ---- 6. 控制组 ----
Console.WriteLine("--- 6. 控制组 ---");
var pB = Marshal.GetComInterfaceForObject(b, typeof(IMFMediaBuffer));
Try("buffer.SetCurrentLength(16)+GetCurrentLength", () =>
{
    b.SetCurrentLength(16);
    b.GetCurrentLength(out var len);
    Console.WriteLine($"  len={len}");
});
Try("mediatype.SetGUID/GetGUID", () =>
{
    var k = AudioInterop.MfMtMajorType;
    var v = AudioInterop.MfMediaTypeAudio;
    mt.SetGUID(ref k, ref v);
    mt.GetGUID(ref k, out var got);
    Console.WriteLine($"  guid roundtrip={(got == v)}");
});

Console.WriteLine("DONE");

static void Try(string name, Action act)
{
    Console.Write($"{name}: ");
    try { act(); Console.WriteLine("  OK"); }
    catch (Exception ex) { Console.WriteLine($"  EX {ex.GetType().Name}: {ex.Message}"); }
}

internal static class Native
{
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
    private static extern IntPtr GetModuleHandle(string name);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
    private static extern uint GetModuleFileName(IntPtr h, StringBuilder sb, uint n);
    public static string ModPath(string name)
    {
        var h = GetModuleHandle(name);
        if (h == IntPtr.Zero) return "(未加载)";
        var sb = new StringBuilder(512);
        GetModuleFileName(h, sb, 512);
        return sb.ToString();
    }
}

[UnmanagedFunctionPointer(CallingConvention.StdCall)]
delegate int VtableFn4(IntPtr self, IntPtr a1, IntPtr a2, IntPtr a3);
