using System.Text;
using SimpleTouch.Core.Config;
using SimpleTouch.Core.Protocol;

namespace SimpleTouch.Core.Folders;

public enum FolderPathError
{
    None,
    NotFound,
    Denied,
    TooDeep,
    Failed,
}

/// <summary>已解析的 root 内路径（FullPath 已经过沙箱校验）。</summary>
public sealed record ResolvedFolderPath(string RootPath, string FullPath, string RelativePath, bool IsDirectory);

/// <summary>一页目录列表（Entries 已按分页切片；Total 为可显示总数，Truncated 表示 &gt;5000 截断）。</summary>
public sealed record FolderPage(IReadOnlyList<FolderEntryInfo> Entries, int Total, bool Truncated);

/// <summary>
/// 共享文件夹只读沙箱（0.36.0，协议 v1.11 FOLDER_*）：
/// - 相对路径规范化：`/` 分隔、拒绝绝对路径/盘符/ADS/`..`/空段/超长；
/// - root 前缀校验（含分隔符边界）+ 逐段拒绝 reparse point（junction/symlink 防逃逸）；
/// - 枚举跳过 hidden/system/reparse，目录优先按名称排序，最多 5000 项；
/// - 无写入能力（只读）。
/// </summary>
public static class FolderPathPolicy
{
    /// <summary>规范化 root 内相对路径；空串表示 root 本身。</summary>
    public static bool TryNormalizeRelative(
        string? relativePath, out string normalized, out int depth, out FolderPathError error)
    {
        normalized = "";
        depth = 0;
        error = FolderPathError.None;
        var raw = (relativePath ?? "").Trim();
        if (raw.Length == 0) return true;
        if (raw.StartsWith('/') || raw.StartsWith('\\'))
        {
            error = FolderPathError.Denied;
            return false;
        }
        if (raw.Contains('\0') || raw.Contains(':'))
        {
            error = FolderPathError.Denied;
            return false;
        }
        if (Encoding.UTF8.GetByteCount(raw) > ProtocolConsts.Folder.MaxRelPathBytes)
        {
            error = FolderPathError.Denied;
            return false;
        }
        var segments = raw.Replace('\\', '/').Split('/');
        var kept = new List<string>(segments.Length);
        foreach (var segment in segments)
        {
            if (segment.Length == 0 || segment == "." || segment == "..")
            {
                error = FolderPathError.Denied;
                return false;
            }
            if (segment.EndsWith(' ') || segment.EndsWith('.'))
            {
                // Windows 会静默去掉尾部空格/点，拒绝以消除「请求路径 ≠ 实际路径」歧义
                error = FolderPathError.Denied;
                return false;
            }
            if (segment.Length > 255)
            {
                error = FolderPathError.Denied;
                return false;
            }
            kept.Add(segment);
        }
        if (kept.Count > ProtocolConsts.Folder.MaxPathDepth)
        {
            error = FolderPathError.TooDeep;
            return false;
        }
        normalized = string.Join('/', kept);
        depth = kept.Count;
        return true;
    }

    /// <summary>
    /// 解析 root 内路径并做沙箱校验。root 自身允许是 junction（用户显式配置），
    /// root 之内任何一段是 reparse point 即拒绝（防止指向 root 外）。
    /// </summary>
    public static bool TryResolve(
        SharedFolderSetting root, string? relativePath, bool requireExists,
        out ResolvedFolderPath resolved, out FolderPathError error)
    {
        resolved = new ResolvedFolderPath("", "", "", false);
        error = FolderPathError.None;
        try
        {
            var rootPath = FolderIdentity.NormalizeRootPath(root.Path);
            if (!Directory.Exists(rootPath))
            {
                error = FolderPathError.NotFound;
                return false;
            }
            if (!TryNormalizeRelative(relativePath, out var normalized, out _, out error)) return false;
            var full = normalized.Length == 0
                ? rootPath
                : Path.GetFullPath(Path.Combine(rootPath, normalized.Replace('/', '\\')));
            var rootPrefix = rootPath.EndsWith('\\') || rootPath.EndsWith('/')
                ? rootPath
                : rootPath + Path.DirectorySeparatorChar;
            if (!full.Equals(rootPath, StringComparison.OrdinalIgnoreCase) &&
                !full.StartsWith(rootPrefix, StringComparison.OrdinalIgnoreCase))
            {
                error = FolderPathError.Denied;
                return false;
            }
            if (normalized.Length > 0)
            {
                var cursor = rootPath;
                foreach (var segment in normalized.Split('/'))
                {
                    cursor = Path.Combine(cursor, segment);
                    if ((File.GetAttributes(cursor) & FileAttributes.ReparsePoint) != 0)
                    {
                        error = FolderPathError.Denied;
                        return false;
                    }
                }
            }
            var isDirectory = Directory.Exists(full);
            if (requireExists && !isDirectory && !File.Exists(full))
            {
                error = FolderPathError.NotFound;
                return false;
            }
            resolved = new ResolvedFolderPath(rootPath, full, normalized, isDirectory);
            return true;
        }
        catch (UnauthorizedAccessException)
        {
            error = FolderPathError.Denied;
            return false;
        }
        catch (FileNotFoundException)
        {
            error = FolderPathError.NotFound;
            return false;
        }
        catch (DirectoryNotFoundException)
        {
            error = FolderPathError.NotFound;
            return false;
        }
        catch (Exception)
        {
            error = FolderPathError.Failed;
            return false;
        }
    }

    /// <summary>
    /// 枚举目录并分页。排序=目录优先→名称 OrdinalIgnoreCase→Ordinal 兜底；隐藏/系统/reparse 跳过；
    /// 超过 [ProtocolConsts.Folder.MaxEntries] 截断；单条目名称 &gt;255B 跳过（协议 entry nameLen:u8）。
    /// </summary>
    public static bool TryBuildListing(
        SharedFolderSetting root, string? relativePath, int startIndex, int maxEntries,
        out FolderPage page, out FolderPathError error)
    {
        page = new FolderPage([], 0, false);
        if (!TryResolve(root, relativePath, requireExists: true, out var resolved, out error)) return false;
        if (!resolved.IsDirectory)
        {
            error = FolderPathError.NotFound;
            return false;
        }
        var items = new List<Entry>();
        bool truncated = false;
        try
        {
            var dir = new DirectoryInfo(resolved.FullPath);
            foreach (var info in dir.EnumerateFileSystemInfos())
            {
                if (items.Count >= ProtocolConsts.Folder.MaxEntries)
                {
                    truncated = true;
                    break;
                }
                FileAttributes attrs;
                try
                {
                    attrs = info.Attributes;
                }
                catch
                {
                    continue;
                }
                if ((attrs & (FileAttributes.Hidden | FileAttributes.System | FileAttributes.ReparsePoint)) != 0)
                    continue;
                bool isDir = info is DirectoryInfo;
                if (!isDir && info is not FileInfo) continue;
                var name = info.Name;
                if (Encoding.UTF8.GetByteCount(name) is < 1 or > ProtocolConsts.Folder.EntryNameMaxBytes) continue;
                ulong size = 0;
                long mtimeSec = 0;
                try
                {
                    mtimeSec = new DateTimeOffset(info.LastWriteTimeUtc).ToUnixTimeSeconds();
                    if (isDir)
                    {
                        size = 0;
                    }
                    else if (info is FileInfo file)
                    {
                        size = file.Length < 0 ? 0 : (ulong)file.Length;
                    }
                }
                catch
                {
                    // 单条目元数据失败按 0 处理，不影响整个目录
                }
                var flags = (byte)(isDir ? ProtocolConsts.Folder.EntryFlagDir : 0);
                var thumbId = Zeros;
                if (!isDir && FolderText.CanThumbnail(name))
                {
                    flags |= ProtocolConsts.Folder.EntryFlagThumb;
                    thumbId = FolderIdentity.ComputeThumbId(resolved.FullPath + Path.DirectorySeparatorChar + name,
                        (long)size, mtimeSec);
                }
                if (!isDir && FolderText.CanPreviewImage(name)) flags |= ProtocolConsts.Folder.EntryFlagPreviewImage;
                if (!isDir && FolderText.CanPreviewText(name)) flags |= ProtocolConsts.Folder.EntryFlagPreviewText;
                items.Add(new Entry(name, isDir, flags, size, (uint)Math.Clamp(mtimeSec, 0, uint.MaxValue), thumbId));
            }
        }
        catch (UnauthorizedAccessException)
        {
            error = FolderPathError.Denied;
            return false;
        }
        catch (Exception)
        {
            error = FolderPathError.Failed;
            return false;
        }
        items.Sort(static (a, b) =>
        {
            int cmp = (a.IsDir ? 0 : 1).CompareTo(b.IsDir ? 0 : 1);
            if (cmp != 0) return cmp;
            cmp = StringComparer.OrdinalIgnoreCase.Compare(a.Name, b.Name);
            return cmp != 0 ? cmp : StringComparer.Ordinal.Compare(a.Name, b.Name);
        });
        var pageSize = Math.Clamp(maxEntries, 1, ProtocolConsts.Folder.MaxEntriesPerFrame);
        var entries = items
            .Skip(Math.Max(0, startIndex))
            .Take(pageSize)
            .Select(e => new FolderEntryInfo(e.Name, e.Flags, e.Size, e.Mtime, e.ThumbId))
            .ToList();
        page = new FolderPage(entries, items.Count, truncated);
        return true;
    }

    private const string Zeros = "00000000000000000000000000000000";

    private sealed record Entry(string Name, bool IsDir, byte Flags, ulong Size, uint Mtime, string ThumbId);
}