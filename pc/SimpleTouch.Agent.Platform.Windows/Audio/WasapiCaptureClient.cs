using System.Runtime.InteropServices;
using SimpleTouch.Core;

namespace SimpleTouch.Platform.Windows.Audio;

/// <summary>
/// 0.33.0 麦克风诊断/验收工具用：WASAPI 共享模式**普通采集**客户端（非 loopback）。
/// 用于 CLI <c>--mic-record</c> 与 Phase 0 探针从虚拟声卡录音端点（CABLE Output）取音，
/// 证明「手机 PCM → CABLE Input 写入 → CABLE Output 被应用读取」闭环。
/// 仅支持 float32 / PCM16 混音格式（虚拟声卡均为其一）；输出统一 PCM16 交错。
/// </summary>
internal sealed class WasapiCaptureClient : IDisposable
{
    private const long BufferDurationHns = 2_000_000;

    private IMMDeviceEnumerator? _enumerator;
    private IMMDevice? _device;
    private IAudioClient? _client;
    private IAudioCaptureClient? _capture;
    private IntPtr _formatPtr;
    private bool _srcIsFloat;
    private bool _started;

    public int SampleRate { get; private set; }
    public int Channels { get; private set; }
    public int BitsPerSample { get; private set; }

    public WasapiCaptureClient(string endpointId)
    {
        if (string.IsNullOrWhiteSpace(endpointId))
            throw new ArgumentException("录音端点 id 为空", nameof(endpointId));
        AudioInterop.CoInitializeExQuiet();
        _enumerator = (IMMDeviceEnumerator)new MMDeviceEnumeratorComClass();
        _enumerator.GetDevice(endpointId, out _device);
        if (_device is null) throw new InvalidOperationException($"音频录音端点不存在: {endpointId}");

        var iidAudioClient = typeof(IAudioClient).GUID;
        _device.Activate(ref iidAudioClient, EndpointConsts.ClsctxAll, IntPtr.Zero, out var clientPtr);
        try
        {
            _client = (IAudioClient)Marshal.GetObjectForIUnknown(clientPtr);
        }
        finally
        {
            Marshal.Release(clientPtr);
        }

        _client.GetMixFormat(out _formatPtr);
        var baseFmt = Marshal.PtrToStructure<WaveFormatEx>(_formatPtr);
        SampleRate = (int)baseFmt.SamplesPerSec;
        Channels = baseFmt.Channels;
        BitsPerSample = baseFmt.BitsPerSample;
        _srcIsFloat = baseFmt.FormatTag == 3;
        if (baseFmt.FormatTag == AudioInterop.WaveFormatExtensible && baseFmt.ExtraSize >= 22)
        {
            var ext = Marshal.PtrToStructure<WaveFormatExtensible>(_formatPtr);
            _srcIsFloat = ext.SubFormat == AudioInterop.KsDataFormatSubTypeIeeeFloat;
            var isPcm = ext.SubFormat == AudioInterop.KsDataFormatSubTypePcm;
            if (!_srcIsFloat && !isPcm)
                throw new InvalidOperationException($"录音端点混音格式不支持: SubFormat={ext.SubFormat}");
        }
        else if (baseFmt.FormatTag != AudioInterop.WaveFormatPcm && !_srcIsFloat)
        {
            throw new InvalidOperationException($"录音端点混音格式不支持: FormatTag=0x{baseFmt.FormatTag:X4}");
        }

        _client.Initialize(
            AudioInterop.AudclntShareModeShared, 0, BufferDurationHns, 0, _formatPtr, IntPtr.Zero);

        var iidCapture = typeof(IAudioCaptureClient).GUID;
        _client.GetService(ref iidCapture, out var capturePtr);
        if (capturePtr == IntPtr.Zero) throw new InvalidOperationException("IAudioCaptureClient 获取失败");
        try
        {
            _capture = (IAudioCaptureClient)Marshal.GetObjectForIUnknown(capturePtr);
        }
        finally
        {
            Marshal.Release(capturePtr);
        }

        Log.Info($"WASAPI 录音就绪: {SampleRate}Hz {Channels}ch {BitsPerSample}bit {(_srcIsFloat ? "float" : "pcm")}");
    }

    public void Start()
    {
        if (_started) return;
        _client!.Start();
        _started = true;
    }

    /// <summary>读取当前可用帧（PCM16 交错）；无数据返回 0。dst 容量不足时丢弃整包并返回 -1。</summary>
    public int Read(short[] dst, int maxFrames)
    {
        var capture = _capture ?? throw new ObjectDisposedException(nameof(WasapiCaptureClient));
        capture.GetNextPacketSize(out var frames);
        if (frames == 0) return 0;
        if (frames > maxFrames)
        {
            // 容量不足：整包必须释放（GetBuffer/ReleaseBuffer 严格配对）
            capture.GetBuffer(out _, out frames, out _, out _, out _);
            capture.ReleaseBuffer(frames);
            return -1;
        }

        capture.GetBuffer(out var data, out frames, out _, out _, out _);
        try
        {
            var samples = (int)frames * Channels;
            if (_srcIsFloat)
            {
                var raw = new float[samples];
                Marshal.Copy(data, raw, 0, samples);
                for (var i = 0; i < samples; i++)
                {
                    var v = raw[i] * 32767f;
                    dst[i] = (short)Math.Clamp((int)MathF.Round(v), short.MinValue, short.MaxValue);
                }
            }
            else
            {
                Marshal.Copy(data, dst, 0, samples);
            }
            return (int)frames;
        }
        finally
        {
            capture.ReleaseBuffer(frames);
        }
    }

    public void Dispose()
    {
        if (_started)
        {
            try { _client?.Stop(); } catch (Exception) { /* 已停/已释放 */ }
            _started = false;
        }
        AudioInterop.SafeRelease(_capture);
        AudioInterop.SafeRelease(_client);
        AudioInterop.SafeRelease(_device);
        AudioInterop.SafeRelease(_enumerator);
        if (_formatPtr != IntPtr.Zero)
        {
            Marshal.FreeCoTaskMem(_formatPtr);
            _formatPtr = IntPtr.Zero;
        }
    }
}