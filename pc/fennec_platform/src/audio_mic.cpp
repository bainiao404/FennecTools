#include "fennec/platform/audio_mic.h"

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

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <stdexcept>
#include <string>
#include <vector>

namespace fennec::platform {
namespace {

using Microsoft::WRL::ComPtr;

constexpr int kAacFrameSamples = 1024;
constexpr DWORD kAutoConvert =
    AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
const CLSID kClsidMMDeviceEnumerator = {
    0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}};

class MicError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

void check(HRESULT hr, const char* what) {
    if (FAILED(hr)) {
        char buffer[160];
        std::snprintf(buffer, sizeof(buffer), "%s failed hr=0x%08lX", what,
                      static_cast<unsigned long>(hr));
        throw MicError(buffer);
    }
}

struct ComScope {
    bool com_initialized = false;
    bool mf_started = false;

    void open() {
        const HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (SUCCEEDED(hr)) {
            com_initialized = true;
        } else if (hr != RPC_E_CHANGED_MODE) {
            check(hr, "CoInitializeEx");
        }
        check(MFStartup(MF_VERSION, MFSTARTUP_FULL), "MFStartup");
        mf_started = true;
    }

    void close() {
        if (mf_started) {
            MFShutdown();
            mf_started = false;
        }
        if (com_initialized) {
            CoUninitialize();
            com_initialized = false;
        }
    }

    ~ComScope() { close(); }
};

class AacDecoder {
public:
    void configure(const std::string& asc, int sample_rate, int channels) {
        if (asc.empty() || asc.size() > 5) throw MicError("ASC length out of range");
        sample_rate_ = sample_rate;
        channels_ = channels;
        frame_duration_hns_ = 10'000'000LL * kAacFrameSamples / sample_rate;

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
            throw MicError("no AAC decoder accepted the configuration: " + failures);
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
            throw MicError("AAC frame larger than input buffer");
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

private:
    static void configure_transform(IMFTransform* mft, const std::string& asc,
                                    int sample_rate, int channels) {
        ComPtr<IMFMediaType> input_type;
        check(MFCreateMediaType(input_type.GetAddressOf()), "MFCreateMediaType(input)");
        check(input_type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio), "SetGUID(major)");
        check(input_type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC), "SetGUID(aac)");
        check(input_type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,
                                    static_cast<UINT32>(sample_rate)),
              "SetUINT32(rate)");
        check(input_type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS,
                                    static_cast<UINT32>(channels)),
              "SetUINT32(ch)");
        check(input_type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16), "SetUINT32(bits)");
        check(input_type->SetUINT32(MF_MT_AAC_PAYLOAD_TYPE, 0), "SetUINT32(payload)");

        std::vector<std::uint8_t> user(12 + asc.size(), 0);
        user[2] = 0x2A;  // wAudioProfileLevelIndication = AAC Profile Level 4
        std::memcpy(user.data() + 12, asc.data(), asc.size());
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
        check(output_type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS,
                                     static_cast<UINT32>(channels)),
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
        if (best == nullptr) throw MicError("decoder has no PCM16 output type");
        check(mft->SetOutputType(0, best.Get(), 0), "SetOutputType(PCM16)");
    }

    void drain_output(std::vector<std::int16_t>& pcm) {
        while (true) {
            if (provides_samples_) {
                MFT_OUTPUT_DATA_BUFFER output{};
                output.dwStreamID = 0;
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
                // The AAC decoder rejects reusing an output sample that already carries a
                // buffer (task inheritance #70): allocate one sample+buffer per ProcessOutput.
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
        else throw MicError("unsupported WASAPI SubFormat");
    }
    if (info.is_float && info.bits != 32) throw MicError("unsupported float render bits");
    if (!info.is_float && info.bits != 16 && info.bits != 32) {
        throw MicError("unsupported render bits");
    }
    return info;
}

class WasapiRender {
public:
    void open(const QString& endpoint_id, int source_rate, int source_channels) {
        source_rate_ = source_rate;
        source_channels_ = source_channels;
        check(CoCreateInstance(kClsidMMDeviceEnumerator, nullptr, CLSCTX_ALL,
                               IID_PPV_ARGS(enumerator_.GetAddressOf())),
              "MMDeviceEnumerator");
        check(enumerator_->GetDevice(reinterpret_cast<LPCWSTR>(endpoint_id.utf16()),
                                     device_.GetAddressOf()),
              "GetDevice(render)");
        activate_client();
        check(client_->GetMixFormat(&mix_format_), "GetMixFormat");
        mix_ = parse_mix_format(mix_format_);

        if (!initialize_auto_convert()) {
            client_.Reset();
            activate_client();
            if (mix_.sample_rate != source_rate_) {
                throw MicError("AUTOCONVERTPCM unavailable and render mix rate differs");
            }
            check(client_->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, 2'000'000, 0,
                                      mix_format_, nullptr),
                  "Initialize render fallback");
            auto_convert_ = false;
        }
        check(client_->GetBufferSize(&buffer_frames_), "GetBufferSize(render)");
        check(client_->GetService(IID_PPV_ARGS(render_.GetAddressOf())),
              "GetService(render)");
        check(client_->Start(), "Start(render)");
        started_ = true;
    }

    void close() {
        if (started_) {
            client_->Stop();
            started_ = false;
        }
        if (mix_format_ != nullptr) {
            CoTaskMemFree(mix_format_);
            mix_format_ = nullptr;
        }
    }

    ~WasapiRender() { close(); }

    [[nodiscard]] int paddingMs() const {
        if (client_ == nullptr || initialized_rate_ <= 0) return 0;
        UINT32 padding = 0;
        if (FAILED(client_->GetCurrentPadding(&padding))) return 0;
        return static_cast<int>(padding * 1000LL / initialized_rate_);
    }

    [[nodiscard]] int bufferFrames() const { return static_cast<int>(buffer_frames_); }

    int write(const std::int16_t* pcm, int samples, int offset_samples) {
        if (source_channels_ <= 0) return 0;
        const int total_frames = samples / source_channels_;
        if (offset_samples >= samples) return 0;
        int frame_offset = offset_samples / source_channels_;
        int written_frames = 0;
        while (frame_offset < total_frames) {
            UINT32 padding = 0;
            check(client_->GetCurrentPadding(&padding), "GetCurrentPadding");
            const int writable = static_cast<int>(buffer_frames_) -
                                 static_cast<int>(std::min<UINT32>(padding, buffer_frames_));
            if (writable <= 0) break;
            const int frames = std::min(writable, total_frames - frame_offset);
            BYTE* dst = nullptr;
            check(render_->GetBuffer(static_cast<UINT32>(frames), &dst), "GetBuffer(render)");
            try {
                write_frames(dst, pcm + (frame_offset * source_channels_), frames);
            } catch (...) {
                render_->ReleaseBuffer(static_cast<UINT32>(frames),
                                       AUDCLNT_BUFFERFLAGS_SILENT);
                throw;
            }
            check(render_->ReleaseBuffer(static_cast<UINT32>(frames), 0), "ReleaseBuffer");
            frame_offset += frames;
            written_frames += frames;
        }
        return written_frames * source_channels_;
    }

    int writeSilence(int frames) {
        UINT32 padding = 0;
        check(client_->GetCurrentPadding(&padding), "GetCurrentPadding");
        const int writable = static_cast<int>(buffer_frames_) -
                             static_cast<int>(std::min<UINT32>(padding, buffer_frames_));
        const int n = std::min(frames, writable);
        if (n <= 0) return 0;
        BYTE* dst = nullptr;
        check(render_->GetBuffer(static_cast<UINT32>(n), &dst), "GetBuffer(silence)");
        check(render_->ReleaseBuffer(static_cast<UINT32>(n), AUDCLNT_BUFFERFLAGS_SILENT),
              "ReleaseBuffer(silence)");
        return n;
    }

private:
    void activate_client() {
        check(device_->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                reinterpret_cast<void**>(client_.GetAddressOf())),
              "Activate IAudioClient");
    }

    bool initialize_auto_convert() {
        WAVEFORMATEX source{};
        source.wFormatTag = WAVE_FORMAT_PCM;
        source.nChannels = static_cast<WORD>(source_channels_);
        source.nSamplesPerSec = static_cast<DWORD>(source_rate_);
        source.wBitsPerSample = 16;
        source.nBlockAlign = static_cast<WORD>(2 * source_channels_);
        source.nAvgBytesPerSec = static_cast<DWORD>(source_rate_ * source.nBlockAlign);
        const HRESULT hr = client_->Initialize(AUDCLNT_SHAREMODE_SHARED, kAutoConvert,
                                               2'000'000, 0, &source, nullptr);
        if (FAILED(hr)) return false;
        auto_convert_ = true;
        initialized_rate_ = source_rate_;
        return true;
    }

    void write_frames(BYTE* dst, const std::int16_t* pcm, int frames) {
        if (auto_convert_) {
            std::memcpy(dst, pcm,
                        static_cast<std::size_t>(frames) * source_channels_ * sizeof(std::int16_t));
            return;
        }
        const int out_channels = mix_.channels;
        if (mix_.is_float) {
            auto* out = reinterpret_cast<float*>(dst);
            for (int i = 0; i < frames; ++i) {
                for (int c = 0; c < out_channels; ++c) {
                    const int source_c = std::min(c, source_channels_ - 1);
                    out[i * out_channels + c] =
                        static_cast<float>(pcm[i * source_channels_ + source_c]) / 32768.0f;
                }
            }
        } else if (mix_.bits == 16) {
            auto* out = reinterpret_cast<std::int16_t*>(dst);
            for (int i = 0; i < frames; ++i) {
                for (int c = 0; c < out_channels; ++c) {
                    const int source_c = std::min(c, source_channels_ - 1);
                    out[i * out_channels + c] = pcm[i * source_channels_ + source_c];
                }
            }
        } else {
            auto* out = reinterpret_cast<std::int32_t*>(dst);
            for (int i = 0; i < frames; ++i) {
                for (int c = 0; c < out_channels; ++c) {
                    const int source_c = std::min(c, source_channels_ - 1);
                    out[i * out_channels + c] =
                        static_cast<std::int32_t>(pcm[i * source_channels_ + source_c]) << 16;
                }
            }
        }
    }

    ComPtr<IMMDeviceEnumerator> enumerator_;
    ComPtr<IMMDevice> device_;
    ComPtr<IAudioClient> client_;
    ComPtr<IAudioRenderClient> render_;
    WAVEFORMATEX* mix_format_ = nullptr;
    MixFormatInfo mix_;
    int source_rate_ = 0;
    int source_channels_ = 0;
    int initialized_rate_ = 0;
    UINT32 buffer_frames_ = 0;
    bool auto_convert_ = false;
    bool started_ = false;
};

bool state_read(const QString& path, QString* previous, QString* target) {
    QFile file(path);
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) return false;
    const auto doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) return false;
    const auto object = doc.object();
    const QString prev = object.value(QStringLiteral("previous")).toString();
    const QString tgt = object.value(QStringLiteral("target")).toString();
    if (prev.isEmpty() || tgt.isEmpty()) return false;
    if (previous != nullptr) *previous = prev;
    if (target != nullptr) *target = tgt;
    return true;
}

bool state_write(const QString& path, const QString& previous, const QString& target,
                 QString* error) {
    const QFileInfo info(path);
    if (!info.dir().exists() && !QDir().mkpath(info.absolutePath())) {
        if (error != nullptr) *error = QStringLiteral("cannot create route directory");
        return false;
    }
    QJsonObject object;
    object.insert(QStringLiteral("previous"), previous);
    object.insert(QStringLiteral("target"), target);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error != nullptr) *error = QStringLiteral("cannot write route state");
        return false;
    }
    return file.write(QJsonDocument(object).toJson(QJsonDocument::Compact)) > 0;
}

}  // namespace

struct MicRenderEngine::Impl {
    ComScope com;
    std::unique_ptr<AacDecoder> decoder;
    std::unique_ptr<WasapiRender> render;
    int sample_rate = 0;
    int channels = 0;
    bool running = false;
};

MicRenderEngine::MicRenderEngine() : impl_(std::make_unique<Impl>()) {}

MicRenderEngine::~MicRenderEngine() { stop(); }

bool MicRenderEngine::start(const std::string& asc, int sample_rate, int channels,
                            const QString& render_endpoint_id, QString* error) {
    stop();
    try {
        if (render_endpoint_id.isEmpty()) throw MicError("render endpoint id is empty");
        impl_->com.open();
        impl_->decoder = std::make_unique<AacDecoder>();
        impl_->decoder->configure(asc, sample_rate, channels);
        impl_->decoder->begin();
        impl_->render = std::make_unique<WasapiRender>();
        impl_->render->open(render_endpoint_id, sample_rate, channels);
        impl_->sample_rate = sample_rate;
        impl_->channels = channels;
        impl_->running = true;
        return true;
    } catch (const std::exception& ex) {
        if (error != nullptr) *error = QString::fromUtf8(ex.what());
        stop();
        return false;
    }
}

void MicRenderEngine::stop() {
    impl_->render.reset();
    impl_->decoder.reset();
    impl_->com.close();
    impl_->running = false;
    impl_->sample_rate = 0;
    impl_->channels = 0;
}

bool MicRenderEngine::running() const { return impl_->running; }
int MicRenderEngine::channels() const { return impl_->channels; }
int MicRenderEngine::sampleRate() const { return impl_->sample_rate; }

std::vector<std::int16_t> MicRenderEngine::decode(const std::uint8_t* data,
                                                  std::size_t size) {
    std::vector<std::int16_t> pcm;
    if (!impl_->running || data == nullptr || size == 0) return pcm;
    try {
        impl_->decoder->decode(data, size, pcm);
    } catch (const std::exception&) {
        impl_->running = false;
        throw;
    }
    return pcm;
}

int MicRenderEngine::write(const std::int16_t* pcm, int samples, int offset_samples) {
    if (!impl_->running || pcm == nullptr) return 0;
    try {
        return impl_->render->write(pcm, samples, offset_samples);
    } catch (const std::exception&) {
        impl_->running = false;
        throw;
    }
}

int MicRenderEngine::writeSilence(int frames) {
    if (!impl_->running) return 0;
    try {
        return impl_->render->writeSilence(frames);
    } catch (const std::exception&) {
        impl_->running = false;
        throw;
    }
}

int MicRenderEngine::paddingMs() const {
    return impl_->running ? impl_->render->paddingMs() : 0;
}

int MicRenderEngine::bufferFrames() const {
    return impl_->running ? impl_->render->bufferFrames() : 0;
}

bool audio_decoder_available() {
    ComScope com;
    try {
        com.open();
        IMFActivate** activates = nullptr;
        UINT32 count = 0;
        check(MFTEnumEx(MFT_CATEGORY_AUDIO_DECODER, 0, nullptr, nullptr, &activates, &count),
              "MFTEnumEx(decoder)");
        if (activates != nullptr) {
            for (UINT32 i = 0; i < count; ++i) {
                if (activates[i] != nullptr) activates[i]->Release();
            }
            CoTaskMemFree(activates);
        }
        return count > 0;
    } catch (...) {
        return false;
    }
}

bool measureCaptureLevel(const QString& endpoint_id, int seconds, double* rms,
                         std::int64_t* frames, QString* error) {
    if (rms == nullptr || frames == nullptr) return false;
    *rms = 0.0;
    *frames = 0;
    ComScope com;
    try {
        com.open();
        ComPtr<IMMDeviceEnumerator> enumerator;
        ComPtr<IMMDevice> device;
        ComPtr<IAudioClient> client;
        ComPtr<IAudioCaptureClient> capture;
        check(CoCreateInstance(kClsidMMDeviceEnumerator, nullptr, CLSCTX_ALL,
                               IID_PPV_ARGS(enumerator.GetAddressOf())),
              "MMDeviceEnumerator");
        check(enumerator->GetDevice(reinterpret_cast<LPCWSTR>(endpoint_id.utf16()),
                                    device.GetAddressOf()),
              "GetDevice(capture)");
        check(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                               reinterpret_cast<void**>(client.GetAddressOf())),
              "Activate(capture)");
        WAVEFORMATEX* mix = nullptr;
        check(client->GetMixFormat(&mix), "GetMixFormat(capture)");
        const auto info = parse_mix_format(mix);
        check(client->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, 2'000'000, 0, mix, nullptr),
              "Initialize capture");
        check(client->GetService(IID_PPV_ARGS(capture.GetAddressOf())),
              "GetService(capture)");
        check(client->Start(), "Start(capture)");
        double sum = 0.0;
        std::uint64_t count = 0;
        const ULONGLONG deadline = GetTickCount64() + static_cast<ULONGLONG>(seconds) * 1000;
        while (GetTickCount64() < deadline) {
            UINT32 packet = 0;
            check(capture->GetNextPacketSize(&packet), "GetNextPacketSize");
            bool any = false;
            while (packet > 0) {
                BYTE* data = nullptr;
                UINT32 packet_frames = 0;
                DWORD flags = 0;
                UINT64 position = 0;
                UINT64 qpc = 0;
                check(capture->GetBuffer(&data, &packet_frames, &flags, &position, &qpc),
                      "GetBuffer(capture)");
                if (packet_frames > 0 && data != nullptr &&
                    (flags & AUDCLNT_BUFFERFLAGS_SILENT) == 0) {
                    const std::size_t samples =
                        static_cast<std::size_t>(packet_frames) * info.channels;
                    if (info.is_float) {
                        const auto* src = reinterpret_cast<const float*>(data);
                        for (std::size_t i = 0; i < samples; ++i) {
                            const double v = static_cast<double>(src[i]) * 32767.0;
                            sum += v * v;
                        }
                    } else if (info.bits == 16) {
                        const auto* src = reinterpret_cast<const std::int16_t*>(data);
                        for (std::size_t i = 0; i < samples; ++i) {
                            const double v = src[i];
                            sum += v * v;
                        }
                    } else {
                        const auto* src = reinterpret_cast<const std::int32_t*>(data);
                        for (std::size_t i = 0; i < samples; ++i) {
                            const double v = static_cast<double>(src[i] >> 16);
                            sum += v * v;
                        }
                    }
                    count += samples;
                    *frames += packet_frames;
                }
                check(capture->ReleaseBuffer(packet_frames), "ReleaseBuffer(capture)");
                check(capture->GetNextPacketSize(&packet), "GetNextPacketSize");
                any = true;
            }
            if (!any) Sleep(10);
        }
        client->Stop();
        CoTaskMemFree(mix);
        if (count > 0) *rms = std::sqrt(sum / static_cast<double>(count));
        return true;
    } catch (const std::exception& ex) {
        if (error != nullptr) *error = QString::fromUtf8(ex.what());
        return false;
    }
}

bool resolveMicEndpoints(const QString& preferred_render, const QString& preferred_capture,
                         MicDeliveryEndpoints* endpoints, QString* error) {
    if (endpoints == nullptr) return false;
    const auto renders = listRenderEndpoints();
    const auto render = selectVirtualRenderEndpoint(renders, preferred_render);
    if (render.id.isEmpty()) {
        if (error != nullptr) {
            *error = QStringLiteral(
                "未检测到虚拟声卡（请安装 VB-CABLE / Virtual Audio Cable / VoiceMeeter）");
        }
        return false;
    }
    const auto captures = listCaptureEndpoints();
    const auto capture = selectMicCaptureEndpoint(render, captures, preferred_capture);
    if (capture.id.isEmpty()) {
        if (error != nullptr) {
            *error = QStringLiteral("未找到与「%1」配对的录音端点（CABLE Output 是否禁用？）")
                         .arg(render.displayName());
        }
        return false;
    }
    endpoints->render = render;
    endpoints->capture = capture;
    if (error != nullptr) error->clear();
    return true;
}

MicInputRouter::MicInputRouter(QString state_path) : state_path_(std::move(state_path)) {}

bool MicInputRouter::apply(const AudioEndpointInfo& capture, QString* error) {
    if (capture.id.isEmpty()) {
        if (error != nullptr) *error = QStringLiteral("capture endpoint is empty");
        return false;
    }
    const QString current = defaultCaptureEndpointId();
    if (current.compare(capture.id, Qt::CaseInsensitive) == 0) return false;
    if (!state_write(state_path_, current, capture.id, error)) return false;
    if (!setDefaultCaptureEndpoint(capture.id, error)) {
        setDefaultCaptureEndpoint(current, nullptr);
        QFile::remove(state_path_);
        return false;
    }
    const QString after = defaultCaptureEndpointId();
    if (after.compare(capture.id, Qt::CaseInsensitive) != 0) {
        setDefaultCaptureEndpoint(current, nullptr);
        QFile::remove(state_path_);
        if (error != nullptr) {
            *error = QStringLiteral("default capture did not change (readback mismatch)");
        }
        return false;
    }
    return true;
}

bool MicInputRouter::restore(QString* error) {
    QString previous;
    QString target;
    if (!state_read(state_path_, &previous, &target)) return false;
    const QString current = defaultCaptureEndpointId();
    if (current.compare(target, Qt::CaseInsensitive) == 0) {
        if (!setDefaultCaptureEndpoint(previous, error)) return false;
        const QString after = defaultCaptureEndpointId();
        if (after.compare(previous, Qt::CaseInsensitive) != 0) {
            if (error != nullptr) {
                *error = QStringLiteral("restore readback mismatch (current=%1)").arg(after);
            }
            return false;
        }
    }
    QFile::remove(state_path_);
    return true;
}

bool MicInputRouter::recoverStale(QString* error) { return restore(error); }

bool MicInputRouter::isApplied() const {
    QString previous;
    QString target;
    if (!state_read(state_path_, &previous, &target)) return false;
    return defaultCaptureEndpointId().compare(target, Qt::CaseInsensitive) == 0;
}

QString MicInputRouter::targetId() const {
    QString previous;
    QString target;
    state_read(state_path_, &previous, &target);
    return target;
}

QString MicInputRouter::previousId() const {
    QString previous;
    QString target;
    state_read(state_path_, &previous, &target);
    return previous;
}

}  // namespace fennec::platform