using System.Runtime.InteropServices;
using SimpleTouch.Core;
using SimpleTouch.Platform.Windows.Imaging;

namespace SimpleTouch.Platform.Windows;

/// <summary>
/// Windows 剪贴板实现（纯 Win32 P/Invoke，免 WinForms 依赖）：
/// - Set/Get：CF_UNICODETEXT，OpenClipboard 自旋重试（剪贴板可能被其他应用短暂占用）
/// - 监听（0.30.0 升级）：message-only 窗口 + AddClipboardFormatListener → WM_CLIPBOARDUPDATE
///   事件驱动（延迟 &lt;100ms；M3 的 1s 轮询遗留项由此解决）；窗口创建失败自动降级 250ms 轮询
/// - 内容读取（0.30.0）：**文本优先**——非空 CF_UNICODETEXT → 文本；否则注册格式 "PNG"
///   （Snipping Tool / 浏览器常直接给 PNG）→ 否则 CF_DIB 转 PNG；都没有 = None
/// - 图片写入（0.31.0）：PNG → GDI+ 解码转 DIB → CF_DIB + 注册格式 "PNG"（手机快捷粘贴用）
/// </summary>
public sealed class WindowsClipboard : IClipboard, IDisposable
{
    private const uint CfUnicodeText = 13;
    private const uint CfDib = 8;
    private const uint GmemMoveable = 0x0002;

    /// <summary>message-only 窗口类名（RegisterClass 用；进程内唯一）。</summary>
    private const string WindowClassName = "SimpleTouchClipboardListener";

    private const uint WmClipboardUpdate = 0x031D;
    private const uint WmDestroy = 0x0002;
    private const int HwndMessage = -3;
    private const uint WsOverlapped = 0x00000000;

    [DllImport("user32.dll", SetLastError = true)]
    private static extern bool OpenClipboard(IntPtr owner);
    [DllImport("user32.dll")]
    private static extern bool CloseClipboard();
    [DllImport("user32.dll")]
    private static extern bool EmptyClipboard();
    [DllImport("user32.dll", SetLastError = true)]
    private static extern IntPtr SetClipboardData(uint format, IntPtr data);
    [DllImport("user32.dll", SetLastError = true)]
    private static extern IntPtr GetClipboardData(uint format);
    [DllImport("user32.dll")]
    private static extern uint GetClipboardSequenceNumber();
    [DllImport("user32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    private static extern uint RegisterClipboardFormat(string format);
    [DllImport("user32.dll")]
    private static extern IntPtr GetClipboardFormatName(uint format, System.Text.StringBuilder name, int maxCount);
    [DllImport("user32.dll", SetLastError = true)]
    private static extern bool IsClipboardFormatAvailable(uint format);

    // ---- message-only 窗口（事件驱动监听） ----
    [DllImport("user32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    private static extern ushort RegisterClass(ref WndClass lpWndClass);
    [DllImport("user32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    private static extern IntPtr CreateWindowEx(
        uint dwExStyle, string lpClassName, string? lpWindowName, uint dwStyle,
        int x, int y, int w, int h, IntPtr hWndParent, IntPtr hMenu, IntPtr hInstance, IntPtr lpParam);
    [DllImport("user32.dll", SetLastError = true)]
    private static extern bool DestroyWindow(IntPtr hWnd);
    [DllImport("user32.dll")]
    private static extern bool AddClipboardFormatListener(IntPtr hwnd);
    [DllImport("user32.dll")]
    private static extern bool RemoveClipboardFormatListener(IntPtr hwnd);
    [DllImport("user32.dll")]
    private static extern IntPtr DefWindowProc(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
    [DllImport("user32.dll")]
    private static extern int GetMessage(out Msg lpMsg, IntPtr hWnd, uint wMsgFilterMin, uint wMsgFilterMax);
    [DllImport("user32.dll")]
    private static extern bool TranslateMessage(ref Msg lpMsg);
    [DllImport("user32.dll")]
    private static extern IntPtr DispatchMessage(ref Msg lpMsg);
    [DllImport("user32.dll")]
    private static extern bool PostThreadMessage(uint idThread, uint msg, IntPtr wParam, IntPtr lParam);
    [DllImport("user32.dll")]
    private static extern bool PostMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
    [DllImport("kernel32.dll")]
    private static extern uint GetCurrentThreadId();
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
    private static extern IntPtr GetModuleHandle(string? lpModuleName);

    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    private struct WndClass
    {
        public uint Style;
        public IntPtr LpfnWndProc;
        public int CbClsExtra;
        public int CbWndExtra;
        public IntPtr HInstance;
        public IntPtr HIcon;
        public IntPtr HCursor;
        public IntPtr HbrBackground;
        public string? LpszMenuName;
        public string LpszClassName;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct Msg
    {
        public IntPtr HWnd;
        public uint Message;
        public IntPtr WParam;
        public IntPtr LParam;
        public uint Time;
        public int PtX;
        public int PtY;
    }

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern IntPtr GlobalAlloc(uint flags, nuint bytes);
    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern IntPtr GlobalLock(IntPtr handle);
    [DllImport("kernel32.dll")]
    private static extern bool GlobalUnlock(IntPtr handle);
    [DllImport("kernel32.dll")]
    private static extern IntPtr GlobalFree(IntPtr handle);
    [DllImport("kernel32.dll")]
    private static extern nuint GlobalSize(IntPtr handle);

    public event Action<ClipboardSnapshot>? ContentChanged;

    private volatile bool _running;
    private Thread? _monitorThread;
    private uint _monitorThreadId;
    private IntPtr _hwnd;
    private string _monitorMode = "off";

    /// <summary>最近一次抛出的内容指纹（防抖后重复事件去重；仅监听线程读写）。</summary>
    private string? _lastFingerprint;

    /// <summary>WndProc 委托必须进程级持有，否则 GC 回收后窗口消息回调会崩进程。</summary>
    private static readonly WndProcDelegate WndProcRef = StaticWndProc;
    private delegate IntPtr WndProcDelegate(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);

    /// <summary>WndProc 分发目标（进程内单实例；AgentHost 只构造一个 WindowsClipboard）。</summary>
    private static WindowsClipboard? _wndProcInstance;

    public WindowsClipboard()
    {
        _wndProcInstance = this;
    }

    public string MonitorMode => _monitorMode;

    public void StartMonitoring()
    {
        if (_monitorThread is not null) return;
        _running = true;
        _monitorThread = new Thread(MonitorLoop) { IsBackground = true, Name = "clipboard-monitor" };
        _monitorThread.Start();
    }

    private void MonitorLoop()
    {
        _monitorThreadId = GetCurrentThreadId();
        try
        {
            if (TryCreateMessageWindow())
            {
                _monitorMode = "event";
                Log.Info("剪贴板监听: 事件驱动（WM_CLIPBOARDUPDATE）");
                // 记下当前指纹，避免启动时的既有内容被当作变更
                _lastFingerprint = Fingerprint(ReadContent());
                MessageLoop();
            }
            else
            {
                Log.Warn("剪贴板监听: 消息窗口创建失败 → 降级 250ms 轮询");
                PollLoop();
            }
        }
        catch (Exception ex)
        {
            Log.Warn($"剪贴板监听异常退出: {ex.Message}");
        }
        finally
        {
            _monitorMode = "off";
            if (_hwnd != IntPtr.Zero)
            {
                RemoveClipboardFormatListener(_hwnd);
                DestroyWindow(_hwnd);
                _hwnd = IntPtr.Zero;
            }
        }
    }

    private bool TryCreateMessageWindow()
    {
        try
        {
            var wc = new WndClass
            {
                LpfnWndProc = Marshal.GetFunctionPointerForDelegate(WndProcRef),
                HInstance = GetModuleHandle(null),
                LpszClassName = WindowClassName,
            };
            // 类已注册（重复启动）时 RegisterClass 返回 0/ERROR_CLASS_ALREADY_EXISTS，可继续用
            RegisterClass(ref wc);
            _hwnd = CreateWindowEx(0, WindowClassName, "SimpleTouch Clipboard", WsOverlapped,
                0, 0, 0, 0, new IntPtr(HwndMessage), IntPtr.Zero, wc.HInstance, IntPtr.Zero);
            if (_hwnd == IntPtr.Zero)
            {
                Log.Warn($"CreateWindowEx 失败 (0x{Marshal.GetLastWin32Error():X})");
                return false;
            }
            return AddClipboardFormatListener(_hwnd);
        }
        catch (Exception ex)
        {
            Log.Warn($"剪贴板消息窗口初始化异常: {ex.Message}");
            return false;
        }
    }

    private void MessageLoop()
    {
        while (_running)
        {
            var r = GetMessage(out var msg, IntPtr.Zero, 0, 0);
            if (r == 0 || r == -1) break; // WM_QUIT / 错误
            TranslateMessage(ref msg);
            DispatchMessage(ref msg);
        }
    }

    private static IntPtr StaticWndProc(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam)
    {
        // 实例方法访问需静态入口：进程内单实例场景直接取静态引用
        return _wndProcInstance?.OnWindowMessage(hWnd, msg, wParam, lParam)
               ?? DefWindowProc(hWnd, msg, wParam, lParam);
    }

    private IntPtr OnWindowMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam)
    {
        if (msg == WmClipboardUpdate)
        {
            // 一次复制常触发多条 WM_CLIPBOARDUPDATE（格式逐个写入）：50ms 去抖后再读
            Thread.Sleep(50);
            try
            {
                var snapshot = ReadContent();
                var fp = Fingerprint(snapshot);
                if (fp == _lastFingerprint) return IntPtr.Zero;
                _lastFingerprint = fp;
                if (snapshot.Kind != ClipboardKind.None) ContentChanged?.Invoke(snapshot);
            }
            catch
            {
                // 监听永不因单次读失败中断
            }
            return IntPtr.Zero;
        }
        if (msg == WmDestroy) return IntPtr.Zero;
        return DefWindowProc(hWnd, msg, wParam, lParam);
    }

    private void PollLoop()
    {
        _monitorMode = "poll";
        var lastSeq = GetClipboardSequenceNumber();
        _lastFingerprint = Fingerprint(ReadContent());
        while (_running)
        {
            Thread.Sleep(250);
            try
            {
                var seq = GetClipboardSequenceNumber();
                if (seq == lastSeq) continue;
                lastSeq = seq;

                var snapshot = ReadContent();
                var fp = Fingerprint(snapshot);
                if (fp == _lastFingerprint) continue;
                _lastFingerprint = fp;
                if (snapshot.Kind != ClipboardKind.None) ContentChanged?.Invoke(snapshot);
            }
            catch
            {
                // 监听永不因单次读失败中断
            }
        }
    }

    /// <summary>内容指纹（去重用）：文本用长度+内容哈希；图片用长度+首尾各 32B 哈希。</summary>
    private static string Fingerprint(ClipboardSnapshot s) => s.Kind switch
    {
        ClipboardKind.Text => $"T:{s.Text?.Length ?? 0}:{s.Text?.GetHashCode()}",
        ClipboardKind.Image => ImageFingerprint(s.Png),
        _ => "N",
    };

    private static string ImageFingerprint(byte[]? png)
    {
        if (png is null || png.Length == 0) return "N";
        var head = png.AsSpan(0, Math.Min(32, png.Length)).ToArray();
        var tail = png.AsSpan(Math.Max(0, png.Length - 32)).ToArray();
        return $"I:{png.Length}:{Convert.ToHexString(head)}:{Convert.ToHexString(tail)}";
    }

    public void SetText(string text)
    {
        var bytes = System.Text.Encoding.Unicode.GetBytes(text + "\0"); // CF_UNICODETEXT = UTF-16LE 含终止符
        var handle = IntPtr.Zero;
        SpinUntilClipboardOpen();
        try
        {
            EmptyClipboard();
            handle = AllocGlobal(bytes);
            if (handle == IntPtr.Zero)
                throw new InvalidOperationException("GlobalAlloc/GlobalLock 失败");
            if (SetClipboardData(CfUnicodeText, handle) == IntPtr.Zero)
                throw new InvalidOperationException($"SetClipboardData 失败 (0x{Marshal.GetLastWin32Error():X})");
            handle = IntPtr.Zero; // 所有权已转移给系统，不 GlobalFree
        }
        finally
        {
            if (handle != IntPtr.Zero) GlobalFree(handle);
            CloseClipboard();
        }
    }

    /// <summary>
    /// 写入图片剪贴板（0.31.0）：PNG → DIB（CF_DIB）+ 注册格式 "PNG"。
    /// 同时写 "PNG" 的目的：① 支持 PNG 的应用保留 alpha；② 剪贴板监听 ReadContent 优先读回
    /// 原始 PNG 字节，使手机快捷粘贴的防回环指纹（长度+首尾哈希）能精确匹配。
    /// </summary>
    public ClipboardImageWriteResult SetImage(byte[] png)
    {
        if (png is null || png.Length == 0) return ClipboardImageWriteResult.DecodeFailed;
        var dib = GdiPng.PngToDib(png);
        if (dib is null || dib.Length < 40) return ClipboardImageWriteResult.DecodeFailed;

        if (!SpinUntilClipboardOpen()) return ClipboardImageWriteResult.WriteFailed;
        var dibHandle = IntPtr.Zero;
        var pngHandle = IntPtr.Zero;
        try
        {
            if (!EmptyClipboard()) return ClipboardImageWriteResult.WriteFailed;

            dibHandle = AllocGlobal(dib);
            if (dibHandle == IntPtr.Zero || SetClipboardData(CfDib, dibHandle) == IntPtr.Zero)
                return ClipboardImageWriteResult.WriteFailed;
            dibHandle = IntPtr.Zero; // 所有权已转移

            var pngFormat = RegisterClipboardFormat("PNG");
            if (pngFormat != 0)
            {
                pngHandle = AllocGlobal(png);
                if (pngHandle != IntPtr.Zero && SetClipboardData(pngFormat, pngHandle) != IntPtr.Zero)
                    pngHandle = IntPtr.Zero; // 所有权已转移；失败则释放，CF_DIB 仍可用
            }
            return ClipboardImageWriteResult.Ok;
        }
        catch (Exception)
        {
            return ClipboardImageWriteResult.WriteFailed;
        }
        finally
        {
            if (dibHandle != IntPtr.Zero) GlobalFree(dibHandle);
            if (pngHandle != IntPtr.Zero) GlobalFree(pngHandle);
            CloseClipboard();
        }
    }

    /// <summary>字节数组 → GMEM_MOVEABLE 全局内存句柄（失败返回 Zero；调用方负责转移/释放）。</summary>
    private static IntPtr AllocGlobal(byte[] bytes)
    {
        var handle = GlobalAlloc(GmemMoveable, (nuint)bytes.Length);
        if (handle == IntPtr.Zero) return IntPtr.Zero;
        var ptr = GlobalLock(handle);
        if (ptr == IntPtr.Zero)
        {
            GlobalFree(handle);
            return IntPtr.Zero;
        }
        Marshal.Copy(bytes, 0, ptr, bytes.Length);
        GlobalUnlock(handle);
        return handle;
    }

    public string? GetText()
    {
        if (!SpinUntilClipboardOpen()) return null;
        try
        {
            return ReadTextUnlocked();
        }
        finally
        {
            CloseClipboard();
        }
    }

    /// <summary>在已打开剪贴板的前提下读 CF_UNICODETEXT（空串=格式存在但内容为空）。</summary>
    private static string? ReadTextUnlocked()
    {
        var handle = GetClipboardData(CfUnicodeText);
        if (handle == IntPtr.Zero) return null;
        var ptr = GlobalLock(handle);
        if (ptr == IntPtr.Zero) return null;
        try
        {
            // 剪贴板文本按约定以 '\0' 结尾；GlobalSize 对其他进程分配的句柄不可靠，
            // 直接扫描终止符（上限 1M 字符防失控）
            const int MaxChars = 1 << 20;
            var len = 0;
            while (len < MaxChars && Marshal.ReadInt16(ptr, len * 2) != 0) len++;
            if (len == 0) return string.Empty;
            var chars = new char[len];
            Marshal.Copy(ptr, chars, 0, len);
            return new string(chars);
        }
        finally
        {
            GlobalUnlock(handle);
        }
    }

    public ClipboardSnapshot ReadContent()
    {
        if (!SpinUntilClipboardOpen()) return ClipboardSnapshot.None;
        try
        {
            // ① 文本优先（非空文本才算；空串视为「无可用内容」，继续看图片）
            var text = ReadTextUnlocked();
            if (!string.IsNullOrEmpty(text)) return new ClipboardSnapshot(ClipboardKind.Text, text, null);

            // ② 注册格式 "PNG"（Snipping Tool / Chrome / Firefox 常直接提供，保真含 alpha）
            var pngFormat = RegisterClipboardFormat("PNG");
            if (pngFormat != 0 && IsClipboardFormatAvailable(pngFormat))
            {
                var png = ReadPngFormat(pngFormat);
                if (png is not null)
                {
                    var (w, h) = PngSize(png);
                    return new ClipboardSnapshot(ClipboardKind.Image, null, png, w, h);
                }
            }

            // ③ CF_DIB → PNG（老式截屏工具/画图走此路）
            if (IsClipboardFormatAvailable(CfDib))
            {
                var png = ReadDibAsPng();
                if (png is not null)
                {
                    var (w, h) = PngSize(png);
                    return new ClipboardSnapshot(ClipboardKind.Image, null, png, w, h);
                }
            }
            return ClipboardSnapshot.None;
        }
        finally
        {
            CloseClipboard();
        }
    }

    /// <summary>读取注册格式 "PNG" 的裸 PNG 字节（句柄内存长度用 GlobalSize，PNG 由本进程外写入亦可用）。</summary>
    private static byte[]? ReadPngFormat(uint format)
    {
        var handle = GetClipboardData(format);
        if (handle == IntPtr.Zero) return null;
        // PNG 流常以 IStream 提供：优先走 GlobalLock 直读（多数应用给 HGLOBAL）
        var ptr = GlobalLock(handle);
        if (ptr != IntPtr.Zero)
        {
            try
            {
                var size = (int)GlobalSize(handle);
                if (size <= 0) return null;
                var bytes = new byte[size];
                Marshal.Copy(ptr, bytes, 0, size);
                return LooksLikePng(bytes) ? bytes : null;
            }
            finally
            {
                GlobalUnlock(handle);
            }
        }
        return null;
    }

    private static bool LooksLikePng(byte[] bytes) =>
        bytes.Length > 8 && bytes[0] == 0x89 && bytes[1] == 0x50 && bytes[2] == 0x4E && bytes[3] == 0x47;

    /// <summary>读 CF_DIB → 像素 → PNG。支持 24/32bpp BI_RGB 与 BI_BITFIELDS；8bpp/调色板/RLE 不支持。</summary>
    private static byte[]? ReadDibAsPng()
    {
        var handle = GetClipboardData(CfDib);
        if (handle == IntPtr.Zero) return null;
        var ptr = GlobalLock(handle);
        if (ptr == IntPtr.Zero) return null;
        try
        {
            var size = (int)GlobalSize(handle);
            if (size < 40) return null;
            var dib = new byte[size];
            Marshal.Copy(ptr, dib, 0, size);
            return DibToPng(dib);
        }
        finally
        {
            GlobalUnlock(handle);
        }
    }

    /// <summary>
    /// DIB（BITMAPINFOHEADER + 调色板 + 像素）转 PNG。<see cref="DibToPng"/> 为纯函数（便于单测）。
    /// </summary>
    internal static byte[]? DibToPng(byte[] dib)
    {
        if (dib.Length < 40) return null;
        var headerSize = BitConverter.ToUInt32(dib, 0);
        var width = BitConverter.ToInt32(dib, 4);
        var rawHeight = BitConverter.ToInt32(dib, 8);
        var bitCount = BitConverter.ToUInt16(dib, 14);
        var compression = BitConverter.ToUInt32(dib, 16);
        if (headerSize < 40 || width <= 0 || rawHeight == 0) return null;
        var height = Math.Abs(rawHeight);
        var topDown = rawHeight < 0;
        if (bitCount != 24 && bitCount != 32) return null;
        if (compression != 0 /*BI_RGB*/ && compression != 3 /*BI_BITFIELDS*/) return null;

        var bytesPerPixel = bitCount / 8;
        var stride = ((width * bitCount + 31) / 32) * 4;
        var pixelOffset = 40L;
        if (compression == 3 && bitCount == 32) pixelOffset += 12; // 3 个颜色掩码
        var needed = pixelOffset + (long)stride * height;
        if (dib.Length < needed) return null;

        // 转 GDI+ PARGB（BGRA + 预乘 alpha），行序统一为 top-down
        var argb = new byte[width * 4 * height];
        var hasAlpha = false;
        for (var y = 0; y < height; y++)
        {
            var srcRow = (int)(pixelOffset + (long)(topDown ? y : height - 1 - y) * stride);
            var dstRow = y * width * 4;
            for (var x = 0; x < width; x++)
            {
                var s = srcRow + x * bytesPerPixel;
                var d = dstRow + x * 4;
                byte b = dib[s], g = dib[s + 1], r = dib[s + 2];
                byte a = bytesPerPixel == 4 ? dib[s + 3] : (byte)255;
                if (a != 0) hasAlpha = true;
                argb[d] = b;
                argb[d + 1] = g;
                argb[d + 2] = r;
                argb[d + 3] = a;
            }
        }
        // 32bpp DIB 的 alpha 通道常被截屏工具整片写 0（语义上应为不透明）→ 全 0 时强制不透明
        if (bytesPerPixel == 4 && !hasAlpha)
        {
            for (var i = 3; i < argb.Length; i += 4) argb[i] = 255;
        }
        // PARGB 需预乘：GDI+ 的 PixelFormat32bppPargb 明确要求，否则半透明边缘发白
        if (bytesPerPixel == 4 && hasAlpha)
        {
            for (var i = 0; i < argb.Length; i += 4)
            {
                var a = argb[i + 3];
                if (a == 255 || a == 0) continue;
                argb[i] = (byte)(argb[i] * a / 255);
                argb[i + 1] = (byte)(argb[i + 1] * a / 255);
                argb[i + 2] = (byte)(argb[i + 2] * a / 255);
            }
        }
        return GdiPng.EncodePngFromPargb(width, height, argb);
    }

    /// <summary>从 PNG IHDR 读宽高（失败返回 0,0；仅用于展示，不影响解码）。</summary>
    internal static (int Width, int Height) PngSize(byte[] png)
    {
        // 8B 签名 + 4B 长度 + 4B "IHDR" + 4B 宽 + 4B 高
        if (png.Length < 24 || !LooksLikePng(png)) return (0, 0);
        var w = (png[16] << 24) | (png[17] << 16) | (png[18] << 8) | png[19];
        var h = (png[20] << 24) | (png[21] << 16) | (png[22] << 8) | png[23];
        return (w, h);
    }

    /// <summary>OpenClipboard 自旋重试：剪贴板可能被其他进程短暂占用（~200ms 上限）。</summary>
    private static bool SpinUntilClipboardOpen()
    {
        for (var i = 0; i < 10; i++)
        {
            if (OpenClipboard(IntPtr.Zero)) return true;
            Thread.Sleep(20);
        }
        return false;
    }

    public void Dispose()
    {
        _running = false;
        // 唤醒消息循环（GetMessage 阻塞中）→ 线程退出并清理窗口
        if (_monitorThreadId != 0) PostThreadMessage(_monitorThreadId, 0x0012 /*WM_QUIT*/, IntPtr.Zero, IntPtr.Zero);
        if (_hwnd != IntPtr.Zero) PostMessage(_hwnd, WmDestroy, IntPtr.Zero, IntPtr.Zero);
    }
}