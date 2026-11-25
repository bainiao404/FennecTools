using System.Security.Cryptography;
using System.Text.Json;
using SimpleTouch.Core.Folders;
using SimpleTouch.Core.Net;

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

    /// <summary>0.33.0：麦克风交付虚拟声卡渲染端点 id（留空=关键词自动识别）。</summary>
    public string MicRenderDeviceId { get; set; } = "";

    /// <summary>0.33.0：麦克风交付录音端点 id（留空=按渲染端点名称自动配对）。</summary>
    public string MicCaptureDeviceId { get; set; } = "";

    /// <summary>0.33.0：开麦时自动切换系统默认录音设备（默认关，首次开启需风险确认）。</summary>
    public bool MicAutoTakeover { get; set; }

    /// <summary>0.33.0：默认录音接管风险提示是否已确认（首次勾选弹窗只弹一次）。</summary>
    public bool MicTakeoverConfirmed { get; set; }

    /// <summary>
    /// 0.36.0：手机画布可浏览的共享文件夹（最多 8 个；仅 PC 端可配置/保存，手机只读）。
    /// 缺失键 = 空列表（旧 settings.json 零扰动）。
    /// </summary>
    public List<SharedFolderSetting> SharedFolders { get; set; } = [];

    /// <summary>0.36.0：允许手机端 OPEN 可执行/脚本文件（默认关，降低误触/恶意文件执行风险）。</summary>
    public bool FolderAllowOpenExecutable { get; set; }

    // ---------- 0.37.0 局域网 TCP 通道（PC = Server，docs/protocol.md v1.12） ----------

    /// <summary>连接方式："auto"（默认，优先局域网）/ "bt"（仅蓝牙）/ "lan"（仅局域网）。</summary>
    public string ConnectionMode { get; set; } = "auto";

    /// <summary>局域网服务开关（默认开；关=不监听 47821）。</summary>
    public bool LanServerEnabled { get; set; } = true;

    /// <summary>局域网 TCP 监听端口（默认 47821）。</summary>
    public int LanPort { get; set; } = 47821;

    /// <summary>PC 自定义配对码（6–32 位 ASCII；为空时 LoadOrCreate 自动生成 8 位并落盘）。</summary>
    public string LanPairCode { get; set; } = "";

    /// <summary>PC 稳定随机身份 16B（32 位小写 hex；首启生成）。</summary>
    public string LanPcId { get; set; } = "";

    /// <summary>UDP 主动发现应答开关（默认开；P4 使用）。</summary>
    public bool LanDiscoveryEnabled { get; set; } = true;

    /// <summary>已配对的局域网设备令牌（最多 8；P3 起由 AgentHost 的 LanDeviceBook 同步落盘）。</summary>
    public List<LanPairedDevice> LanPairedDevices { get; set; } = [];

    public static AgentSettings LoadOrCreate(string path)
    {
        if (!File.Exists(path))
        {
            Directory.CreateDirectory(Path.GetDirectoryName(path)!);
            File.WriteAllText(path, "{\n  \"moveScale\": 1.0,\n  \"deviceName\": \"\",\n  \"fileSaveDir\": \"\",\n  \"audioBitrateKbps\": 128,\n  \"audioOutputMode\": \"mirror\",\n  \"audioDriverDeviceId\": \"\",\n  \"audioDriverConfirmed\": false,\n  \"navCollapsed\": false,\n  \"clipboardTextEnabled\": true,\n  \"clipboardImageEnabled\": true,\n  \"clipboardPushOnConnect\": true,\n  \"clipboardImageMaxKb\": 2048,\n  \"micRenderDeviceId\": \"\",\n  \"micCaptureDeviceId\": \"\",\n  \"micAutoTakeover\": false,\n  \"micTakeoverConfirmed\": false,\n  \"sharedFolders\": [],\n  \"folderAllowOpenExecutable\": false,\n  \"connectionMode\": \"auto\",\n  \"lanServerEnabled\": true,\n  \"lanPort\": 47821,\n  \"lanPairCode\": \"\",\n  \"lanPcId\": \"\",\n  \"lanDiscoveryEnabled\": true,\n  \"lanPairedDevices\": []\n}");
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
            MicRenderDeviceId = doc.RootElement.TryGetProperty("micRenderDeviceId", out var micRender)
                ? micRender.GetString() ?? ""
                : "",
            MicCaptureDeviceId = doc.RootElement.TryGetProperty("micCaptureDeviceId", out var micCapture)
                ? micCapture.GetString() ?? ""
                : "",
            MicAutoTakeover = doc.RootElement.TryGetProperty("micAutoTakeover", out var micTakeover)
                && micTakeover.ValueKind == JsonValueKind.True,
            MicTakeoverConfirmed = doc.RootElement.TryGetProperty("micTakeoverConfirmed", out var micConfirmed)
                && micConfirmed.ValueKind == JsonValueKind.True,
            SharedFolders = ReadSharedFolders(doc.RootElement),
            FolderAllowOpenExecutable = doc.RootElement.TryGetProperty("folderAllowOpenExecutable", out var folderExec)
                && folderExec.ValueKind == JsonValueKind.True,
            ConnectionMode = ReadConnectionMode(doc.RootElement),
            LanServerEnabled = BoolDefaultTrue(doc.RootElement, "lanServerEnabled"),
            LanPort = doc.RootElement.TryGetProperty("lanPort", out var lanPort)
                ? Math.Clamp(lanPort.GetInt32(), 1, 65535)
                : 47821,
            LanPairCode = GetString(doc.RootElement, "lanPairCode"),
            LanPcId = GetString(doc.RootElement, "lanPcId"),
            LanDiscoveryEnabled = BoolDefaultTrue(doc.RootElement, "lanDiscoveryEnabled"),
            LanPairedDevices = ReadLanPairedDevices(doc.RootElement),
        };
        var generated = false;
        if (!LanPairingCode.IsValid(settings.LanPairCode))
        {
            settings.LanPairCode = LanPairingCode.Generate();
            generated = true;
        }
        if (!IsHex32(settings.LanPcId))
        {
            settings.LanPcId = Convert.ToHexString(RandomNumberGenerator.GetBytes(16)).ToLowerInvariant();
            generated = true;
        }
        if (generated) settings.Save(path);
        return settings;
    }

    private static string ReadConnectionMode(JsonElement root)
    {
        var value = GetString(root, "connectionMode");
        return value is "bt" or "lan" or "auto" ? value : "auto";
    }

    private static string GetString(JsonElement element, string name) =>
        element.TryGetProperty(name, out var value) && value.ValueKind == JsonValueKind.String
            ? value.GetString() ?? ""
            : "";

    private static bool IsHex32(string value) =>
        value.Length == 32 && value.All(c => c is >= '0' and <= '9' or >= 'a' and <= 'f' or >= 'A' and <= 'F');

    /// <summary>0.37.0：解析 lanPairedDevices（畸形项跳过；token 必须 base64 32B；上限 8）。</summary>
    private static List<LanPairedDevice> ReadLanPairedDevices(JsonElement root)
    {
        if (!root.TryGetProperty("lanPairedDevices", out var array) || array.ValueKind != JsonValueKind.Array)
            return [];
        var devices = new List<LanPairedDevice>();
        foreach (var item in array.EnumerateArray())
        {
            if (item.ValueKind != JsonValueKind.Object) continue;
            var deviceId = GetString(item, "deviceId").ToLowerInvariant();
            if (!IsHex32(deviceId)) continue;
            var tokenText = GetString(item, "token");
            byte[] token;
            try { token = Convert.FromBase64String(tokenText); }
            catch (FormatException) { continue; }
            if (token.Length != 32) continue;
            var pairedAt = item.TryGetProperty("pairedAt", out var p) && p.ValueKind == JsonValueKind.Number
                ? p.GetInt64() : 0;
            var lastSeenAt = item.TryGetProperty("lastSeenAt", out var l) && l.ValueKind == JsonValueKind.Number
                ? l.GetInt64() : pairedAt;
            devices.Add(new LanPairedDevice(deviceId, GetString(item, "name"), token, pairedAt, lastSeenAt));
            if (devices.Count >= LanDeviceBook.MaxDevices) break;
        }
        return devices;
    }

    /// <summary>0.36.0：解析 sharedFolders 数组（缺失/畸形→空；统一清洗/去重/上限）。</summary>
    private static List<SharedFolderSetting> ReadSharedFolders(JsonElement root)
    {
        if (!root.TryGetProperty("sharedFolders", out var array) || array.ValueKind != JsonValueKind.Array)
            return [];
        var raw = new List<SharedFolderSetting>();
        foreach (var item in array.EnumerateArray())
        {
            if (item.ValueKind != JsonValueKind.Object) continue;
            raw.Add(new SharedFolderSetting
            {
                Id = item.TryGetProperty("id", out var id) ? id.GetString() ?? "" : "",
                Name = item.TryGetProperty("name", out var name) ? name.GetString() ?? "" : "",
                Path = item.TryGetProperty("path", out var path) ? path.GetString() ?? "" : "",
            });
        }
        return FolderConfigSanitizer.Sanitize(raw);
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
            $"  \"clipboardImageMaxKb\": {ClipboardImageMaxKb},",
            $"  \"micRenderDeviceId\": \"{Escape(MicRenderDeviceId)}\",",
            $"  \"micCaptureDeviceId\": \"{Escape(MicCaptureDeviceId)}\",",
            $"  \"micAutoTakeover\": {(MicAutoTakeover ? "true" : "false")},",
            $"  \"micTakeoverConfirmed\": {(MicTakeoverConfirmed ? "true" : "false")},",
            $"  \"sharedFolders\": {SerializeSharedFolders()},",
            $"  \"folderAllowOpenExecutable\": {(FolderAllowOpenExecutable ? "true" : "false")},",
            $"  \"connectionMode\": \"{Escape(ConnectionMode)}\",",
            $"  \"lanServerEnabled\": {(LanServerEnabled ? "true" : "false")},",
            $"  \"lanPort\": {LanPort},",
            $"  \"lanPairCode\": \"{Escape(LanPairCode)}\",",
            $"  \"lanPcId\": \"{Escape(LanPcId)}\",",
            $"  \"lanDiscoveryEnabled\": {(LanDiscoveryEnabled ? "true" : "false")},",
            $"  \"lanPairedDevices\": {SerializeLanPairedDevices()}",
            "}"));
    }

    /// <summary>0.37.0：lanPairedDevices 序列化（token base64；最多 8）。</summary>
    private string SerializeLanPairedDevices()
    {
        var devices = LanPairedDevices ?? [];
        return "[" + string.Join(",", devices.Take(LanDeviceBook.MaxDevices).Select(d =>
            $"{{\"deviceId\":\"{Escape(d.DeviceId.ToLowerInvariant())}\",\"name\":\"{Escape(d.Name)}\"," +
            $"\"token\":\"{Convert.ToBase64String(d.Token)}\",\"pairedAt\":{d.PairedAt},\"lastSeenAt\":{d.LastSeenAt}}}")) + "]";
    }

    /// <summary>0.36.0：sharedFolders 数组序列化（先清洗；按配置顺序）。</summary>
    private string SerializeSharedFolders()
    {
        var folders = FolderConfigSanitizer.Sanitize(SharedFolders);
        return "[" + string.Join(",", folders.Select(f =>
            $"{{\"id\":\"{Escape(f.Id)}\",\"name\":\"{Escape(f.Name)}\",\"path\":\"{Escape(f.Path)}\"}}")) + "]";
    }

    private static string Escape(string value) =>
        value.Replace("\\", "\\\\").Replace("\"", "\\\"");
}
