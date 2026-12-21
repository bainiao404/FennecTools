#include "fennec/host/audio/mic_stream_service.h"

#include <QDebug>
#include <QElapsedTimer>
#include <QFile>
#include <QMetaObject>
#include <QThread>
#include <QTimer>

#include <algorithm>
#include <chrono>
#include <exception>
#include <utility>

#include "fennec/protocol/constants.h"

namespace fennec::host {
namespace {

constexpr int QueueCapacity = 32;
constexpr int TargetBufferMs = 100;
constexpr int MaxBufferMs = 180;
constexpr int LoopSleepMs = 5;

}  // namespace

class MicRenderWorker {
public:
    MicRenderWorker(MicStreamService* service, std::uint64_t generation,
                    fennec::domain::MicStreamConfig config, QString render_endpoint_id)
        : service_(service),
          generation_(generation),
          config_(std::move(config)),
          render_endpoint_id_(std::move(render_endpoint_id)) {}

    void requestStop() { stop_.store(true, std::memory_order_relaxed); }

    void run() {
        fennec::platform::MicRenderEngine engine;
        QString error;
        const auto asc = std::string(reinterpret_cast<const char*>(config_.asc.data()),
                                     config_.asc.size());
        if (!engine.start(asc, static_cast<int>(config_.sample_rate), config_.channels,
                          render_endpoint_id_, &error)) {
            service_->onWorkerFailed(generation_, error);
            return;
        }
        QElapsedTimer clock;
        clock.start();
        const int frame_ms =
            std::max(1, 1000 * 1024 / static_cast<int>(config_.sample_rate));
        std::vector<std::int16_t> pending;
        int pending_offset = 0;
        bool in_underrun = false;
        qint64 stat_window = clock.nsecsElapsed();
        int stat_frames = 0;

        try {
            while (!stop_.load(std::memory_order_relaxed)) {
                bool wrote = false;
                if (!pending.empty()) {
                    const int written = engine.write(pending.data(),
                                                     static_cast<int>(pending.size()),
                                                     pending_offset);
                    pending_offset += written;
                    if (pending_offset >= static_cast<int>(pending.size())) {
                        pending.clear();
                        pending_offset = 0;
                    }
                    wrote = written > 0;
                }

                const int padding = engine.paddingMs();
                service_->setBuffered(padding);

                {
                    std::lock_guard lock(service_->state_mutex_);
                    while (!service_->queue_.empty() &&
                           padding + static_cast<int>(service_->queue_.size()) * frame_ms >
                               MaxBufferMs) {
                        service_->queue_.pop_front();
                        service_->dropped_.fetch_add(1, std::memory_order_relaxed);
                    }
                }

                if (pending.empty() && padding < TargetBufferMs) {
                    auto data = service_->popData();
                    if (data.has_value() && !data->empty()) {
                        ++stat_frames;
                        auto pcm = engine.decode(data->data(), data->size());
                        if (!pcm.empty()) {
                            const int written = engine.write(
                                pcm.data(), static_cast<int>(pcm.size()), 0);
                            if (written < static_cast<int>(pcm.size())) {
                                pending = std::move(pcm);
                                pending_offset = written;
                            }
                            wrote = wrote || written > 0;
                        }
                    }
                }

                if (!wrote && pending.empty() && engine.paddingMs() == 0) {
                    engine.writeSilence(480);
                    const qint64 elapsed_ms = clock.elapsed();
                    if (elapsed_ms > 300 && !in_underrun) {
                        in_underrun = true;
                        service_->addUnderrun();
                    }
                } else if (wrote) {
                    in_underrun = false;
                }

                const qint64 now = clock.nsecsElapsed();
                if (now - stat_window >= 1'000'000'000LL) {
                    const int fps = static_cast<int>(
                        stat_frames * 1'000'000'000LL / (now - stat_window));
                    stat_frames = 0;
                    stat_window = now;
                    service_->onWorkerStat(
                        generation_, engine.paddingMs(),
                        service_->underruns_.load(std::memory_order_relaxed),
                        service_->dropped_.load(std::memory_order_relaxed), fps);
                }

                QThread::msleep(static_cast<unsigned long>(pending.empty() ? LoopSleepMs : 2));
            }
            engine.stop();
            service_->onWorkerFinished(generation_);
        } catch (const std::exception& ex) {
            engine.stop();
            service_->onWorkerFailed(generation_, QString::fromUtf8(ex.what()));
        }
    }

private:
    MicStreamService* service_;
    std::uint64_t generation_;
    fennec::domain::MicStreamConfig config_;
    QString render_endpoint_id_;
    std::atomic<bool> stop_{false};
};

MicStreamService::MicStreamService(QString route_state_path, QObject* parent)
    : QObject(parent),
      route_state_path_(std::move(route_state_path)),
      router_(route_state_path_) {
    cfg_timer_ = new QTimer(this);
    cfg_timer_->setSingleShot(true);
    connect(cfg_timer_, &QTimer::timeout, this, [this]() {
        std::string error = "等待 MIC_CFG 超时";
        {
            std::lock_guard lock(state_mutex_);
            if (!armed_ || generation_ != timer_generation_) return;
            armed_ = false;
            active_.store(false);
            ++generation_;
            queue_.clear();
            frame_rate_.store(0);
            buffered_ms_.store(0);
        }
        qWarning() << "[mic] configuration timeout (3s)";
        restoreRoute();
        StopCallback callback;
        {
            std::lock_guard lock(callback_mutex_);
            callback = stop_callback_;
        }
        if (callback) callback(fennec::protocol::mic::stop_reason::Failed, error);
    });
    if (!route_state_path_.isEmpty() && QFile::exists(route_state_path_)) {
        QString error;
        if (router_.recoverStale(&error)) {
            qInfo() << "[mic] recovered stale default-capture takeover";
        } else {
            qWarning().noquote() << "[mic] stale route recovery failed:" << error;
        }
    }
    refreshAvailability();
}

MicStreamService::~MicStreamService() {
    stopInternal(true);
    if (cfg_timer_ != nullptr) cfg_timer_->stop();
}

void MicStreamService::setStatCallback(StatCallback callback) {
    std::lock_guard lock(callback_mutex_);
    stat_callback_ = std::move(callback);
}

void MicStreamService::setStopCallback(StopCallback callback) {
    std::lock_guard lock(callback_mutex_);
    stop_callback_ = std::move(callback);
}

void MicStreamService::setConflictProbe(ConflictProbe probe) {
    std::lock_guard lock(callback_mutex_);
    conflict_probe_ = std::move(probe);
}

std::string MicStreamService::renderEndpointId() const {
    std::lock_guard lock(state_mutex_);
    return active_render_id_.toStdString();
}

void MicStreamService::setAutoTakeover(bool enabled) {
    auto_takeover_.store(enabled);
}

QString MicStreamService::preferredRender() const {
    std::lock_guard lock(state_mutex_);
    return preferred_render_;
}

QString MicStreamService::preferredCapture() const {
    std::lock_guard lock(state_mutex_);
    return preferred_capture_;
}

QString MicStreamService::activeRenderName() const {
    std::lock_guard lock(state_mutex_);
    return active_render_name_;
}

bool MicStreamService::routeApplied() const {
    std::lock_guard lock(state_mutex_);
    return route_applied_;
}

void MicStreamService::setPreferredEndpoints(QString render, QString capture) {
    {
        std::lock_guard lock(state_mutex_);
        preferred_render_ = std::move(render);
        preferred_capture_ = std::move(capture);
    }
    refreshAvailability();
}

void MicStreamService::refreshAvailability() {
    if (!fennec::platform::audio_decoder_available()) {
        available_.store(false);
        return;
    }
    QString render;
    QString capture;
    {
        std::lock_guard lock(state_mutex_);
        render = preferred_render_;
        capture = preferred_capture_;
    }
    fennec::platform::MicDeliveryEndpoints endpoints;
    QString error;
    available_.store(fennec::platform::resolveMicEndpoints(render, capture, &endpoints, &error));
}

void MicStreamService::request(bool on) {
    if (!on) {
        stopInternal(true);
        qInfo() << "[mic] MIC_REQ on=0 → stopped";
        return;
    }
    {
        std::lock_guard lock(state_mutex_);
        if (armed_ || active_.load()) return;
    }
    QString preferred_render;
    QString preferred_capture;
    {
        std::lock_guard lock(state_mutex_);
        preferred_render = preferred_render_;
        preferred_capture = preferred_capture_;
    }
    fennec::platform::MicDeliveryEndpoints endpoints;
    QString error;
    if (!fennec::platform::resolveMicEndpoints(preferred_render, preferred_capture, &endpoints,
                                          &error)) {
        qWarning().noquote() << "[mic] MIC_REQ on=1 failed:" << error;
        StopCallback callback;
        {
            std::lock_guard lock(callback_mutex_);
            callback = stop_callback_;
        }
        if (callback) callback(fennec::protocol::mic::stop_reason::Failed, error.toStdString());
        return;
    }
    bool conflict = false;
    {
        std::lock_guard lock(callback_mutex_);
        if (conflict_probe_) conflict = conflict_probe_(endpoints.render.id.toStdString());
    }
    if (conflict) {
        const std::string reason = "端点冲突（音频流送占用同一虚拟声卡）";
        qWarning() << "[mic] MIC_REQ rejected: audio capture already uses"
                   << endpoints.render.displayName();
        StopCallback callback;
        {
            std::lock_guard lock(callback_mutex_);
            callback = stop_callback_;
        }
        if (callback) callback(fennec::protocol::mic::stop_reason::Conflict, reason);
        return;
    }

    std::uint64_t generation = 0;
    {
        std::lock_guard lock(state_mutex_);
        if (armed_ || active_.load()) return;
        endpoints_ = endpoints;
        active_render_id_ = endpoints.render.id;
        active_render_name_ = endpoints.render.displayName();
        active_capture_id_ = endpoints.capture.id;
        queue_.clear();
        armed_ = true;
        active_.store(true);
        dropped_.store(0);
        underruns_.store(0);
        frame_rate_.store(0);
        buffered_ms_.store(0);
        generation = ++generation_;
    }
    qInfo().noquote() << "[mic] MIC_REQ on=1 → ready (render"
                      << endpoints.render.displayName() << "/ capture"
                      << endpoints.capture.displayName() << ")";
    QMetaObject::invokeMethod(
        this,
        [this, generation]() { armCfgTimer(generation); }, Qt::QueuedConnection);
}

void MicStreamService::configure(const fennec::domain::MicStreamConfig& config) {
    if (config.codec != 1 || config.sample_rate < 8000 || config.sample_rate > 48000 ||
        config.channels < 1 || config.channels > 2 || config.asc.empty() ||
        config.asc.size() > 5) {
        {
            std::lock_guard lock(state_mutex_);
            if (!armed_) return;
            armed_ = false;
            active_.store(false);
            ++generation_;
        }
        qWarning() << "[mic] invalid MIC_CFG";
        restoreRoute();
        StopCallback callback;
        {
            std::lock_guard callback_lock(callback_mutex_);
            callback = stop_callback_;
        }
        if (callback) {
            callback(fennec::protocol::mic::stop_reason::Failed, "手机音频参数非法");
        }
        return;
    }
    std::uint64_t generation = 0;
    fennec::platform::MicDeliveryEndpoints endpoints;
    {
        std::lock_guard lock(state_mutex_);
        if (!armed_) return;
        if (worker_ != nullptr) return;
        armed_ = false;
        endpoints = endpoints_;
        generation = ++generation_;
        queue_.clear();
        active_.store(true);
    }
    cancelCfgTimer();

    bool applied = false;
    if (auto_takeover_.load()) {
        QString route_error;
        applied = router_.apply(endpoints.capture, &route_error);
        if (!route_error.isEmpty()) {
            qWarning().noquote() << "[mic] default-capture takeover skipped:" << route_error;
        } else if (applied) {
            qInfo().noquote() << "[mic] default capture →" << endpoints.capture.displayName();
        }
    }
    {
        std::lock_guard lock(state_mutex_);
        route_applied_ = applied;
    }

    joinWorker();
    auto* worker = new MicRenderWorker(this, generation, config, endpoints.render.id);
    {
        std::lock_guard lock(state_mutex_);
        worker_ = worker;
    }
    worker_thread_ = std::thread([worker]() {
        worker->run();
        delete worker;
    });
    qInfo() << "[mic] MIC_CFG" << config.sample_rate << "Hz" << config.channels << "ch"
            << config.bitrate_kbps << "kbps asc=" << config.asc.size()
            << "→ render" << endpoints.render.displayName();
}

void MicStreamService::data(std::vector<std::uint8_t> aac) {
    if (aac.empty()) return;
    std::lock_guard lock(state_mutex_);
    if (!active_.load()) return;
    if (queue_.size() >= static_cast<std::size_t>(QueueCapacity)) {
        queue_.pop_front();
        dropped_.fetch_add(1, std::memory_order_relaxed);
    }
    queue_.push_back(std::move(aac));
}

void MicStreamService::stop() { stopInternal(true); }

void MicStreamService::stopInternal(bool restore_route) {
    std::thread thread;
    MicRenderWorker* worker = nullptr;
    {
        std::lock_guard lock(state_mutex_);
        if (!armed_ && worker_ == nullptr && !active_.load()) {
            if (restore_route) {
                // Still allow route restoration from a prior suspended state.
            } else {
                return;
            }
        }
        armed_ = false;
        active_.store(false);
        ++generation_;
        queue_.clear();
        frame_rate_.store(0);
        buffered_ms_.store(0);
        worker = worker_;
        worker_ = nullptr;
        if (worker_thread_.joinable()) thread = std::move(worker_thread_);
    }
    if (worker != nullptr) worker->requestStop();
    if (thread.joinable()) thread.join();
    if (restore_route) restoreRoute();
}

void MicStreamService::armCfgTimer(std::uint64_t generation) {
    std::lock_guard lock(state_mutex_);
    if (!armed_ || generation != generation_) return;
    timer_generation_ = generation;
    cfg_timer_->start(3000);
}

void MicStreamService::cancelCfgTimer() {
    QMetaObject::invokeMethod(
        this,
        [this]() {
            if (cfg_timer_ != nullptr) cfg_timer_->stop();
        },
        Qt::QueuedConnection);
}

void MicStreamService::onWorkerStat(std::uint64_t generation, int buffered_ms, int underruns,
                                    int dropped, int fps) {
    {
        std::lock_guard lock(state_mutex_);
        if (generation != generation_) return;
        frame_rate_.store(fps);
        buffered_ms_.store(buffered_ms);
    }
    StatCallback callback;
    {
        std::lock_guard lock(callback_mutex_);
        callback = stat_callback_;
    }
    if (callback) {
        callback(static_cast<std::uint16_t>(std::min(buffered_ms, 65535)),
                 static_cast<std::uint16_t>(std::min(underruns, 65535)),
                 static_cast<std::uint16_t>(std::min(dropped, 65535)));
    }
}

void MicStreamService::onWorkerFailed(std::uint64_t generation, const QString& error) {
    {
        std::lock_guard lock(state_mutex_);
        if (generation != generation_) return;
        active_.store(false);
        armed_ = false;
        ++generation_;
        queue_.clear();
        frame_rate_.store(0);
        buffered_ms_.store(0);
        worker_ = nullptr;
    }
    qWarning().noquote() << "[mic] render failed:" << error;
    restoreRoute();
    StopCallback callback;
    {
        std::lock_guard lock(callback_mutex_);
        callback = stop_callback_;
    }
    if (callback) callback(fennec::protocol::mic::stop_reason::Failed, error.toStdString());
}

void MicStreamService::onWorkerFinished(std::uint64_t generation) {
    std::lock_guard lock(state_mutex_);
    if (generation != generation_) return;
    frame_rate_.store(0);
    buffered_ms_.store(0);
}

void MicStreamService::joinWorker() {
    std::thread thread;
    {
        std::lock_guard lock(state_mutex_);
        if (worker_thread_.joinable()) thread = std::move(worker_thread_);
        worker_ = nullptr;
    }
    if (thread.joinable()) thread.join();
}

void MicStreamService::restoreRoute() {
    std::lock_guard lock(state_mutex_);
    if (!route_applied_) return;
    route_applied_ = false;
    QString error;
    if (router_.restore(&error)) {
        qInfo() << "[mic] restored previous default capture endpoint";
    } else {
        qWarning().noquote() << "[mic] default-capture restore failed:" << error;
    }
}

std::optional<std::vector<std::uint8_t>> MicStreamService::popData() {
    std::lock_guard lock(state_mutex_);
    if (queue_.empty()) return std::nullopt;
    auto data = std::move(queue_.front());
    queue_.pop_front();
    return data;
}

std::size_t MicStreamService::queuedFrames() const {
    std::lock_guard lock(state_mutex_);
    return queue_.size();
}

void MicStreamService::addDropped(int frames) {
    dropped_.fetch_add(frames, std::memory_order_relaxed);
}

void MicStreamService::addUnderrun() {
    underruns_.fetch_add(1, std::memory_order_relaxed);
}

void MicStreamService::setBuffered(int ms) {
    buffered_ms_.store(ms);
}

}  // namespace fennec::host