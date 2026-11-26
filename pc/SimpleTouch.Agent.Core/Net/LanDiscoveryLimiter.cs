namespace SimpleTouch.Core.Net;

/// <summary>
/// UDP 发现应答限流（协议 v1.12 §1.2）：每来源 ≤5 次/s、全局 ≤50 次/s。
/// 1 秒滑动窗口；时钟由调用方传入，便于单测。
/// </summary>
public sealed class LanDiscoveryLimiter
{
    public const int PerSourcePerSecond = 5;
    public const int GlobalPerSecond = 50;

    private readonly object _gate = new();
    private readonly Dictionary<string, Queue<long>> _perSource = new(StringComparer.Ordinal);
    private readonly Queue<long> _global = new();

    public bool TryAcquire(string sourceIp, long nowMs)
    {
        lock (_gate)
        {
            Prune(_global, nowMs);
            if (!_perSource.TryGetValue(sourceIp, out var source))
            {
                source = new Queue<long>();
                _perSource[sourceIp] = source;
            }
            Prune(source, nowMs);
            if (source.Count >= PerSourcePerSecond || _global.Count >= GlobalPerSecond) return false;
            source.Enqueue(nowMs);
            _global.Enqueue(nowMs);
            return true;
        }
    }

    private static void Prune(Queue<long> queue, long nowMs)
    {
        while (queue.Count > 0 && nowMs - queue.Peek() >= 1000) queue.Dequeue();
    }
}