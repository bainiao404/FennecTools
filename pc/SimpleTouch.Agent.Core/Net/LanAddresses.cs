using System.Net;
using System.Net.NetworkInformation;
using System.Net.Sockets;

namespace SimpleTouch.Core.Net;

/// <summary>局域网地址候选（纯排序用；P4 发现/LAN_INFO 复用）。</summary>
public sealed record LanAddressCandidate(string Address, bool Wireless, bool Ethernet, int Index);

/// <summary>
/// PC 局域网 IPv4 枚举与排序（协议 v1.12，docs/protocol.md §1.2/§4 LAN_INFO）。
/// 排除回环/169.254/隧道；WiFi 优先、以太网次之，最多 4 个。
/// </summary>
public static class LanAddresses
{
    public static IReadOnlyList<string> GetLanIpv4()
    {
        var candidates = new List<LanAddressCandidate>();
        var index = 0;
        foreach (var ni in NetworkInterface.GetAllNetworkInterfaces())
        {
            if (ni.OperationalStatus != OperationalStatus.Up) continue;
            var type = ni.NetworkInterfaceType;
            if (type is NetworkInterfaceType.Loopback or NetworkInterfaceType.Tunnel) continue;

            IPInterfaceProperties props;
            try { props = ni.GetIPProperties(); }
            catch (NetworkInformationException) { continue; }

            foreach (var ua in props.UnicastAddresses)
            {
                if (ua.Address.AddressFamily != AddressFamily.InterNetwork) continue;
                if (IPAddress.IsLoopback(ua.Address)) continue;
                var text = ua.Address.ToString();
                if (text.StartsWith("169.254.", StringComparison.Ordinal)) continue;
                candidates.Add(new LanAddressCandidate(
                    text,
                    type is NetworkInterfaceType.Wireless80211,
                    type is NetworkInterfaceType.Ethernet,
                    index++));
            }
        }
        return Order(candidates);
    }

    /// <summary>纯排序：无线优先、以太网次之、其余按发现序；去重后最多 4 个。</summary>
    public static IReadOnlyList<string> Order(IEnumerable<LanAddressCandidate> candidates) =>
        candidates
            .OrderByDescending(c => c.Wireless)
            .ThenByDescending(c => c.Ethernet)
            .ThenBy(c => c.Index)
            .Select(c => c.Address)
            .Distinct(StringComparer.OrdinalIgnoreCase)
            .Take(4)
            .ToList();
}