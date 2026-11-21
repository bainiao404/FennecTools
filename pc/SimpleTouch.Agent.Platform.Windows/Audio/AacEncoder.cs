using System.Runtime.InteropServices;
using SimpleTouch.Core;

namespace SimpleTouch.Platform.Windows.Audio;

/// <summary>
/// Media Foundation AAC-LC 编码器（MFTEnumEx 激活 → IMFTransform 同步推流，零 CLSID 依赖）。
/// 输入 PCM16 交错，输出裸 AAC 帧（MF_MT_AAC_PAYLOAD_TYPE=0，无 ADTS，一帧=1024 样本）。
/// ASC（AudioSpecificConfig）从编码参数确定性推导（SDK 头无 MF_MT_AAC_AUDIO_SPECIFIC_DATA GUID）。
/// 采样率仅支持 MF AAC 编码器接受率（44100/48000 等）；混音率不被接受时构造抛异常（上层停流告警）。
/// 输入/输出样本与缓冲各一对常驻复用（零每帧分配）；原生引用计数：GetIUnknownForObject(+1)→
/// ProcessOutput→Release(-1) 严格配平（经验 #54② COM 出参纪律）。
/// </summary>
internal sealed class AacEncoder : IDisposable
{
    /// <summary>AAC-LC 标准采样率表（频率索引 0–12；ASC 推导用）。</summary>
    private static readonly int[] AscFrequencyTable =
    {
        96000, 88200, 64000, 48000, 44100, 32000, 24000, 22050, 16000, 12000, 11025, 8000, 7350,
    };

    private IMFTransform? _mft;
    private IMFSample? _inputSample;
    private IMFMediaBuffer? _inputBuffer;
    private IMFSample? _outputSample;
    private IMFMediaBuffer? _outputBuffer;
    private readonly int _inputShorts;
    private readonly long _frameDurationHns;
    private long _timestampHns;
    private bool _streamingNotified;

    public AacEncoder(int sampleRate, int channels, int bitrateKbps)
    {
        _inputShorts = AudioInterop.AacFrameSamples * channels;
        _frameDurationHns = 10_000_000L * AudioInterop.AacFrameSamples / sampleRate;

        // 枚举类别内全部同步编码器 MFT，逐个尝试配置（首个接受本采样率/声道组合者胜出）
        // flags=0 = MFT_ENUM_FLAG_DEFAULT（SYNCMFT|LOCALMFT|SORTANDFILTER）；SyncOnly 组合实测激活对象异常
        AudioInterop.CheckHr(AudioInterop.MFTEnumEx(
            AudioInterop.MftCategoryAudioEncoder, 0,
            IntPtr.Zero, IntPtr.Zero, out var arrayPtr, out var count));
        if (count == 0)
            throw new InvalidOperationException("系统无音频编码器 MFT（Media Foundation 缺失？）");

        var activatePtrs = new IntPtr[count];
        Marshal.Copy(arrayPtr, activatePtrs, 0, (int)count);
        Marshal.FreeCoTaskMem(arrayPtr);

        try
        {
            var failures = new List<string>();
            for (var i = 0; i < activatePtrs.Length; i++)
            {
                IMFActivate? activate = null;
                IMFTransform? mft = null;
                object? mftObject = null;
                try
                {
                    activate = (IMFActivate)Marshal.GetObjectForIUnknown(activatePtrs[i]);
                    // 激活路线：读 MFT_TRANSFORM_CLSID_Attribute（激活对象唯一 VT_CLSID 键）→ CoCreateInstance。
                    // 不走 IMFActivate.ActivateObject——本机（Win10 19044）实测该方法对 MFT 激活对象恒返
                    // MF_E_ATTRIBUTENOTFOUND（同 vtable 的 GetCount/GetItemByIndex/GetGUID 全部正常，见验收文档），
                    // 属性路线已实证可靠（friendly name/CLSID/category 全部可读）
                    var clsidKey = AudioInterop.MftTransformClsidAttribute;
                    activate.GetGUID(ref clsidKey, out var mftClsid);
                    var iidTransform = AudioInterop.IidImfTransform;
                    AudioInterop.CoCreateInstance(ref mftClsid, IntPtr.Zero, 0x1 /* CLSCTX_INPROC_SERVER */, ref iidTransform, out mftObject);
                    mft = (IMFTransform)mftObject;

                    Configure(mft, sampleRate, channels, bitrateKbps);
                    _mft = mft;
                    Log.Info($"AAC 编码器就绪: MFT #{i + 1}/{count} clsid={mftClsid} @ {sampleRate}Hz {channels}ch {bitrateKbps}kbps");
                    break;
                }
                catch (Exception ex)
                {
                    failures.Add($"#{i + 1}: {ex.Message}");
                    AudioInterop.SafeRelease(mft);
                    mftObject = null;
                }
                finally
                {
                    AudioInterop.SafeRelease(activate);
                }
            }

            if (_mft is null)
                throw new InvalidOperationException(
                    $"无编码器接受 {sampleRate}Hz/{channels}ch/{bitrateKbps}kbps 配置（尝试 {activatePtrs.Length} 个 MFT）:\n" +
                    string.Join("\n", failures));

            // 输出流信息：同步音频编码器通常要求调用方提供输出样本（非 PROVIDES_SAMPLES）
            _mft.GetOutputStreamInfo(0, out var outInfo);
            if ((outInfo.Flags & AudioInterop.MftOutputStreamProvidesSamples) != 0)
                throw new InvalidOperationException("编码器为 PROVIDES_SAMPLES 型（本实现要求调用方供样本），拒绝");

            AudioInterop.MFCreateSample(out var outputSample);
            AudioInterop.MFCreateMemoryBuffer(Math.Max(outInfo.Size, 64 * 1024), out var outputBuffer);
            outputSample.AddBuffer(outputBuffer);
            _outputSample = outputSample;
            _outputBuffer = outputBuffer;

            // 复用输入样本 + 缓冲（每帧 RemoveAllBuffers→AddBuffer）
            AudioInterop.MFCreateSample(out var inputSample);
            AudioInterop.MFCreateMemoryBuffer((uint)(_inputShorts * 2), out var inputBuffer);
            _inputSample = inputSample;
            _inputBuffer = inputBuffer;
        }
        finally
        {
            foreach (var p in activatePtrs)
            {
                if (p != IntPtr.Zero) Marshal.Release(p);
            }
        }
    }

    private static void Configure(IMFTransform mft, int sampleRate, int channels, int bitrateKbps)
    {
        // MF 编码器标准配置序：**先 SetOutputType 再 SetInputType**（部分编码器 SetInputType 在输出未定时
        // 返回 MF_E_TRANSFORM_TYPE_NOT_SET，实测 #1/#2/#6/#10）；AAC 编码器输出类型必须含
        // BITS_PER_SAMPLE=16（缺则 MF_E_INVALIDMEDIATYPE，实测 #3/#9）
        var keySamplesPerSecond = AudioInterop.MfMtAudioSamplesPerSecond;
        var keyNumChannels = AudioInterop.MfMtAudioNumChannels;
        var keyBitsPerSample = AudioInterop.MfMtAudioBitsPerSample;
        var keyAvgBytesPerSecond = AudioInterop.MfMtAudioAvgBytesPerSecond;
        var keyAacPayloadType = AudioInterop.MfMtAacPayloadType;
        var subtypePcm = AudioInterop.MfAudioFormatPcm;
        var subtypeAac = AudioInterop.MfAudioFormatAac;
        var mediaTypeAudio = AudioInterop.MfMediaTypeAudio;
        var keyMajor = AudioInterop.MfMtMajorType;
        var keySubtype = AudioInterop.MfMtSubtype;

        IMFMediaType inputType = null!;
        IMFMediaType outputType = null!;
        try
        {
            AudioInterop.MFCreateMediaType(out outputType);
            outputType.SetGUID(ref keyMajor, ref mediaTypeAudio);
            outputType.SetGUID(ref keySubtype, ref subtypeAac);
            outputType.SetUINT32(ref keySamplesPerSecond, (uint)sampleRate);
            outputType.SetUINT32(ref keyNumChannels, (uint)channels);
            outputType.SetUINT32(ref keyAvgBytesPerSecond, (uint)(bitrateKbps * 1000 / 8));
            outputType.SetUINT32(ref keyBitsPerSample, 16);
            outputType.SetUINT32(ref keyAacPayloadType, 0); // 0=raw AAC（无 ADTS 头）
            var hrOut = mft.SetOutputType(0, outputType, 0);
            if (hrOut < 0) throw new InvalidOperationException($"SetOutputType hr=0x{hrOut:X8}");

            AudioInterop.MFCreateMediaType(out inputType);
            inputType.SetGUID(ref keyMajor, ref mediaTypeAudio);
            inputType.SetGUID(ref keySubtype, ref subtypePcm);
            inputType.SetUINT32(ref keySamplesPerSecond, (uint)sampleRate);
            inputType.SetUINT32(ref keyNumChannels, (uint)channels);
            inputType.SetUINT32(ref keyBitsPerSample, 16);
            var hrIn = mft.SetInputType(0, inputType, 0);
            if (hrIn < 0) throw new InvalidOperationException($"SetInputType hr=0x{hrIn:X8}（采样率 {sampleRate} 不被支持？）");
        }
        finally
        {
            AudioInterop.SafeRelease(inputType);
            AudioInterop.SafeRelease(outputType);
        }
    }

    /// <summary>流开始通知（采集 Start 后调用一次）。</summary>
    public void NotifyBeginStreaming()
    {
        if (_streamingNotified) return;
        _mft!.ProcessMessage(AudioInterop.MftMessageNotifyBeginStreaming, UIntPtr.Zero);
        _mft!.ProcessMessage(AudioInterop.MftMessageNotifyStartOfStream, UIntPtr.Zero);
        _streamingNotified = true;
    }

    /// <summary>编码一帧 PCM → 0..n 个 AAC 帧（编码器启动期可能先缓冲 1 帧）。</summary>
    public IEnumerable<byte[]> Encode(short[] pcm, int totalShorts)
    {
        if (totalShorts != _inputShorts)
            throw new ArgumentException($"帧大小 {totalShorts} ≠ 预期 {_inputShorts}", nameof(pcm));

        // PCM → 输入样本（复用样本+缓冲）
        _inputBuffer!.Lock(out var data, out _, out _);
        try
        {
            Marshal.Copy(pcm, 0, data, totalShorts);
        }
        finally
        {
            _inputBuffer!.Unlock();
        }
        _inputBuffer!.SetCurrentLength((uint)(totalShorts * 2));
        _inputSample!.RemoveAllBuffers();
        _inputSample!.AddBuffer(_inputBuffer);
        _inputSample!.SetSampleTime(_timestampHns);
        _inputSample!.SetSampleDuration(_frameDurationHns);
        _timestampHns += _frameDurationHns;
        _mft!.ProcessInput(0, _inputSample, 0);

        // 排空输出（MF_E_TRANSFORM_NEED_MORE_INPUT = 本帧输入已耗尽）
        while (true)
        {
            var nativeSample = Marshal.GetComInterfaceForObject(_outputSample!, typeof(IMFSample)); // +1 接口引用（MFT 按 IMFSample 直调）
            var buffers = new[] { new MftOutputDataBuffer { StreamId = 0, Sample = nativeSample, Status = 0, Events = IntPtr.Zero } };
            int hr;
            try
            {
                hr = _mft!.ProcessOutput(0, 1, buffers, out _);
            }
            finally
            {
                Marshal.Release(nativeSample); // 归还原生引用（严格配平）
            }

            if (hr == AudioInterop.MfETransformNeedMoreInput) yield break;
            AudioInterop.CheckHr(hr);

            yield return ReadOutputBytes();
        }
    }

    /// <summary>从输出样本拷贝 AAC 字节（ConvertToContiguousBuffer → Lock；MFT 已写入我们复用的样本）。</summary>
    private byte[] ReadOutputBytes()
    {
        _outputSample!.ConvertToContiguousBuffer(out var buffer);
        try
        {
            buffer.Lock(out var data, out _, out var current);
            try
            {
                var bytes = new byte[current];
                Marshal.Copy(data, bytes, 0, (int)current);
                return bytes;
            }
            finally
            {
                buffer.Unlock();
            }
        }
        finally
        {
            AudioInterop.SafeRelease(buffer);
        }
    }

    /// <summary>AAC-LC AudioSpecificConfig 推导：5bit AOT(2) + 4bit 频率索引 + 4bit 声道数（16bit，2 字节）。</summary>
    public static byte[] BuildAsc(int sampleRate, int channels)
    {
        var freqIndex = Array.IndexOf(AscFrequencyTable, sampleRate);
        if (freqIndex < 0)
            throw new InvalidOperationException($"采样率 {sampleRate} 不在 AAC 标准频率表内（ASC 无法推导）");
        if (channels is < 1 or > 2)
            throw new InvalidOperationException($"声道数 {channels} 不支持（1..2）");
        var asc = (2 << 11) | (freqIndex << 7) | (channels << 3); // AOT=2 (AAC-LC)，尾 3 bit=0
        return new byte[] { (byte)(asc >> 8), (byte)(asc & 0xFF) };
    }

    public void Dispose()
    {
        AudioInterop.SafeRelease(_inputBuffer);
        AudioInterop.SafeRelease(_inputSample);
        AudioInterop.SafeRelease(_outputBuffer);
        AudioInterop.SafeRelease(_outputSample);
        AudioInterop.SafeRelease(_mft);
    }
}

