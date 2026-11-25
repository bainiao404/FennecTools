using System.Diagnostics;
using SimpleTouch.Platform.Windows.Audio;

// 0.33.0 手机麦克风输入 Phase 0 门禁探针（docs/mic-input-plan.md §6.1）
// ① MF AAC 解码器可用 + 裸 AAC→PCM 回环（ASC 的 MF_MT_USER_DATA 布局实证）
// ② WASAPI 渲染到 CABLE Input + 普通采集 CABLE Output 闭环（虚拟麦克风交付链路）
// ③ IPolicyConfig 录音侧默认端点切换/还原
// 全部通过才进入 Phase 1；失败项打印原因并以退出码 1 结束。

var failures = new List<string>();
void Check(string name, bool ok, string detail = "")
{
    Console.WriteLine($"[{(ok ? "PASS" : "FAIL")}] {name}{(detail.Length > 0 ? " — " + detail : "")}");
    if (!ok) failures.Add(name);
}

var wavPath = Path.Combine(Path.GetTempPath(), "simpletouch_mic_probe.wav");

// ---------- 端点枚举 / 配对 ----------
Console.WriteLine("=== 端点 ===");
var renders = AudioEndpointManager.ListRenderEndpoints();
foreach (var e in renders)
    Console.WriteLine($"  render  {e.DisplayName}  id={e.Id}  default={e.IsDefault} virtual={e.SuspectedVirtual}");
var captures = AudioEndpointManager.ListCaptureEndpoints();
foreach (var e in captures)
    Console.WriteLine($"  capture {e.DisplayName}  id={e.Id}  default={e.IsDefault} virtual={e.SuspectedVirtual}");

var render = AudioEndpointManager.SelectVirtualEndpoint(renders, null);
Check("虚拟渲染端点存在", render is not null, render?.DisplayName ?? "未找到");

var capture = render is null ? null : AudioEndpointManager.SelectCaptureEndpoint(render, captures, null);
Check("渲染→录音端点配对", capture is not null, capture?.DisplayName ?? "未找到（检查 CABLE Output 是否启用）");
if (render is null || capture is null)
{
    Console.WriteLine("DONE (early, 端点缺失)");
    return 1;
}

// ---------- ① MF AAC 解码回环 ----------
Console.WriteLine("\n=== MF AAC 解码 ===");
AudioInterop.CheckHr(AudioInterop.MFStartup(AudioInterop.MfVersion, AudioInterop.MfStartupFull));
const int rate = 48000;
const int channels = 2; // MF AAC 编码器本机不接受 mono（0xC00D36B4）——用立体声验证解码链；
                        // 生产手机端为 mono，解码器单声道配置另做构造断言
var asc = AacEncoder.BuildAsc(rate, channels);
Console.WriteLine($"ASC 48k stereo = {Convert.ToHexString(asc)}");
Check("AAC 解码器可用", AacDecoder.IsAvailable);
var monoAsc = AacEncoder.BuildAsc(48000, 1);
try
{
    using var monoDecoderProbe = new AacDecoder(monoAsc, 48000, 1);
    Check("解码器接受 mono 48k 配置", true, Convert.ToHexString(monoAsc));
}
catch (Exception ex)
{
    Check("解码器接受 mono 48k 配置", false, ex.Message);
}

var decoded = new List<short>();
var aacFrames = 0;
try
{
    using var encoder = new AacEncoder(rate, channels, 128);
    encoder.NotifyBeginStreaming();
    using var decoder = new AacDecoder(asc, rate, channels);
    decoder.NotifyBeginStreaming();
    // 1.024s 440Hz 正弦（48 帧 × 1024 样本/声道），编码后立即解码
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
            aacFrames++;
            try
            {
                foreach (var chunk in decoder.Decode(frame))
                {
                    var samples = chunk.Length / 2;
                    for (var i = 0; i < samples; i++)
                        decoded.Add(BitConverter.ToInt16(chunk, i * 2));
                }
            }
            catch (Exception ex)
            {
                Console.WriteLine($"  第 {aacFrames} 个 AAC 帧（{frame.Length}B）解码失败: {ex.Message}");
                throw;
            }
        }
    }
}
catch (Exception ex)
{
    Check("解码回环", false, ex.Message);
    Console.WriteLine(ex);
}

Console.WriteLine($"  AAC 帧={aacFrames} 解码样本={decoded.Count / channels} 帧/声道 ({decoded.Count / channels * 1000.0 / rate:0}ms)");
Check("解码样本数≈1s", decoded.Count / channels is > 44000 and < 51000, (decoded.Count / channels).ToString());
var decodedRms = Rms(decoded);
Console.WriteLine($"  解码 RMS={decodedRms:0} ({20 * Math.Log10(Math.Max(decodedRms, 1) / short.MaxValue):0.0} dBFS)");
Check("解码 RMS 合理", decodedRms > 5000 && decodedRms < 16000, decodedRms.ToString("0"));
var decodedLeft = new List<short>(decoded.Count / channels);
for (var i = 0; i + channels - 1 < decoded.Count; i += channels) decodedLeft.Add(decoded[i]);
var decodedFreq = EstimateFrequency(decodedLeft, rate);
Console.WriteLine($"  解码主频(左)≈{decodedFreq:0}Hz");
Check("解码主频≈440Hz", Math.Abs(decodedFreq - 440) < 30, $"{decodedFreq:0}Hz");

// ---------- ② CABLE 渲染 → CABLE Output 采集闭环 ----------
Console.WriteLine("\n=== 渲染闭环 ===");
var captured = new List<short>();
var capturedRate = 0;
var capturedChannels = 1;
try
{
    using var captureClient = new WasapiCaptureClient(capture.Id);
    capturedRate = captureClient.SampleRate;
    capturedChannels = captureClient.Channels;
    captureClient.Start();
    using var renderClient = new WasapiRenderClient(render.Id, rate, 1);
    renderClient.Start();

    var sw = Stopwatch.StartNew();
    long sampleCursor = 0;
    var readBuf = new short[capturedRate * capturedChannels / 5]; // 200ms
    var writeBuf = new short[480];
    var rendered = 0;
    long underruns = 0;
    while (sw.ElapsedMilliseconds < 2500)
    {
        for (var i = 0; i < writeBuf.Length; i++)
        {
            var t = (sampleCursor + i) / (double)rate;
            writeBuf[i] = (short)(Math.Sin(2 * Math.PI * 440 * t) * 0.5 * short.MaxValue);
        }
        var n = renderClient.Write(writeBuf, writeBuf.Length);
        rendered += n;
        if (n < writeBuf.Length) underruns++;
        sampleCursor += n;
        if (n == 0) Thread.Sleep(2);

        var c = captureClient.Read(readBuf, readBuf.Length / capturedChannels);
        if (c > 0) for (var i = 0; i < c * capturedChannels; i++) captured.Add(readBuf[i]);
        else if (c == 0) Thread.Sleep(5);
    }
    renderClient.WriteSilence(480);
    Console.WriteLine($"  顶点: {renderClient.MixFormatDescription} 缓冲={renderClient.BufferFrames}帧 待播={renderClient.PaddingMs}ms");
    Console.WriteLine($"  写入 {rendered} 帧，写入受阻 {underruns} 次；采集 {captured.Count / capturedChannels} 帧");
}
catch (Exception ex)
{
    Check("渲染闭环", false, ex.Message);
    Console.WriteLine(ex);
}

if (captured.Count > 0 && capturedRate > 0)
{
    WriteWav(wavPath, captured.ToArray(), capturedChannels, capturedRate);
    var skip = Math.Min(captured.Count, capturedRate * capturedChannels / 2); // 跳过前 0.5s 稳定期
    var tail = captured.Skip(skip).ToList();
    var rms = Rms(tail);
    Console.WriteLine($"  WAV: {wavPath} ({captured.Count / capturedChannels * 1000 / capturedRate}ms)");
    Console.WriteLine($"  采集 RMS={rms:0} ({20 * Math.Log10(Math.Max(rms, 1) / short.MaxValue):0.0} dBFS)");
    Check("采集到非静音音频", rms > 800, $"RMS={rms:0}");
    if (capturedChannels == 1)
    {
        var freq = EstimateFrequency(tail, capturedRate);
        Console.WriteLine($"  采集主频≈{freq:0}Hz");
        Check("采集主频≈440Hz", Math.Abs(freq - 440) < 30, $"{freq:0}Hz");
    }
    else
    {
        // 立体声：取左声道估频
        var left = new List<short>(tail.Count / capturedChannels);
        for (var i = 0; i + capturedChannels - 1 < tail.Count; i += capturedChannels) left.Add(tail[i]);
        var freq = EstimateFrequency(left, capturedRate);
        Console.WriteLine($"  采集主频(左)≈{freq:0}Hz");
        Check("采集主频≈440Hz", Math.Abs(freq - 440) < 30, $"{freq:0}Hz");
    }
}

// ---------- ③ 默认录音端点切换/还原 ----------
Console.WriteLine("\n=== 默认录音端点切换 ===");
var before = AudioEndpointManager.GetDefaultCaptureId();
Console.WriteLine($"  切换前默认录音 id={before ?? "(无)"}");
var applied = AudioEndpointManager.TrySetDefaultCapture(capture.Id);
var afterSet = AudioEndpointManager.GetDefaultCaptureId();
Check("切换到虚拟录音端点", applied && string.Equals(afterSet, capture.Id, StringComparison.OrdinalIgnoreCase),
    $"{afterSet ?? "(无)"}");
var restored = before is not null && AudioEndpointManager.TrySetDefaultCapture(before);
var afterRestore = AudioEndpointManager.GetDefaultCaptureId();
Check("还原默认录音端点", before is null || (restored && string.Equals(afterRestore, before, StringComparison.OrdinalIgnoreCase)),
    $"{afterRestore ?? "(无)"}");

AudioInterop.MFShutdown();
Console.WriteLine(failures.Count == 0 ? "\nALL PASS" : $"\nFAILED: {string.Join(", ", failures)}");
Console.WriteLine("DONE");
return failures.Count == 0 ? 0 : 1;

static double Rms(IReadOnlyList<short> samples)
{
    if (samples.Count == 0) return 0;
    double sum = 0;
    foreach (var s in samples) sum += (double)s * s;
    return Math.Sqrt(sum / samples.Count);
}

/// <summary>正斜率过零率估算主频（探针级精度足够）。</summary>
static double EstimateFrequency(IReadOnlyList<short> samples, int sampleRate)
{
    if (samples.Count < 2) return 0;
    var crossings = 0;
    var prev = samples[0];
    for (var i = 1; i < samples.Count; i++)
    {
        var cur = samples[i];
        if (prev < 0 && cur >= 0) crossings++;
        prev = cur;
    }
    var seconds = samples.Count / (double)sampleRate;
    return seconds <= 0 ? 0 : crossings / seconds;
}

static void WriteWav(string path, short[] samples, int channels, int sampleRate)
{
    var dataBytes = samples.Length * 2;
    using var fs = File.Create(path);
    using var w = new BinaryWriter(fs);
    w.Write("RIFF"u8.ToArray());
    w.Write(36 + dataBytes);
    w.Write("WAVE"u8.ToArray());
    w.Write("fmt "u8.ToArray());
    w.Write(16);
    w.Write((ushort)1); // PCM
    w.Write((ushort)channels);
    w.Write(sampleRate);
    w.Write(sampleRate * channels * 2);
    w.Write((ushort)(channels * 2));
    w.Write((ushort)16);
    w.Write("data"u8.ToArray());
    w.Write(dataBytes);
    foreach (var s in samples) w.Write(s);
}