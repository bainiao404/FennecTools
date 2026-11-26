using SimpleTouch.Core.Net;
using Xunit;

namespace SimpleTouch.Agent.Tests;

public class SessionArbiterTests
{
    [Fact]
    public void 局域网优先_蓝牙会话存在时标记抢占()
    {
        var arbiter = new SessionArbiter();
        Assert.True(arbiter.TryBeginBluetooth());
        Assert.True(arbiter.BtActive);
        Assert.True(arbiter.BeginLan("dev1"));
        Assert.True(arbiter.LanActive);
        Assert.Equal("dev1", arbiter.LanDeviceId);
        Assert.False(arbiter.TryBeginBluetooth());
    }

    [Fact]
    public void 局域网活动时拒绝蓝牙()
    {
        var arbiter = new SessionArbiter();
        Assert.False(arbiter.BeginLan("dev1"));
        Assert.False(arbiter.TryBeginBluetooth());
        Assert.True(arbiter.LanActive);
    }

    [Fact]
    public void 旧链路End不覆盖新会话()
    {
        var arbiter = new SessionArbiter();
        arbiter.TryBeginBluetooth();
        arbiter.BeginLan("dev1");
        arbiter.End(SessionLinkKind.Bluetooth);
        Assert.True(arbiter.LanActive);
        Assert.Equal("dev1", arbiter.LanDeviceId);
        arbiter.End(SessionLinkKind.Lan);
        Assert.Null(arbiter.Active);
        Assert.Null(arbiter.LanDeviceId);
        Assert.True(arbiter.TryBeginBluetooth());
    }
}