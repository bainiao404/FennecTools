using SimpleTouch.Core.Config;
using SimpleTouch.Core.Net;
using Xunit;

namespace SimpleTouch.Agent.Tests;

public class LanSettingsTests
{
    private static string TempPath() =>
        Path.Combine(Path.GetTempPath(), $"st-lan-settings-{Guid.NewGuid():N}", "settings.json");

    [Fact]
    public void 旧配置_首次加载生成配对码与pcId并落盘()
    {
        var path = TempPath();
        try
        {
            Directory.CreateDirectory(Path.GetDirectoryName(path)!);
            File.WriteAllText(path, "{\n  \"moveScale\": 1.0\n}");

            var settings = AgentSettings.LoadOrCreate(path);
            Assert.True(LanPairingCode.IsValid(settings.LanPairCode));
            Assert.Equal(LanPairingCode.DefaultLength, settings.LanPairCode.Length);
            Assert.Equal(32, settings.LanPcId.Length);
            Assert.True(settings.LanServerEnabled);
            Assert.Equal(47821, settings.LanPort);
            Assert.True(settings.LanDiscoveryEnabled);
            Assert.Empty(settings.LanPairedDevices);

            var reloaded = AgentSettings.LoadOrCreate(path);
            Assert.Equal(settings.LanPairCode, reloaded.LanPairCode);
            Assert.Equal(settings.LanPcId, reloaded.LanPcId);
        }
        finally { Directory.Delete(Path.GetDirectoryName(path)!, true); }
    }

    [Fact]
    public void 局域网设置与设备簿_保存后加载往返一致()
    {
        var path = TempPath();
        try
        {
            var token = Enumerable.Range(0, 32).Select(i => (byte)i).ToArray();
            var settings = new AgentSettings
            {
                ConnectionMode = "lan",
                LanServerEnabled = false,
                LanPort = 48999,
                LanPairCode = "Ab12Cd34",
                LanPcId = "00112233445566778899aabbccddeeff",
                LanDiscoveryEnabled = false,
                LanPairedDevices =
                [
                    new LanPairedDevice(
                        "ffeeddccbbaa99887766554433221100", "Xiaomi Pad 5 Pro", token, 100, 200),
                ],
            };
            settings.Save(path);

            var loaded = AgentSettings.LoadOrCreate(path);
            Assert.Equal("lan", loaded.ConnectionMode);
            Assert.False(loaded.LanServerEnabled);
            Assert.Equal(48999, loaded.LanPort);
            Assert.Equal("Ab12Cd34", loaded.LanPairCode);
            Assert.Equal("00112233445566778899aabbccddeeff", loaded.LanPcId);
            Assert.False(loaded.LanDiscoveryEnabled);
            var device = Assert.Single(loaded.LanPairedDevices);
            Assert.Equal("ffeeddccbbaa99887766554433221100", device.DeviceId);
            Assert.Equal("Xiaomi Pad 5 Pro", device.Name);
            Assert.Equal(token, device.Token);
            Assert.Equal(100, device.PairedAt);
            Assert.Equal(200, device.LastSeenAt);
        }
        finally { Directory.Delete(Path.GetDirectoryName(path)!, true); }
    }

    [Fact]
    public void 非法配对码与pcId_加载时自动修复()
    {
        var path = TempPath();
        try
        {
            Directory.CreateDirectory(Path.GetDirectoryName(path)!);
            File.WriteAllText(path,
                "{\n  \"lanPairCode\": \"abc\",\n  \"lanPcId\": \"xyz\"\n}");

            var settings = AgentSettings.LoadOrCreate(path);
            Assert.True(LanPairingCode.IsValid(settings.LanPairCode));
            Assert.NotEqual("abc", settings.LanPairCode);
            Assert.Equal(32, settings.LanPcId.Length);
            Assert.All(settings.LanPcId, c => Assert.True(char.IsAsciiHexDigit(c)));
        }
        finally { Directory.Delete(Path.GetDirectoryName(path)!, true); }
    }

    [Fact]
    public void 配对码_规则与生成()
    {
        Assert.True(LanPairingCode.IsValid("AB12CD34"));
        Assert.True(LanPairingCode.IsValid("abc123"));
        Assert.False(LanPairingCode.IsValid(null));
        Assert.False(LanPairingCode.IsValid("abc12"));
        Assert.False(LanPairingCode.IsValid(new string('A', 33)));
        Assert.False(LanPairingCode.IsValid("ABC 123"));
        Assert.False(LanPairingCode.IsValid("中文123456"));

        for (var i = 0; i < 20; i++)
        {
            var code = LanPairingCode.Generate();
            Assert.Equal(LanPairingCode.DefaultLength, code.Length);
            Assert.True(LanPairingCode.IsValid(code));
        }
    }
}