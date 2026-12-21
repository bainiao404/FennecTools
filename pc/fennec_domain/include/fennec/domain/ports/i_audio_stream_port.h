// PC→phone audio mirror port (M5, AUDIO_*). Implementations own the capture/encode
// worker; callbacks may arrive on any thread and must be marshalled by the consumer.
#pragma once

#include <functional>
#include <string>

namespace fennec::domain {

struct AudioStreamInfo {
    int sample_rate = 0;
    int channels = 0;
    int bitrate_kbps = 0;
    std::string asc;
};

class IAudioStreamPort {
public:
    using ConfigCallback = std::function<void(AudioStreamInfo)>;
    using FrameCallback = std::function<void(std::string aac)>;
    using FailedCallback = std::function<void(std::string error)>;

    virtual ~IAudioStreamPort() = default;

    // Callbacks should be set before start(); configuration is delivered before frames.
    virtual void setConfigCallback(ConfigCallback callback) = 0;
    virtual void setFrameCallback(FrameCallback callback) = 0;
    virtual void setFailedCallback(FailedCallback callback) = 0;

    // true when a Media Foundation AAC encoder is present (dynamic HELLO caps.AUDIO).
    [[nodiscard]] virtual bool available() const = 0;

    virtual void setBitrate(int kbps) = 0;
    [[nodiscard]] virtual int bitrate() const = 0;

    // Asynchronous: the config callback fires once the capture endpoint is open.
    // Idempotent while running. stop() is a local stop and sends no AUDIO_STOP.
    // restore_route=false keeps a driver-mode default-output takeover for a later resume.
    virtual void start() = 0;
    virtual void stop(bool restore_route = true) = 0;
};

}  // namespace fennec::domain