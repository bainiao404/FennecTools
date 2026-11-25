using System.Runtime.InteropServices;
using SimpleTouch.Core;

namespace SimpleTouch.Platform.Windows.Audio;

/// <summary>
/// 0.33.0 手机麦克风输入：WASAPI 共享模式**渲染**客户端（写入第三方虚拟声卡的播放端点，如 CABLE Input）。
///
/// 初始化策略：PCM16 单声道源格式 + <c>AUTOCONVERTPCM|SRC_DEFAULT_QUALITY</c>，由音频引擎完成
/// 声道/位深/采样率转换（虚拟声卡混音格式通常是 48k 立体声 float32）；若引擎拒绝该标志，
/// 回退为按端点混音格式初始化 + 本类内置 mono→Nch、int16→float32/int16 转换（仅同采样率；
/// 不同采样率不自行重采样，按失败处理——AUTOCONVERTPCM 已覆盖该场景）。零外部 NuGet。
/// </summary>
internal sealed class WasapiRenderClient : IDisposable
{
    private const long BufferDurationHns = 2_000_000; // 200ms

    private IMMDeviceEnumerator? _enumerator;
    private IMMDevice? _device;
    private IAudioClient? _client;
    private IAudioRenderClient? _render;
    private IntPtr _mixFormatPtr;
    private IntPtr _srcFormatPtr;
    private bool _autoConvert;
    private bool _started;
    private int _mixRate;
    private int _mixChannels;
    private int _mixBits;
    private bool _mixIsFloat;
    private uint _bufferFrames;
    private int _initializedRate;

    /// <summary>手机流采样率（AAC 解码输出）。</summary>
    public int SampleRate { get; }

    /// <summary>手机流声道数（当前恒 1）。</summary>
    public int Channels { get; }

    /// <summary>初始化格式下的缓冲总帧数。</summary>
    public uint BufferFrames => _bufferFrames;

    /// <summary>当前待播毫秒（GetCurrentPadding 换算；>100ms 说明积压）。</summary>
    public int PaddingMs
    {
        get
        {
            if (_client is null || _initializedRate <= 0) return 0;
            _client.GetCurrentPadding(out var padding);
            return (int)(padding * 1000L / _initializedRate);
        }
    }

    /// <summary>端点混音格式摘要（日志/诊断用）。</summary>
    public string MixFormatDescription => $"{_mixRate}Hz {_mixChannels}ch {_mixBits}bit {(_mixIsFloat ? "float" : "pcm")}";

    public WasapiRenderClient(string renderEndpointId, int sampleRate, int channels)
    {
        if (string.IsNullOrWhiteSpace(renderEndpointId))
            throw new ArgumentException("渲染端点 id 为空", nameof(renderEndpointId));
        SampleRate = sampleRate;
        Channels = channels;
        AudioInterop.CoInitializeExQuiet();

        _enumerator = (IMMDeviceEnumerator)new MMDeviceEnumeratorComClass();
        _enumerator.GetDevice(renderEndpointId, out _device);
        if (_device is null) throw new InvalidOperationException($"音频渲染端点不存在: {renderEndpointId}");

        _client = ActivateClient();

        _client.GetMixFormat(out _mixFormatPtr);
        ParseMixFormat();

        // 先试 AUTOCONVERTPCM（源格式=手机流格式；引擎负责转换）；失败则换新 IAudioClient 回退
        if (!TryInitAutoConvert())
        {
            AudioInterop.SafeRelease(_client);
            _client = ActivateClient();
            // 回退：混音格式 + 本类转换（不同采样率不支持）
            if (_mixRate != SampleRate)
                throw new InvalidOperationException(
                    $"AUTOCONVERTPCM 不可用且混音率 {_mixRate}Hz ≠ 流率 {SampleRate}Hz（不自行重采样）");
            _client.Initialize(
                AudioInterop.AudclntShareModeShared, 0, BufferDurationHns, 0, _mixFormatPtr, IntPtr.Zero);
            _autoConvert = false;
            _initializedRate = _mixRate;
        }

        _client.GetBufferSize(out _bufferFrames);
        if (_bufferFrames == 0) throw new InvalidOperationException("渲染缓冲帧数为 0");

        var iidRender = typeof(IAudioRenderClient).GUID;
        _client.GetService(ref iidRender, out var renderPtr);
        if (renderPtr == IntPtr.Zero) throw new InvalidOperationException("IAudioRenderClient 获取失败");
        try
        {
            _render = (IAudioRenderClient)Marshal.GetObjectForIUnknown(renderPtr);
        }
        finally
        {
            Marshal.Release(renderPtr);
        }

        Log.Info($"WASAPI 渲染就绪: {SampleRate}Hz {Channels}ch → 混音 {MixFormatDescription} " +
                 $"缓冲 {_bufferFrames}帧({_bufferFrames * 1000L / _initializedRate}ms) " +
                 $"{( _autoConvert ? "AUTOCONVERTPCM" : "本类转换")}");
    }

    private IAudioClient ActivateClient()
    {
        var iidAudioClient = typeof(IAudioClient).GUID;
        _device!.Activate(ref iidAudioClient, EndpointConsts.ClsctxAll, IntPtr.Zero, out var clientPtr);
        try
        {
            return (IAudioClient)Marshal.GetObjectForIUnknown(clientPtr);
        }
        finally
        {
            Marshal.Release(clientPtr);
        }
    }

    private bool TryInitAutoConvert()
    {
        var fmt = new WaveFormatEx
        {
            FormatTag = AudioInterop.WaveFormatPcm,
            Channels = (ushort)Channels,
            SamplesPerSec = (uint)SampleRate,
            AvgBytesPerSec = (uint)(SampleRate * 2 * Channels),
            BlockAlign = (ushort)(2 * Channels),
            BitsPerSample = 16,
            ExtraSize = 0,
        };
        _srcFormatPtr = Marshal.AllocHGlobal(Marshal.SizeOf<WaveFormatEx>());
        Marshal.StructureToPtr(fmt, _srcFormatPtr, false);
        try
        {
            _client!.Initialize(
                AudioInterop.AudclntShareModeShared,
                AudioInterop.AudclntStreamFlagsAutoConvertPcm | AudioInterop.AudclntStreamFlagsSrcDefaultQuality,
                BufferDurationHns, 0, _srcFormatPtr, IntPtr.Zero);
            _autoConvert = true;
            _initializedRate = SampleRate;
            return true;
        }
        catch (COMException ex)
        {
            Log.Warn($"AUTOCONVERTPCM 初始化失败（0x{ex.HResult:X8}），回退混音格式转换: {ex.Message}");
            Marshal.FreeHGlobal(_srcFormatPtr);
            _srcFormatPtr = IntPtr.Zero;
            return false;
        }
    }

    private void ParseMixFormat()
    {
        var baseFmt = Marshal.PtrToStructure<WaveFormatEx>(_mixFormatPtr);
        _mixRate = (int)baseFmt.SamplesPerSec;
        _mixChannels = baseFmt.Channels;
        _mixBits = baseFmt.BitsPerSample;
        _mixIsFloat = baseFmt.FormatTag == 3; // WAVE_FORMAT_IEEE_FLOAT
        if (baseFmt.FormatTag == AudioInterop.WaveFormatExtensible && baseFmt.ExtraSize >= 22)
        {
            var ext = Marshal.PtrToStructure<WaveFormatExtensible>(_mixFormatPtr);
            _mixIsFloat = ext.SubFormat == AudioInterop.KsDataFormatSubTypeIeeeFloat;
            var isPcm = ext.SubFormat == AudioInterop.KsDataFormatSubTypePcm;
            if (!_mixIsFloat && !isPcm)
                throw new InvalidOperationException($"端点混音格式不支持: SubFormat={ext.SubFormat}");
        }
        else if (baseFmt.FormatTag != AudioInterop.WaveFormatPcm && !_mixIsFloat)
        {
            throw new InvalidOperationException($"端点混音格式不支持: FormatTag=0x{baseFmt.FormatTag:X4}");
        }
    }

    /// <summary>启动渲染（初始化完成后调用一次）。</summary>
    public void Start()
    {
        if (_started) return;
        _client!.Start();
        _started = true;
    }

    /// <summary>
    /// 写入 PCM16 单声道帧（源格式）。返回实际写入帧数（受端点缓冲可写空间限制；未写入部分
    /// 由调用方保留到下一轮，绝不阻塞）。
    /// </summary>
    public int Write(short[] pcm, int frames, int offset = 0)
    {
        var client = _client ?? throw new ObjectDisposedException(nameof(WasapiRenderClient));
        var render = _render ?? throw new ObjectDisposedException(nameof(WasapiRenderClient));
        var written = 0;
        while (written < frames)
        {
            client.GetCurrentPadding(out var padding);
            var writable = (int)(_bufferFrames - Math.Min(padding, _bufferFrames));
            if (writable <= 0) break;
            var n = Math.Min(writable, frames - written);

            render.GetBuffer((uint)n, out var dst);
            if (dst == IntPtr.Zero) break;
            try
            {
                WriteFrames(dst, pcm, offset + written, n);
            }
            finally
            {
                render.ReleaseBuffer((uint)n, 0);
            }
            written += n;
        }
        return written;
    }

    /// <summary>写入静音帧（欠载兜底；不占数据队列）。</summary>
    public int WriteSilence(int frames)
    {
        var client = _client ?? throw new ObjectDisposedException(nameof(WasapiRenderClient));
        var render = _render ?? throw new ObjectDisposedException(nameof(WasapiRenderClient));
        client.GetCurrentPadding(out var padding);
        var writable = (int)(_bufferFrames - Math.Min(padding, _bufferFrames));
        var n = Math.Min(writable, frames);
        if (n <= 0) return 0;
        render.GetBuffer((uint)n, out var dst);
        if (dst == IntPtr.Zero) return 0;
        var bytes = n * BytesPerInitializedFrame();
        for (var i = 0; i < bytes; i++) Marshal.WriteByte(dst, i, 0);
        render.ReleaseBuffer((uint)n, AudioInterop.AudclntBufferFlagsSilent);
        return n;
    }

    private int BytesPerInitializedFrame() =>
        _autoConvert ? 2 * Channels : _mixChannels * (_mixBits / 8);

    private void WriteFrames(IntPtr dst, short[] pcm, int offset, int frames)
    {
        if (_autoConvert)
        {
            // 源格式 = PCM16 交错（当前单声道）
            Marshal.Copy(pcm, offset, dst, frames * Channels);
            return;
        }

        // 回退路径：mono PCM16 → 混音格式（同采样率，已校验）
        if (_mixIsFloat)
        {
            var dstFloats = frames * _mixChannels;
            var buf = new float[dstFloats];
            for (var i = 0; i < frames; i++)
            {
                var v = pcm[offset + i] / 32768f;
                for (var c = 0; c < _mixChannels; c++) buf[i * _mixChannels + c] = v;
            }
            Marshal.Copy(buf, 0, dst, dstFloats);
        }
        else if (_mixBits == 16)
        {
            var dstShorts = frames * _mixChannels;
            var buf = new short[dstShorts];
            for (var i = 0; i < frames; i++)
            {
                var v = pcm[offset + i];
                for (var c = 0; c < _mixChannels; c++) buf[i * _mixChannels + c] = v;
            }
            Marshal.Copy(buf, 0, dst, dstShorts);
        }
        else
        {
            throw new InvalidOperationException($"不支持的混音位深: {_mixBits}");
        }
    }

    public void Dispose()
    {
        if (_started)
        {
            try { _client?.Stop(); } catch (Exception) { /* 已停/已释放 */ }
            _started = false;
        }
        AudioInterop.SafeRelease(_render);
        AudioInterop.SafeRelease(_client);
        AudioInterop.SafeRelease(_device);
        AudioInterop.SafeRelease(_enumerator);
        if (_srcFormatPtr != IntPtr.Zero)
        {
            Marshal.FreeHGlobal(_srcFormatPtr);
            _srcFormatPtr = IntPtr.Zero;
        }
        if (_mixFormatPtr != IntPtr.Zero)
        {
            Marshal.FreeCoTaskMem(_mixFormatPtr);
            _mixFormatPtr = IntPtr.Zero;
        }
    }
}