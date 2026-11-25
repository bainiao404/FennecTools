namespace SimpleTouch.Core.Config;

/// <summary>
/// PC「共享文件夹」配置条目（0.36.0）：Id=32 位小写 hex（MD5(规范化小写完整路径) 前 16B），
/// Name=手机端展示名（默认取目录名），Path=PC 本地绝对路径。目录只由 PC 配置并保存，
/// 手机端只读访问（协议 v1.11 FOLDER_*）。
/// </summary>
public sealed class SharedFolderSetting
{
    public string Id { get; set; } = "";

    public string Name { get; set; } = "";

    public string Path { get; set; } = "";
}