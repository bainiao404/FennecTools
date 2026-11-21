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
}
