#include "fennec/host/audio/audio_stream_service.h"

#include <QDebug>
#include <QElapsedTimer>
#include <QFile>
#include <QMetaObject>
#include <QSet>
#include <QThread>
#include <QtGlobal>

#include <algorithm>
#include <chrono>
#include <exception>
#include <utility>
#include <vector>

#include "fennec/platform/audio_capture.h"
#include "fennec/platform/audio_endpoints.h"

namespace fennec::host {

class AudioStreamWorker : public QThread {
    Q_OBJECT

public:
    AudioStreamWorker(std::uint64_t generation, int bitrate_kbps, QString endpoint_id)
        : generation_(generation),
          bitrate_kbps_(bitrate_kbps),
          endpoint_id_(std::move(endpoint_id)) {}

    void requestStop() { stop_.store(true, std::memory_order_relaxed); }

signals:
    void configured(quint64 generation, int sample_rate, int channels, int bitrate,
                    QByteArray asc);
    void frameReady(quint64 generation, QByteArray aac);
    void frameRate(quint64 generation, int fps);
    void failed(quint64 generation, QString error);

protected:
    void run() override {
        fennec::platform::AudioCaptureEngine engine;
        QString error;
        const bool started = endpoint_id_.isEmpty()
                                 ? engine.start(bitrate_kbps_, &error)
                                 : engine.startAt(bitrate_kbps_, endpoint_id_, &error);
        if (!started) {
            emit failed(static_cast<quint64>(generation_), error);
            return;
        }
        const auto format = engine.format();
        emit configured(static_cast<quint64>(generation_), format.sample_rate, format.channels,
                        format.bitrate_kbps, format.asc);
        qInfo().noquote() << "[audio] stream started:" << format.sample_rate << "Hz"
                          << format.channels << "ch" << format.bitrate_kbps << "kbps asc="
                          << format.asc.size() << "B";

        QElapsedTimer clock;
        clock.start();
        const qint64 frame_ns = 1024LL * 1'000'000'000LL / format.sample_rate;
        qint64 next_due = clock.nsecsElapsed();
        qint64 window_start = next_due;
        int window_frames = 0;
        qint64 sent_frames = 0;

        while (!stop_.load(std::memory_order_relaxed)) {
            try {
                auto aac = engine.encodeFrame();
                if (!aac.empty()) {
                    emit frameReady(static_cast<quint64>(generation_),
                                    QByteArray(reinterpret_cast<const char*>(aac.data()),
                                               static_cast<qsizetype>(aac.size())));
                    ++window_frames;
                    ++sent_frames;
                }
            } catch (const std::exception& ex) {
                emit failed(static_cast<quint64>(generation_),
                            QString::fromUtf8(ex.what()));
                break;
            }

            const qint64 now = clock.nsecsElapsed();
            if (now - window_start >= 1'000'000'000LL) {
                const auto fps = static_cast<int>(
                    window_frames * 1'000'000'000LL / (now - window_start));
                emit frameRate(static_cast<quint64>(generation_), fps);
                window_start = now;
                window_frames = 0;
            }

            next_due += frame_ns;
            if (now - next_due > frame_ns * 3) {
                next_due = now;  // >3 frames behind: resync instead of bursting
            }
            while (!stop_.load(std::memory_order_relaxed)) {
                const qint64 remaining = next_due - clock.nsecsElapsed();
                if (remaining <= 0) break;
                const int ms = static_cast<int>(remaining / 1'000'000LL);
                msleep(static_cast<unsigned long>(std::clamp(ms, 1, 5)));
            }
        }

        engine.stop();
        qInfo() << "[audio] stream stopped: sentFrames=" << sent_frames
                << "droppedSamples=" << engine.dropped_samples()
                << "underrunSamples=" << engine.underrun_samples();
    }

private:
    std::uint64_t generation_ = 0;
    int bitrate_kbps_ = 128;
    QString endpoint_id_;
    std::atomic<bool> stop_{false};
};

AudioStreamService::AudioStreamService(QString route_state_path, QObject* parent)
    : QObject(parent),
      route_state_path_(std::move(route_state_path)),
      router_(route_state_path_),
      available_(fennec::platform::audio_encoder_available()) {
    qInfo() << "[audio] AAC encoder available=" << available_;
    if (!route_state_path_.isEmpty() && QFile::exists(route_state_path_)) {
        QString error;
        if (router_.recoverStale(&error)) {
            qInfo() << "[audio] recovered stale route takeover:" << route_state_path_;
        } else {
            qWarning().noquote() << "[audio] stale route recovery failed:" << error;
        }
    }
}

AudioStreamService::~AudioStreamService() {
    stopOnOwner(true);
    auto workers = workers_;
    workers_.clear();
    for (auto* base : workers) {
        auto* worker = static_cast<AudioStreamWorker*>(base);
        if (worker->isRunning()) {
            worker->requestStop();
            worker->wait(1500);
        }
        if (!worker->isRunning()) delete worker;
    }
}

void AudioStreamService::setConfigCallback(ConfigCallback callback) {
    std::lock_guard lock(callback_mutex_);
    config_callback_ = std::move(callback);
}

void AudioStreamService::setFrameCallback(FrameCallback callback) {
    std::lock_guard lock(callback_mutex_);
    frame_callback_ = std::move(callback);
}

void AudioStreamService::setFailedCallback(FailedCallback callback) {
    std::lock_guard lock(callback_mutex_);
    failed_callback_ = std::move(callback);
}

void AudioStreamService::setBitrate(int kbps) { bitrate_.store(std::clamp(kbps, 96, 256)); }

int AudioStreamService::bitrate() const { return bitrate_.load(); }

void AudioStreamService::start() {
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(
            this, [this]() { startOnOwner(); }, Qt::QueuedConnection);
        return;
    }
    startOnOwner();
}

void AudioStreamService::stop(bool restore_route) {
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(
            this, [this, restore_route]() { stopOnOwner(restore_route); },
            Qt::QueuedConnection);
        return;
    }
    stopOnOwner(restore_route);
}

void AudioStreamService::setOutputMode(AudioOutputMode mode) {
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(
            this, [this, mode]() { setOutputMode(mode); }, Qt::QueuedConnection);
        return;
    }
    mode_.store(static_cast<int>(mode));
    if (mode == AudioOutputMode::Mirror && worker_ == nullptr) restoreRoute();
}

AudioOutputMode AudioStreamService::outputMode() const {
    return static_cast<AudioOutputMode>(mode_.load());
}

void AudioStreamService::setPreferredVirtualEndpoint(QString id_or_name) {
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(
            this, [this, id_or_name = std::move(id_or_name)]() mutable {
                setPreferredVirtualEndpoint(std::move(id_or_name));
            },
            Qt::QueuedConnection);
        return;
    }
    preferred_virtual_ = std::move(id_or_name);
    if (worker_ == nullptr) restoreRoute();
}

QString AudioStreamService::preferredVirtualEndpoint() const { return preferred_virtual_; }

void AudioStreamService::setConflictProbe(ConflictProbe probe) {
    std::lock_guard lock(callback_mutex_);
    conflict_probe_ = std::move(probe);
}

std::string AudioStreamService::captureEndpointId() const {
    std::lock_guard lock(capture_mutex_);
    return active_capture_id_.toStdString();
}

void AudioStreamService::restoreRoute() {
    if (!route_applied_) return;
    QString error;
    if (router_.restore(&error)) {
        route_applied_ = false;
        qInfo() << "[audio] driver mode restored previous default output";
    } else {
        qWarning().noquote() << "[audio] driver mode route restore failed:" << error;
    }
    active_virtual_name_.clear();
}

void AudioStreamService::reportFailure(QString error) {
    qWarning().noquote() << "[audio] stream failed:" << error;
    FailedCallback callback;
    {
        std::lock_guard lock(callback_mutex_);
        callback = failed_callback_;
    }
    if (callback) callback(error.toStdString());
}

void AudioStreamService::startOnOwner() {
    if (worker_ != nullptr) return;
    QString endpoint_id;
    if (outputMode() == AudioOutputMode::Driver) {
        if (route_state_path_.isEmpty()) {
            reportFailure(QStringLiteral("driver mode has no route state path"));
            return;
        }
        const auto endpoints = fennec::platform::listRenderEndpoints();
        const fennec::platform::AudioEndpointInfo* selected = nullptr;
        for (const auto& endpoint : endpoints) {
            if (preferred_virtual_.isEmpty()) break;
            if (endpoint.id.compare(preferred_virtual_, Qt::CaseInsensitive) == 0 ||
                endpoint.friendly_name.contains(preferred_virtual_, Qt::CaseInsensitive) ||
                endpoint.interface_name.contains(preferred_virtual_, Qt::CaseInsensitive)) {
                selected = &endpoint;
                break;
            }
        }
        if (selected == nullptr) {
            for (const auto& endpoint : endpoints) {
                if (endpoint.suspected_virtual) {
                    selected = &endpoint;
                    break;
                }
            }
        }
        if (selected == nullptr) {
            reportFailure(
                QStringLiteral("未找到虚拟声卡（VB-CABLE / VAC）；驱动模式不可用"));
            return;
        }
        endpoint_id = selected->id;
        active_virtual_name_ = selected->friendly_name;
    } else {
        endpoint_id = fennec::platform::defaultRenderEndpointId();
    }

    bool conflict = false;
    {
        std::lock_guard lock(callback_mutex_);
        if (conflict_probe_ && !endpoint_id.isEmpty()) {
            conflict = conflict_probe_(endpoint_id.toStdString());
        }
    }
    if (conflict) {
        reportFailure(QStringLiteral("端点冲突（麦克风正在使用同一虚拟声卡）"));
        return;
    }

    if (outputMode() == AudioOutputMode::Driver) {
        QString error;
        if (!router_.apply(endpoint_id, &error)) {
            reportFailure(QStringLiteral("切换默认输出失败: %1").arg(error));
            return;
        }
        route_applied_ = router_.isApplied();
        qInfo().noquote() << "[audio] driver mode → default output:" << active_virtual_name_
                          << endpoint_id;
    }

    {
        std::lock_guard lock(capture_mutex_);
        active_capture_id_ = endpoint_id;
    }
    streaming_.store(true);
    ++generation_;
    const auto generation = generation_;
    auto* worker = new AudioStreamWorker(generation, bitrate_.load(), endpoint_id);
    workers_.insert(worker);
    connect(worker, &AudioStreamWorker::configured, this,
            [this](quint64 gen, int sample_rate, int channels, int bitrate, QByteArray asc) {
                onConfigured(gen, sample_rate, channels, bitrate, std::move(asc));
            });
    connect(worker, &AudioStreamWorker::frameReady, this,
            [this](quint64 gen, QByteArray aac) { onFrame(gen, std::move(aac)); });
    connect(worker, &AudioStreamWorker::failed, this,
            [this](quint64 gen, QString error) { onFailed(gen, std::move(error)); });
    connect(worker, &AudioStreamWorker::frameRate, this,
            [this](quint64 gen, int fps) {
                if (gen == generation_) last_frame_rate_.store(fps);
            });
    connect(worker, &QThread::finished, this, [this, worker]() {
        if (worker_ == worker) worker_ = nullptr;
        last_frame_rate_.store(0);
        workers_.remove(worker);
        worker->deleteLater();
    });
    worker_ = worker;
    worker->start();
}

void AudioStreamService::stopOnOwner(bool restore_route) {
    auto* worker = static_cast<AudioStreamWorker*>(worker_);
    worker_ = nullptr;
    streaming_.store(false);
    {
        std::lock_guard lock(capture_mutex_);
        active_capture_id_.clear();
    }
    ++generation_;
    last_frame_rate_.store(0);
    if (worker != nullptr) {
        worker->requestStop();
        worker->wait(300);
    }
    if (restore_route) restoreRoute();
}

void AudioStreamService::onConfigured(std::uint64_t generation, int sample_rate, int channels,
                                      int bitrate, QByteArray asc) {
    if (generation != generation_) return;
    fennec::domain::AudioStreamInfo info;
    info.sample_rate = sample_rate;
    info.channels = channels;
    info.bitrate_kbps = bitrate;
    info.asc.assign(reinterpret_cast<const char*>(asc.constData()),
                    static_cast<std::size_t>(asc.size()));
    ConfigCallback callback;
    {
        std::lock_guard lock(callback_mutex_);
        callback = config_callback_;
    }
    if (callback) callback(std::move(info));
}

void AudioStreamService::onFrame(std::uint64_t generation, QByteArray aac) {
    if (generation != generation_) return;
    FrameCallback callback;
    {
        std::lock_guard lock(callback_mutex_);
        callback = frame_callback_;
    }
    if (callback) {
        callback(std::string(reinterpret_cast<const char*>(aac.constData()),
                             static_cast<std::size_t>(aac.size())));
    }
}

void AudioStreamService::onFailed(std::uint64_t generation, QString error) {
    if (generation != generation_) return;
    qWarning().noquote() << "[audio] stream failed:" << error;
    streaming_.store(false);
    {
        std::lock_guard lock(capture_mutex_);
        active_capture_id_.clear();
    }
    restoreRoute();
    FailedCallback callback;
    {
        std::lock_guard lock(callback_mutex_);
        callback = failed_callback_;
    }
    if (callback) callback(error.toStdString());
}

}  // namespace fennec::host

#include "audio_stream_service.moc"