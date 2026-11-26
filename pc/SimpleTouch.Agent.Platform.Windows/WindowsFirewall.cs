using System.Diagnostics;
using System.Security.Principal;
using System.Text;

namespace SimpleTouch.Platform.Windows;

/// <summary>单条防火墙规则状态（0.37.0 P6）。</summary>
public sealed record FirewallRuleStatus(string Name, bool Exists, bool Enabled)
{
    public string Display => Exists ? (Enabled ? "已启用" : "已存在（未启用）") : "未添加";
}

/// <summary>防火墙规则集合状态（TCP 47821 + UDP 47820）。</summary>
public sealed record FirewallStatus(FirewallRuleStatus Tcp, FirewallRuleStatus Udp)
{
    public bool AllPresent => Tcp.Exists && Udp.Exists;
    public string Display => AllPresent
        ? $"已添加（{Tcp.Name} / {Udp.Name}）"
        : $"TCP {Tcp.Display} · UDP {Udp.Display}";
}

/// <summary>
/// Windows 防火墙助手（0.37.0 P6）：局域网 TCP 47821 + UDP 47820 两条入站规则。
/// 仅 private/domain 配置文件；规则名固定，便于查询/删除；UAC 通过 runas 重新启动当前 exe。
/// </summary>
public static class WindowsFirewall
{
    public const string TcpRuleName = "SimpleTouch LAN TCP";
    public const string UdpRuleName = "SimpleTouch LAN UDP";
    public const int DefaultTcpPort = 47821;
    public const int DefaultUdpPort = 47820;

    public static bool IsAdministrator()
    {
        try
        {
            using var identity = WindowsIdentity.GetCurrent();
            var principal = new WindowsPrincipal(identity);
            return principal.IsInRole(WindowsBuiltInRole.Administrator);
        }
        catch
        {
            return false;
        }
    }

    public static FirewallStatus Query()
    {
        return new FirewallStatus(
            QueryRule(TcpRuleName),
            QueryRule(UdpRuleName));
    }

    private static FirewallRuleStatus QueryRule(string name)
    {
        var result = RunNetsh($"advfirewall firewall show rule name=\"{name}\"");
        if (result.ExitCode != 0) return new FirewallRuleStatus(name, false, false);
        var enabled = result.Output.Contains("已启用:                             是", StringComparison.Ordinal)
                      || result.Output.Contains("Enabled:                             Yes", StringComparison.OrdinalIgnoreCase)
                      || result.Output.Contains("Enabled: Yes", StringComparison.OrdinalIgnoreCase);
        return new FirewallRuleStatus(name, true, enabled);
    }

    /// <summary>
    /// 添加缺失规则（已存在则跳过）。返回是否所有规则就绪；[message] 为人类可读结果/错误。
    /// 需管理员；非管理员请用 <see cref="RequestElevatedAdd"/>。
    /// </summary>
    public static bool AddRules(out string message, int tcpPort = DefaultTcpPort, int udpPort = DefaultUdpPort)
    {
        var status = Query();
        var errors = new List<string>();
        if (!status.Tcp.Exists)
            AddOrError(TcpRuleName, "TCP", tcpPort, errors);
        if (!status.Udp.Exists)
            AddOrError(UdpRuleName, "UDP", udpPort, errors);
        var after = Query();
        message = after.Display;
        if (errors.Count > 0) message += "；" + string.Join("；", errors);
        return after.AllPresent && errors.Count == 0;
    }

    public static bool RemoveRules(out string message)
    {
        var status = Query();
        var errors = new List<string>();
        if (status.Tcp.Exists)
        {
            var r = RunNetsh($"advfirewall firewall delete rule name=\"{TcpRuleName}\"");
            if (r.ExitCode != 0) errors.Add($"删除 TCP 失败: {r.Error.Trim()}");
        }
        if (status.Udp.Exists)
        {
            var r = RunNetsh($"advfirewall firewall delete rule name=\"{UdpRuleName}\"");
            if (r.ExitCode != 0) errors.Add($"删除 UDP 失败: {r.Error.Trim()}");
        }
        var after = Query();
        message = after.Display;
        if (errors.Count > 0) message += "；" + string.Join("；", errors);
        return !after.Tcp.Exists && !after.Udp.Exists && errors.Count == 0;
    }

    /// <summary>非管理员时通过 UAC 启动当前程序执行 --firewall-add；返回是否已发起提权。</summary>
    public static bool RequestElevatedAdd()
    {
        if (IsAdministrator())
        {
            AddRules(out _);
            return true;
        }
        return StartElevated("--firewall-add");
    }

    public static bool RequestElevatedRemove()
    {
        if (IsAdministrator())
        {
            RemoveRules(out _);
            return true;
        }
        return StartElevated("--firewall-remove");
    }

    private static bool StartElevated(string arguments)
    {
        try
        {
            var path = Environment.ProcessPath;
            if (string.IsNullOrWhiteSpace(path)) return false;
            var psi = new ProcessStartInfo
            {
                FileName = path,
                Arguments = arguments,
                UseShellExecute = true,
                Verb = "runas",
            };
            Process.Start(psi);
            return true;
        }
        catch
        {
            // 用户拒绝 UAC 或无法启动
            return false;
        }
    }

    /// <summary>供 UI 复制的 netsh 手动命令（两条规则）。</summary>
    public static string ManualCommands(int tcpPort = DefaultTcpPort, int udpPort = DefaultUdpPort) =>
        $"netsh advfirewall firewall add rule name=\"{TcpRuleName}\" dir=in action=allow protocol=TCP localport={tcpPort} profile=private,domain\n" +
        $"netsh advfirewall firewall add rule name=\"{UdpRuleName}\" dir=in action=allow protocol=UDP localport={udpPort} profile=private,domain";

    private static void AddOrError(string name, string protocol, int port, List<string> errors)
    {
        var result = RunNetsh(
            $"advfirewall firewall add rule name=\"{name}\" dir=in action=allow " +
            $"protocol={protocol} localport={port} profile=private,domain");
        if (result.ExitCode != 0)
            errors.Add($"{protocol} 添加失败: {(string.IsNullOrWhiteSpace(result.Error) ? result.Output : result.Error).Trim()}");
    }

    private static (int ExitCode, string Output, string Error) RunNetsh(string arguments)
    {
        try
        {
            using var process = new Process
            {
                StartInfo = new ProcessStartInfo
                {
                    FileName = "netsh",
                    Arguments = arguments,
                    UseShellExecute = false,
                    RedirectStandardOutput = true,
                    RedirectStandardError = true,
                    CreateNoWindow = true,
                    StandardOutputEncoding = Encoding.UTF8,
                    StandardErrorEncoding = Encoding.UTF8,
                },
            };
            process.Start();
            var output = process.StandardOutput.ReadToEnd();
            var error = process.StandardError.ReadToEnd();
            process.WaitForExit(5000);
            return (process.ExitCode, output, error);
        }
        catch (Exception ex)
        {
            return (-1, "", ex.Message);
        }
    }
}