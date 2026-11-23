
using System.Buffers.Binary;
using SimpleTouch.Core;
using SimpleTouch.Core.Protocol;
using SimpleTouch.Platform.Windows.Audio;
using Xunit;

namespace SimpleTouch.Agent.Tests;

/// <summary>只录不发的传输桩：记录 (type, payload) 序列，供互斥/启停时序断言。</summary>
#pragma warning disable CS0067 // 接口事件在此桩上无订阅者
internal sealed class RecordingTransport : ITransport
{
    public List<(byte Type, byte[] Payload)> Frames { get; } = new();
    public event Action<ParsedFrame>? FrameReceived;
    public event Action<Exception?>? Disconnected;

    public Task ConnectAsync(CancellationToken ct = default) => Task.CompletedTask;
    public Task StartReceivingAsync(CancellationToken ct = default) => Task.CompletedTask;

    public Task SendFrameAsync(byte type, byte seq, ReadOnlyMemory<byte> payload, CancellationToken ct = default)
    {
        lock (Frames) { Frames.Add((type, payload.ToArray())); }
        return Task.CompletedTask;
    }

    public ValueTask DisposeAsync() => ValueTask.CompletedTask;
}

public partial class AudioStreamServiceTests
{
    /// <summary>
    /// 0.26.0 文件互传带宽互斥（PC 侧全链路逻辑）：REQ on → CFG+DATA → 互传开始=STOP(SUSPENDED)+停流干净 →
    /// 互传结束=自动恢复（再发 CFG）+ DATA 续流。真实 WASAPI+MF 栈运行（静音帧保活语义）。
    /// </summary>
    [Fact]
    public async Task 文件互传互斥_STOP挂起_结束后自动恢复CFG()
    {
        AudioInterop.CoInitializeExQuiet();
        AudioInterop.CheckHr(AudioInterop.MFStartup(AudioInterop.MfVersion, AudioInterop.MfStartupFull));
        try
        {
            var t = new RecordingTransport();
            var session = new ProtocolSession(t);
            using var svc = new AudioStreamService(Path.Combine(Path.GetTempPath(), $"st-audio-route-{Guid.NewGuid():N}.json"));
            svc.OnSessionStarted(session);

            svc.HandleRequest(on: true);
            await Task.Delay(900); // CFG + ~40 DATA（静音保活帧）
            svc.OnFileTransferBusy(true);
            await Task.Delay(150);
            svc.OnFileTransferBusy(false);
            await Task.Delay(400);
            svc.OnSessionEnded();

            (byte Type, byte[] Payload)[] frames;
            lock (t.Frames) frames = t.Frames.ToArray();
            Assert.True(frames.Length > 10, $"帧数过少: {frames.Length}");

            // 首帧 CFG（0x37）：48000Hz 2ch 128kbps + ASC 2B
            Assert.Equal(ProtocolConsts.MsgType.AudioCfg, frames[0].Type);
            var cfg = FrameCodec.Decode(FrameCodec.Encode(new AudioCfgMessage(1, 48000, 2, 128, AacEncoder.BuildAsc(48000, 2)), 0));
            _ = cfg; // 参数断言在 AudioCfg编解码往返 已覆盖；此处仅锚定首帧类型

            // 停流前已有足够 DATA
            var stopIdx = Array.FindIndex(frames, f => f.Type == ProtocolConsts.MsgType.AudioStop);
            Assert.True(stopIdx > 5, $"STOP 前 DATA 不足（stopIdx={stopIdx}）");
            var dataBefore = frames.Take(stopIdx).Count(f => f.Type == ProtocolConsts.MsgType.AudioData);
            Assert.True(dataBefore >= 10, $"挂起前 DATA 帧数不足: {dataBefore}");

            // STOP reason=3 (SUSPENDED)
            Assert.Equal((byte)ProtocolConsts.Audio.StopReason.Suspended, frames[stopIdx].Payload[0]);

            // 恢复：STOP 之后必有第二个 CFG，其后必有 DATA 续流
            var cfg2Idx = Array.FindIndex(frames, stopIdx + 1, f => f.Type == ProtocolConsts.MsgType.AudioCfg);
            Assert.True(cfg2Idx > stopIdx, "互传结束后未自动恢复（无第二个 CFG）");
            var dataAfter = frames.Skip(cfg2Idx + 1).Count(f => f.Type == ProtocolConsts.MsgType.AudioData);
            Assert.True(dataAfter >= 3, $"恢复后 DATA 不足: {dataAfter}");
        }
        finally
        {
            AudioInterop.MFShutdown();
        }
    }
}
