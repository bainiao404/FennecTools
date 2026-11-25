using System.Runtime.InteropServices;

namespace SimpleTouch.Platform.Windows.Audio;

/// <summary>
/// 0.26.0 音频镜像 COM 互操作声明（WASAPI + Media Foundation，零外部 NuGet）。
/// 全部 IID/CLSID/GUID/枚举值/结构体布局均从本机 Windows SDK 头文件提取核对
/// （um/Mfobjects.h、um/Mftransform.h、um/mfapi.h、um/Audioclient.h、um/mmdeviceapi.h、
/// um/AudioSessionTypes.h、shared/mmreg.h）——经验 #54③：凭记忆写 GUID 必错。
/// 未使用的 vtable 槽位以占位签名声明（仅保序，从不调用）。
/// </summary>
internal static class AudioInterop
{
    // ---- 帧参数 ----
    /// <summary>AAC-LC 单帧样本数（1024，所有采样率恒定）。</summary>
    public const int AacFrameSamples = 1024;

    // ---- MF 版本与标志（mfapi.h）----
    public const uint MfVersion = 0x00020070; // MF_SDK_VERSION 0x0002 << 16 | MF_API_VERSION 0x0070
    public const uint MfStartupNoSocket = 0x1; // MFSTARTUP_LITE/MFSTARTUP_NOSOCKET
    public const uint MfStartupFull = 0x0; // MFSTARTUP_FULL

    // ---- MFT 枚举（mfapi.h _MFT_ENUM_FLAG）----
    public const uint MftEnumFlagAll = 0x0000003F; // SYNCMFT|ASYNCMFT|HARDWARE|FIELDOFUSE|LOCALMFT|TRANSCODE_ONLY
    /// <summary>仅同步软件 MFT（微软 AAC 编码器为同步型；async 硬件 MFT 在本管线不可用）。</summary>
    public const uint MftEnumFlagSyncOnly = 0x00000011; // SYNCMFT|LOCALMFT

    // ---- MFT 消息（mftransform.h _MFT_MESSAGE_TYPE）----
    public const uint MftMessageNotifyBeginStreaming = 0x10000000;
    public const uint MftMessageNotifyStartOfStream = 0x10000003;

    // ---- MFT 错误码（Mferror.h）----
    public const int MfETransformNeedMoreInput = unchecked((int)0xC00D6D72);
    public const int MfETransformStreamChange = unchecked((int)0xC00D6D61);

    // ---- MFT 输出流标志（mftransform.h）----
    public const uint MftOutputStreamProvidesSamples = 0x100;

    // ---- WASAPI（AudioSessionTypes.h / Audioclient.h）----
    public const uint AudclntShareModeShared = 0;
    public const uint AudclntStreamFlagsLoopback = 0x00020000;
    public const uint AudclntStreamFlagsSrcDefaultQuality = 0x08000000;
    public const uint AudclntStreamFlagsAutoConvertPcm = 0x80000000;
    public const uint AudclntBufferFlagsSilent = 0x2;
    public const uint EDataRender = 0; // EData.eRender
    public const uint EDataCapture = 1; // EData.eCapture
    public const uint RoleConsole = 0; // ERole.eConsole

    // ---- WAVE 格式（mmreg.h）----
    public const ushort WaveFormatPcm = 0x0001;
    public const ushort WaveFormatExtensible = 0xFFFE;
    public const ushort WaveFormatMpegHeAac = 0x1610;

    // ---- GUID（mfapi.h / Mfobjects.h / Mftransform.h）----
    public static readonly Guid MftCategoryAudioEncoder = new("91c64bd0-f91e-4d8c-9276-db248279d975"); // MFT_CATEGORY_AUDIO_ENCODER
    public static readonly Guid MftCategoryAudioDecoder = new("9ea73fb4-ef7a-4559-8d5d-719d8f0426c7"); // MFT_CATEGORY_AUDIO_DECODER
    public static readonly Guid MfMediaTypeAudio = new("73647561-0000-0010-8000-00AA00389B71"); // MFMediaType_Audio
    public static readonly Guid MfAudioFormatPcm = new("00000001-0000-0010-8000-00AA00389B71"); // MFAudioFormat_PCM (DEFINE_MEDIATYPE_GUID × WAVE_FORMAT_PCM)
    public static readonly Guid MfAudioFormatFloat = new("00000003-0000-0010-8000-00AA00389B71"); // MFAudioFormat_Float
    public static readonly Guid MfAudioFormatAac = new("00001610-0000-0010-8000-00AA00389B71"); // MFAudioFormat_AAC (DEFINE_MEDIATYPE_GUID × WAVE_FORMAT_MPEG_HEAAC)

    // MF 属性 GUID（mfapi.h DEFINE_GUID）
    public static readonly Guid MfMtMajorType = new("48eba18e-f8c9-4687-bf11-0a74c9f96a8f");
    public static readonly Guid MfMtSubtype = new("f7e34c9a-42e8-4714-b74b-cb29d72c35e5");
    public static readonly Guid MfMtAudioSamplesPerSecond = new("5faeeae7-0290-4c31-9e8a-c534f68d9dba");
    public static readonly Guid MfMtAudioNumChannels = new("37e48bf5-645e-4c5b-89de-ada9e29b696a");
    public static readonly Guid MfMtAudioBitsPerSample = new("f2deb57f-40fa-4764-aa33-ed4f2d1ff669");
    public static readonly Guid MfMtAudioAvgBytesPerSecond = new("1aab75c8-cfef-451c-ab95-ac034b8e1731");
    public static readonly Guid MfMtAudioBlockAlignment = new("322de230-9eeb-43bd-ab7a-ff412251541d"); // MF_MT_AUDIO_BLOCK_ALIGNMENT
    public static readonly Guid MfMtAacPayloadType = new("bfbabe79-7434-4d1c-94f0-72a3b9e17188"); // MF_MT_AAC_PAYLOAD_TYPE（0=raw AAC 无 ADTS）
    public static readonly Guid MfMtUserData = new("b6bc765f-4c3b-40a4-bd51-2535b66fe09d"); // MF_MT_USER_DATA（AAC: 12B HEAACWAVEINFO 后缀 + ASC）

    /// <summary>
    /// MFT_TRANSFORM_CLSID_Attribute（SDK 22621 头无此 GUID；从本机 MF 运行时激活对象属性枚举实证推导——
    /// MFT 激活对象唯一的 VT_CLSID 属性键，值为待创建 MFT 的 CLSID；用 GetGUID 读取后 CoCreateInstance 激活）。
    /// </summary>
    public static readonly Guid MftTransformClsidAttribute = new("6821c42b-65a4-4e82-99bc-9a88205ecd0c");

    // WASAPI 接口/类 GUID（mmdeviceapi.h / Audioclient.h）
    public static readonly Guid ClsidMmDeviceEnumerator = new("BCDE0395-E52F-467C-8E3D-C4579291692E");
    public static readonly Guid IidImfTransform = new("bf94c121-5b05-4e6f-8000-ba598961414d");

    // KSDATAFORMAT_SUBTYPE_*（ksmedia.h，混音格式判定用；GUID 前 4 字节=FourCC）
    public static readonly Guid KsDataFormatSubTypePcm = new("00000001-0000-0010-8000-00AA00389B71");
    public static readonly Guid KsDataFormatSubTypeIeeeFloat = new("00000003-0000-0010-8000-00AA00389B71");

    // ---- COM 初始化 ----
    private const uint CoinitMultithreaded = 0x0;
    private const int RpcEChangedMode = unchecked((int)0x80010106);

    /// <summary>流送线程 COM 初始化（MTA；已是 MTA 时静默）。</summary>
    public static void CoInitializeExQuiet()
    {
        var hr = CoInitializeEx(IntPtr.Zero, CoinitMultithreaded);
        if (hr != 0 && hr != RpcEChangedMode) CheckHr(hr);
    }

    public static void CheckHr(int hr) => Marshal.ThrowExceptionForHR(hr);

    /// <summary>安全释放 RCW 引用（静默）。</summary>
    public static void SafeRelease(object? rcw)
    {
        if (rcw is null) return;
        try
        {
            Marshal.FinalReleaseComObject(rcw);
        }
        catch
        {
            // 已释放/非 RCW：忽略
        }
    }

    // ---- mfplat.dll 导出 ----

    [DllImport("mfplat.dll")]
    public static extern int MFStartup(uint version, uint flags);

    [DllImport("mfplat.dll")]
    public static extern int MFShutdown();

    [DllImport("mfplat.dll", PreserveSig = false)]
    public static extern void MFCreateMediaType(out IMFMediaType mediaType);

    [DllImport("mfplat.dll", PreserveSig = false)]
    public static extern void MFCreateSample(out IMFSample sample);

    [DllImport("mfplat.dll", PreserveSig = false)]
    public static extern void MFCreateMemoryBuffer(uint cbMaxSize, out IMFMediaBuffer buffer);

    /// <summary>MFT 枚举（MFTEnumEx；pppMFTActivate=IMFActivate*[]）。</summary>
    [DllImport("mfplat.dll")]
    public static extern int MFTEnumEx(
        Guid guidCategory, uint flags,
        IntPtr inputType, IntPtr outputType,
        out IntPtr pppMFTActivate, out uint numMFTActivate);

    [DllImport("ole32.dll")]
    public static extern int CoInitializeEx(IntPtr reserved, uint coInit);

    /// <summary>PROPVARIANT 释放（propsys/ole32；读取 VT_LPWSTR 等需配平）。</summary>
    [DllImport("ole32.dll")]
    public static extern int PropVariantClear(IntPtr pv);

    /// <summary>CoCreateInstance（CLSID→COM 对象；PreserveSig=false 失败抛 COMException）。</summary>
    [DllImport("ole32.dll", PreserveSig = false)]
    public static extern void CoCreateInstance(ref Guid rclsid, IntPtr pUnkOuter, uint dwClsContext, ref Guid riid, [MarshalAs(UnmanagedType.IUnknown)] out object ppv);
}

// ---------- Media Foundation COM 接口（方法序 = 本机 SDK idl）----------

/// <summary>IMFAttributes（Mfobjects.idl，30 方法；IID=2cd2d921-c447-44a7-a13c-4adabfc247e3）。</summary>
[ComImport, Guid("2cd2d921-c447-44a7-a13c-4adabfc247e3"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
internal interface IMFAttributes
{
    void GetItem(ref Guid key, IntPtr value);
    void GetItemType(ref Guid key, out int type);
    void CompareItem(ref Guid key, IntPtr value, out int result);
    void Compare(IMFAttributes theirs, int matchType, out int result);
    void GetUINT32(ref Guid key, out uint value);
    void GetUINT64(ref Guid key, out ulong value);
    void GetDouble(ref Guid key, out double value);
    void GetGUID(ref Guid key, out Guid value);
    void GetStringLength(ref Guid key, out uint length);
    void GetString(ref Guid key, IntPtr buffer, uint bufferLen, out uint written);
    void GetAllocatedString(ref Guid key, out IntPtr str, out uint length);
    void GetBlobSize(ref Guid key, out uint size);
    void GetBlob(ref Guid key, IntPtr buffer, uint bufferSize, out uint copied);
    void GetAllocatedBlob(ref Guid key, out IntPtr buffer, out uint size);
    void GetUnknown(ref Guid key, ref Guid iid, out IntPtr unknown);
    void SetItem(ref Guid key, IntPtr value);
    void DeleteItem(ref Guid key);
    void DeleteAllItems();
    void SetUINT32(ref Guid key, uint value);
    void SetUINT64(ref Guid key, ulong value);
    void SetDouble(ref Guid key, double value);
    void SetGUID(ref Guid key, ref Guid value);
    void SetString(ref Guid key, [MarshalAs(UnmanagedType.LPWStr)] string value);
    void SetBlob(ref Guid key, IntPtr buffer, uint size);
    void SetUnknown(ref Guid key, [MarshalAs(UnmanagedType.IUnknown)] object unknown);
    void LockStore();
    void UnlockStore();
    void GetCount(out uint count);
    void GetItemByIndex(uint index, out Guid key, IntPtr value);
    void CopyAllItems(IMFAttributes target);
}

/// <summary>IMFMediaBuffer（Mfobjects.idl，5 方法；IID=045FA593-8799-42b8-BC8D-8968C6453507）。</summary>
[ComImport, Guid("045FA593-8799-42b8-BC8D-8968C6453507"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
internal interface IMFMediaBuffer
{
    void Lock(out IntPtr data, out uint maxLength, out uint currentLength);
    void Unlock();
    void GetCurrentLength(out uint length);
    void SetCurrentLength(uint length);
    void GetMaxLength(out uint length);
}

/// <summary>
/// IMFSample（IID=c40a00f2-b93a-4d80-ae8c-5a1c634f58e4）——平铺全布局声明：30 IMFAttributes 占位 +
/// 14 自有方法（Mfobjects.idl 序）。
/// ⚠️ .NET CLR 的 ComImport vtable = 隐式 IUnknown（3 槽）+ 接口自身声明的方法，接口继承不参与槽位
/// 布局（经验 #56）：继承式声明的自有方法落在槽 3..（原生槽 3..32 是属性区 → AddBuffer 实测落到
/// GetString 系槽位 → 恒 MF_E_ATTRIBUTENOTFOUND）；而继承自基接口的方法经 QI 出的基接口指针派发
/// 不受影响。故派生接口必须把基方法声明为占位（不可继承、也不可显式声明 IUnknown 占位——那会被
/// 当作自有方法再后移 3 槽）。占位方法从不调用；sample 的属性访问经 IMFAttributes 接口。
/// </summary>
[ComImport, Guid("c40a00f2-b93a-4d80-ae8c-5a1c634f58e4"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
internal interface IMFSample
{
    // IMFAttributes ×30 占位（槽 3..32，保序，从不调用）
    void A0(IntPtr a); void A1(IntPtr a); void A2(IntPtr a); void A3(IntPtr a); void A4(IntPtr a);
    void A5(IntPtr a); void A6(IntPtr a); void A7(IntPtr a); void A8(IntPtr a); void A9(IntPtr a);
    void A10(IntPtr a); void A11(IntPtr a); void A12(IntPtr a); void A13(IntPtr a); void A14(IntPtr a);
    void A15(IntPtr a); void A16(IntPtr a); void A17(IntPtr a); void A18(IntPtr a); void A19(IntPtr a);
    void A20(IntPtr a); void A21(IntPtr a); void A22(IntPtr a); void A23(IntPtr a); void A24(IntPtr a);
    void A25(IntPtr a); void A26(IntPtr a); void A27(IntPtr a); void A28(IntPtr a); void A29(IntPtr a);
    // IMFSample 自有 ×14（槽 33..46，Mfobjects.idl 序）
    void GetSampleFlags(out uint flags);
    void SetSampleFlags(uint flags);
    void GetSampleTime(out long time); // 100ns 单位
    void SetSampleTime(long time);
    void GetSampleDuration(out long duration);
    void SetSampleDuration(long duration);
    void GetBufferCount(out uint count);
    void GetBufferByIndex(uint index, out IMFMediaBuffer buffer);
    void ConvertToContiguousBuffer(out IMFMediaBuffer buffer);
    void AddBuffer(IMFMediaBuffer buffer);
    void RemoveBufferByIndex(uint index);
    void RemoveAllBuffers();
    void GetTotalLength(out uint length);
    void CopyToBuffer(IMFMediaBuffer buffer);
}

/// <summary>IMFMediaType（Mfobjects.idl，继承 IMFAttributes + 5 方法；IID=44ae0fa8-ea31-4109-8d2e-4cae4997c555）。</summary>
[ComImport, Guid("44ae0fa8-ea31-4109-8d2e-4cae4997c555"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
internal interface IMFMediaType : IMFAttributes
{
    void GetMajorType(out Guid type);
    void IsCompressedFormat(out int compressed);
    void IsEqual(IMFMediaType other, out int flags);
    void GetRepresentation(int representation, out IntPtr representationPtr);
    void FreeRepresentation(int representation, IntPtr representationPtr);
}

/// <summary>IMFActivate（Mfobjects.idl，继承 IMFAttributes + 3 方法；IID=7FEE9E9A-4A89-47a6-899C-B6A53A70FB67）。</summary>
[ComImport, Guid("7FEE9E9A-4A89-47a6-899C-B6A53A70FB67"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
internal interface IMFActivate : IMFAttributes
{
    void ActivateObject(ref Guid iid, out IntPtr obj);
    void ShutdownObject();
    void DetachObject();
}

/// <summary>IMFTransform（Mftransform.idl，23 方法序；IID=bf94c121-5b05-4e6f-8000-ba598961414d）。</summary>
[ComImport, Guid("bf94c121-5b05-4e6f-8000-ba598961414d"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
internal interface IMFTransform
{
    void GetStreamLimits(out uint inputMinimum, out uint inputMaximum, out uint outputMinimum, out uint outputMaximum);
    void GetStreamCount(out uint inputStreams, out uint outputStreams);
    void GetStreamIDs(uint inputIdArraySize, IntPtr inputIds, uint outputIdArraySize, IntPtr outputIds);
    void GetInputStreamInfo(uint streamId, IntPtr info);
    void GetOutputStreamInfo(uint streamId, out MftOutputStreamInfo info);
    void GetAttributes(out IntPtr attributes);
    void GetInputStreamAttributes(uint streamId, out IntPtr attributes);
    void GetOutputStreamAttributes(uint streamId, out IntPtr attributes);
    void DeleteInputStream(uint streamId);
    void AddInputStreams(uint streams, IntPtr streamIds);
    void GetInputAvailableType(uint streamId, uint typeIndex, out IMFMediaType type);
    void GetOutputAvailableType(uint streamId, uint typeIndex, out IMFMediaType type);
    [PreserveSig] int SetInputType(uint streamId, IMFMediaType? type, uint flags); // PreserveSig：MF_E_INVALIDMEDIATYPE 走重采样回退
    [PreserveSig] int SetOutputType(uint streamId, IMFMediaType? type, uint flags);
    void GetInputCurrentType(uint streamId, out IMFMediaType type);
    void GetOutputCurrentType(uint streamId, out IMFMediaType type);
    void GetInputStatus(uint streamId, out uint flags);
    void GetOutputStatus(out uint flags);
    void SetOutputBounds(long lowerBound, long upperBound);
    void ProcessEvent(uint streamId, IntPtr @event);
    void ProcessMessage(uint message, UIntPtr param);
    void ProcessInput(uint streamId, IMFSample sample, uint flags);
    // ⚠️ ComImport 接口方法的数组参数默认按 SAFEARRAY 编组（自定义结构体 SAFEARRAY 需 typelib →
    // 0x80131165 "Typelib export" 运行时炸）——必须显式 LPArray 直传元素指针（经验 #54① 同族默认值差异）
    [PreserveSig] int ProcessOutput(uint flags, uint outputBufferCount, [In, Out, MarshalAs(UnmanagedType.LPArray)] MftOutputDataBuffer[] outputSamples, out uint status);
}

/// <summary>MFT_OUTPUT_STREAM_INFO（mftransform.h；{dwFlags, cbSize, cbAlignment}）。</summary>
[StructLayout(LayoutKind.Sequential)]
internal struct MftOutputStreamInfo
{
    public uint Flags;
    public uint Size;
    public uint Alignment;
}

/// <summary>MFT_OUTPUT_DATA_BUFFER（mftransform.h；{dwStreamID, pSample, dwStatus, pEvents}，IntPtr 承载接口指针）。</summary>
[StructLayout(LayoutKind.Sequential)]
internal struct MftOutputDataBuffer
{
    public uint StreamId;
    public IntPtr Sample;
    public uint Status;
    public IntPtr Events;
}

// ---------- WASAPI COM 接口 ----------

/// <summary>IMMDevice（mmdeviceapi.idl，4 方法；IID=D666063F-1587-4E43-81F1-B948E807363F）。
/// GetId 用 IntPtr 出参 + PtrToStringUni（绕过 COM 字符串 marshal 的坑，经验 #54①）。</summary>
[ComImport, Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
internal interface IMMDevice
{
    void Activate(ref Guid iid, uint clsContext, IntPtr activationParams, out IntPtr iface);
    void OpenPropertyStore(uint access, out IntPtr propertyStore);
    void GetId(out IntPtr id);
    void GetState(out uint state);
}

/// <summary>IMMDeviceEnumerator（mmdeviceapi.idl，5 方法；IID=A95664D2-9614-4F35-A746-DE8DB63617E6）。</summary>
[ComImport, Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
internal interface IMMDeviceEnumerator
{
    void EnumAudioEndpoints(uint dataFlow, uint mask, out IntPtr collection);
    void GetDefaultAudioEndpoint(uint dataFlow, uint role, out IMMDevice device);
    void GetDevice([MarshalAs(UnmanagedType.LPWStr)] string id, out IMMDevice device);
    void RegisterEndpointNotificationCallback(IntPtr callback);
    void UnregisterEndpointNotificationCallback(IntPtr callback);
}

/// <summary>IMMDeviceEnumerator COM 类（CoCreateInstance 自动化；CLSID=BCDE0395-E52F-467C-8E3D-C4579291692E）。</summary>
[ComImport, Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")]
internal class MMDeviceEnumeratorComClass
{
}

/// <summary>IAudioClient（Audioclient.idl，12 方法；IID=1CB9AD4C-DBFA-4c32-B178-C2F568A703B2）。</summary>
[ComImport, Guid("1CB9AD4C-DBFA-4c32-B178-C2F568A703B2"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
internal interface IAudioClient
{
    void Initialize(uint shareMode, uint streamFlags, long bufferDuration, long periodicity, IntPtr format, IntPtr audioSessionGuid);
    void GetBufferSize(out uint bufferFrames);
    void GetStreamLatency(out long latency);
    void GetCurrentPadding(out uint padding);
    void IsFormatSupported(uint shareMode, IntPtr format, out IntPtr closestMatch);
    void GetMixFormat(out IntPtr format);
    void GetDevicePeriod(out long defaultPeriod, out long minimumPeriod);
    void Start();
    void Stop();
    void Reset();
    void SetEventHandle(IntPtr @event);
    void GetService(ref Guid iid, out IntPtr service);
}

/// <summary>IAudioCaptureClient（Audioclient.idl，3 方法；IID=C8ADBD64-E71E-48a0-A4DE-185C395CD317）。</summary>
[ComImport, Guid("C8ADBD64-E71E-48a0-A4DE-185C395CD317"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
internal interface IAudioCaptureClient
{
    void GetBuffer(out IntPtr data, out uint frames, out uint flags, out long devicePosition, out long qpcPosition);
    void ReleaseBuffer(uint frames);
    void GetNextPacketSize(out uint frames);
}

/// <summary>IAudioRenderClient（Audioclient.idl，2 方法；IID=F294ACFC-3146-4483-A7BF-ADDCA7C260E2）。
/// 0.33.0 麦克风输入：手机 PCM 渲染到虚拟声卡播放端点（CABLE Input）。</summary>
[ComImport, Guid("F294ACFC-3146-4483-A7BF-ADDCA7C260E2"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
internal interface IAudioRenderClient
{
    void GetBuffer(uint numFramesRequested, out IntPtr data);
    void ReleaseBuffer(uint numFramesWritten, uint flags);
}

// ---------- 端点枚举 / 默认设备切换（0.28.0 驱动模式） ----------

/// <summary>IMMDeviceCollection（mmdeviceapi.h，2 方法；IID=0BD7A1BE-7A1A-44DB-8397-CC5392387B5E）。</summary>
[ComImport, Guid("0BD7A1BE-7A1A-44DB-8397-CC5392387B5E"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
internal interface IMMDeviceCollection
{
    void GetCount(out uint devices);
    void Item(uint index, out IntPtr device);
}

/// <summary>IPropertyStore（propsys.h，5 方法；IID=886D8EEB-8CF2-4446-8D02-CDBA1DBDCF99）。
/// GetValue 出参用 IntPtr（PROPVARIANT 自带 union 布局，由调用方按 vt 解析并 PropVariantClear）。</summary>
[ComImport, Guid("886D8EEB-8CF2-4446-8D02-CDBA1DBDCF99"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
internal interface IPropertyStore
{
    void GetCount(out uint props);
    void GetAt(uint index, out PropertyKey key);
    void GetValue(ref PropertyKey key, IntPtr pv);
    void SetValue(ref PropertyKey key, IntPtr pv);
    void Commit();
}

/// <summary>PROPERTYKEY（propsys.h；{fmtid, pid}）。</summary>
[StructLayout(LayoutKind.Sequential)]
internal struct PropertyKey
{
    public Guid FormatId;
    public uint PropertyId;
}

/// <summary>IAudioEndpointVolume（endpointvolume.h，18 方法；IID=5CDF2C82-841E-4546-9722-0CF74078229A）。
/// 仅用 GetMute/GetMasterVolumeLevelScalar（驱动模式状态告警），其余占位保序。</summary>
[ComImport, Guid("5CDF2C82-841E-4546-9722-0CF74078229A"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
internal interface IAudioEndpointVolume
{
    void RegisterControlChangeNotify(IntPtr notify);          // 1
    void UnregisterControlChangeNotify(IntPtr notify);        // 2
    void GetChannelCount(out uint count);                     // 3
    void SetMasterVolumeLevel(float level, ref Guid context);  // 4
    void SetMasterVolumeLevelScalar(float level, ref Guid context); // 5
    void GetMasterVolumeLevel(out float level);               // 6
    void GetMasterVolumeLevelScalar(out float level);         // 7
    void SetChannelVolumeLevel(uint channel, float level, ref Guid context); // 8
    void SetChannelVolumeLevelScalar(uint channel, float level, ref Guid context); // 9
    void GetChannelVolumeLevel(uint channel, out float level); // 10
    void GetChannelVolumeLevelScalar(uint channel, out float level); // 11
    void SetMute([MarshalAs(UnmanagedType.Bool)] bool mute, ref Guid context); // 12
    void GetMute([MarshalAs(UnmanagedType.Bool)] out bool mute); // 13
    void GetVolumeStepInfo(out uint step, out uint stepCount);  // 14
    void VolumeStepUp(ref Guid context);                        // 15
    void VolumeStepDown(ref Guid context);                      // 16
    void QueryHardwareSupport(out uint mask);                   // 17
    void GetVolumeRange(out float min, out float max, out float increment); // 18
}

/// <summary>CLSID_PolicyConfigClient（AudioSes.dll；未公开接口宿主。本机注册表核对：
/// HKCR\CLSID\{870af99c-171d-4f9e-af0d-e63df40c2bc9} InProcServer32 = AudioSes.dll）。</summary>
[ComImport, Guid("870AF99C-171D-4F9E-AF0D-E63DF40C2BC9")]
internal class PolicyConfigClientComClass
{
}

/// <summary>
/// IPolicyConfig（未公开；IID=F8679F50-850A-41CF-9C72-430F290290C8 —— 0.28.0 Phase 0 探针实证：
/// QI 成功、SetDefaultEndpoint 三角色均 hr=0 且复读默认端点生效）。
/// vtable 12 方法通用布局（Win7–Win11），仅 SetDefaultEndpoint 被调用，其余占位保序。
/// ⚠️ 未公开接口：Windows 未来版本可能移除 —— 调用失败一律按「驱动模式不可用」降级，镜像模式不受影响。
/// </summary>
[ComImport, Guid("F8679F50-850A-41CF-9C72-430F290290C8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
internal interface IPolicyConfig
{
    void GetMixFormat([MarshalAs(UnmanagedType.LPWStr)] string deviceId, out IntPtr format);
    void GetDeviceFormat([MarshalAs(UnmanagedType.LPWStr)] string deviceId, int default1, out IntPtr format);
    void ResetDeviceFormat([MarshalAs(UnmanagedType.LPWStr)] string deviceId);
    void SetDeviceFormat([MarshalAs(UnmanagedType.LPWStr)] string deviceId, IntPtr endpointFormat, IntPtr mixFormat);
    void GetProcessingPeriod([MarshalAs(UnmanagedType.LPWStr)] string deviceId, int default1, out long defaultPeriod, out long minimumPeriod);
    void SetProcessingPeriod([MarshalAs(UnmanagedType.LPWStr)] string deviceId, ref long period);
    void GetShareMode([MarshalAs(UnmanagedType.LPWStr)] string deviceId, out IntPtr mode);
    void SetShareMode([MarshalAs(UnmanagedType.LPWStr)] string deviceId, IntPtr mode);
    void GetPropertyValue([MarshalAs(UnmanagedType.LPWStr)] string deviceId, ref PropertyKey key, IntPtr pv);
    void SetPropertyValue([MarshalAs(UnmanagedType.LPWStr)] string deviceId, ref PropertyKey key, IntPtr pv);
    void SetDefaultEndpoint([MarshalAs(UnmanagedType.LPWStr)] string deviceId, uint role);
    void SetEndpointVisibility([MarshalAs(UnmanagedType.LPWStr)] string deviceId, int visible);
}

/// <summary>端点数据流/角色/状态枚举值（mmdeviceapi.h）。</summary>
internal static class EndpointConsts
{
    public const uint EDataRender = 0;      // EData.eRender
    public const uint ERoleConsole = 0;     // ERole.eConsole
    public const uint ERoleMultimedia = 1;  // ERole.eMultimedia
    public const uint ERoleCommunications = 2; // ERole.eCommunications
    public const uint DeviceStateActive = 0x00000001;   // DEVICE_STATE_ACTIVE
    public const uint StgmRead = 0;         // STGM_READ
    public const ushort PropVariantTypeLpwstr = 31;     // VT_LPWSTR
    public const uint ClsctxAll = 0x17;     // CLSCTX_ALL

    // PKEY_Device_FriendlyName（functiondiscoverykeys_devpkey.h: a45c254e-df1c-4efd-8020-67d146a850e0 pid 14）
    public static readonly PropertyKey DeviceFriendlyName = new()
    {
        FormatId = new Guid("a45c254e-df1c-4efd-8020-67d146a850e0"),
        PropertyId = 14,
    };

    // PKEY_DeviceInterface_FriendlyName（026e516e-b814-414b-83cd-856d6fef4822 pid 2）
    public static readonly PropertyKey DeviceInterfaceFriendlyName = new()
    {
        FormatId = new Guid("026e516e-b814-414b-83cd-856d6fef4822"),
        PropertyId = 2,
    };
}

// ---------- WAVE 格式结构体 ----------

/// <summary>WAVEFORMATEX（mmreg.h pack(2)；18 字节，字段偏移 0/2/4/8/12/14/16）。
/// ⚠️ 必须 Pack=2：默认自然对齐会把 18 字节结构体尺寸填充到 20（4 对齐），
/// 导致 WAVEFORMATEXTENSIBLE 后续字段整体 +4（SubFormat 读到堆垃圾，实测 E2E 抓出）。</summary>
[StructLayout(LayoutKind.Sequential, Pack = 2)]
internal struct WaveFormatEx
{
    public ushort FormatTag;
    public ushort Channels;
    public uint SamplesPerSec;
    public uint AvgBytesPerSec;
    public ushort BlockAlign;
    public ushort BitsPerSample;
    public ushort ExtraSize;
}

/// <summary>WAVEFORMATEXTENSIBLE（mmreg.h pack(2)；WAVEFORMATEX + wValidBits + dwChannelMask + SubFormat GUID）。</summary>
[StructLayout(LayoutKind.Sequential, Pack = 2)]
internal struct WaveFormatExtensible
{
    public WaveFormatEx Base;
    public ushort ValidBitsPerSample;
    public uint ChannelMask;
    public Guid SubFormat;
}

/// <summary>PROPVARIANT 读取视图（x64=24 字节：vt+pad+union+reserved；仅用于激活对象属性枚举诊断）。</summary>
[StructLayout(LayoutKind.Sequential)]
internal struct PropVariant
{
    public ushort Vt;      // VARTYPE
    public ushort Reserved1;
    public ushort Reserved2;
    public ushort Reserved3;
    public IntPtr Value;   // union（VT_CLSID 时指向 GUID）
    public IntPtr Reserved4;

    public const ushort VtClsid = 72;  // VT_CLSID
    public const ushort VtLpwstr = 31; // VT_LPWSTR
    public const ushort VtUi4 = 19;    // VT_UI4
}
