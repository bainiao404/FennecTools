#include "fennec/platform/audio_decode.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <audioclient.h>
#include <ksmedia.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mftransform.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <QByteArray>
#include <QFile>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include "fennec/platform/audio_endpoints.h"

namespace fennec::platform {
namespace {

using Microsoft::WRL::ComPtr;

constexpr int kAacFrameSamples = 1024;
const CLSID kClsidMMDeviceEnumerator = {
    0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}};

class ProbeError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

void check(HRESULT hr, const char* what) {
    if (FAILED(hr)) {
        char buffer[160];
        std::snprintf(buffer, sizeof(buffer), "%s failed hr=0x%08lX", what,
                      static_cast<unsigned long>(hr));
        throw ProbeError(buffer);
    }
}

double pcm_rms(const std::vector<std::int16_t>& pcm) {
    if (pcm.empty()) return 0.0;
    double sum = 0.0;
    for (const auto v : pcm) sum += static_cast<double>(v) * v;
    return std::sqrt(sum / static_cast<double>(pcm.size()));
}

class AacDecoder {
public:
    void configure(const QByteArray& asc, int sample_rate, int channels) {
        sample_rate_ = sample_rate;
        channels_ = channels;
        frame_duration_hns_ = 10'000'000LL * kAacFrameSamples / sample_rate;
        if (asc.size() < 1 || asc.size() > 5) throw ProbeError("ASC length out of range");

        IMFActivate** activates = nullptr;
        UINT32 count = 0;
        check(MFTEnumEx(MFT_CATEGORY_AUDIO_DECODER, 0, nullptr, nullptr, &activates, &count),
              "MFTEnumEx(decoder)");
        std::string failures;
        for (UINT32 i = 0; i < count && mft_ == nullptr; ++i) {
            ComPtr<IMFActivate> activate;
            activate.Attach(activates[i]);
            activates[i] = nullptr;
            GUID clsid{};
            if (FAILED(activate->GetGUID(MFT_TRANSFORM_CLSID_Attribute, &clsid))) continue;
            IMFTransform* raw = nullptr;
            const HRESULT hr = CoCreateInstance(clsid, nullptr, CLSCTX_INPROC_SERVER,
                                                IID_PPV_ARGS(&raw));
            if (FAILED(hr) || raw == nullptr) {
                failures += "#" + std::to_string(i + 1) + " CoCreate; ";
                continue;
            }
            ComPtr<IMFTransform> candidate;
            candidate.Attach(raw);
            try {
                configure_transform(candidate.Get(), asc, sample_rate, channels);
                mft_ = candidate;
            } catch (const std::exception& ex) {
                failures += "#" + std::to_string(i + 1) + " " + ex.what() + "; ";
            }
        }
        if (activates != nullptr) {
            for (UINT32 i = 0; i < count; ++i) {
                if (activates[i] != nullptr) activates[i]->Release();
            }
            CoTaskMemFree(activates);
        }
        if (mft_ == nullptr) {
            throw ProbeError("no AAC decoder accepted the configuration: " + failures);
        }

        MFT_OUTPUT_STREAM_INFO info{};
        check(mft_->GetOutputStreamInfo(0, &info), "GetOutputStreamInfo(decoder)");
        provides_samples_ = (info.dwFlags & MFT_OUTPUT_STREAM_PROVIDES_SAMPLES) != 0;
        output_buffer_size_ = std::max<DWORD>(info.cbSize, 64 * 1024);

        check(MFCreateSample(input_sample_.GetAddressOf()), "MFCreateSample(input)");
        check(MFCreateMemoryBuffer(8192, input_buffer_.GetAddressOf()),
              "MFCreateMemoryBuffer(input)");
    }

    void begin() {
        check(mft_->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0), "BeginStreaming");
        check(mft_->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0), "StartOfStream");
        begun_ = true;
    }

    void decode(const std::uint8_t* data, std::size_t size,
                std::vector<std::int16_t>& pcm) {
        BYTE* dst = nullptr;
        DWORD max_len = 0;
        DWORD cur_len = 0;
        check(input_buffer_->Lock(&dst, &max_len, &cur_len), "Lock(input)");
        if (size > max_len) {
            input_buffer_->Unlock();
            throw ProbeError("AAC frame larger than input buffer");
        }
        std::memcpy(dst, data, size);
        input_buffer_->Unlock();
        check(input_buffer_->SetCurrentLength(static_cast<DWORD>(size)), "SetCurrentLength");
        check(input_sample_->RemoveAllBuffers(), "RemoveAllBuffers");
        check(input_sample_->AddBuffer(input_buffer_.Get()), "AddBuffer(input)");
        check(input_sample_->SetSampleTime(timestamp_hns_), "SetSampleTime");
        check(input_sample_->SetSampleDuration(frame_duration_hns_), "SetSampleDuration");
        timestamp_hns_ += frame_duration_hns_;
        check(mft_->ProcessInput(0, input_sample_.Get(), 0), "ProcessInput(decoder)");
        drain_output(pcm);
    }

    void drain(std::vector<std::int16_t>& pcm) {
        if (!begun_) return;
        check(mft_->ProcessMessage(MFT_MESSAGE_COMMAND_DRAIN, 0), "Drain(decoder)");
        drain_output(pcm);
    }

private:
    static void configure_transform(IMFTransform* mft, const QByteArray& asc, int sample_rate,
                                    int channels) {
        ComPtr<IMFMediaType> input_type;
        check(MFCreateMediaType(input_type.GetAddressOf()), "MFCreateMediaType(input)");
        check(input_type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio), "SetGUID(major)");
        check(input_type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC), "SetGUID(aac)");
        check(input_type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,
                                    static_cast<UINT32>(sample_rate)),
              "SetUINT32(rate)");
        check(input_type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, static_cast<UINT32>(channels)),
              "SetUINT32(ch)");
        check(input_type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16), "SetUINT32(bits)");
        check(input_type->SetUINT32(MF_MT_AAC_PAYLOAD_TYPE, 0), "SetUINT32(payload)");

        std::vector<std::uint8_t> user(12 + static_cast<std::size_t>(asc.size()), 0);
        user[2] = 0x2A;  // wAudioProfileLevelIndication = AAC Profile Level 4
        std::memcpy(user.data() + 12, asc.constData(), static_cast<std::size_t>(asc.size()));
        check(input_type->SetBlob(MF_MT_USER_DATA, user.data(),
                                  static_cast<UINT32>(user.size())),
              "SetBlob(userData)");
        check(mft->SetInputType(0, input_type.Get(), 0), "SetInputType(aac)");

        ComPtr<IMFMediaType> output_type;
        check(MFCreateMediaType(output_type.GetAddressOf()), "MFCreateMediaType(output)");
        check(output_type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio), "SetGUID(major out)");
        check(output_type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM), "SetGUID(pcm)");
        check(output_type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,
                                     static_cast<UINT32>(sample_rate)),
              "SetUINT32(rate out)");
        check(output_type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, static_cast<UINT32>(channels)),
              "SetUINT32(ch out)");
        check(output_type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16), "SetUINT32(bits out)");
        check(output_type->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT,
                                     static_cast<UINT32>(2 * channels)),
              "SetUINT32(blockAlign)");
        check(output_type->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND,
                                     static_cast<UINT32>(sample_rate * 2 * channels)),
              "SetUINT32(avgBytes)");
        if (FAILED(mft->SetOutputType(0, output_type.Get(), 0))) {
            select_pcm_output(mft, sample_rate, channels);
        }
    }

    static void select_pcm_output(IMFTransform* mft, int sample_rate, int channels) {
        ComPtr<IMFMediaType> best;
        int best_score = -1;
        for (UINT32 i = 0; i < 32; ++i) {
            ComPtr<IMFMediaType> type;
            if (FAILED(mft->GetOutputAvailableType(0, i, type.GetAddressOf())) ||
                type == nullptr) {
                break;
            }
            GUID subtype{};
            UINT32 bits = 0;
            UINT32 rate = 0;
            UINT32 ch = 0;
            if (FAILED(type->GetGUID(MF_MT_SUBTYPE, &subtype)) ||
                subtype != MFAudioFormat_PCM ||
                FAILED(type->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, &bits)) || bits != 16 ||
                FAILED(type->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &rate)) ||
                FAILED(type->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &ch))) {
                continue;
            }
            int score = 0;
            if (rate == static_cast<UINT32>(sample_rate)) score += 2;
            if (ch == static_cast<UINT32>(channels)) score += 1;
            if (score > best_score) {
                best = type;
                best_score = score;
            }
        }
        if (best == nullptr) throw ProbeError("decoder has no PCM16 output type");
        check(mft->SetOutputType(0, best.Get(), 0), "SetOutputType(PCM16)");
    }

    void drain_output(std::vector<std::int16_t>& pcm) {
        while (true) {
            if (provides_samples_) {
                MFT_OUTPUT_DATA_BUFFER output{};
                output.dwStreamID = 0;
                output.pSample = nullptr;
                DWORD status = 0;
                const HRESULT hr = mft_->ProcessOutput(0, 1, &output, &status);
                if (output.pEvents != nullptr) output.pEvents->Release();
                if (hr == MF_E_TRANSFORM_NEED_MORE_INPUT) break;
                check(hr, "ProcessOutput(decoder)");
                if (output.pSample != nullptr) {
                    read_output(output.pSample, pcm);
                    output.pSample->Release();
                }
            } else {
                // AAC decoder must not reuse an output sample that already has a buffer
                // attached: the second ProcessOutput returns E_FAIL (任务继承 #70).
                ComPtr<IMFSample> sample;
                ComPtr<IMFMediaBuffer> buffer;
                check(MFCreateSample(sample.GetAddressOf()), "MFCreateSample(output)");
                check(MFCreateMemoryBuffer(output_buffer_size_, buffer.GetAddressOf()),
                      "MFCreateMemoryBuffer(output)");
                check(sample->AddBuffer(buffer.Get()), "AddBuffer(output)");
                MFT_OUTPUT_DATA_BUFFER output{};
                output.dwStreamID = 0;
                output.pSample = sample.Get();
                DWORD status = 0;
                const HRESULT hr = mft_->ProcessOutput(0, 1, &output, &status);
                if (output.pEvents != nullptr) output.pEvents->Release();
                if (hr == MF_E_TRANSFORM_NEED_MORE_INPUT) break;
                check(hr, "ProcessOutput(decoder)");
                if (output.pSample != nullptr && output.pSample != sample.Get()) {
                    read_output(output.pSample, pcm);
                    output.pSample->Release();
                } else {
                    read_output(sample.Get(), pcm);
                }
            }
        }
    }

    static void read_output(IMFSample* sample, std::vector<std::int16_t>& pcm) {
        if (sample == nullptr) return;
        ComPtr<IMFMediaBuffer> buffer;
        check(sample->ConvertToContiguousBuffer(buffer.GetAddressOf()),
              "ConvertToContiguousBuffer");
        BYTE* data = nullptr;
        DWORD max_len = 0;
        DWORD cur_len = 0;
        check(buffer->Lock(&data, &max_len, &cur_len), "Lock(output)");
        const auto samples = static_cast<std::size_t>(cur_len) / sizeof(std::int16_t);
        const auto* src = reinterpret_cast<const std::int16_t*>(data);
        pcm.insert(pcm.end(), src, src + samples);
        buffer->Unlock();
    }

    ComPtr<IMFTransform> mft_;
    ComPtr<IMFSample> input_sample_;
    ComPtr<IMFMediaBuffer> input_buffer_;
    int sample_rate_ = 0;
    int channels_ = 0;
    LONGLONG frame_duration_hns_ = 0;
    LONGLONG timestamp_hns_ = 0;
    bool provides_samples_ = false;
    DWORD output_buffer_size_ = 0;
    bool begun_ = false;
};

struct MixFormatInfo {
    int sample_rate = 0;
    int channels = 0;
    int bits = 0;
    bool is_float = false;
};

MixFormatInfo parse_mix_format(const WAVEFORMATEX* format) {
    MixFormatInfo info;
    info.sample_rate = static_cast<int>(format->nSamplesPerSec);
    info.channels = format->nChannels;
    info.bits = format->wBitsPerSample;
    info.is_float = format->wFormatTag == WAVE_FORMAT_IEEE_FLOAT;
    if (format->wFormatTag == WAVE_FORMAT_EXTENSIBLE && format->cbSize >= 22) {
        const auto* ext = reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(format);
        if (IsEqualGUID(ext->SubFormat, KSDATAFORMAT_SUBTYPE_IEEE_FLOAT)) info.is_float = true;
        else if (IsEqualGUID(ext->SubFormat, KSDATAFORMAT_SUBTYPE_PCM)) info.is_float = false;
        else throw ProbeError("unsupported WASAPI SubFormat");
    }
    return info;
}

class EndpointClient {
public:
    void activate(const QString& endpoint_id, EDataFlow flow) {
        check(CoCreateInstance(kClsidMMDeviceEnumerator, nullptr, CLSCTX_ALL,
                               IID_PPV_ARGS(enumerator_.GetAddressOf())),
              "MMDeviceEnumerator");
        check(enumerator_->GetDevice(reinterpret_cast<LPCWSTR>(endpoint_id.utf16()),
                                     device_.GetAddressOf()),
              "GetDevice");
        check(device_->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                reinterpret_cast<void**>(client_.GetAddressOf())),
              "Activate IAudioClient");
        check(client_->GetMixFormat(&format_), "GetMixFormat");
        info_ = parse_mix_format(format_);
        (void)flow;
    }
    virtual ~EndpointClient() {
        if (format_ != nullptr) CoTaskMemFree(format_);
        format_ = nullptr;
    }
    [[nodiscard]] const MixFormatInfo& info() const { return info_; }
    [[nodiscard]] IAudioClient* client() const { return client_.Get(); }
    [[nodiscard]] WAVEFORMATEX* format() const { return format_; }

protected:
    ComPtr<IMMDeviceEnumerator> enumerator_;
    ComPtr<IMMDevice> device_;
    ComPtr<IAudioClient> client_;
    WAVEFORMATEX* format_ = nullptr;
    MixFormatInfo info_;
};

class RenderClient : public EndpointClient {
public:
    void open(const QString& endpoint_id) {
        activate(endpoint_id, eRender);
        check(client()->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, 2'000'000, 0, format(), nullptr),
              "Initialize render");
        check(client()->GetBufferSize(&buffer_frames_), "GetBufferSize");
        check(client()->GetService(IID_PPV_ARGS(render_.GetAddressOf())), "GetService(render)");
        check(client()->Start(), "Start render");
        started_ = true;
    }
    ~RenderClient() override { close(); }

    void close() {
        if (started_) {
            client()->Stop();
            started_ = false;
        }
    }

    // Copies as many frames as the shared-mode buffer accepts; returns frames written.
    std::size_t write_available(const std::int16_t* pcm, std::size_t total_frames,
                                std::size_t source_channels, std::size_t offset) {
        if (offset >= total_frames) return 0;
        UINT32 padding = 0;
        check(client()->GetCurrentPadding(&padding), "GetCurrentPadding");
        const auto available = buffer_frames_ - padding;
        if (available == 0) return 0;
        const auto frames = std::min<std::size_t>(available, total_frames - offset);
        BYTE* data = nullptr;
        check(render_->GetBuffer(static_cast<UINT32>(frames), &data), "GetBuffer(render)");
        const auto source = info().channels;
        if (static_cast<std::size_t>(source) != source_channels) {
            render_->ReleaseBuffer(static_cast<UINT32>(frames), AUDCLNT_BUFFERFLAGS_SILENT);
            throw ProbeError("render endpoint channel count differs from source");
        }
        if (info().is_float && info().bits == 32) {
            auto* dst = reinterpret_cast<float*>(data);
            const auto* src = pcm + offset * source_channels;
            for (std::size_t i = 0; i < frames * source_channels; ++i) {
                dst[i] = static_cast<float>(src[i]) / 32768.0f;
            }
        } else if (!info().is_float && info().bits == 16) {
            std::memcpy(data, pcm + offset * source_channels,
                        frames * source_channels * sizeof(std::int16_t));
        } else {
            render_->ReleaseBuffer(static_cast<UINT32>(frames), AUDCLNT_BUFFERFLAGS_SILENT);
            throw ProbeError("unsupported render mix format");
        }
        check(render_->ReleaseBuffer(static_cast<UINT32>(frames), 0), "ReleaseBuffer(render)");
        return frames;
    }

private:
    ComPtr<IAudioRenderClient> render_;
    UINT32 buffer_frames_ = 0;
    bool started_ = false;
};

class CaptureClient : public EndpointClient {
public:
    void open(const QString& endpoint_id) {
        activate(endpoint_id, eCapture);
        check(client()->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, 2'000'000, 0, format(), nullptr),
              "Initialize capture");
        check(client()->GetService(IID_PPV_ARGS(capture_.GetAddressOf())), "GetService(capture)");
        check(client()->Start(), "Start capture");
        started_ = true;
    }
    ~CaptureClient() override { close(); }

    void close() {
        if (started_) {
            client()->Stop();
            started_ = false;
        }
    }

    std::size_t read(std::vector<std::int16_t>& out) {
        std::size_t total = 0;
        UINT32 packet = 0;
        check(capture_->GetNextPacketSize(&packet), "GetNextPacketSize");
        while (packet > 0) {
            BYTE* data = nullptr;
            UINT32 frames = 0;
            DWORD flags = 0;
            UINT64 position = 0;
            UINT64 qpc = 0;
            check(capture_->GetBuffer(&data, &frames, &flags, &position, &qpc), "GetBuffer");
            if (frames > 0) {
                if ((flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0 || data == nullptr) {
                    out.insert(out.end(), static_cast<std::size_t>(frames) * info().channels, 0);
                } else if (info().is_float && info().bits == 32) {
                    const auto* src = reinterpret_cast<const float*>(data);
                    for (std::size_t i = 0; i < static_cast<std::size_t>(frames) * info().channels;
                         ++i) {
                        out.push_back(static_cast<std::int16_t>(
                            std::lrint(std::clamp(src[i], -1.0f, 1.0f) * 32767.0f)));
                    }
                } else if (!info().is_float && info().bits == 16) {
                    const auto* src = reinterpret_cast<const std::int16_t*>(data);
                    out.insert(out.end(), src,
                               src + static_cast<std::size_t>(frames) * info().channels);
                } else {
                    capture_->ReleaseBuffer(frames);
                    throw ProbeError("unsupported capture mix format");
                }
                total += frames;
            }
            check(capture_->ReleaseBuffer(frames), "ReleaseBuffer(capture)");
            check(capture_->GetNextPacketSize(&packet), "GetNextPacketSize");
        }
        return total;
    }

private:
    ComPtr<IAudioCaptureClient> capture_;
    bool started_ = false;
};

bool read_frames_file(const QString& path, std::vector<QByteArray>& frames, QString* error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error != nullptr) *error = QStringLiteral("cannot open frames file: %1").arg(path);
        return false;
    }
    while (!file.atEnd()) {
        const QByteArray prefix = file.read(4);
        if (prefix.size() != 4) break;
        const auto length = static_cast<std::uint32_t>(
            static_cast<std::uint8_t>(prefix[0]) |
            (static_cast<std::uint32_t>(static_cast<std::uint8_t>(prefix[1])) << 8) |
            (static_cast<std::uint32_t>(static_cast<std::uint8_t>(prefix[2])) << 16) |
            (static_cast<std::uint32_t>(static_cast<std::uint8_t>(prefix[3])) << 24));
        if (length == 0 || length > 4096) {
            if (error != nullptr) *error = QStringLiteral("invalid AAC frame length %1").arg(length);
            return false;
        }
        const QByteArray frame = file.read(length);
        if (static_cast<std::uint32_t>(frame.size()) != length) {
            if (error != nullptr) *error = QStringLiteral("truncated frames file");
            return false;
        }
        frames.push_back(frame);
    }
    return !frames.empty();
}

QString find_endpoint(const QList<AudioEndpointInfo>& endpoints, const QString& name) {
    for (const auto& endpoint : endpoints) {
        if (endpoint.displayName().contains(name, Qt::CaseInsensitive) ||
            endpoint.friendly_name.contains(name, Qt::CaseInsensitive)) {
            return endpoint.id;
        }
    }
    return {};
}

}  // namespace

AudioDecodeProbeResult run_audio_decode_a2(const QString& frames_path, const QString& asc_hex,
                                           int sample_rate, int channels,
                                           const QString& render_name,
                                           const QString& capture_name) {
    AudioDecodeProbeResult result;
    const auto frames = [&]() {
        std::vector<QByteArray> out;
        QString error;
        if (!read_frames_file(frames_path, out, &error)) {
            result.error = error;
            return out;
        }
        return out;
    }();
    if (frames.empty()) {
        if (result.error.isEmpty()) result.error = QStringLiteral("no AAC frames");
        return result;
    }

    const QByteArray asc = QByteArray::fromHex(asc_hex.toLatin1());
    if (asc.size() < 1 || asc.size() > 5) {
        result.error = QStringLiteral("invalid ASC hex");
        return result;
    }
    const auto render_id = find_endpoint(listRenderEndpoints(), render_name);
    const auto capture_id = find_endpoint(listCaptureEndpoints(), capture_name);
    if (render_id.isEmpty() || capture_id.isEmpty()) {
        result.error = QStringLiteral("endpoint not found (render='%1', capture='%2')")
                           .arg(render_name, capture_name);
        return result;
    }
    result.render_endpoint = render_id;
    result.capture_endpoint = capture_id;

    bool com_initialized = false;
    bool mf_started = false;
    std::vector<std::int16_t> decoded;
    std::vector<std::int16_t> captured;

    try {
        const HRESULT com_hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (SUCCEEDED(com_hr)) com_initialized = true;
        else if (com_hr != RPC_E_CHANGED_MODE) check(com_hr, "CoInitializeEx");
        check(MFStartup(MF_VERSION, MFSTARTUP_FULL), "MFStartup");
        mf_started = true;

        {
            AacDecoder decoder;
            decoder.configure(asc, sample_rate, channels);
            decoder.begin();
            for (const auto& frame : frames) {
                decoder.decode(reinterpret_cast<const std::uint8_t*>(frame.constData()),
                               static_cast<std::size_t>(frame.size()), decoded);
            }
            decoder.drain(decoded);
        }

        result.decoded_frames = static_cast<int>(frames.size());
        result.decoded_samples =
            static_cast<qint64>(decoded.size() / static_cast<std::size_t>(channels));
        result.decoded_rms = pcm_rms(decoded);
        if (result.decoded_samples <= 0) throw ProbeError("decoder produced no PCM");

        {
            RenderClient render;
            CaptureClient capture;
            render.open(render_id);
            capture.open(capture_id);
            const auto start = std::chrono::steady_clock::now();
            std::size_t offset = 0;
            const auto total = static_cast<std::size_t>(result.decoded_samples);
            bool draining = false;
            std::chrono::steady_clock::time_point drain_start;
            while (!draining || std::chrono::steady_clock::now() - drain_start <
                                    std::chrono::milliseconds(300)) {
                offset += render.write_available(decoded.data(), total,
                                                 static_cast<std::size_t>(channels), offset);
                capture.read(captured);
                if (offset >= total && !draining) {
                    draining = true;
                    drain_start = std::chrono::steady_clock::now();
                }
                if (std::chrono::steady_clock::now() - start > std::chrono::seconds(20)) {
                    throw ProbeError("render/capture timed out");
                }
                Sleep(2);
            }
            render.close();
            capture.close();
            result.render_seconds =
                std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        }

        result.captured_frames =
            static_cast<qint64>(captured.size() / static_cast<std::size_t>(channels));
        result.captured_rms = pcm_rms(captured);
        result.ok = result.decoded_samples > 0 && result.captured_frames > 0 &&
                    result.captured_rms > 100.0;
    } catch (const std::exception& ex) {
        result.error = QString::fromUtf8(ex.what());
        result.ok = false;
    }

    if (mf_started) MFShutdown();
    if (com_initialized) CoUninitialize();
    return result;
}

}  // namespace fennec::platform