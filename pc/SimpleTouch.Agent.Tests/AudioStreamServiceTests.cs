using SimpleTouch.Core.Protocol;
using SimpleTouch.Platform.Windows.Audio;
using Xunit;

namespace SimpleTouch.Agent.Tests;

/// <summary>
/// 0.26.0 音频镜像 PC 端集成测试（本机真跑 Media Foundation 栈）：
/// ASC 推导（确定性公式）+ AacEncoder 真编码（1s 正弦→~47 帧、帧长受控、非空）+ 协议消息往返。
/// WASAPI 采集侧依赖音频设备状态，不在此断言（E2E 真机覆盖）。
/// </summary>
public partial class AudioStreamServiceTests
{
    // ---------- ASC 推导（纯函数）----------

    [Theory]
    [InlineData(44100, 2, new byte[] { 0x12, 0x10 })] // AOT=2, freqIdx=4, ch=2
    [InlineData(48000, 2, new byte[] { 0x11, 0x90 })] // AOT=2, freqIdx=3, ch=2
    [InlineData(44100, 1, new byte[] { 0x12, 0x08 })] // AOT=2, freqIdx=4, ch=1
    public void BuildAsc_标准参数_推导正确(int sampleRate, int channels, byte[] expected)
    {
        Assert.Equal(expected, AacEncoder.BuildAsc(sampleRate, channels));
    }

    [Fact]
    public void BuildAsc_非法采样率_抛异常()
    {
        Assert.Throws<InvalidOperationException>(() => AacEncoder.BuildAsc(44000, 2));
        Assert.Throws<InvalidOperationException>(() => AacEncoder.BuildAsc(44100, 5));
    }

    // ---------- MF AAC 编码器真编码（本机可用性探测 + 1s 正弦）----------

    /// <summary>vtable 探针：对 MFCreateMediaType 产物（IMFMediaType : IMFAttributes）调 SetGUID/GetGUID/GetCount。</summary>
    [Fact]
    public void MfAttributes_vtable探针_SetGet往返()
    {
        AudioInterop.CoInitializeExQuiet();
        AudioInterop.CheckHr(AudioInterop.MFStartup(AudioInterop.MfVersion, AudioInterop.MfStartupFull));
        try
        {
            AudioInterop.MFCreateMediaType(out var mt);
            var key = AudioInterop.MfMtMajorType;
            var value = AudioInterop.MfMediaTypeAudio;
            mt.SetGUID(ref key, ref value);
            mt.GetGUID(ref key, out var got);
            Assert.Equal(value, got);
            mt.GetCount(out var count);
            Assert.True(count >= 1);
        }
        finally
        {
            AudioInterop.MFShutdown();
        }
    }

    [Fact]
    public void 可用性探测_本机应可用()
    {
        // 本测试机（Win10 21H2 完整版）恒有 MF AAC 编码器；N 版机器此测试失败即为降级路径证据
        Assert.True(AudioStreamService.IsAvailable);
    }

    [Fact]
    public void 编码1s正弦_产出约47帧且非空()
    {
        const int sampleRate = 48000;
        const int channels = 2;
        var totalSamples = sampleRate; // 1s（每声道）

        // MF 平台初始化（生产路径在 StreamLoopAsync 里做；测试需自备——前序测试的 MFShutdown 会关掉平台）
        AudioInterop.CoInitializeExQuiet();
        AudioInterop.CheckHr(AudioInterop.MFStartup(AudioInterop.MfVersion, AudioInterop.MfStartupFull));
        try
        {
            var outputs = new List<byte[]>();
            using (var encoder = new AacEncoder(sampleRate, channels, bitrateKbps: 128))
            {
                encoder.NotifyBeginStreaming();
                var frame = new short[AudioInterop.AacFrameSamples * channels];
                long sampleValue = 0;
                var sent = 0;
                while (sent < totalSamples)
                {
                    // 440Hz 正弦（幅度 0.5），帧粒度喂入
                    for (var i = 0; i < AudioInterop.AacFrameSamples; i++)
                    {
                        var v = (short)(0.5 * short.MaxValue * Math.Sin(2 * Math.PI * 440.0 * (sampleValue + i) / sampleRate));
                        frame[i * 2] = v;
                        frame[i * 2 + 1] = v;
                    }
                    sampleValue += AudioInterop.AacFrameSamples;
                    sent += AudioInterop.AacFrameSamples;
                    outputs.AddRange(encoder.Encode(frame, frame.Length));
                }
            }

            // 1s@48k = 46.875 帧 → 编码器 priming 后产出在 45–49 帧区间
            Assert.InRange(outputs.Count, 45, 49);
            foreach (var f in outputs)
            {
                Assert.NotEmpty(f);
                // 单帧 AAC ≤4094B（AUDIO_DATA payload 上限）且明显小于（128kbps → ~342B/帧）
                Assert.True(f.Length <= ProtocolConsts.Audio.MaxDataBytes, $"帧长 {f.Length} 超 {ProtocolConsts.Audio.MaxDataBytes}");
                Assert.True(f.Length < 1024, $"帧长 {f.Length} 异常偏大");
            }
        }
        finally
        {
            AudioInterop.MFShutdown();
        }
    }

    // ---------- 协议消息往返（音频家族字段断言）----------

    [Fact]
    public void AudioCfg编解码往返_字段一致()
    {
        var msg = new AudioCfgMessage(ProtocolConsts.Audio.CodecAacLc, 44100, 2, 128, new byte[] { 0x12, 0x10 });
        var frame = FrameCodec.Encode(msg, 0x37);
        var decoded = FrameCodec.Decode(frame);
        var back = Assert.IsType<AudioCfgMessage>(decoded.Message);
        Assert.Equal(ProtocolConsts.Audio.CodecAacLc, back.Codec);
        Assert.Equal(44100, back.SampleRate);
        Assert.Equal(2, back.Channels);
        Assert.Equal(128, back.BitrateKbps);
        Assert.Equal(new byte[] { 0x12, 0x10 }, back.Asc);
    }

    [Fact]
    public void AudioCfg非法asc_编码抛异常()
    {
        Assert.Throws<InvalidOperationException>(() =>
            FrameCodec.Encode(new AudioCfgMessage(1, 44100, 2, 128, Array.Empty<byte>()), 0));
        Assert.Throws<InvalidOperationException>(() =>
            FrameCodec.Encode(new AudioCfgMessage(1, 44100, 2, 128, new byte[6]), 0));
        Assert.Throws<InvalidOperationException>(() =>
            FrameCodec.Encode(new AudioCfgMessage(0, 44100, 2, 128, new byte[] { 0x12, 0x10 }), 0));
    }

    [Fact]
    public void AudioData超上限_编码抛异常()
    {
        Assert.Throws<InvalidOperationException>(() =>
            FrameCodec.Encode(new AudioDataMessage(new byte[ProtocolConsts.Audio.MaxDataBytes + 1]), 0));
        Assert.Throws<InvalidOperationException>(() =>
            FrameCodec.Encode(new AudioDataMessage(Array.Empty<byte>()), 0));
    }

    [Fact]
    public void AudioReq值域_解码非法值抛协议错误()
    {
        // on 值仅 0/1：0x02 为协议错误
        var payload = new byte[] { 0x02 };
        var frame = new byte[4 + payload.Length];
        frame[0] = 1; // len
        frame[2] = ProtocolConsts.MsgType.AudioReq;
        payload.CopyTo(frame, 4);
        Assert.ThrowsAny<Exception>(() => FrameCodec.Decode(frame));
    }
}
