using System.Text;

namespace SimpleTouch.Core.Folders;

/// <summary>
/// 文件类型/文本预览判定（0.36.0，协议 v1.11 FOLDER_*）。
/// 手机端不解析扩展名做能力判断：PC 在列表 entry flags 中直接给出「可缩略图/可图片预览/可文本预览」。
/// 文本预览只做严格 UTF-8 读取（二进制/NUL/非法序列拒绝），图片/视频缩略图由 Shell 提取。
/// </summary>
public static class FolderText
{
    private static readonly HashSet<string> ImageExtensions = new(StringComparer.OrdinalIgnoreCase)
    {
        ".jpg", ".jpeg", ".png", ".gif", ".bmp", ".webp", ".heic", ".heif", ".tif", ".tiff", ".ico",
    };

    private static readonly HashSet<string> VideoExtensions = new(StringComparer.OrdinalIgnoreCase)
    {
        ".mp4", ".mkv", ".avi", ".mov", ".wmv", ".flv", ".webm", ".m4v", ".mpg", ".mpeg", ".ts",
    };

    private static readonly HashSet<string> TextExtensions = new(StringComparer.OrdinalIgnoreCase)
    {
        ".txt", ".md", ".markdown", ".log", ".json", ".xml", ".yaml", ".yml", ".ini", ".cfg", ".conf",
        ".properties", ".csv", ".tsv", ".kt", ".kts", ".java", ".py", ".js", ".ts", ".jsx", ".tsx",
        ".cs", ".c", ".h", ".cpp", ".hpp", ".go", ".rs", ".rb", ".php", ".html", ".htm", ".css",
        ".scss", ".sh", ".ps1", ".bat", ".gradle", ".sql", ".toml", ".gitignore",
    };

    private static readonly HashSet<string> TextFileNames = new(StringComparer.OrdinalIgnoreCase)
    {
        "Makefile", "Dockerfile", "LICENSE", "README", "CHANGELOG",
    };

    /// <summary>OPEN 默认禁止的可执行/脚本扩展名（PC Files 页可显式放开，默认关）。</summary>
    private static readonly HashSet<string> ExecutableExtensions = new(StringComparer.OrdinalIgnoreCase)
    {
        ".exe", ".msi", ".bat", ".cmd", ".com", ".scr", ".ps1", ".vbs", ".vbe", ".js", ".jse",
        ".wsf", ".wsh", ".hta", ".lnk", ".reg", ".cpl", ".jar",
    };

    public static bool IsImage(string name) => ImageExtensions.Contains(Path.GetExtension(name));

    public static bool IsVideo(string name) => VideoExtensions.Contains(Path.GetExtension(name));

    /// <summary>图片/视频可拉取 Shell 缩略图。</summary>
    public static bool CanThumbnail(string name) => IsImage(name) || IsVideo(name);

    /// <summary>仅图片支持手机端大图预览（视频只出缩略图）。</summary>
    public static bool CanPreviewImage(string name) => IsImage(name);

    public static bool CanPreviewText(string name)
    {
        if (TextFileNames.Contains(name)) return true;
        return TextExtensions.Contains(Path.GetExtension(name));
    }

    public static bool IsBlockedExecutable(string name) =>
        ExecutableExtensions.Contains(Path.GetExtension(name));

    /// <summary>
    /// 读取文本预览：最多 [maxBytes] UTF-8 字节（严格解码），可选截断（不切断码点）。
    /// 二进制/NUL/非法 UTF-8 返回 false。BOM 会被剥离。
    /// </summary>
    public static bool TryReadTextPreview(string fullPath, int maxBytes, out byte[] utf8, out bool truncated)
    {
        utf8 = [];
        truncated = false;
        try
        {
            using var stream = new FileStream(fullPath, FileMode.Open, FileAccess.Read, FileShare.ReadWrite);
            long length = stream.Length;
            int readLimit = (int)Math.Min(length, (long)maxBytes + 4);
            var buffer = new byte[readLimit];
            int read = 0;
            while (read < readLimit)
            {
                int n = stream.Read(buffer, read, readLimit - read);
                if (n <= 0) break;
                read += n;
            }
            if (read == 0) return false;
            int end = read;
            truncated = length > maxBytes;
            if (end > maxBytes)
            {
                end = maxBytes;
                // 回退到完整 UTF-8 码点边界（最多 3 个续字节）
                int guard = 0;
                while (end > 0 && (buffer[end] & 0xC0) == 0x80 && guard < 4)
                {
                    end--;
                    guard++;
                }
            }
            if (end == 0) return false;
            // 严格解码校验（截断后仍必须是完整合法 UTF-8）
            var strict = new UTF8Encoding(encoderShouldEmitUTF8Identifier: false, throwOnInvalidBytes: true);
            string text;
            try
            {
                text = strict.GetString(buffer, 0, end);
            }
            catch (DecoderFallbackException)
            {
                return false;
            }
            if (text.Contains('\0')) return false;
            if (text.Length > 0 && text[0] == '\uFEFF') text = text[1..];
            utf8 = Encoding.UTF8.GetBytes(text);
            if (utf8.Length > maxBytes)
            {
                // BOM/解码重整的极端边界兜底
                truncated = true;
                utf8 = Encoding.UTF8.GetBytes(TruncateUtf8(text, maxBytes));
            }
            return utf8.Length > 0;
        }
        catch (Exception)
        {
            return false;
        }
    }

    /// <summary>按 UTF-8 字节上限截断字符串（码点边界），用于 root 名称/路径展示。</summary>
    public static string TruncateUtf8(string text, int maxBytes)
    {
        var bytes = Encoding.UTF8.GetBytes(text);
        if (bytes.Length <= maxBytes) return text;
        int cut = maxBytes;
        while (cut > 0 && (bytes[cut] & 0xC0) == 0x80) cut--;
        return Encoding.UTF8.GetString(bytes, 0, cut);
    }
}