#include "fennec/platform/audio_capture.h"

#include "audio_encoder.h"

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

#include <algorithm>
#include <array>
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

using detail::AacEncoder;
using detail::AudioError;
using detail::build_asc;
using detail::check;
using detail::kAacFrameSamples;


// Same local CLSID definition as audio_probe.cpp: mmdevapi.lib on this SDK does not
// export CLSID_MMDeviceEnumerator even though mmdeviceapi.h declares it.
const CLSID kClsidMMDeviceEnumerator = {
    0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}};


class WasapiLoopback {
public:
    void open(const QString& endpoint_id = {}) {
        check(CoCreateInstance(kClsidMMDeviceEnumerator, nullptr, CLSCTX_ALL,
                               IID_PPV_ARGS(device_enumerator_.GetAddressOf())),
              "MMDeviceEnumerator");
        if (endpoint_id.isEmpty()) {
            check(device_enumerator_->GetDefaultAudioEndpoint(eRender, eConsole,
                                                              device_.GetAddressOf()),
                  "GetDefaultAudioEndpoint");
        } else {
            const auto* id = reinterpret_cast<LPCWSTR>(endpoint_id.utf16());
            check(device_enumerator_->GetDevice(id, device_.GetAddressOf()),
                  "GetDevice(endpoint)");
        }
        check(device_->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                reinterpret_cast<void**>(client_.GetAddressOf())),
              "Activate IAudioClient");
        check(client_->GetMixFormat(&mix_format_), "GetMixFormat");
        sample_rate_ = static_cast<int>(mix_format_->nSamplesPerSec);
        channels_ = mix_format_->nChannels;
        format_tag_ = mix_format_->wFormatTag;
        check(client_->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK,
                                  2'000'000, 0, mix_format_, nullptr),
              "Initialize loopback");
        check(client_->GetService(IID_PPV_ARGS(capture_.GetAddressOf())), "GetService(capture)");
        check(client_->Start(), "IAudioClient::Start");
        started_ = true;
    }

    std::uint64_t read(std::vector<std::int16_t>& pcm) {
        std::uint64_t total_frames = 0;
        UINT32 packet = 0;
        check(capture_->GetNextPacketSize(&packet), "GetNextPacketSize");
        while (packet > 0) {
            BYTE* data = nullptr;
            UINT32 frames = 0;
            DWORD flags = 0;
            UINT64 device_position = 0;
            UINT64 qpc = 0;
            check(capture_->GetBuffer(&data, &frames, &flags, &device_position, &qpc),
                  "GetBuffer");
            if (frames > 0) {
                if ((flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0 || data == nullptr) {
                    pcm.insert(pcm.end(), static_cast<std::size_t>(frames) * channels_, 0);
                } else {
                    append_frames(data, frames, pcm);
                }
                total_frames += frames;
            }
            check(capture_->ReleaseBuffer(frames), "ReleaseBuffer");
            check(capture_->GetNextPacketSize(&packet), "GetNextPacketSize");
        }
        return total_frames;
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

    ~WasapiLoopback() { close(); }

    [[nodiscard]] int sample_rate() const { return sample_rate_; }
    [[nodiscard]] int channels() const { return channels_; }
    [[nodiscard]] int format_tag() const { return format_tag_; }

private:
    void append_frames(const BYTE* data, UINT32 frames, std::vector<std::int16_t>& out) const {
        const int bits = mix_format_->wBitsPerSample;
        const int channels = channels_;
        const bool is_float = is_float_format();
        const std::size_t count = static_cast<std::size_t>(frames) * channels;
        out.reserve(out.size() + count);
        if (is_float && bits == 32) {
            const auto* src = reinterpret_cast<const float*>(data);
            for (std::size_t i = 0; i < count; ++i) {
                const float v = std::clamp(src[i], -1.0f, 1.0f);
                out.push_back(static_cast<std::int16_t>(std::lrint(v * 32767.0f)));
            }
        } else if (!is_float && bits == 16) {
            const auto* src = reinterpret_cast<const std::int16_t*>(data);
            out.insert(out.end(), src, src + count);
        } else if (!is_float && bits == 32) {
            const auto* src = reinterpret_cast<const std::int32_t*>(data);
            for (std::size_t i = 0; i < count; ++i) {
                out.push_back(static_cast<std::int16_t>(src[i] >> 16));
            }
        } else if (!is_float && bits == 24) {
            for (std::size_t i = 0; i < count; ++i) {
                const std::uint32_t v = static_cast<std::uint32_t>(data[i * 3]) |
                                        (static_cast<std::uint32_t>(data[i * 3 + 1]) << 8) |
                                        (static_cast<std::uint32_t>(data[i * 3 + 2]) << 16);
                out.push_back(static_cast<std::int16_t>(static_cast<std::int32_t>(v << 8) >> 16));
            }
        } else {
            throw AudioError("unsupported WASAPI mix sample format (bits=" +
                             std::to_string(bits) + ")");
        }
    }

    bool is_float_format() const {
        if (mix_format_->wFormatTag == WAVE_FORMAT_IEEE_FLOAT) return true;
        if (mix_format_->wFormatTag == WAVE_FORMAT_EXTENSIBLE && mix_format_->cbSize >= 22) {
            const auto* ext = reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(mix_format_);
            if (IsEqualGUID(ext->SubFormat, KSDATAFORMAT_SUBTYPE_IEEE_FLOAT)) return true;
            if (IsEqualGUID(ext->SubFormat, KSDATAFORMAT_SUBTYPE_PCM)) return false;
        }
        return false;
    }

    ComPtr<IMMDeviceEnumerator> device_enumerator_;
    ComPtr<IMMDevice> device_;
    ComPtr<IAudioClient> client_;
    ComPtr<IAudioCaptureClient> capture_;
    WAVEFORMATEX* mix_format_ = nullptr;
    int sample_rate_ = 0;
    int channels_ = 0;
    int format_tag_ = 0;
    bool started_ = false;
};

struct ComScope {
    bool com_initialized = false;
    bool mf_started = false;

    void open() {
        const HRESULT com_hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (SUCCEEDED(com_hr)) {
            com_initialized = true;
        } else if (com_hr != RPC_E_CHANGED_MODE) {
            check(com_hr, "CoInitializeEx");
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

}  // namespace

struct AudioCaptureEngine::Impl {
    ComScope com;
    std::unique_ptr<WasapiLoopback> capture;
    std::unique_ptr<AacEncoder> encoder;
    std::vector<std::int16_t> pcm;
    std::deque<std::vector<std::uint8_t>> pending_frames;
    AudioStreamFormat format;
    std::uint64_t dropped_samples = 0;
    std::uint64_t underrun_samples = 0;
    bool running = false;
};

AudioCaptureEngine::AudioCaptureEngine() : impl_(std::make_unique<Impl>()) {}

AudioCaptureEngine::~AudioCaptureEngine() { stop(); }

bool AudioCaptureEngine::start(int bitrate_kbps, QString* error) {
    return startAt(bitrate_kbps, QString(), error);
}

bool AudioCaptureEngine::startAt(int bitrate_kbps, const QString& endpoint_id,
                                 QString* error) {
    stop();
    try {
        impl_->com.open();
        impl_->capture = std::make_unique<WasapiLoopback>();
        impl_->capture->open(endpoint_id);
        const int rate = impl_->capture->sample_rate();
        const int channels = impl_->capture->channels();
        if (channels < 1 || channels > 2) {
            throw AudioError("unsupported loopback channel count " + std::to_string(channels));
        }
        impl_->encoder = std::make_unique<AacEncoder>();
        impl_->encoder->configure(rate, channels, bitrate_kbps);
        impl_->encoder->begin();
        impl_->format.sample_rate = rate;
        impl_->format.channels = channels;
        impl_->format.asc = build_asc(rate, channels);
        impl_->format.bitrate_kbps = bitrate_kbps;
        impl_->pcm.clear();
        impl_->pending_frames.clear();
        impl_->dropped_samples = 0;
        impl_->underrun_samples = 0;
        impl_->running = true;
        return true;
    } catch (const std::exception& ex) {
        if (error != nullptr) *error = QString::fromUtf8(ex.what());
        stop();
        return false;
    }
}

void AudioCaptureEngine::stop() {
    if (impl_->capture) {
        impl_->capture->close();
        impl_->capture.reset();
    }
    impl_->encoder.reset();
    impl_->pcm.clear();
    impl_->pending_frames.clear();
    impl_->format = AudioStreamFormat{};
    impl_->com.close();
    impl_->running = false;
}

bool AudioCaptureEngine::running() const { return impl_->running; }

AudioStreamFormat AudioCaptureEngine::format() const { return impl_->format; }

std::vector<std::uint8_t> AudioCaptureEngine::encodeFrame() {
    if (!impl_->running) return {};
    try {
        auto& pcm = impl_->pcm;
        impl_->capture->read(pcm);

        const int channels = impl_->format.channels;
        const std::size_t frame_shorts = static_cast<std::size_t>(kAacFrameSamples) * channels;
        const std::size_t capacity = std::max(frame_shorts * 12, frame_shorts * 2);

        // Congestion after a link stall: drop the oldest backlog but keep two frames so
        // the next two sends do not immediately underrun.
        if (pcm.size() > capacity - frame_shorts * 2) {
            const std::size_t drop = pcm.size() - (capacity - frame_shorts * 2);
            pcm.erase(pcm.begin(), pcm.begin() + static_cast<std::ptrdiff_t>(drop));
            impl_->dropped_samples += drop;
        }

        std::vector<std::int16_t> frame(frame_shorts, 0);
        const std::size_t take = std::min(pcm.size(), frame_shorts);
        std::copy_n(pcm.begin(), take, frame.begin());
        impl_->underrun_samples += frame_shorts - take;
        pcm.erase(pcm.begin(), pcm.begin() + static_cast<std::ptrdiff_t>(take));

        std::vector<std::vector<std::uint8_t>> encoded;
        impl_->encoder->encode(frame.data(), encoded);
        for (auto& bytes : encoded) impl_->pending_frames.push_back(std::move(bytes));
    } catch (const std::exception&) {
        impl_->running = false;
        throw;
    }
    if (impl_->pending_frames.empty()) return {};
    auto frame = std::move(impl_->pending_frames.front());
    impl_->pending_frames.pop_front();
    return frame;
}

std::uint64_t AudioCaptureEngine::dropped_samples() const { return impl_->dropped_samples; }

std::uint64_t AudioCaptureEngine::underrun_samples() const { return impl_->underrun_samples; }

bool audio_encoder_available() {
    ComScope com;
    try {
        com.open();
        IMFActivate** activates = nullptr;
        UINT32 count = 0;
        check(MFTEnumEx(MFT_CATEGORY_AUDIO_ENCODER, 0, nullptr, nullptr, &activates, &count),
              "MFTEnumEx");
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

}  // namespace fennec::platform