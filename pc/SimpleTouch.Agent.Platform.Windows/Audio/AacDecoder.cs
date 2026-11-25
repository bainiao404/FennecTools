using System.Runtime.InteropServices;
using SimpleTouch.Core;

namespace SimpleTouch.Platform.Windows.Audio;

/// <summary>
/// 0.33.0 手机麦克风输入：Media Foundation AAC-LC 解码器（MFTEnumEx 激活 → IMFTransform 同步推流）。
/// 输入 = 手机 MediaCodec 产出的**裸 AAC 帧**（无 ADTS），ASC 经 <c>MF_MT_USER_DATA</c> 传入
/// （12B HEAACWAVEINFO 后缀 + AudioSpecificConfig；布局取自 MSDN「AAC Decoder」示例并经 Phase 0 探针实证）。
/// 输出 = PCM16 交错（采样率/声道数=输入参数，WASAPI 渲染侧按需再转混音格式）。
///
/// 与 <see cref="AacEncoder"/> 共用 AudioInterop 的手写 COM 互操作（IID/vtable 全部 SDK 核对，经验 #56）；
/// 输出样本优先由调用方提供（复用样本+缓冲），MFT 声明 PROVIDES_SAMPLES 时改走 MFT 分配路径。
/// </summary>
internal sealed class AacDecoder : IDisposable
{
    private IMFTransform? _mft;
    private IMFSample? _inputSample;
    private IMFMediaBuffer? _inputBuffer;
    private readonly bool _providesSamples;
    private readonly int _outputBufferSize;
    private bool _streamingNotified;
    private long _timestampHns;

    public int SampleRate { get; }

    public int Channels { get; }

    /// <summary>能否提供 AAC 解码（握手 caps 探测用；Windows N 版无 MF → false）。</summary>
    public static bool IsAvailable => DecoderAvailableLazy.Value;

    private static readonly Lazy<bool> DecoderAvailableLazy = new(ProbeAvailable);

    public AacDecoder(byte[] asc, int sampleRate, int channels)
    {
        if (asc.Length is < 1 or > 5)
            throw new ArgumentException($"ASC 长度非法: {asc.Length}", nameof(asc));
        if (channels is < 1 or > 2)
            throw new ArgumentException($"声道数不支持: {channels}", nameof(channels));
        SampleRate = sampleRate;
        Channels = channels;

        AudioInterop.CheckHr(AudioInterop.MFTEnumEx(
            AudioInterop.MftCategoryAudioDecoder, 0,
            IntPtr.Zero, IntPtr.Zero, out var arrayPtr, out var count));
        if (count == 0)
            throw new InvalidOperationException("系统无音频解码器 MFT（Media Foundation 缺失？）");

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
                    var clsidKey = AudioInterop.MftTransformClsidAttribute;
                    activate.GetGUID(ref clsidKey, out var mftClsid);
                    var iidTransform = AudioInterop.IidImfTransform;
                    AudioInterop.CoCreateInstance(ref mftClsid, IntPtr.Zero, 0x1 /* CLSCTX_INPROC_SERVER */,
                        ref iidTransform, out mftObject);
                    mft = (IMFTransform)mftObject;

                    Configure(mft, asc, sampleRate, channels);
                    _mft = mft;
                    Log.Info($"AAC 解码器就绪: MFT #{i + 1}/{count} clsid={mftClsid} @ {sampleRate}Hz {channels}ch asc={asc.Length}B");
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
                    $"无解码器接受 {sampleRate}Hz/{channels}ch AAC 配置（尝试 {activatePtrs.Length} 个 MFT）:\n" +
                    string.Join("\n", failures));

            _mft.GetOutputStreamInfo(0, out var outInfo);
            _providesSamples = (outInfo.Flags & AudioInterop.MftOutputStreamProvidesSamples) != 0;
            _outputBufferSize = (int)Math.Max(outInfo.Size, 64 * 1024);

            // 输入样本复用：容量按单帧上限 4095B 预留（协议 §4）
            AudioInterop.MFCreateSample(out var inputSample);
            AudioInterop.MFCreateMemoryBuffer(8192, out var inputBuffer);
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

    private static void Configure(IMFTransform mft, byte[] asc, int sampleRate, int channels)
    {
        var keyMajor = AudioInterop.MfMtMajorType;
        var keySubtype = AudioInterop.MfMtSubtype;
        var keyRate = AudioInterop.MfMtAudioSamplesPerSecond;
        var keyChannels = AudioInterop.MfMtAudioNumChannels;
        var keyBits = AudioInterop.MfMtAudioBitsPerSample;
        var keyPayload = AudioInterop.MfMtAacPayloadType;
        var keyUserData = AudioInterop.MfMtUserData;
        var subtypeAac = AudioInterop.MfAudioFormatAac;
        var subtypePcm = AudioInterop.MfAudioFormatPcm;
        var mediaTypeAudio = AudioInterop.MfMediaTypeAudio;

        IMFMediaType inputType = null!;
        IMFMediaType outputType = null!;
        IntPtr blob = IntPtr.Zero;
        try
        {
            // 输入：AAC 裸流 + HEAACWAVEINFO 后缀（12B）+ ASC
            AudioInterop.MFCreateMediaType(out inputType);
            inputType.SetGUID(ref keyMajor, ref mediaTypeAudio);
            inputType.SetGUID(ref keySubtype, ref subtypeAac);
            inputType.SetUINT32(ref keyRate, (uint)sampleRate);
            inputType.SetUINT32(ref keyChannels, (uint)channels);
            inputType.SetUINT32(ref keyBits, 16);
            inputType.SetUINT32(ref keyPayload, 0); // raw AAC
            var userData = new byte[12 + asc.Length];
            // wPayloadType=0; wAudioProfileLevelIndication=0x2A(AAC Profile Level 4); wStructType=0; 其余保留 0
            userData[2] = 0x2A;
            asc.CopyTo(userData, 12);
            blob = Marshal.AllocHGlobal(userData.Length);
            Marshal.Copy(userData, 0, blob, userData.Length);
            inputType.SetBlob(ref keyUserData, blob, (uint)userData.Length);

            // 先试显式 PCM16 输出类型（与输入同率/单声道）；不成就枚举可用输出类型
            AudioInterop.MFCreateMediaType(out outputType);
            outputType.SetGUID(ref keyMajor, ref mediaTypeAudio);
            outputType.SetGUID(ref keySubtype, ref subtypePcm);
            outputType.SetUINT32(ref keyRate, (uint)sampleRate);
            outputType.SetUINT32(ref keyChannels, (uint)channels);
            outputType.SetUINT32(ref keyBits, 16);
            var keyBlockAlign = AudioInterop.MfMtAudioBlockAlignment;
            var keyAvgBytes = AudioInterop.MfMtAudioAvgBytesPerSecond;
            outputType.SetUINT32(ref keyBlockAlign, (uint)(2 * channels));
            outputType.SetUINT32(ref keyAvgBytes, (uint)(sampleRate * 2 * channels));

            var hrIn = mft.SetInputType(0, inputType, 0);
            if (hrIn < 0) throw new InvalidOperationException($"SetInputType hr=0x{hrIn:X8}（不支持的 AAC 配置？）");
            var hrOut = mft.SetOutputType(0, outputType, 0);
            if (hrOut < 0)
            {
                SelectAvailablePcmOutput(mft, sampleRate, channels);
            }
        }
        finally
        {
            if (blob != IntPtr.Zero) Marshal.FreeHGlobal(blob);
            AudioInterop.SafeRelease(inputType);
            AudioInterop.SafeRelease(outputType);
        }
    }

    /// <summary>枚举解码器输出类型，选 PCM16（优先同率/同声道），并 SetOutputType。</summary>
    private static void SelectAvailablePcmOutput(IMFTransform mft, int sampleRate, int channels)
    {
        IMFMediaType? best = null;
        var bestScore = -1;
        for (var i = 0u; i < 32; i++)
        {
            IMFMediaType? type = null;
            try
            {
                mft.GetOutputAvailableType(0, i, out type);
                var keySubtype = AudioInterop.MfMtSubtype;
                var keyRate = AudioInterop.MfMtAudioSamplesPerSecond;
                var keyChannels = AudioInterop.MfMtAudioNumChannels;
                var keyBits = AudioInterop.MfMtAudioBitsPerSample;
                type.GetGUID(ref keySubtype, out var subtype);
                if (subtype != AudioInterop.MfAudioFormatPcm) continue;
                type.GetUINT32(ref keyBits, out var bits);
                if (bits != 16) continue;
                type.GetUINT32(ref keyRate, out var rate);
                type.GetUINT32(ref keyChannels, out var ch);
                var score = 0;
                if (rate == (uint)sampleRate) score += 2;
                if (ch == (uint)channels) score += 1;
                if (score > bestScore)
                {
                    AudioInterop.SafeRelease(best);
                    best = type;
                    type = null;
                    bestScore = score;
                }
            }
            catch (Exception)
            {
                break; // 超出可用类型数量（E_NOTFOUND）
            }
            finally
            {
                AudioInterop.SafeRelease(type);
            }
        }

        if (best is null) throw new InvalidOperationException("解码器无 PCM16 输出类型");
        try
        {
            var hr = mft.SetOutputType(0, best, 0);
            if (hr < 0) throw new InvalidOperationException($"SetOutputType(PCM16) hr=0x{hr:X8}");
        }
        finally
        {
            AudioInterop.SafeRelease(best);
        }
    }

    /// <summary>流开始通知（配合解码循环调用一次）。</summary>
    public void NotifyBeginStreaming()
    {
        if (_streamingNotified) return;
        _mft!.ProcessMessage(AudioInterop.MftMessageNotifyBeginStreaming, UIntPtr.Zero);
        _mft!.ProcessMessage(AudioInterop.MftMessageNotifyStartOfStream, UIntPtr.Zero);
        _streamingNotified = true;
    }

    /// <summary>
    /// 解码一个 AAC 帧 → 0..n 块 PCM16 字节（解码器启动期可能先缓冲 1 帧）。
    /// 输出缓冲由 <see cref="AacDecoder"/> 复用，返回的是拷贝，调用方可安全持有。
    /// </summary>
    public IEnumerable<byte[]> Decode(byte[] aacFrame)
    {
        if (aacFrame.Length == 0) yield break;
        if (aacFrame.Length > 8192) throw new ArgumentException($"AAC 帧过大: {aacFrame.Length}", nameof(aacFrame));

        _inputBuffer!.Lock(out var data, out _, out _);
        try
        {
            Marshal.Copy(aacFrame, 0, data, aacFrame.Length);
        }
        finally
        {
            _inputBuffer!.Unlock();
        }
        _inputBuffer!.SetCurrentLength((uint)aacFrame.Length);
        _inputSample!.RemoveAllBuffers();
        _inputSample!.AddBuffer(_inputBuffer);
        var dur = 10_000_000L * AudioInterop.AacFrameSamples / SampleRate;
        _inputSample!.SetSampleTime(_timestampHns);
        _inputSample!.SetSampleDuration(dur);
        _timestampHns += dur;
        _mft!.ProcessInput(0, _inputSample, 0);

        while (true)
        {
            var bytes = ProcessOutputOnce();
            if (bytes is null) yield break;
            if (bytes.Length > 0) yield return bytes;
        }
    }

    /// <summary>
    /// 单次 ProcessOutput：返回 PCM 字节；null = NEED_MORE_INPUT（本帧已耗尽）。
    /// 0.33.0 探针实证：AAC 解码器**不能复用已挂缓冲的输出样本**（第二次输出返回 E_FAIL 0x80004005），
    /// 必须每次 ProcessOutput 新建样本+缓冲（~5KB/帧，46.9 帧/s 的分配量可接受）。
    /// </summary>
    private byte[]? ProcessOutputOnce()
    {
        while (true)
        {
            var buffers = new MftOutputDataBuffer[1];
            if (_providesSamples)
            {
                buffers[0] = new MftOutputDataBuffer { StreamId = 0, Sample = IntPtr.Zero, Status = 0, Events = IntPtr.Zero };
                var hr = _mft!.ProcessOutput(0, 1, buffers, out _);
                if (hr == AudioInterop.MfETransformStreamChange)
                {
                    ReselectOutputType();
                    continue;
                }
                if (hr == AudioInterop.MfETransformNeedMoreInput) return null;
                if (hr < 0) throw new COMException($"AAC 解码 ProcessOutput hr=0x{hr:X8}", hr);
                var samplePtr = buffers[0].Sample;
                if (samplePtr == IntPtr.Zero) return Array.Empty<byte>();
                IMFSample? sample = null;
                try
                {
                    sample = (IMFSample)Marshal.GetObjectForIUnknown(samplePtr); // +1（RCW 自持）
                    return ReadSampleBytes(sample);
                }
                finally
                {
                    Marshal.Release(samplePtr); // 归还 MFT 出参引用
                    AudioInterop.SafeRelease(sample);
                }
            }

            IMFSample? outputSample = null;
            IMFMediaBuffer? outputBuffer = null;
            try
            {
                AudioInterop.MFCreateSample(out outputSample);
                AudioInterop.MFCreateMemoryBuffer((uint)_outputBufferSize, out outputBuffer);
                outputSample.AddBuffer(outputBuffer);
                var nativeSample = Marshal.GetComInterfaceForObject(outputSample, typeof(IMFSample)); // +1
                buffers[0] = new MftOutputDataBuffer { StreamId = 0, Sample = nativeSample, Status = 0, Events = IntPtr.Zero };
                int hr;
                try
                {
                    hr = _mft!.ProcessOutput(0, 1, buffers, out _);
                }
                finally
                {
                    Marshal.Release(nativeSample);
                }
                if (hr == AudioInterop.MfETransformStreamChange)
                {
                    ReselectOutputType();
                    continue;
                }
                if (hr == AudioInterop.MfETransformNeedMoreInput) return null;
                if (hr < 0) throw new COMException($"AAC 解码 ProcessOutput hr=0x{hr:X8}", hr);
                return ReadSampleBytes(outputSample);
            }
            finally
            {
                AudioInterop.SafeRelease(outputBuffer);
                AudioInterop.SafeRelease(outputSample);
            }
        }
    }

    private void ReselectOutputType()
    {
        var keySubtype = AudioInterop.MfMtSubtype;
        var keyRate = AudioInterop.MfMtAudioSamplesPerSecond;
        var keyChannels = AudioInterop.MfMtAudioNumChannels;
        for (var i = 0u; i < 32; i++)
        {
            IMFMediaType? type = null;
            try
            {
                _mft!.GetOutputAvailableType(0, i, out type);
                type.GetGUID(ref keySubtype, out var subtype);
                if (subtype != AudioInterop.MfAudioFormatPcm) continue;
                type.GetUINT32(ref keyRate, out var rate);
                type.GetUINT32(ref keyChannels, out var ch);
                if (rate != (uint)SampleRate || ch != (uint)Channels) continue;
                var hr = _mft.SetOutputType(0, type, 0);
                if (hr < 0) throw new InvalidOperationException($"格式变更后 SetOutputType hr=0x{hr:X8}");
                return;
            }
            catch (Exception)
            {
                break;
            }
            finally
            {
                AudioInterop.SafeRelease(type);
            }
        }
        throw new InvalidOperationException("格式变更后找不到匹配的 PCM16 输出类型");
    }

    private static byte[] ReadSampleBytes(IMFSample sample)
    {
        sample.ConvertToContiguousBuffer(out var buffer);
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

    private static bool ProbeAvailable()
    {
        try
        {
            AudioInterop.CoInitializeExQuiet();
            AudioInterop.CheckHr(AudioInterop.MFStartup(AudioInterop.MfVersion, AudioInterop.MfStartupFull));
            try
            {
                AudioInterop.CheckHr(AudioInterop.MFTEnumEx(
                    AudioInterop.MftCategoryAudioDecoder, AudioInterop.MftEnumFlagAll,
                    IntPtr.Zero, IntPtr.Zero, out var arrayPtr, out var count));
                if (arrayPtr != IntPtr.Zero) Marshal.FreeCoTaskMem(arrayPtr);
                return count > 0;
            }
            finally
            {
                AudioInterop.MFShutdown();
            }
        }
        catch (Exception)
        {
            return false;
        }
    }

    public void Dispose()
    {
        AudioInterop.SafeRelease(_inputBuffer);
        AudioInterop.SafeRelease(_inputSample);
        AudioInterop.SafeRelease(_mft);
    }
}