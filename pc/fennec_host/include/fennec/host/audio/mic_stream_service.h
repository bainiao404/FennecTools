// Phone microphone service (M5-4): MIC_* queue, AAC decode + WASAPI render + route takeover.
#pragma once

#include <QObject>
#include <QString>

#include <atomic>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "fennec/domain/ports/i_mic_stream_port.h"
#include "fennec/platform/audio_mic.h"

class QTimer;

namespace fennec::host {

class MicRenderWorker;

class MicStreamService final : public QObject, public fennec::domain::IMicStreamPort {
    Q_OBJECT

public:
    explicit MicStreamService(QString route_state_path, QObject* parent = nullptr);
    ~MicStreamService() override;

    MicStreamService(const MicStreamService&) = delete;
    MicStreamService& operator=(const MicStreamService&) = delete;

    void setStatCallback(StatCallback callback) override;
    void setStopCallback(StopCallback callback) override;
    void setConflictProbe(ConflictProbe probe) override;

    [[nodiscard]] bool available() const override { return available_.load(); }
    [[nodiscard]] bool streaming() const override { return active_.load(); }
    [[nodiscard]] std::string renderEndpointId() const override;

    void request(bool on) override;
    void configure(const fennec::domain::MicStreamConfig& config) override;
    void data(std::vector<std::uint8_t> aac) override;
    void stop() override;

    // Mic settings (M5-4).
    void setAutoTakeover(bool enabled);
    [[nodiscard]] bool autoTakeover() const { return auto_takeover_.load(); }
    void setPreferredEndpoints(QString render, QString capture);
    [[nodiscard]] QString preferredRender() const;
    [[nodiscard]] QString preferredCapture() const;
    [[nodiscard]] QString activeRenderName() const;
    [[nodiscard]] int lastFrameRate() const { return frame_rate_.load(); }
    [[nodiscard]] int lastBufferedMs() const { return buffered_ms_.load(); }
    [[nodiscard]] bool routeApplied() const;

private:
    friend class MicRenderWorker;

    void refreshAvailability();
    void stopInternal(bool restore_route);
    void armCfgTimer(std::uint64_t generation);
    void cancelCfgTimer();
    void onWorkerStat(std::uint64_t generation, int buffered_ms, int underruns, int dropped,
                      int fps);
    void onWorkerFailed(std::uint64_t generation, const QString& error);
    void onWorkerFinished(std::uint64_t generation);
    void joinWorker();
    void restoreRoute();

    // Worker bridge.
    std::optional<std::vector<std::uint8_t>> popData();
    [[nodiscard]] std::size_t queuedFrames() const;
    void addDropped(int frames);
    void addUnderrun();
    void setBuffered(int ms);

    mutable std::mutex callback_mutex_;
    StatCallback stat_callback_;
    StopCallback stop_callback_;
    ConflictProbe conflict_probe_;

    mutable std::mutex state_mutex_;
    QString preferred_render_;
    QString preferred_capture_;
    QString active_render_id_;
    QString active_render_name_;
    QString active_capture_id_;
    std::deque<std::vector<std::uint8_t>> queue_;
    std::thread worker_thread_;
    MicRenderWorker* worker_ = nullptr;
    std::uint64_t generation_ = 0;
    bool armed_ = false;
    bool route_applied_ = false;

    std::atomic<bool> available_{false};
    std::atomic<bool> active_{false};
    std::atomic<bool> auto_takeover_{false};
    std::atomic<int> dropped_{0};
    std::atomic<int> underruns_{0};
    std::atomic<int> frame_rate_{0};
    std::atomic<int> buffered_ms_{0};

    QString route_state_path_;
    fennec::platform::MicInputRouter router_;
    fennec::platform::MicDeliveryEndpoints endpoints_;
    QTimer* cfg_timer_ = nullptr;
    std::uint64_t timer_generation_ = 0;
};

}  // namespace fennec::host