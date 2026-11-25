using System.Security.Cryptography;
using System.Text;
using SimpleTouch.Core.Protocol;

namespace SimpleTouch.Core.FileTransfer;

/// <summary>传输方向。</summary>
public enum FileTransferDirection
{
    Send,
    Receive,
}

/// <summary>传输状态（UI 展示用）。WaitingAccept/Active 为进行中，其余为终态。</summary>
public enum FileTransferState
{
    /// <summary>已发出 OFFER，等待对端应答（发送方）。</summary>
    WaitingAccept,
    /// <summary>数据传输中（双向）。</summary>
    Active,
    /// <summary>完成且校验通过。</summary>
    Completed,
    /// <summary>失败（哈希/大小不符、IO 错误、超时、断线）。</summary>
    Failed,
    /// <summary>被本端或对端取消。</summary>
    Cancelled,
}

/// <summary>传输进度快照（事件载荷；UI 按需格式化）。</summary>
public sealed record FileTransferProgress(
    FileTransferDirection Direction,
    byte TransferId,
    string FileName,
    long TotalBytes,
    long BytesDone,
    FileTransferState State,
    string? Error = null);

/// <summary>
/// 文件互传状态机（协议 v1.2/0.8.0，docs/protocol.md §4 FILE_*）。
/// <para>每会话一个实例，由 AgentHost.RunSessionAsync 创建——同 TEXT/CLIPBOARD 重组缓冲的跨会话隔离先例。</para>
/// <para>接收：自动同意（0.8.0 产品决策），流式落盘 + 边写边算 SHA-256，完成后比对并回 FILE_RESULT；
/// 发送：整文件预计算 SHA-256 → OFFER → ACCEPT(≤5s) → DATA 流式（阻塞写即背压）→ RESULT(≤30s)。</para>
/// <para>单传输并发；HandleFrame 由会话接收线程调用（小缓冲内联写盘，慢操作走线程池由调用方决定）。</para>
/// </summary>
public sealed class FileTransferManager
{
    /// <summary>OFFER 应答等待（双端自动接收，秒级应答；超时即链路异常）。</summary>
    public const int OfferTimeoutMs = 5_000;
    public const int ResultTimeoutMs = 30_000;
    /// <summary>字节进度节流：每 32KB 至少间隔一次上报（状态变化不受限）。</summary>
    private const long ProgressGranularityBytes = 32 * 1024;

    private readonly ProtocolSession _session;
    private readonly Func<string> _saveDirProvider;
    private readonly object _gate = new();
    private CancellationTokenSource _sessionCts = new();

    private SendState? _sending;
    private ReceiveState? _receiving;
    private byte _nextTid = 1;

    /// <summary>进度/终态变化（接收方向在会话接收线程触发，发送方向在线程池触发；UI 需自行切线程）。</summary>
    public event Action<FileTransferProgress>? TransferUpdated;

    public FileTransferManager(ProtocolSession session, Func<string> saveDirProvider)
    {
        _session = session;
        _saveDirProvider = saveDirProvider;
    }

    /// <summary>当前是否有传输（发送/接收任一端进行中；0.36.0 文件夹下载 BUSY 判定）。</summary>
    public bool IsBusy
    {
        get
        {
            lock (_gate) return _sending is not null || _receiving is not null;
        }
    }

    /// <summary>会话消息入口（AgentHost.RunSessionAsync 的消息 switch 委托调用）。</summary>
    public void HandleFrame(ProtocolMessage m)
    {
        switch (m)
        {
            case FileOfferMessage offer:
                OnOffer(offer);
                break;
            case FileAcceptMessage accept:
                OnAccept(accept);
                break;
            case FileDataMessage data:
                OnData(data);
                break;
            case FileCancelMessage cancel:
                OnCancel(cancel);
                break;
            case FileResultMessage result:
                OnResult(result);
                break;
        }
    }

    /// <summary>取消当前传输（双向；本端为发送方时同时通知对端）。</summary>
    public void Cancel()
    {
        SendState? sending;
        ReceiveState? receiving;
        lock (_gate)
        {
            sending = _sending;
            receiving = _receiving;
        }
        if (sending is not null)
        {
            sending.CancelledLocally = true;
            sending.Cts.Cancel();
            _ = SendSafe(new FileCancelMessage(sending.Tid, ProtocolConsts.FileTransfer.CancelReason.UserCancel));
        }
        if (receiving is not null)
        {
            _ = SendSafe(new FileCancelMessage(receiving.Tid, ProtocolConsts.FileTransfer.CancelReason.UserCancel));
            CleanupReceive(receiving);
            Raise(receiving.Direction, receiving.Tid, receiving.Name, receiving.Total, receiving.BytesDone,
                FileTransferState.Cancelled, "本端取消");
        }
    }

    /// <summary>断线/会话结束：重置两端状态并删除未完成文件（协议 §4 FILE_* 清理规则）。</summary>
    public void Abort(string reason)
    {
        CancellationTokenSource sessionCts;
        SendState? sending;
        ReceiveState? receiving;
        lock (_gate)
        {
            sessionCts = _sessionCts;
            _sessionCts = new CancellationTokenSource();
            sending = _sending;
            _sending = null;
            receiving = _receiving;
            _receiving = null;
        }
        sessionCts.Cancel();
        if (receiving is not null)
        {
            CleanupReceive(receiving);
            Raise(receiving.Direction, receiving.Tid, receiving.Name, receiving.Total, receiving.BytesDone,
                FileTransferState.Failed, reason);
        }
        if (sending is not null)
        {
            // 发送方有 async 等待方（SendFileAsync），仅取消令牌，由其自行收尾上报，避免双重终态
            sending.Cts.Cancel();
        }
    }

    // ---------------------------------------------------------------- 发送方向

    /// <summary>发送本地文件到对端。返回最终进度快照（终态）。</summary>
    /// <exception cref="InvalidOperationException">文件不存在或已有传输进行中。</exception>
    public async Task<FileTransferProgress> SendFileAsync(string path, CancellationToken ct = default)
    {
        var fullPath = Path.GetFullPath(path);
        if (!File.Exists(fullPath))
            throw new FileNotFoundException("发送文件不存在", fullPath);
        var name = SanitizeFileName(Path.GetFileName(fullPath));
        var total = new FileInfo(fullPath).Length;

        SendState state;
        lock (_gate)
        {
            if (_sending is not null || _receiving is not null)
                throw new InvalidOperationException("已有传输进行中（单传输并发）");
            state = new SendState
            {
                Tid = NextTid(),
                Name = name,
                Total = total,
            };
            _sending = state;
        }

        using var linked = CancellationTokenSource.CreateLinkedTokenSource(ct, _sessionCts.Token, state.Cts.Token);
        var token = linked.Token;
        try
        {
            Log.Info($"FILE 发送开始: {name} ({total} 字节), 先计算 SHA-256…");
            var sha = await ComputeSha256Async(fullPath, token);
            Raise(state.Direction, state.Tid, name, total, 0, FileTransferState.WaitingAccept);

            await _session.SendAsync(new FileOfferMessage(state.Tid, name, total, sha), token);

            byte accept;
            try
            {
                accept = await state.AcceptTcs.Task
                    .WaitAsync(TimeSpan.FromMilliseconds(OfferTimeoutMs), token);
            }
            catch (TimeoutException)
            {
                return FinishSend(state, FileTransferState.Failed, "等待对端应答超时");
            }
            if (accept != ProtocolConsts.FileTransfer.AcceptResult.Accepted)
            {
                var why = accept == ProtocolConsts.FileTransfer.AcceptResult.Busy ? "对端忙（已有传输）" : "对端拒绝接收";
                return FinishSend(state, FileTransferState.Failed, why);
            }

            Raise(state.Direction, state.Tid, name, total, 0, FileTransferState.Active);
            Log.Info($"FILE_OFFER 已同意，开始传输数据块 (tid={state.Tid})");

            await using var file = new FileStream(fullPath, FileMode.Open, FileAccess.Read, FileShare.Read,
                64 * 1024, FileOptions.Asynchronous | FileOptions.SequentialScan);
            var buffer = new byte[ProtocolConsts.FileTransfer.MaxChunkDataBytes];
            int read;
            while ((read = await file.ReadAsync(buffer, token)) > 0)
            {
                await _session.SendAsync(new FileDataMessage(state.Tid, buffer.AsSpan(0, read).ToArray()), token);
                state.BytesDone += read;
                RaiseThrottled(state);
            }

            byte result;
            try
            {
                var resultMsg = await state.ResultTcs.Task
                    .WaitAsync(TimeSpan.FromMilliseconds(ResultTimeoutMs), token);
                result = resultMsg.Result;
            }
            catch (TimeoutException)
            {
                return FinishSend(state, FileTransferState.Failed, "等待传输结果超时");
            }

            return result == ProtocolConsts.FileTransfer.ResultCode.Ok
                ? FinishSend(state, FileTransferState.Completed)
                : FinishSend(state, FileTransferState.Failed, ResultText(result));
        }
        catch (OperationCanceledException) when (state.CancelledLocally)
        {
            return FinishSend(state, FileTransferState.Cancelled, "本端取消");
        }
        catch (OperationCanceledException) when (state.CancelledByPeer)
        {
            return FinishSend(state, FileTransferState.Cancelled, "对端取消");
        }
        catch (OperationCanceledException)
        {
            return FinishSend(state, FileTransferState.Failed, "已取消或连接断开");
        }
        catch (Exception ex)
        {
            return FinishSend(state, FileTransferState.Failed, $"传输失败: {ex.Message}");
        }
    }

    private void OnAccept(FileAcceptMessage a)
    {
        SendState? sending;
        lock (_gate) sending = _sending;
        if (sending is null || sending.Tid != a.TransferId)
        {
            Log.Warn($"FILE_ACCEPT tid={a.TransferId} 无匹配传输，忽略");
            return;
        }
        sending.AcceptTcs.TrySetResult(a.Result);
    }

    private void OnResult(FileResultMessage r)
    {
        SendState? sending;
        lock (_gate) sending = _sending;
        if (sending is null || sending.Tid != r.TransferId)
        {
            Log.Warn($"FILE_RESULT tid={r.TransferId} 无匹配传输，忽略");
            return;
        }
        sending.ResultTcs.TrySetResult(r);
    }

    private FileTransferProgress FinishSend(SendState state, FileTransferState final, string? error = null)
    {
        ClearSending(state);
        if (final == FileTransferState.Completed)
            Log.Info($"FILE 发送完成: {state.Name} ({state.BytesDone}/{state.Total} 字节)");
        else
            Log.Warn($"FILE 发送结束({final}): {state.Name} — {error}");
        return Raise(state.Direction, state.Tid, state.Name, state.Total, state.BytesDone, final, error);
    }

    private void ClearSending(SendState state)
    {
        lock (_gate)
        {
            if (ReferenceEquals(_sending, state)) _sending = null;
        }
        state.Dispose();
    }

    private void RaiseThrottled(SendState state)
    {
        if (state.BytesDone / ProgressGranularityBytes == state.LastReported / ProgressGranularityBytes &&
            state.BytesDone != state.Total)
            return;
        state.LastReported = state.BytesDone;
        Raise(state.Direction, state.Tid, state.Name, state.Total, state.BytesDone, FileTransferState.Active);
    }

    // ---------------------------------------------------------------- 接收方向

    private void OnOffer(FileOfferMessage offer)
    {
        SendState? sending;
        ReceiveState? receiving;
        lock (_gate)
        {
            sending = _sending;
            receiving = _receiving;
        }
        if (sending is not null || receiving is not null)
        {
            Log.Warn($"FILE_OFFER tid={offer.TransferId} 被拒：已有传输进行中");
            _ = SendSafe(new FileAcceptMessage(offer.TransferId, ProtocolConsts.FileTransfer.AcceptResult.Busy));
            return;
        }
        if (offer.Size < 0 || offer.Sha256.Length != ProtocolConsts.FileTransfer.Sha256Bytes)
        {
            Log.Warn($"FILE_OFFER tid={offer.TransferId} 元数据非法，拒绝");
            _ = SendSafe(new FileAcceptMessage(offer.TransferId, ProtocolConsts.FileTransfer.AcceptResult.Declined));
            return;
        }

        // 0.8.0 产品决策：PC 端自动接收。落盘准备失败（磁盘/权限）时回拒绝，避免"同意后写失败"尴尬。
        try
        {
            receiving = BeginReceive(offer);
        }
        catch (Exception ex)
        {
            Log.Error($"FILE_OFFER 接收准备失败: {ex.Message}");
            _ = SendSafe(new FileAcceptMessage(offer.TransferId, ProtocolConsts.FileTransfer.AcceptResult.Declined));
            return;
        }
        lock (_gate) _receiving = receiving;
        Log.Info($"FILE_OFFER ← 对端: {receiving.Name} ({offer.Size} 字节) → 自动接收至 {_saveDirProvider()}");
        _ = SendSafe(new FileAcceptMessage(offer.TransferId, ProtocolConsts.FileTransfer.AcceptResult.Accepted));
        Raise(receiving.Direction, receiving.Tid, receiving.Name, receiving.Total, 0, FileTransferState.Active);

        // 空文件：DATA 流不会到来，累计字节判定需在应答后立即收尾
        if (receiving.Total == 0)
            CompleteReceive(receiving);
    }

    private ReceiveState BeginReceive(FileOfferMessage offer)
    {
        var saveDir = _saveDirProvider();
        Directory.CreateDirectory(saveDir);
        var name = SanitizeFileName(offer.Name);
        var finalPath = UniquePath(saveDir, name);
        var tempPath = finalPath + ".stpart";

        var stream = new FileStream(tempPath, FileMode.CreateNew, FileAccess.Write, FileShare.None, 64 * 1024,
            FileOptions.Asynchronous | FileOptions.SequentialScan);
        return new ReceiveState
        {
            Tid = offer.TransferId,
            Name = Path.GetFileName(finalPath),
            Total = offer.Size,
            Sha256 = offer.Sha256,
            Stream = stream,
            Hash = IncrementalHash.CreateHash(HashAlgorithmName.SHA256),
            TempPath = tempPath,
            FinalPath = finalPath,
        };
    }

    private void OnData(FileDataMessage data)
    {
        ReceiveState? receiving;
        lock (_gate) receiving = _receiving;
        if (receiving is null || receiving.Tid != data.TransferId)
        {
            Log.Warn($"FILE_DATA tid={data.TransferId} 无匹配接收，忽略");
            return;
        }
        try
        {
            receiving.Stream.Write(data.Data);
            receiving.Hash.AppendData(data.Data);
            receiving.BytesDone += data.Data.Length;
        }
        catch (Exception ex)
        {
            FailReceive(receiving, $"写入失败: {ex.Message}");
            _ = SendSafe(new FileCancelMessage(receiving.Tid, ProtocolConsts.FileTransfer.CancelReason.ReceiverError));
            return;
        }
        if (receiving.BytesDone > receiving.Total)
        {
            // 对端实际文件与 OFFER.size 不符（源文件中途变化等）：按协议回 RESULT(SizeMismatch) 并丢弃
            receiving.Stream.Dispose();
            receiving.Hash.Dispose();
            ClearReceiving(receiving, disposeHash: false);
            _ = SendSafe(new FileResultMessage(receiving.Tid, ProtocolConsts.FileTransfer.ResultCode.SizeMismatch));
            TryDelete(receiving.TempPath);
            Log.Warn($"FILE 数据超长: {receiving.Name}（{receiving.BytesDone} > {receiving.Total}），文件已删除");
            Raise(receiving.Direction, receiving.Tid, receiving.Name, receiving.Total, receiving.BytesDone,
                FileTransferState.Failed, "大小不符（数据超长），文件已删除");
            return;
        }
        RaiseThrottled(receiving);
        if (receiving.BytesDone == receiving.Total)
            CompleteReceive(receiving);
    }

    private void CompleteReceive(ReceiveState receiving)
    {
        receiving.Stream.Flush();
        receiving.Stream.Dispose();
        var actual = Convert.ToHexString(receiving.Hash.GetHashAndReset());
        var expected = Convert.ToHexString(receiving.Sha256);
        var ok = string.Equals(actual, expected, StringComparison.OrdinalIgnoreCase);
        ClearReceiving(receiving, disposeHash: false);
        receiving.Hash.Dispose();

        var code = ok ? ProtocolConsts.FileTransfer.ResultCode.Ok
            : ProtocolConsts.FileTransfer.ResultCode.HashMismatch;
        var verdict = ok ? "一致" : $"不符 (actual={actual[..12]}… expected={expected[..12]}…)";
        Log.Info($"FILE 接收校验: {receiving.Name} — SHA-256 {verdict}");
        _ = SendSafe(new FileResultMessage(receiving.Tid, code));

        if (ok)
        {
            try
            {
                File.Move(receiving.TempPath, receiving.FinalPath);
                Log.Info($"FILE 接收完成: {receiving.FinalPath} ({receiving.BytesDone} 字节)");
                Raise(receiving.Direction, receiving.Tid, receiving.Name, receiving.Total, receiving.BytesDone,
                    FileTransferState.Completed);
            }
            catch (Exception ex)
            {
                TryDelete(receiving.TempPath);
                Log.Error($"FILE 落盘改名失败: {ex.Message}");
                Raise(receiving.Direction, receiving.Tid, receiving.Name, receiving.Total, receiving.BytesDone,
                    FileTransferState.Failed, $"落盘失败: {ex.Message}");
            }
        }
        else
        {
            TryDelete(receiving.TempPath);
            Raise(receiving.Direction, receiving.Tid, receiving.Name, receiving.Total, receiving.BytesDone,
                FileTransferState.Failed, "哈希不一致，文件已删除");
        }
    }

    private void FailReceive(ReceiveState receiving, string error)
    {
        ClearReceiving(receiving);
        Log.Warn($"FILE 接收失败: {receiving.Name} — {error}");
        Raise(receiving.Direction, receiving.Tid, receiving.Name, receiving.Total, receiving.BytesDone,
            FileTransferState.Failed, error);
    }

    private void OnCancel(FileCancelMessage c)
    {
        ReceiveState? receiving;
        SendState? sending;
        lock (_gate)
        {
            receiving = _receiving;
            sending = _sending;
        }
        if (receiving is not null && receiving.Tid == c.TransferId)
        {
            ClearReceiving(receiving);
            Log.Info($"FILE 接收被对端取消: {receiving.Name}");
            Raise(receiving.Direction, receiving.Tid, receiving.Name, receiving.Total, receiving.BytesDone,
                FileTransferState.Cancelled, "对端取消");
            return;
        }
        if (sending is not null && sending.Tid == c.TransferId)
        {
            sending.CancelledByPeer = true;
            sending.Cts.Cancel();
        }
    }

    private void RaiseThrottled(ReceiveState receiving)
    {
        if (receiving.BytesDone / ProgressGranularityBytes == receiving.LastReported / ProgressGranularityBytes &&
            receiving.BytesDone != receiving.Total)
            return;
        receiving.LastReported = receiving.BytesDone;
        Raise(receiving.Direction, receiving.Tid, receiving.Name, receiving.Total, receiving.BytesDone,
            FileTransferState.Active);
    }

    /// <summary>删除半成品并释放接收资源（不改传输状态）。</summary>
    private void CleanupReceive(ReceiveState receiving)
    {
        ClearReceiving(receiving);
        TryDelete(receiving.TempPath);
    }

    private void ClearReceiving(ReceiveState receiving, bool disposeHash = true)
    {
        lock (_gate)
        {
            if (ReferenceEquals(_receiving, receiving)) _receiving = null;
        }
        receiving.Stream.Dispose();
        if (disposeHash) receiving.Hash.Dispose();
    }

    // ---------------------------------------------------------------- 公共辅助

    private byte NextTid()
    {
        var tid = _nextTid;
        _nextTid = tid == 0xFF ? (byte)1 : (byte)(tid + 1);
        return tid;
    }

    private FileTransferProgress Raise(FileTransferDirection direction, byte tid, string name, long total,
        long bytesDone, FileTransferState state, string? error = null)
    {
        var progress = new FileTransferProgress(direction, tid, name, total, bytesDone, state, error);
        TransferUpdated?.Invoke(progress);
        return progress;
    }

    private async Task SendSafe(ProtocolMessage message)
    {
        try
        {
            await _session.SendAsync(message, _sessionCts.Token);
        }
        catch (Exception ex)
        {
            Log.Warn($"FILE 消息发送失败（type={FrameCodec.TypeOf(message):X2}）: {ex.Message}");
        }
    }

    private static async Task<byte[]> ComputeSha256Async(string path, CancellationToken ct)
    {
        await using var file = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.Read,
            64 * 1024, FileOptions.Asynchronous | FileOptions.SequentialScan);
        var hash = IncrementalHash.CreateHash(HashAlgorithmName.SHA256);
        var buffer = new byte[64 * 1024];
        int read;
        while ((read = await file.ReadAsync(buffer, ct)) > 0)
            hash.AppendData(buffer, 0, read);
        return hash.GetHashAndReset();
    }

    /// <summary>文件名消毒：剥离目录成分，替换非法字符，按 UTF-8 字节截断到 255（协议 nameLen 上限）；为空回退 "file"。</summary>
    public static string SanitizeFileName(string raw)
    {
        var name = Path.GetFileName(raw.Trim());
        var invalid = Path.GetInvalidFileNameChars();
        var sb = new StringBuilder(name.Length);
        foreach (var ch in name)
            sb.Append(Array.IndexOf(invalid, ch) >= 0 ? '_' : ch);
        var result = sb.ToString().Trim();
        if (result.Length == 0 || result == "." || result == "..")
            return "file";

        var bytes = Encoding.UTF8.GetByteCount(result);
        if (bytes <= ProtocolConsts.FileTransfer.MaxNameBytes)
            return result;
        // 按码点裁剪（emoji 等增补字符是 UTF-16 代理对，按单 char 计会低估字节数）
        var sum = 0;
        var count = 0;
        var i = 0;
        while (i < result.Length)
        {
            var charLen = i + 1 < result.Length &&
                          char.IsHighSurrogate(result[i]) && char.IsLowSurrogate(result[i + 1]) ? 2 : 1;
            var piece = result.Substring(i, charLen);
            var b = Encoding.UTF8.GetByteCount(piece);
            if (sum + b > ProtocolConsts.FileTransfer.MaxNameBytes) break;
            sum += b;
            count += charLen;
            i += charLen;
        }
        return count == 0 ? "file" : result[..count];
    }

    /// <summary>重名避让：name.ext 已存在 → name (1).ext、name (2).ext …。</summary>
    public static string UniquePath(string dir, string name)
    {
        var candidate = Path.Combine(dir, name);
        if (!File.Exists(candidate))
            return candidate;
        var ext = Path.GetExtension(name);
        var stem = Path.GetFileNameWithoutExtension(name);
        for (var i = 1; i < 1000; i++)
        {
            candidate = Path.Combine(dir, $"{stem} ({i}){ext}");
            if (!File.Exists(candidate))
                return candidate;
        }
        return Path.Combine(dir, $"{stem} ({Guid.NewGuid():N}){ext}");
    }

    /// <summary>FILE_RESULT 结果码 → 人类可读文本（UI/控制台共用）。</summary>
    public static string ResultText(byte code) => code switch
    {
        ProtocolConsts.FileTransfer.ResultCode.Ok => "校验通过",
        ProtocolConsts.FileTransfer.ResultCode.HashMismatch => "哈希不一致",
        ProtocolConsts.FileTransfer.ResultCode.SizeMismatch => "大小不符",
        ProtocolConsts.FileTransfer.ResultCode.IoError => "写入失败",
        _ => $"未知结果 {code}",
    };

    private static void TryDelete(string path)
    {
        try
        {
            if (File.Exists(path)) File.Delete(path);
        }
        catch (Exception ex)
        {
            Log.Warn($"半成品文件删除失败: {path} — {ex.Message}");
        }
    }

    private sealed class SendState : IDisposable
    {
        public required byte Tid;
        public required string Name;
        public required long Total;
        public long BytesDone;
        public long LastReported;
        public bool CancelledLocally;
        public bool CancelledByPeer;
        public TaskCompletionSource<byte> AcceptTcs = new(TaskCreationOptions.RunContinuationsAsynchronously);
        public TaskCompletionSource<FileResultMessage> ResultTcs = new(TaskCreationOptions.RunContinuationsAsynchronously);
        public CancellationTokenSource Cts = new();

        public FileTransferDirection Direction => FileTransferDirection.Send;

        public void Dispose()
        {
            AcceptTcs.TrySetCanceled();
            ResultTcs.TrySetCanceled();
            Cts.Dispose();
        }
    }

    private sealed class ReceiveState
    {
        public required byte Tid;
        public required string Name;
        public required long Total;
        public required byte[] Sha256;
        public required FileStream Stream;
        public required IncrementalHash Hash;
        public required string TempPath;
        public required string FinalPath;
        public long BytesDone;
        public long LastReported;

        public FileTransferDirection Direction => FileTransferDirection.Receive;
    }
}
