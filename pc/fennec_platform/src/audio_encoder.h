// Shared Media Foundation AAC-LC encoder used by the capture engine and the A0 probe.
// Internal to fennec_platform; throws AudioError on any MF failure.
#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mftransform.h>
#include <wrl/client.h>

#include <QByteArray>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace fennec::platform::detail {

using Microsoft::WRL::ComPtr;

inline constexpr int kAacFrameSamples = 1024;

class AudioError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

void check(HRESULT hr, const char* what);
QByteArray build_asc(int sample_rate, int channels);

class AacEncoder {
public:
    void configure(int sample_rate, int channels, int bitrate_kbps) {
        sample_rate_ = sample_rate;
        channels_ = channels;
        bitrate_kbps_ = bitrate_kbps;
        input_shorts_ = kAacFrameSamples * channels;
        frame_duration_hns_ = 10'000'000LL * kAacFrameSamples / sample_rate;

        IMFActivate** activates = nullptr;
        UINT32 count = 0;
        check(MFTEnumEx(MFT_CATEGORY_AUDIO_ENCODER, 0, nullptr, nullptr, &activates, &count),
              "MFTEnumEx");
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
                failures += "#" + std::to_string(i + 1) + " CoCreateInstance failed; ";
                continue;
            }
            ComPtr<IMFTransform> candidate;
            candidate.Attach(raw);
            try {
                configure_transform(candidate.Get(), sample_rate, channels, bitrate_kbps);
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
            throw AudioError("no AAC encoder accepted " + std::to_string(sample_rate) + "Hz/" +
                             std::to_string(channels) + "ch: " + failures);
        }

        MFT_OUTPUT_STREAM_INFO info{};
        check(mft_->GetOutputStreamInfo(0, &info), "GetOutputStreamInfo");
        if ((info.dwFlags & MFT_OUTPUT_STREAM_PROVIDES_SAMPLES) != 0) {
            throw AudioError("encoder PROVIDES_SAMPLES is not supported");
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

private:
    static void configure_transform(IMFTransform* mft, int sample_rate, int channels,
                                    int bitrate_kbps) {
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
                                     static_cast<UINT32>(bitrate_kbps * 1000 / 8)),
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
        if (cur_len > 0) frames.emplace_back(data, data + cur_len);
        buffer->Unlock();
    }

    ComPtr<IMFTransform> mft_;
    ComPtr<IMFSample> input_sample_;
    ComPtr<IMFMediaBuffer> input_buffer_;
    ComPtr<IMFSample> output_sample_;
    ComPtr<IMFMediaBuffer> output_buffer_;
    int sample_rate_ = 0;
    int channels_ = 0;
    int bitrate_kbps_ = 128;
    int input_shorts_ = 0;
    LONGLONG frame_duration_hns_ = 0;
    LONGLONG timestamp_hns_ = 0;
    bool begun_ = false;
};

}  // namespace fennec::platform::detail
