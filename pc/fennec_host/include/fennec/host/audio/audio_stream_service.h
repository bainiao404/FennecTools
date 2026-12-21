// PC audio mirror service (M5-1): dedicated capture/encode thread + AUDIO_* port.
#pragma once

#include <QByteArray>
#include <QObject>
#include <QSet>
#include <QString>

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>

#include "fennec/domain/ports/i_audio_stream_port.h"
#include "fennec/platform/audio_route.h"

class QThread;

namespace fennec::host {

class AudioStreamWorker;

enum class AudioOutputMode { Mirror, Driver };

class AudioStreamService final : public QObject, public fennec::domain::IAudioStreamPort {
    Q_OBJECT

public:
    explicit AudioStreamService(QString route_state_path = {}, QObject* parent = nullptr);
    ~AudioStreamService() override;

    AudioStreamService(const AudioStreamService&) = delete;
    AudioStreamService& operator=(const AudioStreamService&) = delete;

    void setConfigCallback(ConfigCallback callback) override;
    void setFrameCallback(FrameCallback callback) override;
    void setFailedCallback(FailedCallback callback) override;

    [[nodiscard]] bool available() const override { return available_; }
    void setBitrate(int kbps) override;
    [[nodiscard]] int bitrate() const override;

    void start() override;
    void stop(bool restore_route = true) override;

    // Driver mode (M5-3): take over the default output before capture and restore it on
    // stop/session end/failure. Suspend (file/clipboard busy) keeps the route applied.
    void setOutputMode(AudioOutputMode mode);
    [[nodiscard]] AudioOutputMode outputMode() const;
    void setPreferredVirtualEndpoint(QString id_or_name);
    [[nodiscard]] QString preferredVirtualEndpoint() const;
    [[nodiscard]] bool routeApplied() const { return route_applied_; }
    [[nodiscard]] QString activeVirtualName() const { return active_virtual_name_; }

    // Loopback guard: rejects start when the mic is rendering to the endpoint this
    // stream would capture (driver mode CABLE Input, or a default set to the cable).
    using ConflictProbe = std::function<bool(const std::string& capture_endpoint_id)>;
    void setConflictProbe(ConflictProbe probe);
    [[nodiscard]] bool streaming() const { return streaming_.load(); }
    [[nodiscard]] std::string captureEndpointId() const;

    // Per-second frame rate for the UI/log (0 when idle).
    [[nodiscard]] int lastFrameRate() const { return last_frame_rate_; }

private:
    void startOnOwner();
    void stopOnOwner(bool restore_route);
    void restoreRoute();
    void reportFailure(QString error);
    void onConfigured(std::uint64_t generation, int sample_rate, int channels, int bitrate,
                      QByteArray asc);
    void onFrame(std::uint64_t generation, QByteArray aac);
    void onFailed(std::uint64_t generation, QString error);

    mutable std::mutex callback_mutex_;
    ConfigCallback config_callback_;
    FrameCallback frame_callback_;
    FailedCallback failed_callback_;
    ConflictProbe conflict_probe_;

    mutable std::mutex capture_mutex_;
    QString active_capture_id_;

    std::atomic<int> bitrate_{128};
    std::atomic<int> last_frame_rate_{0};
    std::atomic<bool> available_{false};
    std::atomic<bool> streaming_{false};
    std::atomic<int> mode_{static_cast<int>(AudioOutputMode::Mirror)};
    QString preferred_virtual_;  // owner-thread only
    QString route_state_path_;
    fennec::platform::AudioOutputRouter router_;
    bool route_applied_ = false;
    QString active_virtual_name_;

    QThread* worker_ = nullptr;  // owner-thread only
    QSet<QThread*> workers_;     // includes workers still shutting down
    std::uint64_t generation_ = 0;
};

}  // namespace fennec::host