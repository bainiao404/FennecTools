using SimpleTouch.Core.Config;
using Xunit;

namespace SimpleTouch.Agent.Tests;

public class AgentSettingsTests
{
    private static string TempPath() =>
        Path.Combine(Path.GetTempPath(), $"st-settings-{Guid.NewGuid():N}", "settings.json");

    /// <summary>旧版 settings.json（无 deviceName 字段）：加载容忍未知缺失，deviceName 为空串。</summary>
    [Fact]
    public void 旧版配置_缺失deviceName_容忍并返回空()
    {
        var path = TempPath();
        try
        {
            Directory.CreateDirectory(Path.GetDirectoryName(path)!);
            File.WriteAllText(path, "{\n  \"moveScale\": 1.7\n}");

            var settings = AgentSettings.LoadOrCreate(path);
            Assert.Equal(1.7f, settings.MoveScale);
            Assert.Equal("", settings.DeviceName);
        }
        finally { Directory.Delete(Path.GetDirectoryName(path)!, true); }
    }

    /// <summary>Save→Load 往返：moveScale 与 deviceName 均保留（M4.5 UI 落盘路径）。</summary>
    [Fact]
    public void 保存后加载_字段往返一致()
    {
        var path = TempPath();
        try
        {
            var settings = new AgentSettings { MoveScale = 1.35f, DeviceName = "Xiaomi Pad 5 Pro" };
            settings.Save(path);
            Assert.True(File.Exists(path));

            var loaded = AgentSettings.LoadOrCreate(path);
            Assert.Equal(1.35f, loaded.MoveScale);
            Assert.Equal("Xiaomi Pad 5 Pro", loaded.DeviceName);
        }
        finally { Directory.Delete(Path.GetDirectoryName(path)!, true); }
    }

    /// <summary>deviceName 含引号/反斜杠时的转义安全。</summary>
    [Fact]
    public void 保存后加载_特殊字符设备名_往返一致()
    {
        var path = TempPath();
        try
        {
            var settings = new AgentSettings { MoveScale = 1f, DeviceName = "DESKTOP-\\\"X\"BT" };
            settings.Save(path);
            var loaded = AgentSettings.LoadOrCreate(path);
            Assert.Equal("DESKTOP-\\\"X\"BT", loaded.DeviceName);
        }
        finally { Directory.Delete(Path.GetDirectoryName(path)!, true); }
    }

    /// <summary>旧版 settings.json（无 fileSaveDir 字段）：容忍缺失，回退空串（运行时解析默认下载目录）。</summary>
    [Fact]
    public void 旧版配置_缺失fileSaveDir_容忍并返回空()
    {
        var path = TempPath();
        try
        {
            Directory.CreateDirectory(Path.GetDirectoryName(path)!);
            File.WriteAllText(path, "{\n  \"moveScale\": 1.0\n}");

            var settings = AgentSettings.LoadOrCreate(path);
            Assert.Equal("", settings.FileSaveDir);
        }
        finally { Directory.Delete(Path.GetDirectoryName(path)!, true); }
    }

    /// <summary>fileSaveDir 含反斜杠（Windows 路径）的转义安全（0.8.0 文件互传）。</summary>
    [Fact]
    public void 保存后加载_特殊字符保存目录_往返一致()
    {
        var path = TempPath();
        try
        {
            var settings = new AgentSettings { MoveScale = 1f, FileSaveDir = "C:\\Users\\下载\\新建文件夹\\" };
            settings.Save(path);
            var loaded = AgentSettings.LoadOrCreate(path);
            Assert.Equal("C:\\Users\\下载\\新建文件夹\\", loaded.FileSaveDir);
        }
        finally { Directory.Delete(Path.GetDirectoryName(path)!, true); }
    }

    /// <summary>旧版 settings.json（无 audioBitrateKbps 字段，0.26.0 前）：容忍缺失，回退默认 128。</summary>
    [Fact]
    public void 旧版配置_缺失audioBitrateKbps_回退默认128()
    {
        var path = TempPath();
        try
        {
            Directory.CreateDirectory(Path.GetDirectoryName(path)!);
            File.WriteAllText(path, "{\n  \"moveScale\": 1.0\n}");

            var settings = AgentSettings.LoadOrCreate(path);
            Assert.Equal(128, settings.AudioBitrateKbps);
        }
        finally { Directory.Delete(Path.GetDirectoryName(path)!, true); }
    }

    /// <summary>audioBitrateKbps Save→Load 往返（0.26.0 音频镜像）。</summary>
    [Fact]
    public void 保存后加载_audioBitrateKbps_往返一致()
    {
        var path = TempPath();
        try
        {
            var settings = new AgentSettings { MoveScale = 1f, AudioBitrateKbps = 192 };
            settings.Save(path);
            var loaded = AgentSettings.LoadOrCreate(path);
            Assert.Equal(192, loaded.AudioBitrateKbps);
        }
        finally { Directory.Delete(Path.GetDirectoryName(path)!, true); }
    }

    /// <summary>旧版 settings.json（无 navCollapsed 字段，0.29.0 前）：容忍缺失，回退 false（展开态）。</summary>
    [Fact]
    public void 旧版配置_缺失navCollapsed_回退展开态()
    {
        var path = TempPath();
        try
        {
            Directory.CreateDirectory(Path.GetDirectoryName(path)!);
            File.WriteAllText(path, "{\n  \"moveScale\": 1.0,\n  \"audioBitrateKbps\": 128\n}");

            var settings = AgentSettings.LoadOrCreate(path);
            Assert.False(settings.NavCollapsed);
        }
        finally { Directory.Delete(Path.GetDirectoryName(path)!, true); }
    }

    /// <summary>
    /// navCollapsed Save→Load 往返（0.29.0 页面栏折叠态）。
    /// 同时守住手写 Save 的固定键集：新增字段漏写会让下次保存静默丢值。
    /// </summary>
    [Fact]
    public void 保存后加载_navCollapsed_往返一致且不丢既有字段()
    {
        var path = TempPath();
        try
        {
            var settings = new AgentSettings
            {
                MoveScale = 1.4f,
                DeviceName = "Xiaomi Pad 5 Pro",
                AudioBitrateKbps = 192,
                AudioDriverConfirmed = true,
                NavCollapsed = true,
            };
            settings.Save(path);
            Assert.Contains("\"navCollapsed\": true", File.ReadAllText(path));

            var loaded = AgentSettings.LoadOrCreate(path);
            Assert.True(loaded.NavCollapsed);
            Assert.Equal(1.4f, loaded.MoveScale);
            Assert.Equal("Xiaomi Pad 5 Pro", loaded.DeviceName);
            Assert.Equal(192, loaded.AudioBitrateKbps);
            Assert.True(loaded.AudioDriverConfirmed);
        }
        finally { Directory.Delete(Path.GetDirectoryName(path)!, true); }
    }

    // ---------- 0.30.0 剪贴板四字段 ----------

    /// <summary>旧版 settings.json（无剪贴板字段）：三项默认开的开关必须回退 true，上限回退 2048。</summary>
    [Fact]
    public void 旧版配置_缺失剪贴板字段_默认全开()
    {
        var path = TempPath();
        try
        {
            Directory.CreateDirectory(Path.GetDirectoryName(path)!);
            File.WriteAllText(path, "{\n  \"moveScale\": 1.0,\n  \"navCollapsed\": false\n}");

            var settings = AgentSettings.LoadOrCreate(path);
            Assert.True(settings.ClipboardTextEnabled);
            Assert.True(settings.ClipboardImageEnabled);
            Assert.True(settings.ClipboardPushOnConnect);
            Assert.Equal(2048, settings.ClipboardImageMaxKb);
        }
        finally { Directory.Delete(Path.GetDirectoryName(path)!, true); }
    }

    /// <summary>显式 false 必须被读到（不能沿用「缺失=默认」掩盖关闭意图）。</summary>
    [Fact]
    public void 显式关闭_剪贴板开关读到false()
    {
        var path = TempPath();
        try
        {
            Directory.CreateDirectory(Path.GetDirectoryName(path)!);
            File.WriteAllText(path,
                "{\n  \"clipboardTextEnabled\": false,\n  \"clipboardImageEnabled\": false,\n  \"clipboardPushOnConnect\": false,\n  \"clipboardImageMaxKb\": 4096\n}");
            var settings = AgentSettings.LoadOrCreate(path);
            Assert.False(settings.ClipboardTextEnabled);
            Assert.False(settings.ClipboardImageEnabled);
            Assert.False(settings.ClipboardPushOnConnect);
            Assert.Equal(4096, settings.ClipboardImageMaxKb);
        }
        finally { Directory.Delete(Path.GetDirectoryName(path)!, true); }
    }

    /// <summary>Save→Load 往返 + 落盘键集完整（手写 Save 漏键会让下次保存静默丢值）。</summary>
    [Fact]
    public void 保存后加载_剪贴板四字段_往返一致且落盘键齐全()
    {
        var path = TempPath();
        try
        {
            var settings = new AgentSettings
            {
                ClipboardTextEnabled = false,
                ClipboardImageEnabled = true,
                ClipboardPushOnConnect = false,
                ClipboardImageMaxKb = 1024,
            };
            settings.Save(path);
            var json = File.ReadAllText(path);
            Assert.Contains("\"clipboardTextEnabled\": false", json);
            Assert.Contains("\"clipboardImageEnabled\": true", json);
            Assert.Contains("\"clipboardPushOnConnect\": false", json);
            Assert.Contains("\"clipboardImageMaxKb\": 1024", json);

            var loaded = AgentSettings.LoadOrCreate(path);
            Assert.False(loaded.ClipboardTextEnabled);
            Assert.True(loaded.ClipboardImageEnabled);
            Assert.False(loaded.ClipboardPushOnConnect);
            Assert.Equal(1024, loaded.ClipboardImageMaxKb);
        }
        finally { Directory.Delete(Path.GetDirectoryName(path)!, true); }
    }

    /// <summary>上限越界（超出 512..4096）读取时钳制。</summary>
    [Theory]
    [InlineData(1, 512)]
    [InlineData(99999, 4096)]
    public void 图片上限越界_读取时钳制(int raw, int expected)
    {
        var path = TempPath();
        try
        {
            Directory.CreateDirectory(Path.GetDirectoryName(path)!);
            File.WriteAllText(path, $"{{\n  \"clipboardImageMaxKb\": {raw}\n}}");
            Assert.Equal(expected, AgentSettings.LoadOrCreate(path).ClipboardImageMaxKb);
        }
        finally { Directory.Delete(Path.GetDirectoryName(path)!, true); }
    }
}
