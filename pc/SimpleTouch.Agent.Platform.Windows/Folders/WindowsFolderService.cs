using System.Collections.Concurrent;
using System.Diagnostics;
using System.Text;
using SimpleTouch.Core;
using SimpleTouch.Core.Config;
using SimpleTouch.Core.Folders;
using SimpleTouch.Core.Protocol;
using SimpleTouch.Platform.Windows.Imaging;

namespace SimpleTouch.Platform.Windows.Folders;

/// <summary>
/// Windows 共享文件夹服务（0.36.0，协议 v1.11 FOLDER_*）——每个 BT 会话一个实例：
/// - 快照：配置变化/会话建立时推 FOLDER_SYNC（全量替换；空列表也发）
/// - 列表：rootId+相对路径 → FolderPathPolicy 沙箱枚举 → 按字节装填分页
/// - 动作：OPEN/REVEAL/DOWNLOAD/OPEN_FOLDER；DOWNLOAD 复用 FileTransferManager.SendFileAsync
/// - 缩略图：单线程 worker + 有界队列 + 内存缓存/失败负缓存（Shell 调用可能阻塞，不占接收线程）
/// - 预览：单线程 worker（图片 Shell 1280px→JPEG；文本严格 UTF-8 ≤128KB），latest-wins
/// 只读：无任何写入/删除/重命名能力。
/// </summary>
public sealed class WindowsFolderService : IDisposable
{
    private readonly Func<IReadOnlyList<SharedFolderSetting>> _rootsProvider;
    private readonly Func<ProtocolMessage, Task> _send;
    private readonly Func<string, Task> _sendFile;
    private readonly Func<bool> _transferBusy;
    private readonly Func<bool> _allowExecutable;

    private readonly object _rootsGate = new();
    private volatile List<SharedFolderSetting> _roots = [];

    private readonly ConcurrentDictionary<string, (string FullPath, long Size, long Mtime)> _thumbIdentity = new();
    private readonly ConcurrentDictionary<string, byte[]> _thumbCache = new();
    private readonly ConcurrentDictionary<string, byte> _thumbQueued = new();
    private readonly BlockingCollection<string> _thumbQueue = new(new ConcurrentQueue<string>(), 64);
    private Thread? _thumbThread;

    private readonly BlockingCollection<PreviewJob> _previewQueue = new(new ConcurrentQueue<PreviewJob>(), 4);
    private Thread? _previewThread;
    private int _previewGeneration;

    private volatile bool _running = true;

    private sealed record PreviewJob(FolderPreviewRequestMessage Request, int Generation);

    public WindowsFolderService(
        Func<IReadOnlyList<SharedFolderSetting>> rootsProvider,
        Func<ProtocolMessage, Task> send,
        Func<string, Task> sendFile,
        Func<bool> transferBusy,
        Func<bool> allowExecutable)
    {
        _rootsProvider = rootsProvider;
        _send = send;
        _sendFile = sendFile;
        _transferBusy = transferBusy;
        _allowExecutable = allowExecutable;
        _thumbThread = new Thread(ThumbWorker) { IsBackground = true, Name = "folder-thumb" };
        _thumbThread.Start();
        _previewThread = new Thread(PreviewWorker) { IsBackground = true, Name = "folder-preview" };
        _previewThread.Start();
    }

    /// <summary>会话建立：刷新配置并推一次全量快照（空列表也发）。</summary>
    public void OnSessionStarted()
    {
        RefreshRoots();
        SendSnapshot();
    }

    /// <summary>PC 端配置变化（连接中）：刷新快照并重推；清空缩略图身份映射。</summary>
    public void NotifyRootsChanged()
    {
        RefreshRoots();
        _thumbIdentity.Clear();
        SendSnapshot();
    }

    private void RefreshRoots()
    {
        lock (_rootsGate)
        {
            _roots = FolderConfigSanitizer.Sanitize(_rootsProvider());
        }
    }

    /// <summary>会话结束：停止 worker、清身份映射（缩略图缓存随实例释放）。</summary>
    public void OnSessionEnded() => Dispose();

    private List<SharedFolderSetting> Roots
    {
        get { lock (_rootsGate) return _roots; }
    }

    private SharedFolderSetting? FindRoot(string rootId) =>
        Roots.FirstOrDefault(r => string.Equals(r.Id, rootId, StringComparison.Ordinal));

    private void SendSnapshot()
    {
        var roots = Roots.Select(root =>
        {
            var path = root.Path;
            var available = Directory.Exists(path);
            return new FolderRootInfo(
                root.Id,
                available,
                FolderText.TruncateUtf8(root.Name, ProtocolConsts.Folder.RootNameMaxBytes),
                FolderText.TruncateUtf8(path, ProtocolConsts.Folder.RootPathMaxBytes),
                available ? CountVisibleChildren(path) : 0);
        }).ToList();
        Log.Info($"FOLDER_SYNC count={roots.Count}");
        _ = SendSafe(new FolderSyncMessage(roots));
    }

    private static int CountVisibleChildren(string path)
    {
        try
        {
            int count = 0;
            foreach (var info in new DirectoryInfo(path).EnumerateFileSystemInfos())
            {
                if ((info.Attributes & (FileAttributes.Hidden | FileAttributes.System | FileAttributes.ReparsePoint)) != 0)
                    continue;
                if (info is not DirectoryInfo && info is not FileInfo) continue;
                count++;
                if (count >= ushort.MaxValue) break;
            }
            return count;
        }
        catch
        {
            return 0;
        }
    }

    // ---------- 列表 ----------

    public void HandleListRequest(FolderListRequestMessage request)
    {
        var root = FindRoot(request.RootId);
        if (root is null)
        {
            Log.Warn($"FOLDER_LIST_REQ 未知 rootId={request.RootId[..Math.Min(8, request.RootId.Length)]}… 已忽略");
            _ = SendSafe(new FolderListMessage(
                request.ReqId, request.RootId, request.StartIndex, 0,
                ProtocolConsts.Folder.ListResult.NotFound, 0, []));
            return;
        }
        _ = Task.Run(() => ProcessList(root, request));
    }

    private async Task ProcessList(SharedFolderSetting root, FolderListRequestMessage request)
    {
        try
        {
            if (!FolderPathPolicy.TryBuildListing(
                    root, request.RelativePath, request.StartIndex,
                    ProtocolConsts.Folder.MaxEntriesPerFrame, out var page, out var error))
            {
                byte result = error switch
                {
                    FolderPathError.NotFound => ProtocolConsts.Folder.ListResult.NotFound,
                    FolderPathError.Denied => ProtocolConsts.Folder.ListResult.Denied,
                    FolderPathError.TooDeep => ProtocolConsts.Folder.ListResult.TooDeep,
                    _ => ProtocolConsts.Folder.ListResult.Failed,
                };
                Log.Warn($"FOLDER_LIST root={root.Name} path=\"{request.RelativePath}\" 失败: {error}");
                await SendSafe(new FolderListMessage(
                    request.ReqId, request.RootId, request.StartIndex, 0, result, 0, []));
                return;
            }
            // 按字节装填（header 26B；entry = 1+nameLen+1+8+4+16）
            int headerLen = 2 + ProtocolConsts.Folder.RootIdBytes + 2 + 2 + 2 + 1 + 1;
            int used = headerLen;
            var selected = new List<FolderEntryInfo>(page.Entries.Count);
            foreach (var entry in page.Entries)
            {
                int entrySize = 1 + Encoding.UTF8.GetByteCount(entry.Name) + 1 + 8 + 4 + ProtocolConsts.Folder.ThumbIdBytes;
                if (used + entrySize > ProtocolConsts.MaxPayloadSize) break;
                used += entrySize;
                selected.Add(entry);
                if ((entry.Flags & ProtocolConsts.Folder.EntryFlagThumb) != 0)
                {
                    var full = Path.Combine(
                        FolderIdentity.NormalizeRootPath(root.Path),
                        request.RelativePath.Replace('/', Path.DirectorySeparatorChar),
                        entry.Name);
                    _thumbIdentity[entry.ThumbId] = (full, (long)entry.Size, entry.Mtime);
                }
            }
            var flags = page.Truncated ? ProtocolConsts.Folder.ListFlagTruncated : (byte)0;
            Log.Info($"FOLDER_LIST root={root.Name} path=\"{request.RelativePath}\" start={request.StartIndex} " +
                     $"count={selected.Count} total={page.Total} truncated={page.Truncated}");
            await SendSafe(new FolderListMessage(
                request.ReqId, request.RootId, request.StartIndex,
                (ushort)Math.Min(page.Total, ushort.MaxValue),
                ProtocolConsts.Folder.ListResult.Ok, flags, selected));
        }
        catch (Exception ex)
        {
            Log.Warn($"FOLDER_LIST 处理异常: {ex.Message}");
            await SendSafe(new FolderListMessage(
                request.ReqId, request.RootId, request.StartIndex, 0,
                ProtocolConsts.Folder.ListResult.Failed, 0, []));
        }
    }

    // ---------- 动作 ----------

    public void HandleAction(FolderActionMessage request)
    {
        var (action, result, fullPath) = ResolveAction(request);
        if (result == ProtocolConsts.Folder.Result.Ok && action != 0)
        {
            try
            {
                switch (action)
                {
                    case ProtocolConsts.Folder.Action.Open:
                        if (!Directory.Exists(fullPath) &&
                            !_allowExecutable() && FolderText.IsBlockedExecutable(Path.GetFileName(fullPath)))
                        {
                            result = ProtocolConsts.Folder.Result.Denied;
                            break;
                        }
                        Process.Start(new ProcessStartInfo(fullPath) { UseShellExecute = true });
                        break;
                    case ProtocolConsts.Folder.Action.Reveal:
                        if (Directory.Exists(fullPath))
                        {
                            Process.Start(new ProcessStartInfo("explorer.exe", $"\"{fullPath}\"")
                            { UseShellExecute = true });
                        }
                        else
                        {
                            Process.Start(new ProcessStartInfo("explorer.exe", $"/select,\"{fullPath}\"")
                            { UseShellExecute = true });
                        }
                        break;
                    case ProtocolConsts.Folder.Action.Download:
                        if (Directory.Exists(fullPath))
                        {
                            result = ProtocolConsts.Folder.Result.Unsupported;
                            break;
                        }
                        if (_transferBusy())
                        {
                            result = ProtocolConsts.Folder.Result.Busy;
                            break;
                        }
                        _ = Task.Run(async () =>
                        {
                            try
                            {
                                Log.Info($"FOLDER_DOWNLOAD → FILE_OFFER path=\"{fullPath}\"");
                                await _sendFile(fullPath);
                            }
                            catch (Exception ex)
                            {
                                Log.Warn($"FOLDER_DOWNLOAD 失败: {ex.Message}");
                            }
                        });
                        break;
                    case ProtocolConsts.Folder.Action.OpenFolder:
                        if (!Directory.Exists(fullPath))
                        {
                            result = ProtocolConsts.Folder.Result.Unsupported;
                            break;
                        }
                        Process.Start(new ProcessStartInfo("explorer.exe", $"\"{fullPath}\"")
                        { UseShellExecute = true });
                        break;
                }
            }
            catch (Exception ex)
            {
                Log.Warn($"FOLDER_ACTION {action} 执行失败: {ex.Message}");
                result = ProtocolConsts.Folder.Result.Failed;
            }
        }
        Log.Info($"FOLDER_ACTION req={request.ReqId} action={request.Action} " +
                 $"path=\"{request.RelativePath}\" result={result}");
        _ = SendSafe(new FolderResultMessage(request.ReqId, request.Action, result));
    }

    private (byte Action, byte Result, string FullPath) ResolveAction(FolderActionMessage request)
    {
        var root = FindRoot(request.RootId);
        if (root is null) return (0, ProtocolConsts.Folder.Result.NotFound, "");
        if (!FolderPathPolicy.TryResolve(root, request.RelativePath, requireExists: true,
                out var resolved, out var error))
        {
            byte code = error switch
            {
                FolderPathError.NotFound => ProtocolConsts.Folder.Result.NotFound,
                FolderPathError.Denied => ProtocolConsts.Folder.Result.Denied,
                _ => ProtocolConsts.Folder.Result.Failed,
            };
            return (0, code, "");
        }
        return (request.Action, ProtocolConsts.Folder.Result.Ok, resolved.FullPath);
    }

    // ---------- 缩略图 ----------

    public void HandleThumbRequest(FolderThumbRequestMessage request)
    {
        if (!_thumbQueued.TryAdd(request.ThumbId, 0)) return;
        if (!_thumbQueue.TryAdd(request.ThumbId))
        {
            _thumbQueued.TryRemove(request.ThumbId, out _);
        }
    }

    private void ThumbWorker()
    {
        try
        {
            foreach (var thumbId in _thumbQueue.GetConsumingEnumerable())
            {
                _thumbQueued.TryRemove(thumbId, out _);
                if (!_running) return;
                try
                {
                    byte[] png;
                    if (_thumbCache.TryGetValue(thumbId, out var cached))
                    {
                        png = cached ?? [];
                    }
                    else if (_thumbIdentity.TryGetValue(thumbId, out var identity))
                    {
                        var extracted = ShellImageExtractor.TryExtractPng(
                            identity.FullPath, ProtocolConsts.Folder.ThumbSizePx, thumbnailOnly: true, out var error);
                        if (extracted is null)
                        {
                            Log.Warn($"FOLDER_THUMB 提取失败 thumb={thumbId[..8]}…: {error}");
                            png = [];
                        }
                        else
                        {
                            png = extracted;
                        }
                        _thumbCache[thumbId] = png;
                    }
                    else
                    {
                        Log.Warn($"FOLDER_THUMB 未知 thumbId={thumbId[..Math.Min(8, thumbId.Length)]}… 已忽略");
                        continue;
                    }
                    if (png.Length > 0) SendThumb(thumbId, png);
                }
                catch (Exception ex)
                {
                    Log.Warn($"FOLDER_THUMB 处理异常: {ex.Message}");
                }
            }
        }
        catch (ObjectDisposedException) { /* 会话结束 */ }
        catch (InvalidOperationException) { /* CompleteAdding 后 */ }
    }

    private void SendThumb(string thumbId, byte[] png)
    {
        const int chunk = ProtocolConsts.Folder.ThumbChunkDataBytes;
        for (int offset = 0; offset < png.Length; offset += chunk)
        {
            var data = png.AsSpan(offset, Math.Min(chunk, png.Length - offset)).ToArray();
            var fin = offset + chunk >= png.Length;
            _ = SendSafe(new FolderThumbMessage(thumbId, fin, data));
        }
        Log.Info($"FOLDER_THUMB thumb={thumbId[..8]}… bytes={png.Length}");
    }

    // ---------- 预览 ----------

    public void HandlePreviewRequest(FolderPreviewRequestMessage request)
    {
        var root = FindRoot(request.RootId);
        if (root is null)
        {
            _ = SendSafe(new FolderResultMessage(
                request.ReqId, ProtocolConsts.Folder.Action.PreviewResult, ProtocolConsts.Folder.Result.NotFound));
            return;
        }
        if (!FolderPathPolicy.TryResolve(root, request.RelativePath, requireExists: true,
                out var resolved, out var error))
        {
            byte code = error == FolderPathError.Denied
                ? ProtocolConsts.Folder.Result.Denied
                : ProtocolConsts.Folder.Result.NotFound;
            _ = SendSafe(new FolderResultMessage(
                request.ReqId, ProtocolConsts.Folder.Action.PreviewResult, code));
            return;
        }
        if (resolved.IsDirectory)
        {
            _ = SendSafe(new FolderResultMessage(
                request.ReqId, ProtocolConsts.Folder.Action.PreviewResult, ProtocolConsts.Folder.Result.Unsupported));
            return;
        }
        var generation = Interlocked.Increment(ref _previewGeneration);
        // 有界队列 latest-wins：满则丢最旧
        if (!_previewQueue.TryAdd(new PreviewJob(request, generation)))
        {
            _previewQueue.TryTake(out _);
            _previewQueue.TryAdd(new PreviewJob(request, generation));
        }
    }

    private void PreviewWorker()
    {
        try
        {
            foreach (var job in _previewQueue.GetConsumingEnumerable())
            {
                if (!_running) return;
                try
                {
                    ProcessPreview(job);
                }
                catch (Exception ex)
                {
                    Log.Warn($"FOLDER_PREVIEW 处理异常: {ex.Message}");
                }
            }
        }
        catch (ObjectDisposedException) { /* 会话结束 */ }
        catch (InvalidOperationException) { /* CompleteAdding 后 */ }
    }

    private void ProcessPreview(PreviewJob job)
    {
        var request = job.Request;
        var root = FindRoot(request.RootId);
        if (root is null) return;
        if (!FolderPathPolicy.TryResolve(root, request.RelativePath, requireExists: true,
                out var resolved, out _))
            return;
        if (resolved.IsDirectory) return;
        if (request.Kind == ProtocolConsts.Folder.PreviewKind.Text)
        {
            if (!FolderText.CanPreviewText(Path.GetFileName(resolved.FullPath)))
            {
                _ = SendSafe(new FolderResultMessage(
                    request.ReqId, ProtocolConsts.Folder.Action.PreviewResult,
                    ProtocolConsts.Folder.Result.Unsupported));
                return;
            }
            if (!FolderText.TryReadTextPreview(
                    resolved.FullPath, ProtocolConsts.Folder.MaxPreviewTextBytes,
                    out var text, out var truncated))
            {
                _ = SendSafe(new FolderResultMessage(
                    request.ReqId, ProtocolConsts.Folder.Action.PreviewResult,
                    ProtocolConsts.Folder.Result.Unsupported));
                return;
            }
            SendPreview(job, ProtocolConsts.Folder.PreviewKind.Text, text, truncated);
            return;
        }
        // IMAGE
        if (!FolderText.CanPreviewImage(Path.GetFileName(resolved.FullPath)))
        {
            _ = SendSafe(new FolderResultMessage(
                request.ReqId, ProtocolConsts.Folder.Action.PreviewResult,
                ProtocolConsts.Folder.Result.Unsupported));
            return;
        }
        var jpeg = ShellImageExtractor.TryExtractJpeg(
            resolved.FullPath, ProtocolConsts.Folder.PreviewMaxPx, out var error);
        if (jpeg is null || jpeg.Length == 0)
        {
            Log.Warn($"FOLDER_PREVIEW 图片提取失败: {error}");
            _ = SendSafe(new FolderResultMessage(
                request.ReqId, ProtocolConsts.Folder.Action.PreviewResult, ProtocolConsts.Folder.Result.Failed));
            return;
        }
        if (jpeg.Length > ProtocolConsts.Folder.MaxPreviewImageBytes)
        {
            _ = SendSafe(new FolderResultMessage(
                request.ReqId, ProtocolConsts.Folder.Action.PreviewResult, ProtocolConsts.Folder.Result.TooLarge));
            return;
        }
        SendPreview(job, ProtocolConsts.Folder.PreviewKind.Image, jpeg, truncated: false);
    }

    private void SendPreview(PreviewJob job, byte kind, byte[] data, bool truncated)
    {
        if (data.Length == 0) return;
        const int chunk = ProtocolConsts.Folder.PreviewChunkDataBytes;
        for (int offset = 0; offset < data.Length; offset += chunk)
        {
            if (Volatile.Read(ref _previewGeneration) != job.Generation)
                return; // latest-wins：新请求已到达，停止发送旧内容（手机按 reqId 忽略残留帧）
            var slice = data.AsSpan(offset, Math.Min(chunk, data.Length - offset)).ToArray();
            var fin = offset + chunk >= data.Length;
            _ = SendSafe(new FolderPreviewMessage(
                job.Request.ReqId, kind, data.Length, fin, fin && truncated, slice));
        }
        Log.Info($"FOLDER_PREVIEW req={job.Request.ReqId} kind={kind} bytes={data.Length} truncated={truncated}");
    }

    private async Task SendSafe(ProtocolMessage message)
    {
        try
        {
            await _send(message);
        }
        catch (Exception ex)
        {
            Log.Warn($"FOLDER 发送失败：{ex.Message}");
        }
    }

    public void Dispose()
    {
        if (!_running) return;
        _running = false;
        try { _thumbQueue.CompleteAdding(); } catch { /* 已关闭 */ }
        try { _previewQueue.CompleteAdding(); } catch { /* 已关闭 */ }
        try { _thumbThread?.Join(1000); } catch { /* 线程退出 */ }
        try { _previewThread?.Join(1000); } catch { /* 线程退出 */ }
        _thumbQueue.Dispose();
        _previewQueue.Dispose();
        _thumbIdentity.Clear();
        _thumbCache.Clear();
        _thumbThread = null;
        _previewThread = null;
    }
}