using System.Runtime.InteropServices;
using System.Runtime.InteropServices.ComTypes;

namespace SimpleTouch.Platform.Windows.Imaging;

/// <summary>
/// GDI+ PNG 编码助手（0.30.0 从 WindowsTaskbarService 抽出，任务栏图标与剪贴板图片共用，
/// 避免两份 P/Invoke 漂移）。
/// <para>
/// ⚠ GDI+ 有全局初始化状态（GdiplusStartup 一次、GdiplusShutdown 一次），进程内唯一：
/// 本类持有静态 token，**不需要也不允许**各调用方自行 Startup/Shutdown——
/// 否则后者 Shutdown 会让先前创建但未释放的 image 句柄失效（0.24.0 任务栏实测踩坑）。
/// </para>
/// </summary>
internal static class GdiPng
{
    /// <summary>GDI+ 像素格式：32bpp 预乘 alpha（PARGB）。</summary>
    public const int PixelFormat32bppPargb = 0x000E200B;

    private static readonly object InitGate = new();
    private static bool _started;
    private static nuint _token;

    [StructLayout(LayoutKind.Sequential)]
    private struct GdiplusStartupInput
    {
        public uint GdiplusVersion;
        public IntPtr DebugEventCallback;
        public bool SuppressBackgroundThread;
        public bool SuppressExternalCodecs;
    }

    [DllImport("gdiplus.dll")]
    private static extern int GdiplusStartup(ref nuint token, ref GdiplusStartupInput input, IntPtr output);
    [DllImport("gdiplus.dll")]
    private static extern void GdiplusShutdown(nuint token);
    [DllImport("gdiplus.dll")]
    private static extern int GdipCreateBitmapFromScan0(int width, int height, int stride, int pixelFormat, byte[] scan0, out IntPtr image);
    [DllImport("gdiplus.dll")]
    private static extern int GdipSaveImageToStream(IntPtr image, IStream stream, ref Guid clsidEncoder, IntPtr encoderParams);
    [DllImport("gdiplus.dll")]
    private static extern int GdipDisposeImage(IntPtr image);
    [DllImport("ole32.dll")]
    private static extern int CreateStreamOnHGlobal(IntPtr hGlobal, bool deleteOnRelease, [MarshalAs(UnmanagedType.Interface)] out IStream? stream);
    [DllImport("ole32.dll")]
    private static extern int GetHGlobalFromStream(IStream stream, out IntPtr hGlobal);
    [DllImport("kernel32.dll")]
    private static extern nuint GlobalSize(IntPtr handle);
    [DllImport("kernel32.dll")]
    private static extern IntPtr GlobalLock(IntPtr handle);
    [DllImport("kernel32.dll")]
    private static extern bool GlobalUnlock(IntPtr handle);

    /// <summary>PNG 编码器 CLSID（557CF406-1A04-11D3-9A73-0000F81EF32E）。</summary>
    private static readonly Guid PngEncoderClsid = new(0x557CF406, 0x1A04, 0x11D3, 0x9A, 0x73, 0x00, 0x00, 0xF8, 0x1E, 0xF3, 0x2E);

    /// <summary>确保 GDI+ 已初始化（幂等；进程级一次，永不 Shutdown —— 见类注释）。</summary>
    public static void EnsureStarted()
    {
        lock (InitGate)
        {
            if (_started) return;
            var input = new GdiplusStartupInput { GdiplusVersion = 1 };
            if (GdiplusStartup(ref _token, ref input, IntPtr.Zero) != 0)
                throw new InvalidOperationException("GdiplusStartup 失败");
            _started = true;
        }
    }

    /// <summary>
    /// PARGB 像素缓冲（BGRA 顺序，stride=width*4，top-down）→ PNG 字节。
    /// 失败返回 null（调用方记日志）。
    /// </summary>
    public static byte[]? EncodePngFromPargb(int width, int height, byte[] pixels)
    {
        if (width <= 0 || height <= 0) return null;
        if (pixels.Length < width * 4 * height) return null;
        EnsureStarted();
        if (GdipCreateBitmapFromScan0(width, height, width * 4, PixelFormat32bppPargb, pixels, out var image) != 0)
            return null;
        try
        {
            return EncodePng(image);
        }
        finally
        {
            GdipDisposeImage(image);
        }
    }

    /// <summary>已有 GDI+ image 句柄 → PNG 字节（CreateStreamOnHGlobal 内存流）。</summary>
    public static byte[]? EncodePng(IntPtr image)
    {
        EnsureStarted();
        var hr = CreateStreamOnHGlobal(IntPtr.Zero, true, out IStream? stream);
        if (hr != 0 || stream is null) return null;
        try
        {
            var clsid = PngEncoderClsid;
            if (GdipSaveImageToStream(image, stream, ref clsid, IntPtr.Zero) != 0) return null;
            hr = GetHGlobalFromStream(stream, out var hGlobal);
            if (hr != 0) return null;
            var size = (int)GlobalSize(hGlobal);
            var ptr = GlobalLock(hGlobal);
            if (ptr == IntPtr.Zero) return null;
            try
            {
                var bytes = new byte[size];
                Marshal.Copy(ptr, bytes, 0, size);
                return bytes;
            }
            finally
            {
                GlobalUnlock(hGlobal);
            }
        }
        finally
        {
            // deleteOnRelease=true：释放 IStream 连带释放 HGLOBAL
            Marshal.ReleaseComObject(stream);
        }
    }
}