using System.Runtime.InteropServices;

namespace SimpleTouch.Platform.Windows.Audio;

/// <summary>
/// WASAPI loopback 采集（共享模式混音）。
/// 默认端点（endpointId=null）= 镜像模式：采集系统默认渲染端点，本机扬声器照常出声；
/// 指定端点（驱动模式）= 采集被接管的虚拟声卡（0.28.0；Phase 0 探针实证虚拟端点 loopback 有数据）。
/// 轮询驱动（loopback 事件驱动在部分 Windows 版本不触发信号——按 §5 已知坑选轮询），
/// DrainInto 由流送循环按实时节拍调用，把可用包转成 int16 PCM 推入环形缓冲。
/// 支持 float32 / int16 / extensible 混音格式（典型=float32 extensible）。
/// </summary>
internal sealed class WasapiLoopbackCapture : IDisposable
{
    public int SampleRate { get; }
    public int Channels { get; }

    private const long BufferDurationHns = 2_000_000; // 200ms（100ns 单位）

    private readonly IMMDeviceEnumerator _enumerator;
    private readonly IMMDevice _device;
    private readonly IAudioClient _client;
    private readonly IAudioCaptureClient _capture;
    private readonly IntPtr _formatPtr;
    private readonly bool _sourceIsFloat;
    private bool _started;

    /// <param name="endpointId">null = 系统默认渲染端点（镜像模式）；非 null = 指定端点（驱动模式）。</param>
    public WasapiLoopbackCapture(string? endpointId = null)
    {
        AudioInterop.CoInitializeExQuiet();
        _enumerator = (IMMDeviceEnumerator)new MMDeviceEnumeratorComClass();
        if (string.IsNullOrWhiteSpace(endpointId))
        {
            _enumerator.GetDefaultAudioEndpoint(AudioInterop.EDataRender, AudioInterop.RoleConsole, out _device);
        }
        else
        {
            _enumerator.GetDevice(endpointId, out _device);
            if (_device is null)
                throw new InvalidOperationException($"指定的音频端点不存在: {endpointId}");
        }

        var iidAudioClient = typeof(IAudioClient).GUID;
        _device.Activate(ref iidAudioClient, 0x17 /* CLSCTX_ALL */, IntPtr.Zero, out var clientPtr);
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

        var isFloat = baseFmt.FormatTag == 3; // WAVE_FORMAT_IEEE_FLOAT
        if (baseFmt.FormatTag == AudioInterop.WaveFormatExtensible && baseFmt.ExtraSize >= 22)
        {
            var ext = Marshal.PtrToStructure<WaveFormatExtensible>(_formatPtr);
            isFloat = ext.SubFormat == AudioInterop.KsDataFormatSubTypeIeeeFloat;
            var isPcm = ext.SubFormat == AudioInterop.KsDataFormatSubTypePcm;
            if (!isFloat && !isPcm)
                throw new InvalidOperationException($"默认端点混音格式不支持: SubFormat={ext.SubFormat}");
        }
        else if (baseFmt.FormatTag != AudioInterop.WaveFormatPcm && baseFmt.FormatTag != 3)
        {
            throw new InvalidOperationException($"默认端点混音格式不支持: FormatTag=0x{baseFmt.FormatTag:X4}");
        }
        _sourceIsFloat = isFloat;

        _client.Initialize(
            AudioInterop.AudclntShareModeShared,
            AudioInterop.AudclntStreamFlagsLoopback,
            BufferDurationHns,
            0, // 共享+非事件驱动：periodicity 恒 0
            _formatPtr,
            IntPtr.Zero);

        var iidCapture = typeof(IAudioCaptureClient).GUID;
        _client.GetService(ref iidCapture, out var capturePtr);
        try
        {
            _capture = (IAudioCaptureClient)Marshal.GetObjectForIUnknown(capturePtr);
        }
        finally
        {
            Marshal.Release(capturePtr);
        }
    }

    public void Start()
    {
        _client.Start();
        _started = true;
    }

    /// <summary>取走当前所有可用包→int16 PCM 推入环形缓冲（非阻塞；包空即返回）。</summary>
    public void DrainInto(PcmRing ring)
    {
        while (true)
        {
            _capture.GetNextPacketSize(out var packetFrames);
            if (packetFrames == 0) return;

            _capture.GetBuffer(out var data, out var frames, out var flags, out _, out _);
            try
            {
                var total = (int)frames * Channels;
                if ((flags & AudioInterop.AudclntBufferFlagsSilent) != 0 || data == IntPtr.Zero)
                {
                    // SILENT 包=整段零（切静音时端点可能以此标记）
                    var zeros = new short[total];
                    ring.Push(zeros, total);
                }
                else if (_sourceIsFloat)
                {
                    var floats = new float[total];
                    Marshal.Copy(data, floats, 0, total);
                    var pcm = new short[total];
                    for (var i = 0; i < total; i++)
                    {
                        // float32 [-1,1] → int16，clamp 防超界削波
                        var v = (int)Math.Round(floats[i] * 32767f);
                        pcm[i] = (short)Math.Clamp(v, short.MinValue, short.MaxValue);
                    }
                    ring.Push(pcm, total);
                }
                else
                {
                    var pcm = new short[total];
                    Marshal.Copy(data, pcm, 0, total);
                    ring.Push(pcm, total);
                }
            }
            finally
            {
                _capture.ReleaseBuffer(frames);
            }
        }
    }

    public void Dispose()
    {
        try
        {
            if (_started) _client.Stop();
        }
        catch
        {
            // 端点已失效等：忽略
        }

        AudioInterop.SafeRelease(_capture);
        AudioInterop.SafeRelease(_client);
        AudioInterop.SafeRelease(_device);
        AudioInterop.SafeRelease(_enumerator);
        if (_formatPtr != IntPtr.Zero) Marshal.FreeCoTaskMem(_formatPtr);
    }
}
