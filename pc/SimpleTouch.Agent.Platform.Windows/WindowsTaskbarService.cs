using System.Collections.Concurrent;
using System.Diagnostics;
using System.Drawing;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.ComTypes;
using SimpleTouch.Core;
using SimpleTouch.Core.Protocol;
using SimpleTouch.Core.Taskbar;

namespace SimpleTouch.Platform.Windows;

/// <summary>
/// Windows 任务栏镜像服务（0.24.0，协议 v1.6 TASKBAR_*）——WindowsClipboard 轮询先例：
/// - 快照：1s 轮询 EnumWindows（可见+无 owner+非 toolwindow+非 cloaked+非空标题+排除 shell
///   类）+ 固定项（User Pinned\TaskBar\*.lnk 经 IShellLink 解析目标/AUMID）→ 与运行窗口按
///   exe/AUMID 匹配 → pinned 序+余下窗口 z 序合并 → diff 变化才发全量 SYNC
/// - 动作：ACTIVATE=仿真任务栏单击（前台→SW_MINIMIZE、最小化→SW_RESTORE+SetForeground、
///   后台→SetForeground+AttachThreadInput 前台锁解法）；CLOSE=PostMessage WM_CLOSE（应用自身
///   保存提示兜底）；LAUNCH=ShellExecute .lnk；id 校验 ∈ 当前快照集合防陈旧误操作
/// - 图标：SHCreateItemFromParsingName(exe | shell:AppsFolder\&lt;aumid&gt; | .lnk) →
///   IShellItemImageFactory.GetImage(64×64, ICONONLY) → HBITMAP → GDI+（gdiplus P/Invoke，
///   免 System.Drawing 依赖——仅用其 PNG 编码器 CLSID 与编码 API）→ 分帧 PNG 拉取应答
/// </summary>
public sealed class WindowsTaskbarService : IDisposable
{
    /// <summary>快照变化事件（diff 变化才触发；轮询线程触发，调用方自行 SendAsync）。</summary>
    public event Action<IReadOnlyList<TaskbarItemInfo>>? SnapshotChanged;

    private const int PollIntervalMs = 1000;

    /// <summary>固定项（.lnk COM 解析）刷新周期：COM shell 调用有偶发阻塞风险，降频到 30s（运行窗口每秒枚举）。</summary>
    private const int PinnedRefreshIntervalMs = 30_000;

    /// <summary>排除的 shell/系统类（任务栏自身、桌面、输入体验窗口等）。</summary>
    private static readonly HashSet<string> ExcludedClasses = new(StringComparer.Ordinal)
    {
        "Shell_TrayWnd", "Shell_SecondaryTrayWnd", "Progman", "WorkerW",
        "Windows.UI.Core.CoreWindow", "XamlExplorerHostIslandWindow",
    };

    // ---------- 会话状态（volatile + lock，与 AgentHost 事件线程解耦） ----------

    private volatile bool _running;
    private Thread? _pollThread;
    private IReadOnlyList<TaskbarItemInfo>? _lastSnapshot;
    private readonly object _gate = new();

    /// <summary>快照条目 id → 目标（窗口句柄 / 固定项 .lnk 路径），动作与图标解析的合法性来源。</summary>
    private readonly ConcurrentDictionary<long, TaskbarTarget> _targets = new();

    /// <summary>iconId hash（REQ 载荷）→ 身份串（exe/AUMID/shell: 路径）——协议只传 hash，PC 端持映射表。</summary>
    private readonly ConcurrentDictionary<string, string> _iconIdentity = new();
    private readonly ConcurrentDictionary<string, byte[]> _iconCache = new();

    /// <summary>固定项缓存（COM 解析降频 30s——SHCreateItemFromParsingName 等调用实测可偶发阻塞拖死轮询线程）。</summary>
    private List<PinnedInfo> _pinsCache = [];
    private long _pinsLastRefreshTicks;

    /// <summary>GDI+ 进程初始化令牌（惰性，PNG 编码用）。</summary>
    private static readonly object GdiplusInitGate = new();
    private static bool _gdiplusStarted;
    private static nuint _gdiplusToken;

    /// <summary>快照条目目标（窗口 / 固定项）。</summary>
    private sealed record TaskbarTarget(IntPtr? Window, string? LaunchPath, string Identity);

    public void Start()
    {
        if (_pollThread is not null) return;
        _running = true;
        _pollThread = new Thread(PollLoop) { IsBackground = true, Name = "taskbar-poll" };
        _pollThread.Start();
    }

    /// <summary>会话建立：强制全量重发（清 diff 基线；AgentHost 在 READY 后调用）。</summary>
    public void OnSessionStarted()
    {
        lock (_gate) _lastSnapshot = null;
    }

    /// <summary>会话断开：清基线与目标表（重连后重发全量，陈旧 hwnd 不可再动作）。</summary>
    public void OnSessionEnded()
    {
        lock (_gate) _lastSnapshot = null;
        _targets.Clear();
        _iconIdentity.Clear();
    }

    private void PollLoop()
    {
        while (_running)
        {
            Thread.Sleep(PollIntervalMs);
            var sw = Stopwatch.StartNew();
            try
            {
                var (snapshot, targets) = BuildSnapshot();
                if (sw.ElapsedMilliseconds > 5000)
                {
                    Log.Warn($"TASKBAR_POLL 单轮耗时 {sw.ElapsedMilliseconds}ms（阈值 5000，疑似 COM 阻塞）");
                }
                lock (_gate)
                {
                    if (TaskbarSnapshot.HasChanged(_lastSnapshot ?? [], snapshot))
                    {
                        _lastSnapshot = snapshot;
                        _targets.Clear();
                        foreach (var (id, target) in targets) _targets[id] = target;
                        SnapshotChanged?.Invoke(snapshot);
                    }
                }
            }
            catch
            {
                // 轮询永不因单次枚举失败中断（同 clipboard-poll 哲学）
            }
        }
    }

    // ---------- 快照构建 ----------

    /// <summary>构建快照：pinned 序（匹配到运行窗口则替换为窗口项）+ 余下窗口 z 序；截断到 MaxItems。</summary>
    private (List<TaskbarItemInfo> Items, Dictionary<long, TaskbarTarget> Targets) BuildSnapshot()
    {
        var targets = new Dictionary<long, TaskbarTarget>();
        var windows = EnumerateWindows(); // z 序（EnumWindows 自顶向下）

        // 固定项解析（COM 降频缓存 30s；运行窗口每秒枚举）
        var pins = GetPinnedCached();
        var remainingWindows = new List<WindowMeta>(windows);
        var usedWindowIndices = new HashSet<int>();
        var items = new List<TaskbarItemInfo>();

        void AddWindowItem(WindowMeta meta, byte state)
        {
            items.Add(new TaskbarItemInfo(
                meta.Hwnd.ToInt64(), state,
                TaskbarSnapshot.ComputeIconId(meta.Identity),
                TaskbarSnapshot.TruncateTitle(meta.Title)));
            targets[meta.Hwnd.ToInt64()] = new TaskbarTarget(meta.Hwnd, null, meta.Identity);
            _iconIdentity[TaskbarSnapshot.ComputeIconId(meta.Identity)] = meta.Identity;
        }

        // 固定项位次优先：匹配上的展示运行窗口（保留窗口真实状态），未匹配的展示固定项
        foreach (var pin in pins)
        {
            var matched = -1;
            for (var i = 0; i < remainingWindows.Count; i++)
            {
                if (usedWindowIndices.Contains(i)) continue;
                if (!IdentityEquals(remainingWindows[i].Identity, pin.Identity)) continue;
                matched = i;
                break;
            }
            if (matched >= 0)
            {
                var meta = remainingWindows[matched];
                usedWindowIndices.Add(matched);
                AddWindowItem(meta, StateOf(meta.Hwnd));
            }
            else if (pin.LaunchPath is not null)
            {
                var id = TaskbarSnapshot.StableItemId(pin.LaunchPath);
                items.Add(new TaskbarItemInfo(
                    id, ProtocolConsts.Taskbar.ItemState.PinnedNotRunning,
                    TaskbarSnapshot.ComputeIconId(pin.Identity),
                    TaskbarSnapshot.TruncateTitle(pin.Title)));
                targets[id] = new TaskbarTarget(null, pin.LaunchPath, pin.Identity);
                _iconIdentity[TaskbarSnapshot.ComputeIconId(pin.Identity)] = pin.Identity;
            }
        }
        // 余下运行窗口按 z 序追加（非固定的普通窗口）
        for (var i = 0; i < remainingWindows.Count; i++)
        {
            if (usedWindowIndices.Contains(i)) continue;
            AddWindowItem(remainingWindows[i], StateOf(remainingWindows[i].Hwnd));
        }

        return (items.Take(ProtocolConsts.Taskbar.MaxItems).ToList(), targets);
    }

    private static bool IdentityEquals(string a, string b)
        => string.Equals(a, b, StringComparison.OrdinalIgnoreCase);

    private static byte StateOf(IntPtr hwnd)
        => IsIconic(hwnd) ? ProtocolConsts.Taskbar.ItemState.Minimized
           : GetForegroundWindow() == hwnd ? ProtocolConsts.Taskbar.ItemState.Foreground
           : ProtocolConsts.Taskbar.ItemState.Normal;

    private sealed record WindowMeta(IntPtr Hwnd, string Title, string Identity, string ExePath);

    /// <summary>任务栏按钮语义窗口枚举（z 序）：过滤规则见类注释；Identity=exe 路径或 "aumid:&lt;值&gt;"。</summary>
    private static List<WindowMeta> EnumerateWindows()
    {
        var list = new List<WindowMeta>();
        EnumWindows((hwnd, _) =>
        {
            try
            {
                if (!IsWindowVisible(hwnd)) return true;
                if ((GetWindowLong(hwnd, GwlExstyle) & WsExToolWindow) != 0) return true;
                if (GetWindow(hwnd, GwOwner) != IntPtr.Zero) return true;
                if (IsCloaked(hwnd)) return true;
                var title = GetWindowTitle(hwnd);
                if (string.IsNullOrWhiteSpace(title)) return true;
                var className = GetWindowClass(hwnd);
                if (ExcludedClasses.Contains(className)) return true;

                GetWindowThreadProcessId(hwnd, out var pid);
                if (pid == 0 || pid == Environment.ProcessId) return true;

                var identity = ResolveWindowIdentity(hwnd, pid, className, out var exePath);
                if (identity is null) return true; // 进程已退出/拒绝访问：窗口即将消失，跳过
                list.Add(new WindowMeta(hwnd, title, identity, exePath ?? string.Empty));
            }
            catch
            {
                // 单窗口失败不中断枚举
            }
            return true;
        }, IntPtr.Zero);
        return list;
    }

    private static string GetWindowTitle(IntPtr hwnd)
    {
        var sb = new System.Text.StringBuilder(256);
        var len = GetWindowText(hwnd, sb, sb.Capacity);
        return len > 0 ? sb.ToString(0, len) : string.Empty;
    }

    private static string GetWindowClass(IntPtr hwnd)
    {
        var sb = new System.Text.StringBuilder(256);
        var len = GetClassName(hwnd, sb, sb.Capacity);
        return len > 0 ? sb.ToString(0, len) : string.Empty;
    }

    /// <summary>
    /// 窗口身份解析（图标/固定项匹配的键）：优先 GetApplicationUserModelId（packaged/UWP 进程）；
    /// ApplicationFrameWindow 的宿主进程是 ApplicationFrameHost.exe（多 frame 共享），
    /// 经子窗口（Windows.UI.Core.CoreWindow）pid 解析真实应用的 AUMID；普通窗口 → exe 路径。
    /// </summary>
    private static string? ResolveWindowIdentity(IntPtr hwnd, uint pid, string className, out string? exePath)
    {
        exePath = null;
        var hProcess = OpenProcess(ProgressQueryLimitedInformation, false, pid);
        if (hProcess == IntPtr.Zero) return null;
        try
        {
            var aumid = TryGetAumid(hProcess);
            if (aumid is null && className == "ApplicationFrameWindow")
            {
                var childPid = FindAppFrameChildPid(hwnd);
                if (childPid is { } cp && cp != pid)
                {
                    var hChild = OpenProcess(ProgressQueryLimitedInformation, false, cp);
                    if (hChild != IntPtr.Zero)
                    {
                        try { aumid = TryGetAumid(hChild); }
                        finally { CloseHandle(hChild); }
                    }
                }
            }
            var pathBuffer = new char[1024];
            var pathLen = (uint)pathBuffer.Length;
            if (QueryFullProcessImageName(hProcess, 0, pathBuffer, ref pathLen) && pathLen > 0)
            {
                exePath = new string(pathBuffer, 0, (int)pathLen);
            }
            if (aumid is not null) return $"aumid:{aumid}";
            return exePath;
        }
        finally
        {
            CloseHandle(hProcess);
        }
    }

    private static string? TryGetAumid(IntPtr hProcess)
    {
        var buffer = new char[256];
        var len = (uint)buffer.Length;
        if (GetApplicationUserModelId(hProcess, buffer, ref len) != 0 || len == 0) return null;
        return new string(buffer, 0, (int)len - 1); // 长度含终止符
    }

    /// <summary>UWP frame 宿主窗口的子窗口 pid（真实应用进程，区别于 ApplicationFrameHost）。</summary>
    private static uint? FindAppFrameChildPid(IntPtr frameHwnd)
    {
        uint? found = null;
        EnumChildWindows(frameHwnd, (hwnd, _) =>
        {
            GetWindowThreadProcessId(hwnd, out var pid);
            if (pid != 0) found = pid;
            return false; // 取首个子窗口即止
        }, IntPtr.Zero);
        return found;
    }

    [DllImport("user32.dll")]
    private static extern bool EnumChildWindows(IntPtr parent, EnumWindowsProc cb, IntPtr lParam);

    private sealed record PinnedInfo(string Title, string Identity, string LaunchPath);

    /// <summary>固定项枚举（30s 缓存）：COM 解析降频，防 shell 调用偶发阻塞拖死轮询线程。</summary>
    private List<PinnedInfo> GetPinnedCached()
    {
        var now = Environment.TickCount64;
        if (_pinsCache.Count == 0 || now - _pinsLastRefreshTicks > PinnedRefreshIntervalMs)
        {
            _pinsCache = EnumeratePinned();
            _pinsLastRefreshTicks = now;
        }
        return _pinsCache;
    }

    /// <summary>固定项枚举：%APPDATA%\Microsoft\Internet Explorer\Quick Launch\User Pinned\TaskBar\*.lnk。</summary>
    private static List<PinnedInfo> EnumeratePinned()
    {
        var pins = new List<PinnedInfo>();
        try
        {
            var dir = Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
                "Microsoft", "Internet Explorer", "Quick Launch", "User Pinned", "TaskBar");
            if (!Directory.Exists(dir)) return pins;

            foreach (var lnk in Directory.GetFiles(dir, "*.lnk"))
            {
                try
                {
                    var target = ResolveShortcut(lnk, out var aumid);
                    var identity = target is not null && File.Exists(target)
                        ? target
                        : aumid is not null ? $"aumid:{aumid}" : lnk;
                    pins.Add(new PinnedInfo(Path.GetFileNameWithoutExtension(lnk), identity, lnk));
                }
                catch
                {
                    // 单个 .lnk 解析失败跳过（损坏快捷方式）
                }
            }
        }
        catch
        {
            // 固定项枚举失败不致命（快照仍含运行窗口）
        }
        return pins;
    }

    /// <summary>
    /// IShellLink 解析 .lnk 目标（GetIDList→SHGetPathFromIDListW 纯 P/Invoke——COM 接口字符串
    /// 出参实测被 marshaler 按 ANSI 读回产生错位乱码，详见 E2E 经验）+ IPropertyStore 读 AUMID。
    /// </summary>
    private static string? ResolveShortcut(string lnkPath, out string? aumid)
    {
        aumid = null;
        IShellLinkW? link = null;
        try
        {
            link = (IShellLinkW)new ShellLinkC();
            ((IPersistFile)link).Load(lnkPath, 0 /* STGM_READ */);
            link.GetIDList(out var pidl);
            if (pidl == IntPtr.Zero) return null;
            try
            {
                var pathBuilder = new System.Text.StringBuilder(1024);
                if (!SHGetPathFromIDList(pidl, pathBuilder)) return null;
                var target = pathBuilder.ToString();
                if (string.IsNullOrEmpty(target))
                {
                    // 目标解析失败（UWP pin 等）：读 shell item 的 System.AppUserModel.ID 属性
                    aumid = ReadLnkAumid(lnkPath);
                }
                return string.IsNullOrEmpty(target) ? null : target;
            }
            finally
            {
                ILFree(pidl);
            }
        }
        catch
        {
            return null;
        }
        finally
        {
            if (link is not null && Marshal.IsComObject(link)) Marshal.ReleaseComObject(link);
        }
    }

    /// <summary>读 .lnk shell item 的 System.AppUserModel.ID（UWP 固定项身份，best-effort）。</summary>
    private static string? ReadLnkAumid(string lnkPath)
    {
        try
        {
            var iidShellItem2 = new Guid("7e9fb8d4-5ea8-40d9-8c1c-1d3a5b0f6c3d"); // IShellItem2
            var hr = SHCreateItemFromParsingName(lnkPath, IntPtr.Zero, ref iidShellItem2, out object item);
            if (hr != 0 || item is not IShellItem2 item2) return null;
            try
            {
                var iidPropStore = new Guid("886d8eeb-8cf2-444e-8edd-49d9cb6cf81a"); // IPropertyStore
                item2.GetPropertyStore(0 /* GPS_DEFAULT */, ref iidPropStore, out object storeObj);
                if (storeObj is not IPropertyStore store) return null;
                try
                {
                    var pkey = PkeyAppUserModelId;
                    store.GetValue(ref pkey, out var value);
                    if (value.vt == 31 /* VT_LPWSTR */ && value.pwszVal != IntPtr.Zero)
                    {
                        return Marshal.PtrToStringUni(value.pwszVal);
                    }
                    return null;
                }
                finally
                {
                    if (Marshal.IsComObject(store)) Marshal.ReleaseComObject(store);
                }
            }
            finally
            {
                if (Marshal.IsComObject(item2)) Marshal.ReleaseComObject(item2);
            }
        }
        catch
        {
            return null;
        }
    }

    private static readonly PropertyKey PkeyAppUserModelId = new(
        unchecked((int)0x9F4C2855), unchecked((short)0x935B), unchecked((short)0x4326),
        0xA8, 0x18, 0xD0, 0x96, 0x5F, 0x85, 0xE3, 0x86, 4);

    // ---------- 动作处理（AgentHost 收 TASKBAR_ACTION 后调用；瞬时注入不入线程池） ----------

    /// <summary>执行任务栏动作；id 不在当前快照集合时忽略（陈旧 id 防误操作）。</summary>
    public void HandleAction(long id, byte action)
    {
        if (!_targets.TryGetValue(id, out var target))
        {
            Log.Warn($"TASKBAR_ACTION id=0x{id:X} 不在当前快照集合，已忽略（陈旧 id）");
            return;
        }
        try
        {
            switch (action)
            {
                case ProtocolConsts.Taskbar.Action.Activate when target.Window is { } hwnd:
                    Activate(hwnd);
                    break;
                case ProtocolConsts.Taskbar.Action.Close when target.Window is { } hwnd:
                    PostMessage(hwnd, WmClose, IntPtr.Zero, IntPtr.Zero);
                    break;
                case ProtocolConsts.Taskbar.Action.Launch when target.LaunchPath is not null:
                    Process.Start(new ProcessStartInfo(target.LaunchPath) { UseShellExecute = true });
                    break;
                default:
                    Log.Warn($"TASKBAR_ACTION id=0x{id:X} action={action} 与目标类型不匹配，已忽略");
                    break;
            }
        }
        catch (Exception ex)
        {
            Log.Warn($"TASKBAR_ACTION 执行失败 id=0x{id:X}: {ex.Message}");
        }
    }

    /// <summary>仿真任务栏单击：前台→最小化；最小化→还原+置前台；后台→置前台（AttachThreadInput 前台锁解法）。</summary>
    private static void Activate(IntPtr hwnd)
    {
        if (GetForegroundWindow() == hwnd)
        {
            ShowWindow(hwnd, SwMinimize);
            return;
        }
        if (IsIconic(hwnd)) ShowWindow(hwnd, SwRestore);

        // SetForegroundWindow 前台锁绕过：短暂 AttachThreadInput 到前台线程共享输入状态
        var fg = GetForegroundWindow();
        var fgThread = fg != IntPtr.Zero ? GetWindowThreadProcessId(fg, out _) : 0;
        var thisThread = GetCurrentThreadId();
        var attached = fgThread != 0 && fgThread != thisThread && AttachThreadInput(thisThread, fgThread, true);
        try
        {
            ShowWindow(hwnd, SwShow);
            BringWindowToTop(hwnd);
            if (!SetForegroundWindow(hwnd))
            {
                Log.Warn("SetForegroundWindow 失败（前台锁未解除），窗口可能仅置顶");
            }
        }
        finally
        {
            if (attached) AttachThreadInput(thisThread, fgThread, false);
        }
    }

    // ---------- 图标拉取（AgentHost 收 TASKBAR_ICON_REQ 后内联 await 应答） ----------

    /// <summary>
    /// 提取并编码图标 PNG（内存缓存）；REQ 载荷只含 iconId hash，PC 端经会话内映射表
    /// 还原身份串后提取；失败返回 null（手机端渲染占位）。
    /// identity：exe 路径 / "aumid:&lt;值&gt;"（shell:AppsFolder） / .lnk 路径（快捷方式自身图标）。
    /// </summary>
    public byte[]? GetIconPng(string iconIdHex)
    {
        if (!_iconIdentity.TryGetValue(iconIdHex, out var identity))
        {
            Log.Warn($"TASKBAR_ICON req={iconIdHex[..Math.Min(8, iconIdHex.Length)]}… 不在当前快照映射（陈旧图标），忽略");
            return null;
        }
        if (identity.StartsWith("aumid:", StringComparison.OrdinalIgnoreCase))
        {
            identity = "shell:AppsFolder\\" + identity["aumid:".Length..];
        }
        return _iconCache.GetOrAdd(identity, static key =>
        {
            var png = ExtractIconPng(key, out var error);
            if (png is null) Log.Warn($"TASKBAR_ICON 提取失败 {key}: {error}");
            return png ?? [];
        });
        // 空数组=「提取失败已缓存」，避免每秒轮询重复尝试失败提取
    }

    private static byte[]? ExtractIconPng(string source, out string error)
    {
        error = string.Empty;
        try
        {
            EnsureGdiplus();
            var iidFactory = new Guid("bcc18b79-ba16-442f-80c4-8a59c30c463b"); // IShellItemImageFactory
            var hr = SHCreateItemFromParsingName(source, IntPtr.Zero, ref iidFactory, out object factoryObj);
            if (hr != 0 || factoryObj is not IShellItemImageFactory factory)
            {
                error = $"SHCreateItem hr=0x{hr:X8}";
                return null;
            }
            IntPtr hbitmap = IntPtr.Zero;
            try
            {
                // SIIGBF_ICONONLY=4 | SIIGBF_BIGGERSIZEOK=1：取 64×64 应用图标
                var gr = factory.GetImage(new Size(64, 64), 1 | 4, out hbitmap);
                if (gr != 0 || hbitmap == IntPtr.Zero)
                {
                    error = $"GetImage hr=0x{gr:X8}";
                    return null;
                }
                // GdipCreateBitmapFromHBITMAP 对 32bpp 带 alpha 的 DIB section 恒返回
                // InvalidParameter（GDI+ 经典缺陷）——GetDIBits 取像素再 FromScan0(PARGB)
                if (GetObject(hbitmap, Marshal.SizeOf<BitmapInfo>(), out var bm) == 0 || bm.BmWidth <= 0 || bm.BmHeight <= 0)
                {
                    error = "GetObject 失败";
                    return null;
                }
                var width = bm.BmWidth;
                var height = bm.BmHeight;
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
                if (GdipCreateBitmapFromScan0(width, height, width * 4, PixelFormat32bppPargb, pixels, out var image) != 0)
                {
                    error = "FromScan0 失败";
                    return null;
                }
                try
                {
                    var png = EncodePng(image);
                    if (png is null) error = "PNG 编码失败";
                    return png;
                }
                finally
                {
                    GdipDisposeImage(image);
                }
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

    /// <summary>GDI+ P/Invoke 编码 PNG（CreateStreamOnHGlobal 内存流）。</summary>
    private static byte[]? EncodePng(IntPtr image)
    {
        var hr = CreateStreamOnHGlobal(IntPtr.Zero, true, out IStream? stream);
        if (hr != 0 || stream is null) return null;
        try
        {
            var clsidPng = new Guid(0x557CF406, 0x1A04, 0x11D3, 0x9A, 0x73, 0x00, 0x00, 0xF8, 0x1E, 0xF3, 0x2E);
            if (GdipSaveImageToStream(image, stream, ref clsidPng, IntPtr.Zero) != 0) return null;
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

    private static void EnsureGdiplus()
    {
        lock (GdiplusInitGate)
        {
            if (_gdiplusStarted) return;
            var input = new GdiplusStartupInput { GdiplusVersion = 1 };
            GdiplusStartup(ref _gdiplusToken, ref input, IntPtr.Zero);
            _gdiplusStarted = true;
        }
    }

    // ---------- Win32/COM P/Invoke（纯 Win32 风格，同 WindowsClipboard/WindowsInputInjector） ----------

    private const int GwlExstyle = -20; // 0xFFFFFFEC
    private const int WsExToolWindow = 0x00000080;
    private const uint GwOwner = 4;
    private const uint ProgressQueryLimitedInformation = 0x1000;
    private const uint SwMinimize = 6;
    private const uint SwRestore = 9;
    private const uint SwShow = 5;
    private const uint SlgpUncPriority = 0x0002;
    private const uint WmClose = 0x0010;

    [DllImport("user32.dll")]
    private static extern bool EnumWindows(EnumWindowsProc cb, IntPtr lParam);
    private delegate bool EnumWindowsProc(IntPtr hWnd, IntPtr lParam);

    [DllImport("user32.dll")]
    private static extern bool IsWindowVisible(IntPtr hWnd);
    [DllImport("user32.dll")]
    private static extern bool IsIconic(IntPtr hWnd);
    [DllImport("user32.dll")]
    private static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")]
    private static extern bool ShowWindow(IntPtr hWnd, uint cmd);
    [DllImport("user32.dll")]
    private static extern bool SetForegroundWindow(IntPtr hWnd);
    [DllImport("user32.dll")]
    private static extern bool BringWindowToTop(IntPtr hWnd);
    [DllImport("user32.dll")]
    private static extern bool PostMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
    [DllImport("user32.dll")]
    private static extern int GetWindowLong(IntPtr hWnd, int index);
    [DllImport("user32.dll")]
    private static extern IntPtr GetWindow(IntPtr hWnd, uint cmd);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    private static extern int GetWindowText(IntPtr hWnd, System.Text.StringBuilder sb, int max);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    private static extern int GetClassName(IntPtr hWnd, System.Text.StringBuilder sb, int max);
    [DllImport("user32.dll")]
    private static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint pid);
    [DllImport("user32.dll")]
    private static extern bool AttachThreadInput(uint idAttach, uint idAttachTo, bool attach);
    [DllImport("kernel32.dll")]
    private static extern uint GetCurrentThreadId();

    [DllImport("dwmapi.dll")]
    private static extern int DwmGetWindowAttribute(IntPtr hwnd, int attr, out int value, int size);

    /// <summary>DWMWA_CLOAKED：UWP 挂起/已脱壳窗口对任务栏不可见，必须过滤。</summary>
    private static bool IsCloaked(IntPtr hwnd)
    {
        try
        {
            return DwmGetWindowAttribute(hwnd, 14 /* DWMWA_CLOAKED */, out var value, 4) == 0 && value != 0;
        }
        catch
        {
            return false;
        }
    }

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern IntPtr OpenProcess(uint access, bool inherit, uint pid);
    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool CloseHandle(IntPtr handle);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern bool QueryFullProcessImageName(IntPtr hProcess, uint flags, [Out] char[] buffer, ref uint size);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
    private static extern int GetApplicationUserModelId(IntPtr hProcess, [Out] char[] buffer, ref uint length);
    [DllImport("kernel32.dll")]
    private static extern nuint GlobalSize(IntPtr handle);
    [DllImport("kernel32.dll")]
    private static extern IntPtr GlobalLock(IntPtr handle);
    [DllImport("kernel32.dll")]
    private static extern bool GlobalUnlock(IntPtr handle);

    [DllImport("shell32.dll", CharSet = CharSet.Unicode)]
    private static extern int SHCreateItemFromParsingName(string path, IntPtr pbc, ref Guid riid, [MarshalAs(UnmanagedType.Interface)] out object ppv);
    [DllImport("shell32.dll", CharSet = CharSet.Unicode)]
    private static extern bool SHGetPathFromIDList(IntPtr pidl, System.Text.StringBuilder pszPath);
    [DllImport("shell32.dll")]
    private static extern void ILFree(IntPtr pidl);

    // ---- IShellItemImageFactory（shell item QI 直得，图标提取） ----

    [ComImport]
    [Guid("bcc18b79-ba16-442f-80c4-8a59c30c463b")]
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    private interface IShellItemImageFactory
    {
        /// <summary>返回 HBITMAP（调用方 DeleteObject）。flags: 1=BIGGERSIZEOK, 4=ICONONLY。</summary>
        [PreserveSig]
        int GetImage(Size size, int flags, out IntPtr phbm);
    }

    // ---- IShellLinkW（固定项 .lnk 解析；IPersistFile 用 ComTypes 内建接口） ----

    [ComImport]
    [Guid("00021401-0000-0000-C000-000000000046")]
    private class ShellLinkC
    {
    }

    [ComImport]
    [Guid("000214EE-0000-0000-C000-000000000046")]
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    private interface IShellLinkW
    {
        // vtable 前缀声明：只调用 GetPath，后续槽位无需声明。
        // ⚠ pszFile 必须 StringBuilder+LPWStr——[Out] char[] 在 COM 接口默认走 SafeArray
        // marshaler（MngdSafeArrayMarshaler），实测 CLR FailFast 0x80131506 崩进程
        void GetPath([Out, MarshalAs(UnmanagedType.LPWStr)] System.Text.StringBuilder pszFile, int cch, ref Win32FindDataW pfd, uint fFlags);
        void GetIDList(out IntPtr ppidl);
        void SetIDList(IntPtr pidl);
    }

    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    private struct Win32FindDataW
    {
        public uint dwFileAttributes;
        public uint ftCreationTime_low;
        public uint ftCreationTime_high;
        public uint ftLastAccessTime_low;
        public uint ftLastAccessTime_high;
        public uint ftLastWriteTime_low;
        public uint ftLastWriteTime_high;
        public uint nFileSizeHigh;
        public uint nFileSizeLow;
        public uint dwReserved0;
        public uint dwReserved1;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
        public string cFileName;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 14)]
        public string cAlternateFileName;
    }

    // ---- IPropertyStore（System.AppUserModel.ID 属性读取；IShellItem2.GetPropertyStore 取得） ----

    [StructLayout(LayoutKind.Sequential)]
    private struct PropertyKey
    {
        public PropertyKey(int a, short b, short c, byte d, byte e, byte f, byte g, byte h, byte i, byte j, byte k, short pid = 0)
        {
            FormatId = a; FormatB = b; FormatC = c; D = d; E = e; F = f; G = g; H = h; I = i; J = j; K = k; PropertyId = pid;
        }
        public int FormatId;
        public short FormatB;
        public short FormatC;
        public byte D;
        public byte E;
        public byte F;
        public byte G;
        public byte H;
        public byte I;
        public byte J;
        public byte K;
        public short PropertyId;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct PropVariant
    {
        public ushort vt;
        public ushort _reserved1;
        public ushort _reserved2;
        public ushort _reserved3;
        public IntPtr pwszVal;
    }

    // ---- IShellItem2（AUMID 属性）—— vtable 前缀声明（IShellItem 5 方法 + GetPropertyStore） ----

    [ComImport]
    [Guid("7e9fb8d4-5ea8-40d9-8c1c-1d3a5b0f6c3d")]
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    private interface IShellItem2
    {
        // IShellItem 前缀（未调用的方法签名不精确仅影响调用，不影响 vtable 槽位计数）
        void BindToHandler(IntPtr pbc, ref Guid bhid, ref Guid riid, out object ppv);
        void GetParent(out object ppsi);
        void GetDisplayName(int sigdnName, [MarshalAs(UnmanagedType.LPWStr)] out string ppszName);
        void GetAttributes(uint sfgaoMask, out uint psfgaoAttribs);
        void Compare(IntPtr psi, uint hint, out int iOrder);
        // IShellItem2 续（只用到 GetPropertyStore）
        void GetPropertyStore(uint flags, ref Guid riid, out object ppv);
    }

    [ComImport]
    [Guid("886d8eeb-8cf2-444e-8edd-49d9cb6cf81a")]
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    private interface IPropertyStore
    {
        void GetCount(out uint count);
        void GetAt(uint prop, out PropertyKey key);
        void GetValue(ref PropertyKey key, out PropVariant value);
    }

    // ---- GDI+（PNG 编码；仅 P/Invoke，不引 System.Drawing 包） ----

    /// <summary>GDI+ 像素格式：32bpp 预乘 alpha（IShellItemImageFactory.GetImage 的 HBITMAP 语义）。</summary>
    private const int PixelFormat32bppPargb = 0x000E200B;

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
        public uint BmiColors; // 单色占位（32bpp BI_RGB 不需要调色板）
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
    private static extern int GdipCreateBitmapFromScan0(int width, int height, int stride, int pixelFormat, byte[] scan0, out IntPtr image);
    [DllImport("gdiplus.dll")]
    private static extern int GdipSaveImageToStream(IntPtr image, IStream stream, ref Guid clsidEncoder, IntPtr encoderParams);
    [DllImport("gdiplus.dll")]
    private static extern int GdipDisposeImage(IntPtr image);
    [DllImport("gdi32.dll")]
    private static extern int GetObject(IntPtr handle, int count, out BitmapInfoNative buffer);
    [DllImport("gdi32.dll")]
    private static extern int GetDIBits(IntPtr hdc, IntPtr hbm, uint start, uint lines, byte[] bits, ref BitmapInfo bmi, uint usage);
    [DllImport("user32.dll")]
    private static extern IntPtr GetDC(IntPtr hWnd);
    [DllImport("user32.dll")]
    private static extern int ReleaseDC(IntPtr hWnd, IntPtr hdc);
    [DllImport("ole32.dll")]
    private static extern int CreateStreamOnHGlobal(IntPtr hGlobal, bool deleteOnRelease, [MarshalAs(UnmanagedType.Interface)] out IStream? stream);
    [DllImport("ole32.dll")]
    private static extern int GetHGlobalFromStream(IStream stream, out IntPtr hGlobal);
    [DllImport("gdi32.dll")]
    private static extern bool DeleteObject(IntPtr hObject);

    public void Dispose()
    {
        _running = false;
        lock (GdiplusInitGate)
        {
            if (_gdiplusStarted)
            {
                GdiplusShutdown(_gdiplusToken);
                _gdiplusStarted = false;
            }
        }
    }

    [DllImport("gdiplus.dll")]
    private static extern void GdiplusShutdown(nuint token);
}
