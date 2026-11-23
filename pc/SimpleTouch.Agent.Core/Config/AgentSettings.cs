using System.Text.Json;

namespace SimpleTouch.Core.Config;

/// <summary>
/// PC 端自身设置（settings.json，与手机端设置各自独立持有）。
/// MoveScale：MOVE 增量在注入前再乘的系数——用于补偿 Windows 指针加速造成的综合放大（M1 实测 ≈2.2×）。
/// DeviceName：上次成功使用的目标设备名（UI/CLI 启动时的默认值）。
/// FileSaveDir：文件互传接收目录（留空 = 下载\SimpleTouch，由 AgentHost.ResolveFileSaveDir 解析）。
/// AudioBitrateKbps：音频镜像编码码率（0.26.0，96/128/192/256，默认 128）。
/// AudioOutputMode：音频输出路由模式（0.28.0，mirror=镜像（默认）/ driver=驱动）。
/// AudioDriverDeviceId：驱动模式虚拟声卡 id（留空 = 关键词自动识别 VB-CABLE/VAC/VoiceMeeter）。
/// AudioDriverConfirmed：用户已确认过「扬声器将被静音」的风险提示（首次切驱动模式弹窗用，只弹一次）。
/// NavCollapsed：0.29.0 PC UI 页面栏折叠状态（64dp 纯图标态）。
/// </summary>
public sealed class AgentSettings
{
    public float MoveScale { get; set; } = 1.0f;

    public string DeviceName { get; set; } = "";

    public string FileSaveDir { get; set; } = "";

    public int AudioBitrateKbps { get; set; } = 128;

    /// <summary>音频输出模式："mirror"（默认）/ "driver"（0.28.0）。未知值按 mirror 处理。</summary>
    public string AudioOutputMode { get; set; } = "mirror";

    /// <summary>驱动模式虚拟声卡端点 id（留空=自动识别）。</summary>
    public string AudioDriverDeviceId { get; set; } = "";

    /// <summary>驱动模式风险提示是否已确认（首次切换弹窗只弹一次）。</summary>
    public bool AudioDriverConfirmed { get; set; }

    /// <summary>0.29.0：页面栏折叠状态（true=64dp 纯图标形态）。</summary>
    public bool NavCollapsed { get; set; }

    /// <summary>0.30.0：剪贴板文本同步开关（默认开）。</summary>
    public bool ClipboardTextEnabled { get; set; } = true;

    /// <summary>0.30.0：剪贴板图片同步开关（默认开；对端无 caps.CLIPBOARD_IMAGE 时仍不推）。</summary>
    public bool ClipboardImageEnabled { get; set; } = true;

    /// <summary>0.30.0：连接建立后补推当前 PC 剪贴板（默认开）。</summary>
    public bool ClipboardPushOnConnect { get; set; } = true;

    /// <summary>0.30.0：图片推送字节上限（KB，512/1024/2048/4096，默认 2048）。</summary>
    public int ClipboardImageMaxKb { get; set; } = 2048;

    public static AgentSettings LoadOrCreate(string path)
    {
        if (!File.Exists(path))
        {
            Directory.CreateDirectory(Path.GetDirectoryName(path)!);
            File.WriteAllText(path, "{\n  \"moveScale\": 1.0,\n  \"deviceName\": \"\",\n  \"fileSaveDir\": \"\",\n  \"audioBitrateKbps\": 128,\n  \"audioOutputMode\": \"mirror\",\n  \"audioDriverDeviceId\": \"\",\n  \"audioDriverConfirmed\": false,\n  \"navCollapsed\": false,\n  \"clipboardTextEnabled\": true,\n  \"clipboardImageEnabled\": true,\n  \"clipboardPushOnConnect\": true,\n  \"clipboardImageMaxKb\": 2048\n}");
        }
        using var doc = JsonDocument.Parse(File.ReadAllText(path));
        var settings = new AgentSettings
        {
            MoveScale = doc.RootElement.TryGetProperty("moveScale", out var scale)
                ? scale.GetSingle()
                : 1.0f,
            DeviceName = doc.RootElement.TryGetProperty("deviceName", out var device)
                ? device.GetString() ?? ""
                : "",
            FileSaveDir = doc.RootElement.TryGetProperty("fileSaveDir", out var saveDir)
                ? saveDir.GetString() ?? ""
                : "",
            AudioBitrateKbps = doc.RootElement.TryGetProperty("audioBitrateKbps", out var bitrate)
                ? bitrate.GetInt32()
                : 128,
            AudioOutputMode = doc.RootElement.TryGetProperty("audioOutputMode", out var mode)
                ? mode.GetString() ?? "mirror"
                : "mirror",
            AudioDriverDeviceId = doc.RootElement.TryGetProperty("audioDriverDeviceId", out var driverDev)
                ? driverDev.GetString() ?? ""
                : "",
            AudioDriverConfirmed = doc.RootElement.TryGetProperty("audioDriverConfirmed", out var confirmed)
                && confirmed.ValueKind == JsonValueKind.True,
            NavCollapsed = doc.RootElement.TryGetProperty("navCollapsed", out var navCollapsed)
                && navCollapsed.ValueKind == JsonValueKind.True,
            // 0.30.0：默认 true 的开关——缺失键必须回退 true（不能套用上面 navCollapsed 的 && True 惯用法）
            ClipboardTextEnabled = BoolDefaultTrue(doc.RootElement, "clipboardTextEnabled"),
            ClipboardImageEnabled = BoolDefaultTrue(doc.RootElement, "clipboardImageEnabled"),
            ClipboardPushOnConnect = BoolDefaultTrue(doc.RootElement, "clipboardPushOnConnect"),
            ClipboardImageMaxKb = doc.RootElement.TryGetProperty("clipboardImageMaxKb", out var clipMaxKb)
                ? Math.Clamp(clipMaxKb.GetInt32(), 512, 4096)
                : 2048,
        };
        return settings;
    }

    /// <summary>缺失键或非 false 一律视为 true（0.30.0 默认开的开关用；旧 settings.json 升级后仍保持开启）。</summary>
    private static bool BoolDefaultTrue(JsonElement root, string name) =>
        !root.TryGetProperty(name, out var value) || value.ValueKind != JsonValueKind.False;

    /// <summary>落盘（M4.5：UI 改设置后调用；JSON 结构与 LoadOrCreate 对应）。</summary>
    public void Save(string path)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        File.WriteAllText(path, string.Join("\n",
            "{",
            $"  \"moveScale\": {MoveScale.ToString("0.0##", System.Globalization.CultureInfo.InvariantCulture)},",
            $"  \"deviceName\": \"{Escape(DeviceName)}\",",
            $"  \"fileSaveDir\": \"{Escape(FileSaveDir)}\",",
            $"  \"audioBitrateKbps\": {AudioBitrateKbps},",
            $"  \"audioOutputMode\": \"{Escape(AudioOutputMode)}\",",
            $"  \"audioDriverDeviceId\": \"{Escape(AudioDriverDeviceId)}\",",
            $"  \"audioDriverConfirmed\": {(AudioDriverConfirmed ? "true" : "false")},",
            $"  \"navCollapsed\": {(NavCollapsed ? "true" : "false")},",
            $"  \"clipboardTextEnabled\": {(ClipboardTextEnabled ? "true" : "false")},",
            $"  \"clipboardImageEnabled\": {(ClipboardImageEnabled ? "true" : "false")},",
            $"  \"clipboardPushOnConnect\": {(ClipboardPushOnConnect ? "true" : "false")},",
            $"  \"clipboardImageMaxKb\": {ClipboardImageMaxKb}",
            "}"));
    }

    private static string Escape(string value) =>
        value.Replace("\\", "\\\\").Replace("\"", "\\\"");
}
