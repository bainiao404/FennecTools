using SimpleTouch.Core.Config;

namespace SimpleTouch.Core.Folders;

/// <summary>
/// 共享文件夹配置清洗（0.36.0）：加载/UI 保存共用——去空、路径规范化、去重（忽略大小写）、
/// 生成/校正 rootId、名称回落目录名并按 UTF-8 64B 截断、最多 8 个、保留用户顺序。
/// 路径不存在仍保留（可用性由 FOLDER_SYNC 的 available 标志表达，用户可稍后插回磁盘）。
/// </summary>
public static class FolderConfigSanitizer
{
    public static List<SharedFolderSetting> Sanitize(IEnumerable<SharedFolderSetting>? source)
    {
        var result = new List<SharedFolderSetting>();
        if (source is null) return result;
        var seenPaths = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        var seenIds = new HashSet<string>(StringComparer.Ordinal);
        foreach (var raw in source)
        {
            if (raw is null || string.IsNullOrWhiteSpace(raw.Path)) continue;
            string path;
            try
            {
                path = FolderIdentity.NormalizeRootPath(raw.Path);
            }
            catch
            {
                continue;
            }
            if (!seenPaths.Add(path)) continue;
            var id = FolderIdentity.IsValidIdHex(raw.Id)
                ? raw.Id.ToLowerInvariant()
                : FolderIdentity.ComputeRootId(path);
            if (!seenIds.Add(id))
                id = FolderIdentity.ComputeRootId(path + "|" + result.Count);
            var name = (raw.Name ?? "").Trim();
            if (name.Length == 0)
            {
                try
                {
                    name = new DirectoryInfo(path).Name;
                }
                catch
                {
                    name = "";
                }
            }
            if (name.Length == 0) name = path;
            name = FolderText.TruncateUtf8(name, 64);
            result.Add(new SharedFolderSetting { Id = id, Name = name, Path = path });
            if (result.Count >= 8) break;
        }
        return result;
    }
}