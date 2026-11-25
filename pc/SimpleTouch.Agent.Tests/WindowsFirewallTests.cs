using SimpleTouch.Platform.Windows;
using Xunit;

namespace SimpleTouch.Agent.Tests;

public class WindowsFirewallTests
{
    [Fact]
    public void 手动命令包含TCP与UDP两条规则()
    {
        var commands = WindowsFirewall.ManualCommands(47821, 47820);
        Assert.Contains(WindowsFirewall.TcpRuleName, commands);
        Assert.Contains(WindowsFirewall.UdpRuleName, commands);
        Assert.Contains("protocol=TCP", commands);
        Assert.Contains("protocol=UDP", commands);
        Assert.Contains("localport=47821", commands);
        Assert.Contains("localport=47820", commands);
        Assert.Equal(2, commands.Split('\n').Length);
    }

    [Fact]
    public void 状态显示聚合两条规则()
    {
        var missing = new FirewallStatus(
            new FirewallRuleStatus(WindowsFirewall.TcpRuleName, false, false),
            new FirewallRuleStatus(WindowsFirewall.UdpRuleName, false, false));
        Assert.False(missing.AllPresent);
        Assert.Contains("未添加", missing.Display);

        var present = new FirewallStatus(
            new FirewallRuleStatus(WindowsFirewall.TcpRuleName, true, true),
            new FirewallRuleStatus(WindowsFirewall.UdpRuleName, true, true));
        Assert.True(present.AllPresent);
        Assert.Contains("已添加", present.Display);
    }
}