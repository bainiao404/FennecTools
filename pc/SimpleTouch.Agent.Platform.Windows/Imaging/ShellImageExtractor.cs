using System.Drawing;
using System.Runtime.InteropServices;

namespace SimpleTouch.Platform.Windows.Imaging;

/// <summary>
/// Shell 图标/缩略图提取（0.36.0 文件夹映射）：SHCreateItemFromParsingName →
/// IShellItemImageFactory.GetImage → HBITMAP → GetDIBits（top-down 32bpp PARGB）→ GDI+ 编码。
/// <para>
/// 复用 WindowsTaskbarService 已验证的 GetDIBits + GdipCreateBitmapFromScan0(PARGB) 路径
/// （GdipCreateBitmapFromHBITMAP 对 32bpp alpha DIB 有 InvalidParameter 缺陷）。
/// 调用方必须放在单线程 worker（Shell 调用实测可能偶发阻塞），并自行缓存结果。
/// </para>
/// </summary>
internal static class ShellImageExtractor
{
    public const int FlagBiggerSizeOk = 0x01;
    public const int FlagIconOnly = 0x04;
    public const int FlagThumbnailOnly = 0x08;

    /// <summary>提取 PNG（图标/缩略图；保留 alpha）。失败返回 null + error。</summary>
    public static byte[]? TryExtractPng(string source, int size, bool thumbnailOnly, out string error)
    {
        var pixels = TryExtractPargb(source, size, thumbnailOnly, out var width, out var height, out error);
        if (pixels is null) return null;
        var png = GdiPng.EncodePngFromPargb(width, height, pixels);
        if (png is null) error = "PNG 编码失败";
        return png;
    }

    /// <summary>提取 JPEG（大图预览；质量默认，透明区域会压黑）。失败返回 null + error。</summary>
    public static byte[]? TryExtractJpeg(string source, int size, out string error)
    {
        var pixels = TryExtractPargb(source, size, thumbnailOnly: true, out var width, out var height, out error);
        if (pixels is null) return null;
        var jpeg = GdiPng.EncodeJpegFromPargb(width, height, pixels);
        if (jpeg is null) error = "JPEG 编码失败";
        return jpeg;
    }

    private static byte[]? TryExtractPargb(
        string source, int size, bool thumbnailOnly, out int width, out int height, out string error)
    {
        width = 0;
        height = 0;
        error = "";
        try
        {
            GdiPng.EnsureStarted();
            var iidFactory = new Guid("bcc18b79-ba16-442f-80c4-8a59c30c463b"); // IShellItemImageFactory
            var hr = SHCreateItemFromParsingName(source, IntPtr.Zero, ref iidFactory, out var factoryObj);
            if (hr != 0 || factoryObj is not IShellItemImageFactory factory)
            {
                error = $"SHCreateItem hr=0x{hr:X8}";
                return null;
            }
            IntPtr hbitmap = IntPtr.Zero;
            try
            {
                var flags = FlagBiggerSizeOk | (thumbnailOnly ? FlagThumbnailOnly : FlagIconOnly);
                var gr = factory.GetImage(new Size(size, size), flags, out hbitmap);
                if (gr != 0 || hbitmap == IntPtr.Zero)
                {
                    error = $"GetImage hr=0x{gr:X8}";
                    return null;
                }
                if (GetObject(hbitmap, Marshal.SizeOf<BitmapInfo>(), out var bm) == 0 ||
                    bm.BmWidth <= 0 || bm.BmHeight <= 0)
                {
                    error = "GetObject 失败";
                    return null;
                }
                width = bm.BmWidth;
                height = bm.BmHeight;
                var bmi = new BitmapInfo();
                bmi.BmiHeader.BiSize = (uint)Marshal.SizeOf<BitmapInfoHeader>();
                bmi.BmiHeader.BiWidth = width;
                bmi.BmiHeader.BiHeight = -height; // top-down
                bmi.BmiHeader.BiPlanes = 1;
                bmi.BmiHeader.BiBitCount = 32;
                bmi.BmiHeader.BiCompression = 0; // BI_RGB
                var pixels = new byte[width * 4 * height];
                var hdc = GetDC(IntPtr.Zero);
                try
                {
                    var lines = GetDIBits(hdc, hbitmap, 0, (uint)height, pixels, ref bmi, 0 /* DIB_RGB_COLORS */);
                    if (lines != height)
                    {
                        error = $"GetDIBits lines={lines}";
                        return null;
                    }
                }
                finally
                {
                    ReleaseDC(IntPtr.Zero, hdc);
                }
                return pixels;
            }
            finally
            {
                if (hbitmap != IntPtr.Zero) DeleteObject(hbitmap);
            }
        }
        catch (Exception ex)
        {
            error = ex.Message;
            return null;
        }
    }

    [ComImport]
    [Guid("bcc18b79-ba16-442f-80c4-8a59c30c463b")]
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    private interface IShellItemImageFactory
    {
        /// <summary>返回 HBITMAP（调用方 DeleteObject）。flags: 1=BIGGERSIZEOK, 4=ICONONLY, 8=THUMBNAILONLY。</summary>
        [PreserveSig]
        int GetImage(Size size, int flags, out IntPtr phbm);
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct BitmapInfoHeader
    {
        public uint BiSize;
        public int BiWidth;
        public int BiHeight;
        public ushort BiPlanes;
        public ushort BiBitCount;
        public uint BiCompression;
        public uint BiSizeImage;
        public int BiXPelsPerMeter;
        public int BiYPelsPerMeter;
        public uint BiClrUsed;
        public uint BiClrImportant;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct BitmapInfo
    {
        public BitmapInfoHeader BmiHeader;
        public uint BmiColors;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct BitmapInfoNative
    {
        public int BmType;
        public int BmWidth;
        public int BmHeight;
        public int BmWidthBytes;
        public ushort BmPlanes;
        public ushort BmBitsPixel;
        public IntPtr BmBits;
    }

    [DllImport("shell32.dll", CharSet = CharSet.Unicode)]
    private static extern int SHCreateItemFromParsingName(
        string path, IntPtr pbc, ref Guid riid, [MarshalAs(UnmanagedType.Interface)] out object ppv);

    [DllImport("gdi32.dll")]
    private static extern int GetObject(IntPtr handle, int count, out BitmapInfoNative buffer);

    [DllImport("gdi32.dll")]
    private static extern int GetDIBits(
        IntPtr hdc, IntPtr hbm, uint start, uint lines, byte[] bits, ref BitmapInfo bmi, uint usage);

    [DllImport("user32.dll")]
    private static extern IntPtr GetDC(IntPtr hWnd);

    [DllImport("user32.dll")]
    private static extern int ReleaseDC(IntPtr hWnd, IntPtr hdc);

    [DllImport("gdi32.dll")]
    private static extern bool DeleteObject(IntPtr hObject);
}