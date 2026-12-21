#include "fennec/platform/audio_probe.h"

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

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace fennec::platform {
namespace {

using Microsoft::WRL::ComPtr;

constexpr int kAacFrameSamples = 1024;
constexpr int kBitrateKbps = 128;

// CLSID_MMDeviceEnumerator is declared EXTERN_C but not exported by mmdevapi.lib on this
// SDK; defining it locally avoids a link dependency (same GUID as mmdeviceapi.h).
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

std::uint64_t filetime_to_u64(const FILETIME& ft) {
    ULARGE_INTEGER value{};
    value.LowPart = ft.dwLowDateTime;
    value.HighPart = ft.dwHighDateTime;
    return value.QuadPart;
}

double process_cpu_seconds() {
    FILETIME creation{}, exit{}, kernel{}, user{};
    if (!GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user)) return 0.0;
    return static_cast<double>(filetime_to_u64(kernel) + filetime_to_u64(user)) / 1e7;
}

QByteArray build_asc(int sample_rate, int channels) {
    static constexpr int kRates[] = {96000, 88200, 64000, 48000, 44100, 32000, 24000,
                                     22050, 16000, 12000, 11025, 8000,  7350};
    int index = -1;
    for (int i = 0; i < static_cast<int>(std::size(kRates)); ++i) {
        if (kRates[i] == sample_rate) {
            index = i;
            break;
        }
    }
    if (index < 0) throw ProbeError("sample rate not in AAC frequency table");
    if (channels < 1 || channels > 2) throw ProbeError("unsupported channel count");
    const auto asc = (2 << 11) | (index << 7) | (channels << 3);
    QByteArray out(2, '\0');
    out[0] = static_cast<char>((asc >> 8) & 0xFF);
    out[1] = static_cast<char>(asc & 0xFF);
    return out;
}

class AacEncoder {
public:
    void configure(int sample_rate, int channels) {
        sample_rate_ = sample_rate;
        channels_ = channels;
        input_shorts_ = kAacFrameSamples * channels;
        frame_duration_hns_ = 10'000'000LL * kAacFrameSamples / sample_rate;

        IMFActivate** activates = nullptr;
        UINT32 count = 0;
        check(MFTEnumEx(MFT_CATEGORY_AUDIO_ENCODER, 0, nullptr, nullptr, &activates, &count),
              "MFTEnumEx");
        std::fprintf(stderr, "[a0] encoder MFT count=%u\n", count);
        std::string failures;
        for (UINT32 i = 0; i < count && mft_ == nullptr; ++i) {
            ComPtr<IMFActivate> activate;
            activate.Attach(activates[i]);
            activates[i] = nullptr;  // ownership moved into ComPtr
            GUID clsid{};
            if (FAILED(activate->GetGUID(MFT_TRANSFORM_CLSID_Attribute, &clsid))) {
                continue;
            }
            IMFTransform* raw = nullptr;
            const HRESULT hr = CoCreateInstance(clsid, nullptr, CLSCTX_INPROC_SERVER,
                                                IID_PPV_ARGS(&raw));
            if (FAILED(hr) || raw == nullptr) {
                failures += "#" + std::to_string(i + 1) + " CoCreateInstance failed; ";
                continue;
            }
            ComPtr<IMFTransform> candidate;
            candidate.Attach(raw);
            try {
                configure_transform(candidate.Get(), sample_rate, channels);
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
            throw ProbeError("no AAC encoder accepted " + std::to_string(sample_rate) + "Hz/" +
                             std::to_string(channels) + "ch: " + failures);
        }

        MFT_OUTPUT_STREAM_INFO info{};
        check(mft_->GetOutputStreamInfo(0, &info), "GetOutputStreamInfo");
        if ((info.dwFlags & MFT_OUTPUT_STREAM_PROVIDES_SAMPLES) != 0) {
            throw ProbeError("encoder is PROVIDES_SAMPLES (not supported by this probe)");
        }
        check(MFCreateSample(input_sample_.GetAddressOf()), "MFCreateSample(input)");
        check(MFCreateMemoryBuffer(static_cast<DWORD>(input_shorts_ * 2),
                                   input_buffer_.GetAddressOf()),
              "MFCreateMemoryBuffer(input)");
        check(MFCreateSample(output_sample_.GetAddressOf()), "MFCreateSample(output)");
        check(MFCreateMemoryBuffer(std::max<DWORD>(info.cbSize, 64 * 1024),
                                   output_buffer_.GetAddressOf()),
              "MFCreateMemoryBuffer(output)");
        check(output_sample_->AddBuffer(output_buffer_.Get()), "AddBuffer(output)");
    }

    void begin() {
        check(mft_->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0), "BeginStreaming");
        check(mft_->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0), "StartOfStream");
        begun_ = true;
    }

    void encode(const std::int16_t* pcm, std::vector<std::vector<std::uint8_t>>& frames) {
        BYTE* data = nullptr;
        DWORD max_len = 0;
        DWORD cur_len = 0;
        check(input_buffer_->Lock(&data, &max_len, &cur_len), "Lock(input)");
        std::memcpy(data, pcm, static_cast<std::size_t>(input_shorts_) * 2);
        input_buffer_->Unlock();
        check(input_buffer_->SetCurrentLength(static_cast<DWORD>(input_shorts_ * 2)),
              "SetCurrentLength(input)");
        check(input_sample_->RemoveAllBuffers(), "RemoveAllBuffers(input)");
        check(input_sample_->AddBuffer(input_buffer_.Get()), "AddBuffer(input)");
        check(input_sample_->SetSampleTime(timestamp_hns_), "SetSampleTime");
        check(input_sample_->SetSampleDuration(frame_duration_hns_), "SetSampleDuration");
        timestamp_hns_ += frame_duration_hns_;
        const HRESULT hr = mft_->ProcessInput(0, input_sample_.Get(), 0);
        check(hr, "ProcessInput");
        drain_output(frames);
    }

    void drain(std::vector<std::vector<std::uint8_t>>& frames) {
        if (!begun_) return;
        check(mft_->ProcessMessage(MFT_MESSAGE_COMMAND_DRAIN, 0), "Drain");
        while (true) {
            MFT_OUTPUT_DATA_BUFFER output{};
            output.dwStreamID = 0;
            output.pSample = output_sample_.Get();
            DWORD status = 0;
            const HRESULT hr = mft_->ProcessOutput(0, 1, &output, &status);
            if (output.pEvents != nullptr) output.pEvents->Release();
            if (hr == MF_E_TRANSFORM_NEED_MORE_INPUT) break;
            check(hr, "ProcessOutput(drain)");
            if (output.pSample != nullptr && output.pSample != output_sample_.Get()) {
                output.pSample->Release();
            }
            read_output(frames);
        }
    }

    [[nodiscard]] int sample_rate() const { return sample_rate_; }
    [[nodiscard]] int channels() const { return channels_; }

private:
    static void configure_transform(IMFTransform* mft, int sample_rate, int channels) {
        ComPtr<IMFMediaType> output_type;
        check(MFCreateMediaType(output_type.GetAddressOf()), "MFCreateMediaType(output)");
        check(output_type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio), "SetGUID(major)");
        check(output_type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC), "SetGUID(aac)");
        check(output_type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,
                                     static_cast<UINT32>(sample_rate)),
              "SetUINT32(sampleRate)");
        check(output_type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS,
                                     static_cast<UINT32>(channels)),
              "SetUINT32(channels)");
        check(output_type->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND,
                                     static_cast<UINT32>(kBitrateKbps * 1000 / 8)),
              "SetUINT32(avgBytes)");
        check(output_type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16), "SetUINT32(bits)");
        check(output_type->SetUINT32(MF_MT_AAC_PAYLOAD_TYPE, 0), "SetUINT32(payload)");
        check(mft->SetOutputType(0, output_type.Get(), 0), "SetOutputType");

        ComPtr<IMFMediaType> input_type;
        check(MFCreateMediaType(input_type.GetAddressOf()), "MFCreateMediaType(input)");
        check(input_type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio), "SetGUID(major in)");
        check(input_type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM), "SetGUID(pcm)");
        check(input_type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,
                                    static_cast<UINT32>(sample_rate)),
              "SetUINT32(sampleRate in)");
        check(input_type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS,
                                    static_cast<UINT32>(channels)),
              "SetUINT32(channels in)");
        check(input_type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16), "SetUINT32(bits in)");
        check(mft->SetInputType(0, input_type.Get(), 0), "SetInputType");
    }

    void drain_output(std::vector<std::vector<std::uint8_t>>& frames) {
        while (true) {
            MFT_OUTPUT_DATA_BUFFER output{};
            output.dwStreamID = 0;
            output.pSample = output_sample_.Get();
            DWORD status = 0;
            const HRESULT hr = mft_->ProcessOutput(0, 1, &output, &status);
            if (output.pEvents != nullptr) output.pEvents->Release();
            if (hr == MF_E_TRANSFORM_NEED_MORE_INPUT) break;
            check(hr, "ProcessOutput");
            if (output.pSample != nullptr && output.pSample != output_sample_.Get()) {
                output.pSample->Release();
            }
            if (output.pSample == nullptr) continue;
            read_output(frames);
        }
    }

    void read_output(std::vector<std::vector<std::uint8_t>>& frames) {
        ComPtr<IMFMediaBuffer> buffer;
        check(output_sample_->ConvertToContiguousBuffer(buffer.GetAddressOf()),
              "ConvertToContiguousBuffer");
        BYTE* data = nullptr;
        DWORD max_len = 0;
        DWORD cur_len = 0;
        check(buffer->Lock(&data, &max_len, &cur_len), "Lock(output)");
        if (cur_len > 0) {
            frames.emplace_back(data, data + cur_len);
        }
        buffer->Unlock();
    }

    ComPtr<IMFTransform> mft_;
    ComPtr<IMFSample> input_sample_;
    ComPtr<IMFMediaBuffer> input_buffer_;
    ComPtr<IMFSample> output_sample_;
    ComPtr<IMFMediaBuffer> output_buffer_;
    int sample_rate_ = 0;
    int channels_ = 0;
    int input_shorts_ = 0;
    LONGLONG frame_duration_hns_ = 0;
    LONGLONG timestamp_hns_ = 0;
    bool begun_ = false;
};

class WasapiLoopback {
public:
    void open() {
        check(CoCreateInstance(kClsidMMDeviceEnumerator, nullptr, CLSCTX_ALL,
                               IID_PPV_ARGS(device_enumerator_.GetAddressOf())),
              "MMDeviceEnumerator");
        check(device_enumerator_->GetDefaultAudioEndpoint(eRender, eConsole,
                                                          device_.GetAddressOf()),
              "GetDefaultAudioEndpoint");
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

    // Reads all available packets, appending interleaved PCM16 into `pcm`.
    // Returns number of source frames (per channel) captured.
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
            throw ProbeError("unsupported WASAPI mix sample format (bits=" +
                             std::to_string(bits) + ")");
        }
    }

    bool is_float_format() const {
        if (mix_format_->wFormatTag == WAVE_FORMAT_IEEE_FLOAT) return true;
        if (mix_format_->wFormatTag == WAVE_FORMAT_EXTENSIBLE &&
            mix_format_->cbSize >= 22) {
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

void write_wav(const QString& path, int sample_rate, int channels,
               const std::vector<std::int16_t>& pcm) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return;
    const auto data_bytes = static_cast<std::uint32_t>(pcm.size() * 2);
    const std::uint32_t riff_size = 36 + data_bytes;
    auto write_u16 = [&file](std::uint16_t v) {
        char b[2] = {static_cast<char>(v & 0xFF), static_cast<char>((v >> 8) & 0xFF)};
        file.write(b, 2);
    };
    auto write_u32 = [&file](std::uint32_t v) {
        char b[4] = {static_cast<char>(v & 0xFF), static_cast<char>((v >> 8) & 0xFF),
                     static_cast<char>((v >> 16) & 0xFF), static_cast<char>((v >> 24) & 0xFF)};
        file.write(b, 4);
    };
    file.write("RIFF", 4);
    write_u32(riff_size);
    file.write("WAVEfmt ", 8);
    write_u32(16);
    write_u16(1);
    write_u16(static_cast<std::uint16_t>(channels));
    write_u32(static_cast<std::uint32_t>(sample_rate));
    write_u32(static_cast<std::uint32_t>(sample_rate * channels * 2));
    write_u16(static_cast<std::uint16_t>(channels * 2));
    write_u16(16);
    file.write("data", 4);
    write_u32(data_bytes);
    file.write(reinterpret_cast<const char*>(pcm.data()), static_cast<qint64>(data_bytes));
}

}  // namespace

AudioProbeResult run_audio_a0(int seconds, const QString& out_dir) {
    AudioProbeResult result;
    seconds = std::clamp(seconds, 1, 60);
    const double wall_start = static_cast<double>(GetTickCount64()) / 1000.0;
    const double cpu_start = process_cpu_seconds();

    bool com_initialized = false;
    bool mf_started = false;
    std::vector<std::int16_t> pcm;
    std::vector<std::int16_t> all_pcm;
    std::vector<std::uint8_t> aac;
    std::vector<std::vector<std::uint8_t>> frames;

    try {
        const HRESULT com_hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (SUCCEEDED(com_hr)) {
            com_initialized = true;
        } else if (com_hr != RPC_E_CHANGED_MODE) {
            check(com_hr, "CoInitializeEx");
        }
        std::fprintf(stderr, "[a0] com ready\n");
        check(MFStartup(MF_VERSION, MFSTARTUP_FULL), "MFStartup");
        mf_started = true;
        std::fprintf(stderr, "[a0] MF ready\n");

        // Keep COM objects scoped so they are released before MFShutdown/CoUninitialize.
        {
        WasapiLoopback capture;
        AacEncoder encoder;

        capture.open();
        std::fprintf(stderr, "[a0] capture open: %dHz %dch tag=0x%04X\n", capture.sample_rate(),
                     capture.channels(), capture.format_tag());
        result.sample_rate = capture.sample_rate();
        result.channels = capture.channels();
        result.mix_format_tag = capture.format_tag();
        result.asc = build_asc(result.sample_rate, result.channels);

        encoder.configure(result.sample_rate, result.channels);
        std::fprintf(stderr, "[a0] encoder ready\n");
        encoder.begin();
        std::fprintf(stderr, "[a0] streaming\n");

        const int frame_shorts = kAacFrameSamples * result.channels;
        const double loop_start = static_cast<double>(GetTickCount64()) / 1000.0;
        const double deadline = loop_start + seconds;
        while (static_cast<double>(GetTickCount64()) / 1000.0 < deadline) {
            const auto before = pcm.size();
            const auto got = capture.read(pcm);
            all_pcm.insert(all_pcm.end(), pcm.begin() + static_cast<std::ptrdiff_t>(before),
                           pcm.end());
            result.captured_frames += static_cast<qint64>(got);
            std::size_t offset = 0;
            while (pcm.size() - offset >= static_cast<std::size_t>(frame_shorts)) {
                encoder.encode(pcm.data() + offset, frames);
                offset += static_cast<std::size_t>(frame_shorts);
            }
            if (offset > 0) pcm.erase(pcm.begin(), pcm.begin() + static_cast<std::ptrdiff_t>(offset));
            if (got == 0) Sleep(2);
        }

        // Feed the remaining partial frame zero-padded so the duration is represented.
        if (!pcm.empty()) {
            std::vector<std::int16_t> tail(static_cast<std::size_t>(frame_shorts), 0);
            std::copy(pcm.begin(), pcm.end(), tail.begin());
            encoder.encode(tail.data(), frames);
        }
        encoder.drain(frames);

        for (const auto& frame : frames) {
            aac.insert(aac.end(), frame.begin(), frame.end());
            result.aac_bytes += static_cast<qint64>(frame.size());
        }
        result.aac_frames = static_cast<int>(frames.size());
        result.pcm_bytes = static_cast<qint64>(result.captured_frames) * result.channels * 2;
        result.ok = result.aac_frames > 0 && result.asc.size() == 2;
        capture.close();
        }  // capture/encoder destructors release COM before MFShutdown
    } catch (const std::exception& ex) {
        result.error = QString::fromUtf8(ex.what());
        result.ok = false;
    }

    if (mf_started) MFShutdown();
    if (com_initialized) CoUninitialize();

    result.wall_seconds = static_cast<double>(GetTickCount64()) / 1000.0 - wall_start;
    result.cpu_seconds = process_cpu_seconds() - cpu_start;
    result.cpu_percent = result.wall_seconds > 0 ? result.cpu_seconds / result.wall_seconds * 100.0
                                                 : 0.0;

    if (result.ok && !out_dir.isEmpty()) {
        QDir().mkpath(out_dir);
        QFile asc_file(QDir(out_dir).filePath(QStringLiteral("a0.asc")));
        if (asc_file.open(QIODevice::WriteOnly)) asc_file.write(result.asc);
        QFile aac_file(QDir(out_dir).filePath(QStringLiteral("a0.aac")));
        if (aac_file.open(QIODevice::WriteOnly)) {
            aac_file.write(reinterpret_cast<const char*>(aac.data()),
                           static_cast<qint64>(aac.size()));
        }
        QFile frames_file(QDir(out_dir).filePath(QStringLiteral("a0.frames")));
        if (frames_file.open(QIODevice::WriteOnly)) {
            for (const auto& frame : frames) {
                const auto length = static_cast<std::uint32_t>(frame.size());
                char prefix[4] = {static_cast<char>(length & 0xFF),
                                  static_cast<char>((length >> 8) & 0xFF),
                                  static_cast<char>((length >> 16) & 0xFF),
                                  static_cast<char>((length >> 24) & 0xFF)};
                frames_file.write(prefix, 4);
                frames_file.write(reinterpret_cast<const char*>(frame.data()),
                                  static_cast<qint64>(frame.size()));
            }
        }
        write_wav(QDir(out_dir).filePath(QStringLiteral("a0.wav")), result.sample_rate,
                  result.channels, all_pcm);
    }

    return result;
}

}  // namespace fennec::platform
