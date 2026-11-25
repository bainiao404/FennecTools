using System.Diagnostics;
using SimpleTouch.Core.Config;
using SimpleTouch.Platform.Windows.Audio;
using Xunit;

namespace SimpleTouch.Agent.Tests;

/// <summary>0.33.0 麦克风端点配对（纯函数；VB-CABLE/16ch/VoiceMeeter/VAC/覆盖选择）。</summary>
public class MicEndpointTests
{
    private static AudioEndpointInfo Ep(string id, string friendly, string iface = "")
        => new(id, friendly, iface, false, AudioEndpointManager.IsVirtualDeviceName(friendly, iface));

    [Fact]
    public void 配对_CABLE_Input到Output()
    {
        var render = Ep("r1", "CABLE Input (VB-Audio Virtual Cable)");
        var captures = new[]
        {
            Ep("c1", "麦克风 (Realtek High Definition Audio)"),
            Ep("c2", "CABLE Output (VB-Audio Virtual Cable)"),
        };
        var paired = AudioEndpointManager.SelectCaptureEndpoint(render, captures, null);
        Assert.Equal("c2", paired?.Id);
    }

    [Fact]
    public void 配对_16ch_In到Out()
    {
        var render = Ep("r1", "CABLE In 16ch (VB-Audio Virtual Cable)");
        var captures = new[] { Ep("c1", "CABLE Out 16ch (VB-Audio Virtual Cable)") };
        Assert.Equal("c1", AudioEndpointManager.SelectCaptureEndpoint(render, captures, null)?.Id);
    }

    [Fact]
    public void 配对_VoiceMeeter_Input到Output()
    {
        var render = Ep("r1", "VoiceMeeter Input (VB-Audio VoiceMeeter VAIO)");
        var captures = new[] { Ep("c1", "VoiceMeeter Output (VB-Audio VoiceMeeter VAIO)") };
        Assert.Equal("c1", AudioEndpointManager.SelectCaptureEndpoint(render, captures, null)?.Id);
    }

    [Fact]
    public void 配对_VAC_同名端点()
    {
        var render = Ep("r1", "Line 1 (Virtual Audio Cable)");
        var captures = new[] { Ep("c1", "Line 1 (Virtual Audio Cable)") };
        Assert.Equal("c1", AudioEndpointManager.SelectCaptureEndpoint(render, captures, null)?.Id);
    }

    [Fact]
    public void 配对_无对应录音端点返回null()
    {
        var render = Ep("r1", "CABLE Input (VB-Audio Virtual Cable)");
        var captures = new[] { Ep("c1", "麦克风 (Realtek High Definition Audio)") };
        Assert.Null(AudioEndpointManager.SelectCaptureEndpoint(render, captures, null));
    }

    [Fact]
    public void 配对_用户指定录音端点优先()
    {
        var render = Ep("r1", "CABLE Input (VB-Audio Virtual Cable)");
        var captures = new[]
        {
            Ep("c1", "CABLE Output (VB-Audio Virtual Cable)"),
            Ep("c2", "自定义录音设备"),
        };
        Assert.Equal("c2", AudioEndpointManager.SelectCaptureEndpoint(render, captures, "c2")?.Id);
    }

    [Theory]
    [InlineData("CABLE Input (VB-Audio Virtual Cable)", "CABLE Output (VB-Audio Virtual Cable)")]
    [InlineData("CABLE In 16ch (VB-Audio Virtual Cable)", "CABLE Out 16ch (VB-Audio Virtual Cable)")]
    [InlineData("VoiceMeeter Input (VB-Audio VoiceMeeter VAIO)", "VoiceMeeter Output (VB-Audio VoiceMeeter VAIO)")]
    public void 名称互换_Input与Output(string input, string expected)
        => Assert.Equal(expected, AudioEndpointManager.SwapInputOutput(input), ignoreCase: true);
}

/// <summary>0.33.0 麦克风默认录音路由状态（文件往返 + 还原决策纯函数）。</summary>
public class MicRouteStateTests
{
    [Fact]
    public void 状态文件往返()
    {
        var path = Path.Combine(Path.GetTempPath(), $"st-mic-{Guid.NewGuid():N}.json");
        try
        {
            var state = new MicRouteState
            {
                Applied = true,
                PreviousCaptureId = "prev",
                PreviousCaptureName = "原麦克风",
                VirtualCaptureId = "virt",
                VirtualCaptureName = "CABLE Output",
                AppliedAt = new DateTime(2026, 11, 25, 10, 0, 0),
            };
            state.Save(path);
            var loaded = MicRouteState.LoadOrNull(path);
            Assert.NotNull(loaded);
            Assert.Equal("prev", loaded!.PreviousCaptureId);
            Assert.Equal("virt", loaded.VirtualCaptureId);
            Assert.True(loaded.Applied);
        }
        finally
        {
            MicRouteState.Delete(path);
        }
    }

    [Fact]
    public void 损坏或未应用状态按null处理()
    {
        var path = Path.Combine(Path.GetTempPath(), $"st-mic-{Guid.NewGuid():N}.json");
        try
        {
            File.WriteAllText(path, "{\"applied\":false}");
            Assert.Null(MicRouteState.LoadOrNull(path));
            File.WriteAllText(path, "{not json");
            Assert.Null(MicRouteState.LoadOrNull(path));
        }
        finally
        {
            MicRouteState.Delete(path);
        }
    }

    [Fact]
    public void 当前默认仍是虚拟端点才还原()
    {
        var state = new MicRouteState
        {
            Applied = true,
            PreviousCaptureId = "prev",
            VirtualCaptureId = "virt",
        };
        Assert.True(MicInputRouter.ShouldRestore("virt", state));
        Assert.False(MicInputRouter.ShouldRestore("user-changed", state));
        Assert.False(MicInputRouter.ShouldRestore(null, state));
        state.PreviousCaptureId = "";
        Assert.False(MicInputRouter.ShouldRestore("virt", state));
        Assert.False(MicInputRouter.ShouldRestore("virt", new MicRouteState { Applied = false }));
    }
}

/// <summary>0.33.0 MF AAC 解码器（真编码→解码回环；ASC 经 MF_MT_USER_DATA）。</summary>
public class AacDecoderTests
{
    [Fact]
    public void 解码器接受mono_48k配置()
    {
        using var decoder = new AacDecoder(AacEncoder.BuildAsc(48000, 1), 48000, 1);
        Assert.Equal(48000, decoder.SampleRate);
        Assert.Equal(1, decoder.Channels);
    }

    [Fact]
    public void AAC编码解码回环_立体声正弦()
    {
        AudioInterop.CoInitializeExQuiet();
        AudioInterop.CheckHr(AudioInterop.MFStartup(AudioInterop.MfVersion, AudioInterop.MfStartupFull));
        try
        {
            const int rate = 48000;
            const int channels = 2;
            var decoded = new List<short>();
            var frames = 0;
            using (var encoder = new AacEncoder(rate, channels, 128))
            using (var decoder = new AacDecoder(AacEncoder.BuildAsc(rate, channels), rate, channels))
            {
                encoder.NotifyBeginStreaming();
                decoder.NotifyBeginStreaming();
                for (var f = 0; f < 48; f++)
                {
                    var pcm = new short[AudioInterop.AacFrameSamples * channels];
                    for (var i = 0; i < AudioInterop.AacFrameSamples; i++)
                    {
                        var t = (f * (long)AudioInterop.AacFrameSamples + i) / (double)rate;
                        var v = (short)(Math.Sin(2 * Math.PI * 440 * t) * 0.5 * short.MaxValue);
                        for (var c = 0; c < channels; c++) pcm[i * channels + c] = v;
                    }
                    foreach (var frame in encoder.Encode(pcm, pcm.Length))
                    {
                        frames++;
                        foreach (var chunk in decoder.Decode(frame))
                        {
                            for (var i = 0; i < chunk.Length / 2; i++)
                                decoded.Add(BitConverter.ToInt16(chunk, i * 2));
                        }
                    }
                }
            }

            Assert.True(frames > 40, $"AAC 帧数 {frames}");
            var perChannel = decoded.Count / channels;
            Assert.InRange(perChannel, 44000, 51000);
            double sum = 0;
            for (var i = 0; i < decoded.Count; i += channels) sum += (double)decoded[i] * decoded[i];
            var rms = Math.Sqrt(sum / (decoded.Count / channels));
            Assert.InRange(rms, 8000, 16000);

            // 正斜率过零率 ≈ 440Hz（左声道）
            var left = new List<short>(perChannel);
            for (var i = 0; i + channels - 1 < decoded.Count; i += channels) left.Add(decoded[i]);
            var crossings = 0;
            var prev = left.Count > 0 ? left[0] : (short)0;
            for (var i = 1; i < left.Count; i++)
            {
                if (prev < 0 && left[i] >= 0) crossings++;
                prev = left[i];
            }
            var freq = crossings / (left.Count / (double)rate);
            Assert.InRange(freq, 415, 465);
        }
        finally
        {
            AudioInterop.MFShutdown();
        }
    }
}

/// <summary>0.33.0 麦克风 PC 设置字段（往返 + 旧文件缺失键默认关）。</summary>
public class MicAgentSettingsTests
{
    [Fact]
    public void 麦克风字段往返()
    {
        var path = Path.Combine(Path.GetTempPath(), $"st-mic-settings-{Guid.NewGuid():N}.json");
        try
        {
            new AgentSettings
            {
                MicRenderDeviceId = "render-1",
                MicCaptureDeviceId = "capture-1",
                MicAutoTakeover = true,
                MicTakeoverConfirmed = true,
            }.Save(path);
            var loaded = AgentSettings.LoadOrCreate(path);
            Assert.Equal("render-1", loaded.MicRenderDeviceId);
            Assert.Equal("capture-1", loaded.MicCaptureDeviceId);
            Assert.True(loaded.MicAutoTakeover);
            Assert.True(loaded.MicTakeoverConfirmed);
        }
        finally
        {
            try { File.Delete(path); } catch { }
        }
    }

    [Fact]
    public void 旧文件无麦克风键时默认关闭()
    {
        var path = Path.Combine(Path.GetTempPath(), $"st-mic-settings-{Guid.NewGuid():N}.json");
        try
        {
            File.WriteAllText(path, "{\n \"moveScale\": 1.0,\n \"deviceName\": \"x\"\n}");
            var loaded = AgentSettings.LoadOrCreate(path);
            Assert.Equal("", loaded.MicRenderDeviceId);
            Assert.Equal("", loaded.MicCaptureDeviceId);
            Assert.False(loaded.MicAutoTakeover);
            Assert.False(loaded.MicTakeoverConfirmed);
        }
        finally
        {
            try { File.Delete(path); } catch { }
        }
    }
}
