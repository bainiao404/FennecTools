using System.Security.Cryptography;
using System.Text;

namespace SimpleTouch.Core.Folders;

/// <summary>
/// 文件夹映射稳定标识（0.36.0，协议 v1.11 FOLDER_*）：
/// - rootId = MD5(规范化小写完整路径) 前 16B；路径不变则跨会话稳定，路径变更=新 id。
/// - thumbId = MD5(完整路径小写|size|mtime秒) 前 16B；文件内容/元数据变化自动换成新缓存键。
/// 与 TASKBAR_ICON 的 iconId 同套路（32 位小写 hex 作双端缓存键）。
/// </summary>
public static class FolderIdentity
{
    /// <summary>规范化 root 路径：GetFullPath + 去尾部多余分隔符（盘根保留），不做大小写改写。</summary>
    public static string NormalizeRootPath(string path)
    {
        var full = System.IO.Path.GetFullPath(path.Trim());
        var root = System.IO.Path.GetPathRoot(full) ?? "";
        while (full.Length > root.Length && (full.EndsWith('\\') || full.EndsWith('/')))
            full = full[..^1];
        return full;
    }

    public static string ComputeRootId(string path) =>
        ToHex(MD5.HashData(Encoding.UTF8.GetBytes(NormalizeRootPath(path).ToLowerInvariant())), 16);

    public static string ComputeThumbId(string fullPath, long size, long mtimeSec)
    {
        var normalized = NormalizeRootPath(fullPath).ToLowerInvariant();
        var identity = normalized + "|" + size.ToString() + "|" + mtimeSec.ToString();
        return ToHex(MD5.HashData(Encoding.UTF8.GetBytes(identity)), 16);
    }

    /// <summary>16 字节 → 32 位小写 hex（双端字符串键统一小写）。</summary>
    public static string ToHex(ReadOnlySpan<byte> bytes, int count)
    {
        var sb = new StringBuilder(count * 2);
        for (int i = 0; i < count; i++)
            sb.Append(bytes[i].ToString("x2"));
        return sb.ToString();
    }

    public static bool IsValidIdHex(string? id) =>
        id is { Length: 32 } && id.All(c => c is >= '0' and <= '9' or >= 'a' and <= 'f');
}