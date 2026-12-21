// WASAPI loopback capture + Media Foundation AAC-LC encoder (M5).
// Not thread-safe: create/start/pump/stop on the same audio worker thread.
#pragma once

#include <QByteArray>
#include <QString>

#include <cstdint>
#include <memory>
#include <vector>

namespace fennec::platform {

struct AudioStreamFormat {
    int sample_rate = 0;
    int channels = 0;
    QByteArray asc;
    int bitrate_kbps = 128;
};

class AudioCaptureEngine {
public:
    AudioCaptureEngine();
    ~AudioCaptureEngine();

    AudioCaptureEngine(const AudioCaptureEngine&) = delete;
    AudioCaptureEngine& operator=(const AudioCaptureEngine&) = delete;

    bool start(int bitrate_kbps, QString* error = nullptr);
    // Driver mode: capture the given render endpoint (already switched to virtual cable).
    bool startAt(int bitrate_kbps, const QString& endpoint_id, QString* error = nullptr);
    void stop();
    [[nodiscard]] bool running() const;
    [[nodiscard]] AudioStreamFormat format() const;

    // Drains available loopback packets into an internal PCM ring and returns exactly one
    // 1024-sample AAC frame (zero-padded when the endpoint is silent). Counters expose
    // congestion drops/underruns for AUDIO_STAT and logs.
    std::vector<std::uint8_t> encodeFrame();
    [[nodiscard]] std::uint64_t dropped_samples() const;
    [[nodiscard]] std::uint64_t underrun_samples() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

bool audio_encoder_available();

}  // namespace fennec::platform