namespace SimpleTouch.Core.Net;

/// <summary>
/// 已配对设备（局域网通道，协议 v1.12/0.37.0）：
/// DeviceId 为 32 位小写 hex；Token 为 32B 设备令牌。
/// </summary>
public sealed record LanPairedDevice(string DeviceId, string Name, byte[] Token, long PairedAt, long LastSeenAt);

/// <summary>
/// 局域网已配对设备簿（内存；P3 起由 AgentSettings 持久化）。
/// 上限 8，满时按 LastSeenAt LRU 淘汰；所有操作线程安全。
/// </summary>
public sealed class LanDeviceBook
{
    public const int MaxDevices = 8;

    private readonly object _gate = new();
    private readonly Dictionary<string, LanPairedDevice> _devices = new(StringComparer.OrdinalIgnoreCase);

    public LanDeviceBook(IEnumerable<LanPairedDevice>? initial = null)
    {
        if (initial is null) return;
        foreach (var d in initial)
            AddOrUpdate(d.DeviceId, d.Name, d.Token, d.PairedAt, d.LastSeenAt);
    }

    public int Count
    {
        get { lock (_gate) return _devices.Count; }
    }

    public LanPairedDevice? TryGet(string deviceId)
    {
        lock (_gate)
        {
            return _devices.TryGetValue(deviceId, out var d) ? Clone(d) : null;
        }
    }

    /// <summary>新增/更新设备令牌；新设备满 8 时淘汰最久未见的设备。</summary>
    public void AddOrUpdate(string deviceId, string name, byte[] token, long nowMs) =>
        AddOrUpdate(deviceId, name, token, nowMs, nowMs);

    private void AddOrUpdate(string deviceId, string name, byte[] token, long pairedAt, long lastSeenAt)
    {
        if (token.Length != 32) throw new ArgumentException("局域网设备令牌必须 32 字节", nameof(token));
        var id = deviceId.ToLowerInvariant();
        lock (_gate)
        {
            if (_devices.TryGetValue(id, out var existing))
            {
                _devices[id] = existing with
                {
                    Name = name,
                    Token = token.ToArray(),
                    LastSeenAt = lastSeenAt,
                };
                return;
            }

            if (_devices.Count >= MaxDevices)
            {
                var oldest = _devices.OrderBy(kv => kv.Value.LastSeenAt).First();
                _devices.Remove(oldest.Key);
            }

            _devices[id] = new LanPairedDevice(id, name, token.ToArray(), pairedAt, lastSeenAt);
        }
    }

    /// <summary>令牌认证成功后刷新最近使用时间。</summary>
    public void Touch(string deviceId, long nowMs)
    {
        var id = deviceId.ToLowerInvariant();
        lock (_gate)
        {
            if (_devices.TryGetValue(id, out var d))
                _devices[id] = d with { LastSeenAt = nowMs };
        }
    }

    public bool Remove(string deviceId)
    {
        lock (_gate) return _devices.Remove(deviceId);
    }

    public void Clear()
    {
        lock (_gate) _devices.Clear();
    }

    public IReadOnlyList<LanPairedDevice> Snapshot()
    {
        lock (_gate)
        {
            return _devices.Values
                .OrderByDescending(d => d.LastSeenAt)
                .Select(Clone)
                .ToList();
        }
    }

    private static LanPairedDevice Clone(LanPairedDevice d) => d with { Token = d.Token.ToArray() };
}