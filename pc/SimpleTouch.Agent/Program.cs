using System.Diagnostics;
using SimpleTouch.Core;
using SimpleTouch.Core.Config;
using SimpleTouch.Core.FileTransfer;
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
