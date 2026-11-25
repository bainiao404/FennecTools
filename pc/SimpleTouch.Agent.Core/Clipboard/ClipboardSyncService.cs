using System.Text;
using SimpleTouch.Core.Protocol;

namespace SimpleTouch.Core.Clipboard;

/// <summary>推送记录状态（PC 剪贴板页展示用）。</summary>
public enum ClipboardPushState
{
    /// <summary>已入队，尚未发出（等待前一次推送完成）。</summary>
    Pending,
    /// <summary>帧已全部写入链路，等待对端 ACK（仅图片有 ACK）。</summary>
    Sent,
    /// <summary>对端确认已入库（图片）或文本帧已写出（文本无 ACK，写出即记为 Delivered）。</summary>
    Delivered,
    /// <summary>失败/跳过（含超限、未连接、对端不支持、ACK 失败码）。</summary>
    Failed,
}

/// <summary>
/// 一条推送记录（不可变快照）。相同 <see cref="Seq"/> 的记录在状态变化时重新发布，
/// 订阅方（WPF ViewModel）按 Seq 更新行。
/// </summary>
public sealed record ClipboardPushRecord(
    long Seq,
    DateTime Time,
    ClipboardKind Kind,
    int TextChars,
    int ImageBytes,
    int Width,
    int Height,
    ClipboardPushState State,
    string? Detail,
    uint ImageId);

/// <summary>
/// 剪贴板推送服务（协议 v1.8/0.30.0，PC→手机 文本 + 图片）。
/// <para>
/// **单消费者串行队列**：所有剪贴板帧（文本 CLIPBOARD_SET 与图片 CLIPBOARD_IMAGE）都从同一队列
/// 按序发出——这修掉了 M3 起潜伏的缺陷（每次变更各起一个 Task.Run，两次快速复制会让两组分帧在
/// 链路上交错，手机端单缓冲拼接串味）。
/// </para>
/// <para>
/// **latest-wins**：队列中只保留最新一条待发内容；正在发送时的新内容排在其后（不会切半张图）。
/// </para>
/// <para>
/// 门控：文本受 <see cref="TextEnabled"/> 控制（对端 caps.clipboard 只作展示，保持 0.29.x 行为不变）；
/// 图片受 <see cref="ImageEnabled"/> 且要求对端 HELLO 含 caps.CLIPBOARD_IMAGE（旧 APK 不会被推图）。
/// </para>
/// </summary>
public sealed class ClipboardSyncService
{
    /// <summary>文本 UTF-8 字节上限（超出跳过并记日志，避免刷爆链路）。</summary>
    public const int MaxTextBytes = 512 * 1024;

    /// <summary>推送记录环大小。</summary>
    public const int MaxRecords = 50;

    private readonly Func<ClipboardSnapshot> _readClipboard;
    private readonly Func<ProtocolMessage, CancellationToken, Task> _send;
    private readonly Action<bool>? _busyNotify;

    private readonly object _gate = new();
    private ClipboardSnapshot? _pending;
    private bool _working;
    private bool _stopped;
    private readonly SemaphoreSlim _wake = new(0);
    private readonly List<TaskCompletionSource> _idleWaiters = new();
    private readonly List<ClipboardPushRecord> _records = new();
    private readonly Task _worker;

    private int _peerCaps;
    private string? _lastFromPhoneText;
    private string? _lastFromPhoneImage;
    private string? _lastSentFingerprint;
    private long _seq;
    private uint _imageId;
    private uint _inflightImageId;
    private long _inflightSeq;
    private CancellationTokenSource _sessionCts = new();

    public ClipboardSyncService(
        Func<ClipboardSnapshot> readClipboard,
        Func<ProtocolMessage, CancellationToken, Task> send,
        Action<bool>? busyNotify = null)
    {
        _readClipboard = readClipboard;
        _send = send;
        _busyNotify = busyNotify;
        _worker = Task.Run(WorkerLoopAsync);
    }

    /// <summary>文本推送开关（PC 设置页）。</summary>
    public bool TextEnabled { get; set; } = true;

    /// <summary>图片推送开关（PC 设置页）。</summary>
    public bool ImageEnabled { get; set; } = true;

    /// <summary>连接建立后自动补推一次当前 PC 剪贴板（PC 设置页）。</summary>
    public bool PushOnConnect { get; set; } = true;

    /// <summary>图片推送字节上限（KB，PC 设置页 512/1024/2048/4096）。</summary>
    public int ImageMaxKb { get; set; } = 2048;

    /// <summary>对端 caps（握手后设置；0 = 未连接）。</summary>
    public int PeerCaps
    {
        get { lock (_gate) return _peerCaps; }
    }

    /// <summary>推送记录（时间倒序，最多 <see cref="MaxRecords"/> 条）。</summary>
    public IReadOnlyList<ClipboardPushRecord> Records
    {
        get { lock (_gate) return _records.ToArray(); }
    }

    /// <summary>记录新增/状态变化通知（同一 Seq 可能触发多次）。</summary>
    public event Action<ClipboardPushRecord>? RecordChanged;

    /// <summary>会话建立：记录对端 caps；PushOnConnect 时补推当前剪贴板。</summary>
    public void OnSessionStarted(int peerCaps)
    {
        lock (_gate)
        {
            _peerCaps = peerCaps;
            _sessionCts = new CancellationTokenSource();
            _inflightImageId = 0;
        }
        if (!PushOnConnect)
        {
            Log.Info("剪贴板: 未启用「连接时补推」");
            return;
        }
        var snapshot = SafeRead();
        if (snapshot.Kind == ClipboardKind.None)
        {
            Log.Info("剪贴板: 连接时补推跳过（当前剪贴板无文本/图片）");
            return;
        }
        Log.Info($"剪贴板: 连接时补推当前内容（{Describe(snapshot)}）");
        Enqueue(snapshot);
    }

    /// <summary>会话结束：清空待发队列，未完成的图片推送记为失败。</summary>
    public void OnSessionEnded()
    {
        CancellationTokenSource cts;
        uint inflight;
        long inflightSeq;
        lock (_gate)
        {
            _peerCaps = 0;
            _pending = null;
            inflight = _inflightImageId;
            inflightSeq = _inflightSeq;
            _inflightImageId = 0;
            cts = _sessionCts;
        }
        try { cts.Cancel(); } catch { /* 已释放 */ }
        if (inflight != 0) UpdateRecord(inflightSeq, ClipboardPushState.Failed, "连接断开");
        SignalIdleIfDone();
    }

    /// <summary>只更新对端 caps（握手完成但不需要补推时用）。</summary>
    public void SetPeerCaps(int peerCaps)
    {
        lock (_gate) _peerCaps = peerCaps;
    }

    /// <summary>
    /// 手机端刚推来的文本（防回环）：PC 随后读到的同内容变更不再回推。
    /// 写入与读取都在锁内（修掉 0.29.x 的跨线程裸字段读写）。
    /// </summary>
    public void NotePhonePushedText(string text) =>
        NotePhonePushedContent(new ClipboardSnapshot(ClipboardKind.Text, text, null));

    /// <summary>
    /// 手机端刚推来的内容（0.31.0 泛化，防回环）：文本按内容、图片按 PNG 指纹登记；
    /// 剪贴板监听随后的同内容事件不再回推。快捷粘贴（CLIPBOARD_PASTE）写剪贴板前调用。
    /// </summary>
    public void NotePhonePushedContent(ClipboardSnapshot snapshot)
    {
        lock (_gate)
        {
            switch (snapshot.Kind)
            {
                case ClipboardKind.Text:
                    _lastFromPhoneText = snapshot.Text;
                    break;
                case ClipboardKind.Image:
                    _lastFromPhoneImage = ImageFingerprint(snapshot.Png);
                    break;
            }
        }
    }

    private bool IsEchoOfPhone(ClipboardSnapshot snapshot)
    {
        lock (_gate)
        {
            return snapshot.Kind switch
            {
                ClipboardKind.Text => _lastFromPhoneText is not null && _lastFromPhoneText == snapshot.Text,
                ClipboardKind.Image => _lastFromPhoneImage is not null && _lastFromPhoneImage == ImageFingerprint(snapshot.Png),
                _ => false,
            };
        }
    }

    /// <summary>剪贴板监视回调入口（可能来自事件/轮询线程）：内容入队，latest-wins。</summary>
    public void OnClipboardChanged(ClipboardSnapshot snapshot)
    {
        if (snapshot.Kind == ClipboardKind.None) return;
        if (IsEchoOfPhone(snapshot))
        {
            Log.Info($"剪贴板变更与手机端推送内容相同（{snapshot.Kind}），跳过回推（防回环）");
            return;
        }
        Enqueue(snapshot);
    }

    /// <summary>立即推送当前剪贴板（PC 页「立即推送」按钮）。返回是否进入了推送流程。</summary>
    public bool PushNow()
    {
        var snapshot = SafeRead();
        if (snapshot.Kind == ClipboardKind.None)
        {
            Log.Warn("剪贴板: 立即推送跳过（当前剪贴板无文本/图片）");
            return false;
        }
        Enqueue(snapshot);
        return true;
    }

    /// <summary>入队（latest-wins：队列非空时替换待发项）。</summary>
    public void Enqueue(ClipboardSnapshot snapshot)
    {
        lock (_gate)
        {
            if (_stopped || _peerCaps == 0) return;
            _pending = snapshot;
        }
        try { _wake.Release(); } catch (SemaphoreFullException) { /* 已有唤醒信号 */ }
    }

    /// <summary>等待队列清空且当前推送结束（自动化/E2E 断言用）。</summary>
    public async Task WhenIdleAsync(int timeoutMs = 10_000)
    {
        TaskCompletionSource tcs;
        lock (_gate)
        {
            if (_pending is null && !_working) return;
            tcs = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            _idleWaiters.Add(tcs);
        }
        await tcs.Task.WaitAsync(TimeSpan.FromMilliseconds(timeoutMs)).ConfigureAwait(false);
    }

    private async Task WorkerLoopAsync()
    {
        while (true)
        {
            await _wake.WaitAsync().ConfigureAwait(false);
            while (true)
            {
                ClipboardSnapshot snapshot;
                CancellationToken token;
                lock (_gate)
                {
                    if (_stopped) return;
                    if (_pending is null) break;
                    snapshot = _pending;
                    _pending = null;
                    _working = true;
                    token = _sessionCts.Token;
                }
                try
                {
                    await SendSnapshotAsync(snapshot, token).ConfigureAwait(false);
                }
                catch (OperationCanceledException)
                {
                    // 会话结束：已由 OnSessionEnded 记录
                }
                catch (Exception ex)
                {
                    Log.Warn($"剪贴板推送异常: {ex.Message}");
                    AddRecord(snapshot, ClipboardPushState.Failed, ex.Message, 0);
                }
                finally
                {
                    lock (_gate) _working = false;
                    SignalIdleIfDone();
                }
            }
        }
    }

    private async Task SendSnapshotAsync(ClipboardSnapshot snapshot, CancellationToken ct)
    {
        var fp = Fingerprint(snapshot);
        lock (_gate)
        {
            if (fp == _lastSentFingerprint)
            {
                // 同内容重复入队（如连接补推后又发生一次相同变更）：跳过，不入记录
                _lastSentFingerprint = fp;
                return;
            }
            _lastSentFingerprint = fp;
        }

        switch (snapshot.Kind)
        {
            case ClipboardKind.Text:
                await SendTextAsync(snapshot.Text ?? "", ct).ConfigureAwait(false);
                break;
            case ClipboardKind.Image:
                await SendImageAsync(snapshot, ct).ConfigureAwait(false);
                break;
        }
    }

    private async Task SendTextAsync(string text, CancellationToken ct)
    {
        if (!TextEnabled)
        {
            Log.Info("剪贴板: 文本同步已关闭，跳过推送");
            AddRecord(new ClipboardSnapshot(ClipboardKind.Text, text, null), ClipboardPushState.Failed, "文本同步已关闭", 0);
            return;
        }
        var frames = TextFrameSplitter.Split(text);
        var totalBytes = Encoding.UTF8.GetByteCount(text);
        if (totalBytes > MaxTextBytes)
        {
            Log.Warn($"剪贴板: 文本 {totalBytes}B 超上限 {MaxTextBytes}B，跳过推送");
            AddRecord(new ClipboardSnapshot(ClipboardKind.Text, text, null), ClipboardPushState.Failed, $"超上限 {MaxTextBytes / 1024}KB", 0);
            return;
        }
        var record = AddRecord(new ClipboardSnapshot(ClipboardKind.Text, text, null), ClipboardPushState.Pending, null, 0);
        for (var i = 0; i < frames.Count; i++)
            await _send(new ClipboardSetMessage(i == frames.Count - 1, frames[i]), ct).ConfigureAwait(false);
        UpdateRecord(record.Seq, ClipboardPushState.Delivered, $"{frames.Count} 帧");
        Log.Info($"PC 剪贴板变更 → 推送 CLIPBOARD_SET ({text.Length} 字符, {frames.Count} 帧)");
    }

    private async Task SendImageAsync(ClipboardSnapshot snapshot, CancellationToken ct)
    {
        var png = snapshot.Png;
        if (png is null || png.Length == 0)
        {
            AddRecord(snapshot, ClipboardPushState.Failed, "图片数据为空", 0);
            return;
        }
        // 图片必须先获得对端 caps（旧 APK 无此位 → 不推，避免出现「PC 说发了、手机没反应」）
        if ((PeerCaps & ProtocolConsts.CapsBits.ClipboardImage) == 0)
        {
            Log.Info("剪贴板: 对端不支持图片同步（无 CLIPBOARD_IMAGE caps），跳过");
            AddRecord(snapshot, ClipboardPushState.Failed, "对端不支持图片同步（旧版 App）", 0);
            return;
        }
        if (!ImageEnabled)
        {
            Log.Info("剪贴板: 图片同步已关闭，跳过推送");
            AddRecord(snapshot, ClipboardPushState.Failed, "图片同步已关闭", 0);
            return;
        }
        var limitBytes = Math.Clamp(ImageMaxKb, 512, 4096) * 1024;
        if (png.Length > limitBytes)
        {
            Log.Warn($"剪贴板: 图片 {png.Length}B 超上限 {limitBytes}B（设置 {ImageMaxKb}KB），跳过推送");
            AddRecord(snapshot, ClipboardPushState.Failed, $"图片 {png.Length / 1024}KB 超上限 {ImageMaxKb}KB", 0);
            return;
        }
        if (png.Length > ProtocolConsts.ClipboardImage.MaxTotalBytes)
        {
            AddRecord(snapshot, ClipboardPushState.Failed, "超出协议上限 4MB", 0);
            return;
        }

        uint id;
        lock (_gate)
        {
            if (++_imageId == 0) _imageId = 1; // id=0 保留
            id = _imageId;
        }
        var record = AddRecord(snapshot, ClipboardPushState.Pending, null, id);
        lock (_gate)
        {
            _inflightImageId = id;
            _inflightSeq = record.Seq;
        }

        var chunk = ProtocolConsts.ClipboardImage.MaxChunkDataBytes;
        var frameCount = (png.Length + chunk - 1) / chunk;
        _busyNotify?.Invoke(true);
        try
        {
            for (var offset = 0; offset < png.Length; offset += chunk)
            {
                var size = Math.Min(chunk, png.Length - offset);
                var data = new byte[size];
                Buffer.BlockCopy(png, offset, data, 0, size);
                var fin = offset + size >= png.Length;
                await _send(new ClipboardImageMessage(id, png.Length, fin, data), ct).ConfigureAwait(false);
            }
        }
        finally
        {
            _busyNotify?.Invoke(false);
        }
        UpdateRecord(record.Seq, ClipboardPushState.Sent, $"{frameCount} 帧 · {png.Length / 1024.0:0.0}KB");
        Log.Info($"PC 剪贴板图片 → 推送 CLIPBOARD_IMAGE id={id} ({snapshot.Width}×{snapshot.Height}, {png.Length}B, {frameCount} 帧)");
    }

    /// <summary>图片 ACK（手机→PC）：更新对应记录状态。</summary>
    public void OnImageAck(uint id, byte result)
    {
        long seq;
        lock (_gate)
        {
            if (id != _inflightImageId) return;
            seq = _inflightSeq;
            _inflightImageId = 0;
        }
        var (state, detail) = result switch
        {
            ProtocolConsts.ClipboardImage.Result.Ok => (ClipboardPushState.Delivered, "已入库"),
            ProtocolConsts.ClipboardImage.Result.DecodeFailed => (ClipboardPushState.Failed, "图片解码失败"),
            ProtocolConsts.ClipboardImage.Result.Dropped => (ClipboardPushState.Failed, "超限/长度不符被丢弃"),
            ProtocolConsts.ClipboardImage.Result.Superseded => (ClipboardPushState.Failed, "被新图取代"),
            ProtocolConsts.ClipboardImage.Result.Disabled => (ClipboardPushState.Failed, "手机端已关闭图片同步"),
            _ => (ClipboardPushState.Failed, $"未知结果码 {result}"),
        };
        UpdateRecord(seq, state, detail);
        Log.Info($"CLIPBOARD_IMAGE_ACK id={id} result={result}（{detail}）");
    }

    public async ValueTask DisposeAsync()
    {
        lock (_gate) _stopped = true;
        try { _wake.Release(); } catch (SemaphoreFullException) { }
        try { await _worker.WaitAsync(TimeSpan.FromSeconds(2)).ConfigureAwait(false); } catch { /* 超时即放弃 */ }
        _wake.Dispose();
    }

    // ---------------- 记录与工具 ----------------

    private ClipboardSnapshot SafeRead()
    {
        try
        {
            return _readClipboard();
        }
        catch (Exception ex)
        {
            Log.Warn($"剪贴板读取失败: {ex.Message}");
            return ClipboardSnapshot.None;
        }
    }

    private ClipboardPushRecord AddRecord(ClipboardSnapshot snapshot, ClipboardPushState state, string? detail, uint imageId)
    {
        ClipboardPushRecord record;
        lock (_gate)
        {
            record = new ClipboardPushRecord(
                Seq: ++_seq,
                Time: DateTime.Now,
                Kind: snapshot.Kind,
                TextChars: snapshot.Text?.Length ?? 0,
                ImageBytes: snapshot.Png?.Length ?? 0,
                Width: snapshot.Width,
                Height: snapshot.Height,
                State: state,
                Detail: detail,
                ImageId: imageId);
            _records.Add(record);
            if (_records.Count > MaxRecords) _records.RemoveAt(0);
        }
        RecordChanged?.Invoke(record);
        return record;
    }

    private void UpdateRecord(long seq, ClipboardPushState state, string? detail)
    {
        ClipboardPushRecord? updated = null;
        lock (_gate)
        {
            var index = _records.FindIndex(r => r.Seq == seq);
            if (index < 0) return;
            updated = _records[index] with { State = state, Detail = detail };
            _records[index] = updated;
        }
        RecordChanged?.Invoke(updated);
    }

    private void SignalIdleIfDone()
    {
        List<TaskCompletionSource>? waiters = null;
        lock (_gate)
        {
            if (_pending is null && !_working && _idleWaiters.Count > 0)
            {
                waiters = _idleWaiters.ToList();
                _idleWaiters.Clear();
            }
        }
        waiters?.ForEach(w => w.TrySetResult());
    }

    private static string Fingerprint(ClipboardSnapshot s) => s.Kind switch
    {
        ClipboardKind.Text => $"T:{s.Text?.Length}:{s.Text?.GetHashCode()}",
        ClipboardKind.Image => ImageFingerprint(s.Png),
        _ => "N",
    };

    /// <summary>图片指纹：长度 + 首尾各 32B（与 WindowsClipboard 同算法，快捷粘贴防回环需精确匹配）。</summary>
    private static string ImageFingerprint(byte[]? png)
    {
        if (png is null || png.Length == 0) return "N";
        var head = png.AsSpan(0, Math.Min(32, png.Length)).ToArray();
        var tail = png.AsSpan(Math.Max(0, png.Length - 32)).ToArray();
        return $"I:{png.Length}:{Convert.ToHexString(head)}:{Convert.ToHexString(tail)}";
    }

    public static string Describe(ClipboardSnapshot s) => s.Kind switch
    {
        ClipboardKind.Text => $"文本 {s.Text?.Length ?? 0} 字符",
        ClipboardKind.Image => $"图片 {s.Width}×{s.Height}, {(s.Png?.Length ?? 0) / 1024.0:0.0}KB",
        _ => "无内容",
    };
}