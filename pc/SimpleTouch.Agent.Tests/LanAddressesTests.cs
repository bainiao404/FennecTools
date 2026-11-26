using SimpleTouch.Core.Net;
using Xunit;

namespace SimpleTouch.Agent.Tests;

public class LanAddressesTests
{
    [Fact]
    public void 排序_无线优先_以太网次之_其余按发现序()
    {
        var candidates = new[]
        {
            new LanAddressCandidate("10.0.0.5", false, false, 0),
            new LanAddressCandidate("192.168.1.20", false, true, 1),
            new LanAddressCandidate("192.168.1.10", true, false, 2),
            new LanAddressCandidate("172.16.0.2", false, true, 4),
        };
        Assert.Equal(
            new[] { "192.168.1.10", "192.168.1.20", "172.16.0.2", "10.0.0.5" },
            LanAddresses.Order(candidates));
    }

    [Fact]
    public void 去重且最多4个()
    {
        var candidates = new[]
        {
            new LanAddressCandidate("192.168.1.10", true, false, 0),
            new LanAddressCandidate("192.168.1.10", true, false, 1),
            new LanAddressCandidate("192.168.1.11", true, false, 2),
            new LanAddressCandidate("192.168.1.12", false, true, 3),
            new LanAddressCandidate("192.168.1.13", false, true, 4),
        };
        var ordered = LanAddresses.Order(candidates);
        Assert.Equal(4, ordered.Count);
        Assert.Equal(new[] { "192.168.1.10", "192.168.1.11", "192.168.1.12", "192.168.1.13" }, ordered);
    }
}