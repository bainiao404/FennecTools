using System.Diagnostics;
using SimpleTouch.Core;
using SimpleTouch.Core.Config;
using SimpleTouch.Core.FileTransfer;
using SimpleTouch.Core.Net;
using SimpleTouch.Core.Protocol;
using SimpleTouch.Host;
using SimpleTouch.Platform.Windows;
using SimpleTouch.Platform.Windows.Audio;

if (!OperatingSystem.IsWindows())
{
    Console.Error.WriteLine("SimpleTouch Agent 仅支持 Windows。");
    return 1;
}

Console.OutputEncoding = System.Text.Encoding.UTF8;
Log.Init(Path.Combine(AppContext.BaseDirectory, "logs", $"agent-{DateTime.Now:yyyyMMdd-HHmmss}.log"));

using var cts = new CancellationTokenSource();
Console.CancelKeyPress += (_, e) => { e.Cancel = true; cts.Cancel(); };

var argsList = args.ToList();

// 0.8.0 文件互传：--send <文件路径>（先摘除参数，避免路径被设备名解析误认）
string? sendPath = null;
var sendIdx = argsList.IndexOf("--send");
if (sendIdx >= 0)
{
    if (sendIdx + 1 >= argsList.Count)
    {
        Console.Error.WriteLine("--send 需要文件路径参数：SimpleTouch.Agent --send <文件路径> [设备名]");
        return 2;
    }
    sendPath = argsList[sendIdx + 1];
    argsList.RemoveAt(sendIdx + 1);
    argsList.RemoveAt(sendIdx);
}

// 0.37.0 P6：CLI 参数/防火墙/设备簿（值参先摘除，再做设备名=首个非 - 参数解析）
string? TakeOption(string name)
{
    var idx = argsList.IndexOf(name);
    if (idx < 0) return null;
    if (idx + 1 >= argsList.Count || argsList[idx + 1].StartsWith('-'))
    {
        Console.Error.WriteLine($"{name} 需要参数");
        Environment.Exit(2);
    }
    var value = argsList[idx + 1];
    argsList.RemoveAt(idx + 1);
    argsList.RemoveAt(idx);
    return value;
}

bool TakeFlag(string name)
{
    var idx = argsList.IndexOf(name);
    if (idx < 0) return false;
    argsList.RemoveAt(idx);
    return true;
}

var settingsPath = Path.Combine(AppContext.BaseDirectory, "config", "settings.json");
var cliSettings = AgentSettings.LoadOrCreate(settingsPath);

if (TakeFlag("--firewall-status"))
{
    var status = WindowsFirewall.Query();
    Console.WriteLine($"防火墙: {status.Display}");
    return status.AllPresent ? 0 : 1;
}
if (TakeFlag("--firewall-add"))
{
    var ok = WindowsFirewall.AddRules(out var message);
    Console.WriteLine($"防火墙: {message}");
    return ok ? 0 : 1;
}
if (TakeFlag("--firewall-remove"))
{
    var ok = WindowsFirewall.RemoveRules(out var message);
    Console.WriteLine($"防火墙: {message}");
    return ok ? 0 : 1;
}

if (TakeFlag("--list-lan-devices"))
{
    Console.WriteLine($"局域网已配对设备 {cliSettings.LanPairedDevices.Count} 台:");
    foreach (var d in cliSettings.LanPairedDevices)
        Console.WriteLine($"  {d.Name}  id={d.DeviceId}  lastSeen={DateTimeOffset.FromUnixTimeMilliseconds(d.LastSeenAt).LocalDateTime:yyyy-MM-dd HH:mm:ss}");
    return 0;
}
var removeDeviceId = TakeOption("--remove-lan-device");
if (removeDeviceId is not null)
{
    var before = cliSettings.LanPairedDevices.Count;
    cliSettings.LanPairedDevices = cliSettings.LanPairedDevices
        .Where(d => !string.Equals(d.DeviceId, removeDeviceId, StringComparison.OrdinalIgnoreCase))
        .ToList();
    cliSettings.Save(settingsPath);
    var removed = before - cliSettings.LanPairedDevices.Count;
    Console.WriteLine(removed > 0 ? $"已移除设备 {removeDeviceId}" : $"未找到设备 {removeDeviceId}");
    return removed > 0 ? 0 : 1;
}
if (TakeFlag("--forget-lan"))
{
    var count = cliSettings.LanPairedDevices.Count;
    cliSettings.LanPairedDevices = [];
    cliSettings.Save(settingsPath);
    Console.WriteLine($"已清空局域网配对（{count} 台）");
    return 0;
}

var transport = TakeOption("--transport");
if (transport is not null)
{
    if (transport is not ("auto" or "bt" or "lan"))
    {
        Console.Error.WriteLine("--transport 取值: auto | bt | lan");
        return 2;
    }
    cliSettings.ConnectionMode = transport;
}
var lanPortText = TakeOption("--lan-port");
if (lanPortText is not null)
{
    if (!int.TryParse(lanPortText, out var lanPort) || lanPort is < 1 or > 65535)
    {
        Console.Error.WriteLine("--lan-port 需为 1–65535");
        return 2;
    }
    cliSettings.LanPort = lanPort;
}
var pairCode = TakeOption("--pair-code");
if (pairCode is not null)
{
    if (!LanPairingCode.IsValid(pairCode))
    {
        Console.Error.WriteLine("--pair-code 需为 6–32 位 ASCII 字母/数字");
        return 2;
    }
    cliSettings.LanPairCode = pairCode;
}
if (TakeFlag("--no-lan-discovery"))
{
    cliSettings.LanDiscoveryEnabled = false;
}
cliSettings.Save(settingsPath);
Console.WriteLine($"局域网直连: 模式={cliSettings.ConnectionMode} 端口={cliSettings.LanPort} " +
                  $"发现={(cliSettings.LanDiscoveryEnabled ? "开" : "关")} 配对码={cliSettings.LanPairCode}");

if (argsList.Contains("--list"))
{
    Console.WriteLine("已配对蓝牙设备:");
    foreach (var name in await DeviceScanner.ListPairedDeviceNamesAsync(cts.Token))
        Console.WriteLine($"  {name}");
    return 0;
}

if (argsList.Contains("--diag"))
{
    var diagDevice = argsList.FirstOrDefault(a => !a.StartsWith('-')) ?? "Xiaomi Pad 5 Pro";
    await DeviceDiagnostics.DumpAsync(diagDevice, ProtocolConsts.RfcommServiceUuid, cts.Token);
    return 0;
}

// 0.28.0 驱动模式：--audio-route <list|default|set|restore>（E2E 断言 + 故障自救；无需连接手机）
if (argsList.Contains("--audio-route"))
{
    var idx = argsList.IndexOf("--audio-route");
    var sub = idx + 1 < argsList.Count && !argsList[idx + 1].StartsWith("--") ? argsList[idx + 1] : "list";
    var arg = idx + 2 < argsList.Count ? argsList[idx + 2] : null;
    switch (sub)
    {
        case "list":
        {
            var endpoints = AudioEndpointManager.ListRenderEndpoints();
            Console.WriteLine($"渲染端点 {endpoints.Count} 个（* = 当前默认）：");
            foreach (var e in endpoints)
                Console.WriteLine($"  {(e.IsDefault ? "*" : " ")} [{(e.SuspectedVirtual ? "虚拟" : "普通")}] {e.DisplayName}\n      id={e.Id}");
            return 0;
        }
        case "default":
        {
            var id = AudioEndpointManager.GetDefaultRenderId();
            if (id is null) { Console.Error.WriteLine("读取默认渲染端点失败"); return 1; }
            var info = AudioEndpointManager.FindById(id);
            Console.WriteLine($"默认渲染端点: {id}");
            Console.WriteLine($"  名称: {info?.DisplayName ?? "(已移除)"}  虚拟: {info?.SuspectedVirtual}");
            return 0;
        }
        case "set":
        {
            if (string.IsNullOrWhiteSpace(arg))
            {
                Console.Error.WriteLine("--audio-route set 需要端点 id 或名称片段");
                return 2;
            }
            var match = AudioEndpointManager.ListRenderEndpoints()
                .FirstOrDefault(e => string.Equals(e.Id, arg, StringComparison.OrdinalIgnoreCase)
                                     || e.DisplayName.Contains(arg, StringComparison.OrdinalIgnoreCase)
                                     || e.FriendlyName.Contains(arg, StringComparison.OrdinalIgnoreCase));
            if (match is null) { Console.Error.WriteLine($"未匹配到端点: {arg}"); return 1; }
            Console.WriteLine($"切换默认输出 → {match.DisplayName} ({match.Id})");
            return AudioEndpointManager.TrySetDefaultRender(match.Id) ? 0 : 1;
        }
        case "restore":
        {
            var statePath = Path.Combine(AppContext.BaseDirectory, "config", "audio-route-state.json");
            var router = new AudioOutputRouter(statePath);
            var ok = router.RecoverStaleRoute();
            var id = AudioEndpointManager.GetDefaultRenderId();
            Console.WriteLine($"已按状态文件还原: {ok}");
            Console.WriteLine($"默认渲染端点: {id}（{AudioEndpointManager.FindById(id)?.DisplayName ?? "(已移除)"}）");
            return ok ? 0 : 1;
        }
        default:
            Console.Error.WriteLine("--audio-route 子命令: list | default | set <id|名称> | restore");
            return 2;
    }
}

// 0.33.0 麦克风：--mic-route <list|default|set|restore>（录音端点诊断/自救）+ --mic-record <wav> [秒]
if (argsList.Contains("--mic-route"))
{
    var idx = argsList.IndexOf("--mic-route");
    var sub = idx + 1 < argsList.Count && !argsList[idx + 1].StartsWith("--") ? argsList[idx + 1] : "list";
    var arg = idx + 2 < argsList.Count ? argsList[idx + 2] : null;
    switch (sub)
    {
        case "list":
        {
            var renders = AudioEndpointManager.ListRenderEndpoints();
            var captures = AudioEndpointManager.ListCaptureEndpoints();
            var render = AudioEndpointManager.SelectVirtualEndpoint(renders, null);
            var capture = render is null ? null : AudioEndpointManager.SelectCaptureEndpoint(render, captures, null);
            Console.WriteLine("录音端点（* = 当前默认）：");
            foreach (var e in captures)
                Console.WriteLine($"  {(e.IsDefault ? "*" : " ")} [{(e.SuspectedVirtual ? "虚拟" : "普通")}] {e.DisplayName}\n      id={e.Id}");
            Console.WriteLine($"配对: 渲染 {(render?.DisplayName ?? "(无)")} → 录音 {(capture?.DisplayName ?? "(无)")}");
            return 0;
        }
        case "default":
        {
            var id = AudioEndpointManager.GetDefaultCaptureId();
            if (id is null) { Console.Error.WriteLine("读取默认录音端点失败"); return 1; }
            Console.WriteLine($"默认录音端点: {id}");
            Console.WriteLine($"  名称: {AudioEndpointManager.FindCaptureById(id)?.DisplayName ?? "(已移除)"}");
            return 0;
        }
        case "set":
        {
            if (string.IsNullOrWhiteSpace(arg))
            {
                Console.Error.WriteLine("--mic-route set 需要端点 id 或名称片段");
                return 2;
            }
            var match = AudioEndpointManager.ListCaptureEndpoints()
                .FirstOrDefault(e => string.Equals(e.Id, arg, StringComparison.OrdinalIgnoreCase)
                                     || e.DisplayName.Contains(arg, StringComparison.OrdinalIgnoreCase)
                                     || e.FriendlyName.Contains(arg, StringComparison.OrdinalIgnoreCase));
            if (match is null) { Console.Error.WriteLine($"未匹配到录音端点: {arg}"); return 1; }
            Console.WriteLine($"切换默认录音 → {match.DisplayName} ({match.Id})");
            return AudioEndpointManager.TrySetDefaultCapture(match.Id) ? 0 : 1;
        }
        case "restore":
        {
            var statePath = Path.Combine(AppContext.BaseDirectory, "config", "mic-route-state.json");
            var router = new MicInputRouter(statePath);
            var ok = router.RecoverStaleRoute();
            var id = AudioEndpointManager.GetDefaultCaptureId();
            Console.WriteLine($"已按状态文件还原: {ok}");
            Console.WriteLine($"默认录音端点: {id}（{AudioEndpointManager.FindCaptureById(id)?.DisplayName ?? "(已移除)"}）");
            return ok ? 0 : 1;
        }
        default:
            Console.Error.WriteLine("--mic-route 子命令: list | default | set <id|名称> | restore");
            return 2;
    }
}

// --mic-record <wav> [秒]：从「配对录音端点」录 PCM16 WAV（E2E 断言/故障诊断；无需连接手机）
if (argsList.Contains("--mic-record"))
{
    var idx = argsList.IndexOf("--mic-record");
    if (idx + 1 >= argsList.Count) { Console.Error.WriteLine("--mic-record 需要输出 WAV 路径"); return 2; }
    var wavPath = argsList[idx + 1];
    var seconds = idx + 2 < argsList.Count && int.TryParse(argsList[idx + 2], out var s) ? Math.Clamp(s, 1, 60) : 5;
    argsList.RemoveAt(idx + 1);
    if (idx + 1 < argsList.Count && int.TryParse(argsList[idx + 1], out _)) argsList.RemoveAt(idx + 1);
    argsList.RemoveAt(idx);

    var cfgDir = Path.Combine(AppContext.BaseDirectory, "config");
    var settings = AgentSettings.LoadOrCreate(Path.Combine(cfgDir, "settings.json"));
    var (pair, reason) = MicStreamService.ResolveEndpoints(settings.MicRenderDeviceId, settings.MicCaptureDeviceId);
    if (pair is null) { Console.Error.WriteLine($"麦克风端点不可用: {reason}"); return 1; }
    Console.WriteLine($"录音端点: {pair.Capture.DisplayName} ({pair.Capture.Id})");
    using var cap = new WasapiCaptureClient(pair.Capture.Id);
    cap.Start();
    var buf = new short[cap.SampleRate * cap.Channels / 5]; // 200ms
    using var fs = File.Create(wavPath);
    using var w = new BinaryWriter(fs);
    var headerPos = fs.Position;
    w.Write(new byte[44]); // 占位，结束后回填
    var totalFrames = 0L;
    double sumSq = 0;
    var peak = 0;
    var sw = Stopwatch.StartNew();
    while (sw.Elapsed.TotalSeconds < seconds)
    {
        var n = cap.Read(buf, buf.Length / cap.Channels);
        if (n <= 0) { Thread.Sleep(10); continue; }
        var count = n * cap.Channels;
        for (var i = 0; i < count; i++)
        {
            w.Write(buf[i]);
            var v = Math.Abs((int)buf[i]);
            if (v > peak) peak = v;
            sumSq += (double)buf[i] * buf[i];
        }
        totalFrames += n;
    }
    var dataBytes = (int)(fs.Position - 44);
    var rms = totalFrames > 0 && cap.Channels > 0
        ? Math.Sqrt(sumSq / ((double)totalFrames * cap.Channels))
        : 0;
    fs.Position = headerPos;
    w.Write("RIFF"u8.ToArray());
    w.Write(36 + dataBytes);
    w.Write("WAVE"u8.ToArray());
    w.Write("fmt "u8.ToArray());
    w.Write(16);
    w.Write((ushort)1);
    w.Write((ushort)cap.Channels);
    w.Write(cap.SampleRate);
    w.Write(cap.SampleRate * cap.Channels * 2);
    w.Write((ushort)(cap.Channels * 2));
    w.Write((ushort)16);
    w.Write("data"u8.ToArray());
    w.Write(dataBytes);
    Console.WriteLine($"WAV: {wavPath}  {totalFrames / (double)cap.SampleRate:0.00}s  {cap.SampleRate}Hz {cap.Channels}ch");
    Console.WriteLine($"RMS={rms:0} ({20 * Math.Log10(Math.Max(rms, 1) / short.MaxValue):0.0} dBFS)  peak={peak} ({peak * 100.0 / short.MaxValue:0.0}%FS)");
    return 0;
}

// 设备名优先级：命令行参数 > settings.json 记忆值 > 出厂默认
var savedDevice = AgentSettings.LoadOrCreate(Path.Combine(AppContext.BaseDirectory, "config", "settings.json")).DeviceName;
var deviceName = argsList.FirstOrDefault(a => !a.StartsWith('-'))
    ?? (string.IsNullOrWhiteSpace(savedDevice) ? "Xiaomi Pad 5 Pro" : savedDevice);
Log.Info($"SimpleTouch Agent 启动（协议 v{ProtocolConsts.ProtocolVersion}），目标设备: {deviceName}");

try
{
    if (argsList.Contains("--repair"))
    {
        Log.Info("=== 重新配对流程 ===");
        Log.Info("请配合：① 平板端先删除本机配对（如未删）② 保持平板蓝牙设置页打开 ③ App 保持监听中");
        var repaired = await RepairFlow.RunAsync(deviceName, cts.Token);
        if (!repaired)
        {
            Log.Error("重新配对未能缓存 SimpleTouch 服务，中止");
            return 1;
        }
        Log.Info("SimpleTouch 服务已进入配对缓存，继续连接验收");
    }

    if (argsList.Contains("--ping"))
    {
        // RTT 测量模式：延迟报告数据源（执行文档 §4）。测量场景单次连接，不适用重连循环
        await using var pingTransport = await WinRfcommTransport.ConnectAsync(deviceName, ProtocolConsts.RfcommServiceUuid, cts.Token);
        await using var pingSession = new ProtocolSession(pingTransport);
        await pingTransport.StartReceivingAsync();

        if (!await pingSession.HandshakeAsync("SimpleTouch.PC", AgentHost.BaseHandshakeCaps, sendReady: true, cts.Token))
        {
            Log.Error("握手失败（版本不兼容或 5s 内未收到对端 HELLO）");
            return 1;
        }
        Log.Info($"握手完成: peer={pingSession.PeerName} ver={pingSession.PeerVersion} caps=0x{pingSession.PeerCaps:X}");

        var rtts = new List<double>();
        for (var i = 0; i < 100 && !cts.IsCancellationRequested; i++)
        {
            var sw = Stopwatch.StartNew();
            var pong = await pingSession.PingAsync(Environment.TickCount64, cts.Token);
            sw.Stop();
            rtts.Add(sw.Elapsed.TotalMilliseconds);
            Log.Info($"PING #{i + 1}: {sw.Elapsed.TotalMilliseconds:F1} ms (ts={pong.Timestamp})");
            await Task.Delay(200, cts.Token);
        }

        var sorted = rtts.OrderBy(x => x).ToList();
        Log.Info($"RTT 统计: N={sorted.Count} P50={Percentile(sorted, 50):F1}ms P95={Percentile(sorted, 95):F1}ms Max={sorted[^1]:F1}ms");
        await pingSession.SendAsync(new ByeMessage(ProtocolConsts.ByeReason.Normal), CancellationToken.None);
        return 0;
    }

    if (sendPath is not null)
    {
        // 文件发送模式（0.8.0）：连接 → 握手 → OFFER/DATA/RESULT → BYE。自动化验收通道，不进重连循环
        await using var sendTransport = await WinRfcommTransport.ConnectAsync(deviceName, ProtocolConsts.RfcommServiceUuid, cts.Token);
        await using var sendSession = new ProtocolSession(sendTransport);
        await sendTransport.StartReceivingAsync();

        if (!await sendSession.HandshakeAsync("SimpleTouch.PC", AgentHost.BaseHandshakeCaps, sendReady: true, cts.Token))
        {
            Log.Error("握手失败（版本不兼容或 5s 内未收到对端 HELLO）");
            return 1;
        }
        Log.Info($"握手完成: peer={sendSession.PeerName} ver={sendSession.PeerVersion} caps=0x{sendSession.PeerCaps:X}");
        if ((sendSession.PeerCaps & ProtocolConsts.CapsBits.File) == 0)
        {
            Log.Error("对端不支持文件互传（caps 缺少 FILE 位）——请升级手机端 App 后重试");
            await sendSession.SendAsync(new ByeMessage(ProtocolConsts.ByeReason.Normal), CancellationToken.None);
            return 1;
        }

        var manager = new FileTransferManager(sendSession,
            () => Path.Combine(AppContext.BaseDirectory, "received"));
        // 会话帧 → 状态机（AgentHost 路径在 RunSessionAsync 的 switch 里委托，此处独立接线）
        sendSession.MessageReceived += m => manager.HandleFrame(m);
        manager.TransferUpdated += p =>
            Log.Info($"[FILE {p.State}] {p.FileName} {p.BytesDone}/{p.TotalBytes}" +
                     (string.IsNullOrEmpty(p.Error) ? "" : $" — {p.Error}"));

        var sw = Stopwatch.StartNew();
        var result = await manager.SendFileAsync(sendPath, cts.Token);
        sw.Stop();
        var seconds = Math.Max(sw.Elapsed.TotalSeconds, 0.001);
        if (result.State == FileTransferState.Completed)
            Log.Info($"发送成功: {result.FileName} ({result.TotalBytes} 字节, {sw.Elapsed.TotalMilliseconds:F0}ms, {result.TotalBytes / seconds / 1024:F0} KB/s)");
        else
            Log.Error($"发送失败: {result.FileName} — {result.Error}");
        try
        {
            await sendSession.SendAsync(new ByeMessage(ProtocolConsts.ByeReason.Normal), CancellationToken.None);
        }
        catch { /* 链路已断开（传输失败场景常见） */ }
        return result.State == FileTransferState.Completed ? 0 : 1;
    }

    // M4.5 主模式：内核已解耦至 SimpleTouch.Agent.Host（与 WPF UI 共用同一 AgentHost）
    await using var host = new AgentHost(deviceName);
    host.RememberDevice(deviceName);
    await host.RunAsync(cts.Token);
    return 0;
}
catch (OperationCanceledException)
{
    Log.Info("用户取消（Ctrl+C）");
    return 130;
}
catch (Exception ex)
{
    Log.Error(ex.ToString());
    return 1;
}

static double Percentile(List<double> sorted, int p) =>
    sorted[Math.Min(sorted.Count - 1, (int)Math.Ceiling(sorted.Count * p / 100.0) - 1)];
