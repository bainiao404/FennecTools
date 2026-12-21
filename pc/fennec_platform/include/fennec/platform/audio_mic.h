// Phone microphone delivery (M5-4): MF AAC-LC decode + WASAPI render to a virtual cable.
#pragma once

#include <QString>

#include <cstdint>
#include <memory>
#include <vector>

#include "fennec/platform/audio_endpoints.h"

namespace fennec::platform {

struct MicDeliveryEndpoints {
    AudioEndpointInfo render;   // where decoded phone audio is written (e.g. CABLE Input)
    AudioEndpointInfo capture;  // paired recording endpoint (e.g. CABLE Output)
};

bool audio_decoder_available();
bool resolveMicEndpoints(const QString& preferred_render, const QString& preferred_capture,
                         MicDeliveryEndpoints* endpoints, QString* error);

// Diagnostic: records a capture endpoint and returns PCM RMS (0..32767) + source frames.
bool measureCaptureLevel(const QString& endpoint_id, int seconds, double* rms,
                         std::int64_t* frames, QString* error);

// Not thread-safe: create/start/decode/write/stop on the same mic worker thread.
class MicRenderEngine {
public:
    MicRenderEngine();
    ~MicRenderEngine();

    MicRenderEngine(const MicRenderEngine&) = delete;
    MicRenderEngine& operator=(const MicRenderEngine&) = delete;

    bool start(const std::string& asc, int sample_rate, int channels,
               const QString& render_endpoint_id, QString* error = nullptr);
    void stop();
    [[nodiscard]] bool running() const;
    [[nodiscard]] int channels() const;
    [[nodiscard]] int sampleRate() const;

    // Decodes one raw AAC frame to interleaved PCM16 samples (0..n).
    std::vector<std::int16_t> decode(const std::uint8_t* data, std::size_t size);
    // Writes as much as the shared render buffer accepts; offsets are in samples.
    int write(const std::int16_t* pcm, int samples, int offset_samples);
    int writeSilence(int frames);
    [[nodiscard]] int paddingMs() const;
    [[nodiscard]] int bufferFrames() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Default recording endpoint takeover for mic auto-takeover, with crash recovery.
class MicInputRouter {
public:
    explicit MicInputRouter(QString state_path);

    bool apply(const AudioEndpointInfo& capture, QString* error = nullptr);
    bool restore(QString* error = nullptr);
    bool recoverStale(QString* error = nullptr);
    [[nodiscard]] bool isApplied() const;
    [[nodiscard]] QString targetId() const;
    [[nodiscard]] QString previousId() const;

private:
    QString state_path_;
};

}  // namespace fennec::platform