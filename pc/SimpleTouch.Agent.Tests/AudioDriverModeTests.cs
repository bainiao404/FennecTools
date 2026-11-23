using SimpleTouch.Core.Config;
using SimpleTouch.Platform.Windows.Audio;
using Xunit;

namespace SimpleTouch.Agent.Tests;

/// <summary>
/// 0.28.0 驱动模式（纯逻辑层）：虚拟声卡识别关键词、目标端点选择、路由还原/自恢复决策、
/// 路由状态文件往返与损坏容忍、settings 新模式字段兼容。
/// 真机端点切换（IPolicyConfig）另由 policy_probe 探针 + E2E 覆盖，此处不触碰系统状态。
/// </summary>
public class AudioDriverModeTests
{
    // ---------- 虚拟声卡识别 ----------

    [Theory]
    [InlineData("CABLE Input (VB-Audio Virtual Cable)", "VB-Audio Virtual Cable")]
    [InlineData("CABLE In 16ch (VB-Audio Virtual Cable)", "VB-Audio Virtual Cable")]
    [InlineData("VoiceMeeter Input (VB-Audio VoiceMeeter VAIO)", "VB-Audio VoiceMeeter VAIO")]
    [InlineData("Line 1 (Virtual Audio Cable)", "Virtual Audio Cable")]
    [InlineData("cable input", "")]
    public void 虚拟声卡识别_命中VB系列与VAC(string friendly, string iface)
    {
        Assert.True(AudioEndpointManager.IsVirtualDeviceName(friendly, iface));
    }

    [Theory]
    [InlineData("扬声器 (Realtek High Definition Audio)", "Realtek High Definition Audio")]
    [InlineData("DigitalOutput (NVIDIA High Definition Audio)", "NVIDIA High Definition Audio")]
    [InlineData("扬声器 (UGREEN USB MIC-CM379)", "UGREEN USB MIC-CM379")]
    [InlineData("Speakers (High Definition Audio Device)", "High Definition Audio Device")]
    [InlineData("", "")]
    public void 虚拟声卡识别_普通设备不误判(string friendly, string iface)
    {
        Assert.False(AudioEndpointManager.IsVirtualDeviceName(friendly, iface));
    }

    // ---------- 目标端点选择 ----------

    private static AudioEndpointInfo Ep(string id, string name, bool isVirtual, bool isDefault = false) =>
        new(id, name, name, isDefault, isVirtual);

    [Fact]
    public void 选择目标_优先用户指定的id()
    {
        var list = new[]
        {
            Ep("d1", "扬声器 A", false),
            Ep("d2", "CABLE Input (VB-Audio)", true),
            Ep("d3", "我的自定义电缆", false),
        };
        // 用户指定了非关键词命中的端点 → 尊重用户选择
        var picked = AudioEndpointManager.SelectVirtualEndpoint(list, "d3");
        Assert.Equal("d3", picked?.Id);
    }

    [Fact]
    public void 选择目标_指定id失效_回退关键词识别()
    {
        var list = new[]
        {
            Ep("d1", "扬声器 A", false),
            Ep("d2", "CABLE Input (VB-Audio)", true),
        };
        var picked = AudioEndpointManager.SelectVirtualEndpoint(list, "gone");
        Assert.Equal("d2", picked?.Id);
    }

    [Fact]
    public void 选择目标_无虚拟端点_返回null()
    {
        var list = new[] { Ep("d1", "扬声器 A", false), Ep("d2", "扬声器 B", false) };
        Assert.Null(AudioEndpointManager.SelectVirtualEndpoint(list, null));
        Assert.Null(AudioEndpointManager.SelectVirtualEndpoint(list, "不存在的id"));
    }

    // ---------- 路由还原 / 崩溃自恢复决策 ----------

    private static AudioRouteState AppliedState(bool applied = true) => new()
    {
        Applied = applied,
        PreviousDeviceId = "prev-speaker",
        PreviousDeviceName = "扬声器 (Realtek)",
        VirtualDeviceId = "cable-input",
        VirtualDeviceName = "CABLE Input (VB-Audio Virtual Cable)",
        AppliedAt = DateTime.Now,
    };

    [Fact]
    public void 还原决策_当前默认仍是虚拟端点_应还原()
    {
        Assert.True(AudioOutputRouter.ShouldRestore("cable-input", AppliedState()));
    }

    [Fact]
    public void 还原决策_用户已手动改默认_不抢回()
    {
        Assert.False(AudioOutputRouter.ShouldRestore("someone-else", AppliedState()));
        Assert.False(AudioOutputRouter.ShouldRestore(null, AppliedState()));
    }

    [Fact]
    public void 还原决策_未接管或无可还原前值_不动作()
    {
        Assert.False(AudioOutputRouter.ShouldRestore("cable-input", AppliedState(applied: false)));
        var noPrev = AppliedState();
        noPrev.PreviousDeviceId = "";
        Assert.False(AudioOutputRouter.ShouldRestore("cable-input", noPrev));
    }

    [Fact]
    public void 自恢复判据_与还原一致()
    {
        Assert.True(AudioOutputRouter.ShouldRecover("cable-input", AppliedState()));
        Assert.False(AudioOutputRouter.ShouldRecover("someone-else", AppliedState()));
    }

    [Fact]
    public void 已是虚拟端点_无需切换默认设备()
    {
        Assert.False(AudioOutputRouter.NeedsDefaultSwitch("cable-input", "cable-input"));
        Assert.True(AudioOutputRouter.NeedsDefaultSwitch("realtek", "cable-input"));
        Assert.True(AudioOutputRouter.NeedsDefaultSwitch(null, "cable-input"));
    }

    // ---------- 路由状态文件 ----------

    [Fact]
    public void 路由状态_保存加载往返一致()
    {
        var path = Path.Combine(Path.GetTempPath(), $"st-route-{Guid.NewGuid():N}.json");
        try
        {
            var state = AppliedState();
            state.Save(path);
            var loaded = AudioRouteState.LoadOrNull(path);
            Assert.NotNull(loaded);
            Assert.True(loaded!.Applied);
            Assert.Equal(state.PreviousDeviceId, loaded.PreviousDeviceId);
            Assert.Equal(state.VirtualDeviceId, loaded.VirtualDeviceId);
            Assert.Equal(state.VirtualDeviceName, loaded.VirtualDeviceName);
        }
        finally
        {
            AudioRouteState.Delete(path);
        }
    }

    [Fact]
    public void 路由状态_文件不存在或损坏_不抛异常()
    {
        var missing = Path.Combine(Path.GetTempPath(), $"st-route-missing-{Guid.NewGuid():N}.json");
        Assert.Null(AudioRouteState.LoadOrNull(missing));

        var broken = Path.Combine(Path.GetTempPath(), $"st-route-broken-{Guid.NewGuid():N}.json");
        try
        {
            File.WriteAllText(broken, "{ 这不是 JSON");
            Assert.Null(AudioRouteState.LoadOrNull(broken));

            // applied=false / 缺 virtualDeviceId 的文件按「无待恢复状态」处理
            File.WriteAllText(broken, "{\"applied\":true,\"previousDeviceId\":\"prev\"}");
            Assert.Null(AudioRouteState.LoadOrNull(broken));
        }
        finally
        {
            AudioRouteState.Delete(broken);
        }
    }

    // ---------- settings 新模式字段 ----------

    [Fact]
    public void 旧版配置_缺失驱动模式字段_回退默认镜像()
    {
        var path = Path.Combine(Path.GetTempPath(), $"st-settings-{Guid.NewGuid():N}.json");
        try
        {
            File.WriteAllText(path,
                "{\n  \"moveScale\": 1.0,\n  \"deviceName\": \"Xiaomi Pad 5 Pro\",\n  \"fileSaveDir\": \"\",\n  \"audioBitrateKbps\": 192\n}");
            var s = AgentSettings.LoadOrCreate(path);
            Assert.Equal("mirror", s.AudioOutputMode);
            Assert.Equal("", s.AudioDriverDeviceId);
            Assert.False(s.AudioDriverConfirmed);
            Assert.Equal(192, s.AudioBitrateKbps); // 既有字段不受影响
        }
        finally
        {
            if (File.Exists(path)) File.Delete(path);
        }
    }

    [Fact]
    public void 驱动模式设置_保存加载往返一致()
    {
        var path = Path.Combine(Path.GetTempPath(), $"st-settings-{Guid.NewGuid():N}.json");
        try
        {
            var s = new AgentSettings
            {
                AudioOutputMode = "driver",
                AudioDriverDeviceId = "{0.0.0.00000000}.{abc}",
                AudioDriverConfirmed = true,
                AudioBitrateKbps = 96,
            };
            s.Save(path);
            var loaded = AgentSettings.LoadOrCreate(path);
            Assert.Equal("driver", loaded.AudioOutputMode);
            Assert.Equal("{0.0.0.00000000}.{abc}", loaded.AudioDriverDeviceId);
            Assert.True(loaded.AudioDriverConfirmed);
            Assert.Equal(96, loaded.AudioBitrateKbps);
        }
        finally
        {
            if (File.Exists(path)) File.Delete(path);
        }
    }

    [Fact]
    public void 模式字符串解析_未知值按镜像处理()
    {
        Assert.Equal(AudioOutputMode.Driver, AudioOutputModes.Parse("driver"));
        Assert.Equal(AudioOutputMode.Driver, AudioOutputModes.Parse("DRIVER"));
        Assert.Equal(AudioOutputMode.Mirror, AudioOutputModes.Parse("mirror"));
        Assert.Equal(AudioOutputMode.Mirror, AudioOutputModes.Parse(""));
        Assert.Equal(AudioOutputMode.Mirror, AudioOutputModes.Parse(null));
        Assert.Equal(AudioOutputMode.Mirror, AudioOutputModes.Parse("什么鬼"));
        Assert.Equal("driver", AudioOutputModes.ToSettingsValue(AudioOutputMode.Driver));
        Assert.Equal("mirror", AudioOutputModes.ToSettingsValue(AudioOutputMode.Mirror));
    }

    // ---------- 本机端点枚举（真机环境断言：至少一个端点，且默认端点可读） ----------

    [Fact]
    public void 本机端点枚举_非空且默认端点可读()
    {
        var endpoints = AudioEndpointManager.ListRenderEndpoints();
        Assert.NotEmpty(endpoints);
        Assert.Single(endpoints, e => e.IsDefault);
        Assert.False(string.IsNullOrWhiteSpace(AudioEndpointManager.GetDefaultRenderId()));
        Assert.All(endpoints, e => Assert.False(string.IsNullOrWhiteSpace(e.Id)));
    }
}