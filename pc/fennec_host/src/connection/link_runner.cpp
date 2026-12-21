#include "fennec/host/connection/link_runner.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QThread>

#include <algorithm>
#include <utility>

#include "fennec/domain/session.h"
#include "fennec/host/connection/frame_writer_sender.h"
#include "fennec/transport/frame_writer.h"
#include "fennec/transport/rfcomm_transport.h"

namespace fennec::host {
namespace {


bool wait_writer_idle(fennec::transport::FrameWriter* writer, int timeout_ms) {
    if (writer == nullptr) return true;
    QElapsedTimer timer;
    timer.start();
    while (!writer->isIdle() && timer.elapsed() < timeout_ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    return writer->isIdle();
}

}  // namespace

LinkRunner::LinkRunner(fennec::domain::CoreExecutor& core, fennec::domain::InjectWorker& injection,
                       const fennec::domain::HotkeyMap& hotkeys,
                       fennec::domain::IClipboardPort* clipboard,
                       fennec::domain::IClipboardTableLink* clipboard_tables,
                       const fennec::domain::IGamepad* gamepad,
                       fennec::domain::ITaskbarPort* taskbar,
                       fennec::domain::IAudioStreamPort* audio,
                       fennec::domain::IMicStreamPort* mic,
                       fennec::domain::FolderHost folder_host,
                       fennec::domain::MessageRepository* messages,
                       fennec::domain::TileHost tile_host, QObject* parent)
    : QObject(parent),
      core_(core),
      injection_(injection),
      hotkeys_(hotkeys),
      clipboard_(clipboard),
      clipboard_tables_(clipboard_tables),
      gamepad_(gamepad),
      taskbar_(taskbar),
      audio_(audio),
      mic_(mic),
      folder_host_(std::move(folder_host)),
      messages_(messages),
      tile_host_(std::move(tile_host)) {
    retry_timer_.setSingleShot(true);
    connect(&retry_timer_, &QTimer::timeout, this, &LinkRunner::startAttempt);
}

LinkRunner::~LinkRunner() {
    stop();
    retry_timer_.stop();
}

void LinkRunner::setConfig(const LinkConfig& config) {
    if (link_open_) return;
    config_ = config;
}

void LinkRunner::setClipboardSettings(bool text_enabled, bool push_on_connect,
                                      bool image_enabled, int image_max_kb) {
    clipboard_text_enabled_ = text_enabled;
    clipboard_push_on_connect_ = push_on_connect;
    clipboard_image_enabled_ = image_enabled;
    clipboard_image_max_kb_ = image_max_kb;
    if (!session_) return;
    const auto generation = generation_.load();
    core_.post([this, generation, text_enabled, push_on_connect, image_enabled,
                image_max_kb]() {
        if (generation != generation_.load() || !session_) return;
        session_->setClipboardSettings(text_enabled, push_on_connect, image_enabled,
                                       image_max_kb);
    });
}

void LinkRunner::setFileSaveDirectory(const QString& directory) {
    file_save_dir_ = directory;
    if (!session_) return;
    const auto generation = generation_.load();
    core_.post([this, generation, directory]() {
        if (generation != generation_.load() || !session_) return;
        session_->setFileSaveDirectory(directory);
    });
}

void LinkRunner::pushClipboardNow() {
    if (!session_) return;
    const auto generation = generation_.load();
    core_.post([this, generation]() {
        if (generation != generation_.load() || !session_) return;
        session_->pushClipboardNow();
    });
}

void LinkRunner::sendFile(const QString& path) {
    if (!session_) return;
    const auto generation = generation_.load();
    core_.post([this, generation, path]() {
        if (generation != generation_.load() || !session_) return;
        if (!session_->sendFile(path)) {
            qWarning() << "[host] send file rejected (busy/disconnected):" << path;
        }
    });
}

bool LinkRunner::sendChatText(const QString& text, QString* error) {
    if (error != nullptr) error->clear();
    if (!chat_ready_.load() || session_ == nullptr) {
        if (error != nullptr) *error = QStringLiteral("未连接");
        return false;
    }
    const auto generation = generation_.load();
    core_.post([this, generation, text]() {
        if (generation != generation_.load() || !session_) return;
        QString why;
        if (!session_->sendChatText(text, &why)) {
            qWarning().noquote() << "[host] chat text rejected:" << why;
        }
    });
    return true;
}

bool LinkRunner::sendChatAttachment(const QString& path, const QString& caption,
                                    QString* error) {
    if (error != nullptr) error->clear();
    if (!chat_ready_.load() || session_ == nullptr) {
        if (error != nullptr) *error = QStringLiteral("未连接");
        return false;
    }
    const auto generation = generation_.load();
    core_.post([this, generation, path, caption]() {
        if (generation != generation_.load() || !session_) return;
        QString why;
        if (!session_->sendChatAttachment(path, caption, &why)) {
            qWarning().noquote() << "[host] chat attachment rejected:" << why;
        }
    });
    return true;
}

void LinkRunner::cancelFileTransfer() {
    if (!session_) return;
    const auto generation = generation_.load();
    core_.post([this, generation]() {
        if (generation != generation_.load() || !session_) return;
        session_->cancelFileTransfer();
    });
}

void LinkRunner::notifyFolderRootsChanged() {
    notifyFolderRootsChanged(QString());
}

void LinkRunner::notifyFolderRootsChanged(const QString& changed_path) {
    if (!session_) return;
    const auto generation = generation_.load();
    core_.post([this, generation, changed_path]() {
        if (generation != generation_.load() || !session_) return;
        session_->notifyFolderRootsChanged(changed_path);
    });
}

void LinkRunner::notifyTilesChanged() {
    if (!session_) return;
    const auto generation = generation_.load();
    core_.post([this, generation]() {
        if (generation != generation_.load() || !session_) return;
        session_->notifyTilesChanged();
    });
}

void LinkRunner::setMoveScale(double scale) {
    config_.move_scale = std::clamp(scale, 0.1, 3.0);
    if (!session_) return;
    const std::uint64_t generation = generation_.load();
    const double value = config_.move_scale;
    core_.post([this, generation, value]() {
        if (generation != generation_.load() || !session_) return;
        session_->setMoveScale(value);
    });
}

void LinkRunner::updateLanInfo(std::optional<fennec::protocol::LanInfo> info) {
    lan_info_ = std::move(info);
    if (!session_) return;
    const std::uint64_t generation = generation_.load();
    const auto snapshot = lan_info_;
    core_.post([this, generation, snapshot]() {
        if (generation != generation_.load() || !session_) return;
        session_->updateLanInfo(snapshot);
    });
}

void LinkRunner::start() {
    if (state_ == LinkState::Connecting || state_ == LinkState::Connected ||
        state_ == LinkState::Reconnecting) {
        return;
    }
    stopping_ = false;
    retry_count_ = 0;
    stats_ = LinkStats{};
    retry_timer_.stop();
    startAttempt();
}

int LinkRunner::backoffDelayMs(int failed_attempt) {
    switch (failed_attempt) {
        case 1: return 1000;
        case 2: return 2000;
        case 3: return 4000;
        case 4: return 8000;
        case 5: return 15000;
        default: return 30000;
    }
}

void LinkRunner::startAttempt() {
    if (stopping_) return;
    emit retryCleared();
    ++stats_.attempts;
    createLink();
    if (retry_count_ > 0) {
        setState(LinkState::Reconnecting,
                 QStringLiteral("第 %1 次重连尝试…").arg(stats_.attempts));
    } else {
        setState(LinkState::Connecting, QStringLiteral("正在连接…"));
    }
    if (!config_.address.isEmpty()) {
        const QBluetoothAddress address(config_.address);
        if (address.isNull()) {
            onTransportError(QStringLiteral("invalid Bluetooth address"));
            return;
        }
        transport_->startByAddress(address);
    } else {
        transport_->startByName(config_.device_name);
    }
}

void LinkRunner::createLink() {
    ++generation_;
    const std::uint64_t generation = generation_.load();

    transport_ = std::make_unique<fennec::transport::RfcommTransport>();
    writer_ = std::make_unique<fennec::transport::FrameWriter>();
    writer_->start(*transport_);
    sender_ = std::make_unique<FrameWriterSender>(*writer_);
    session_ = std::make_unique<fennec::domain::Session>(core_, *sender_, injection_, &hotkeys_,
                                                     clipboard_, gamepad_, taskbar_, audio_,
                                                     mic_, folder_host_, messages_, tile_host_);
    session_->setClipboardTableLink(clipboard_tables_);
    const QString peer_key = QStringLiteral("bt:") +
                             (config_.address.isEmpty() ? config_.device_name : config_.address);
    peer_key_ = peer_key;
    chat_ready_.store(false);
    session_->setPeerIdentity(peer_key, config_.device_name);
    session_->setMoveScale(config_.move_scale);
    session_->setClipboardSettings(clipboard_text_enabled_, clipboard_push_on_connect_,
                                   clipboard_image_enabled_, clipboard_image_max_kb_);
    session_->setFileSaveDirectory(file_save_dir_);
    link_open_ = true;

    connect(transport_.get(), &fennec::transport::RfcommTransport::connected, this,
            [this, generation]() {
                if (generation != generation_.load() || !link_open_) return;
                onTransportConnected();
            });
    connect(transport_.get(), &fennec::transport::RfcommTransport::frameReceived, this,
            [this, generation](fennec::protocol::ParsedFrame frame) {
                core_.post([this, generation, frame = std::move(frame)]() mutable {
                    if (generation != generation_.load() || !session_) return;
                    session_->handleFrame(std::move(frame));
                });
            });
    connect(transport_.get(), &fennec::transport::RfcommTransport::error, this,
            [this, generation](const QString& message) {
                if (generation != generation_.load() || !link_open_) return;
                onTransportError(message);
            });
    connect(transport_.get(), &fennec::transport::RfcommTransport::disconnected, this,
            [this, generation](const QString& reason) {
                if (generation != generation_.load() || !link_open_) return;
                onTransportDisconnected(reason);
            });

    // Session signals are emitted on the core thread; receiver (this) lives on the main
    // thread, so these connections are queued.
    connect(session_.get(), &fennec::domain::Session::handshakeCompleted, this,
            [this, generation](const QString& peer, std::uint16_t version,
                               std::uint32_t caps) {
                if (generation != generation_.load() || !link_open_) return;
                onHandshake(peer, version, caps);
            });
    connect(session_.get(), &fennec::domain::Session::closed, this,
            [this, generation](const QString& reason) {
                if (generation != generation_.load() || !link_open_) return;
                onSessionClosed(reason);
            });
    connect(session_.get(), &fennec::domain::Session::fileTransferProgress, this,
            &LinkRunner::fileTransferProgress, Qt::QueuedConnection);
    connect(session_.get(), &fennec::domain::Session::clipboardPushStarted, this,
            &LinkRunner::clipboardPushStarted, Qt::QueuedConnection);
    connect(session_.get(), &fennec::domain::Session::clipboardPushFinished, this,
            &LinkRunner::clipboardPushFinished, Qt::QueuedConnection);
    connect(session_.get(), &fennec::domain::Session::clipboardPasteApplied, this,
            &LinkRunner::clipboardPasteApplied, Qt::QueuedConnection);
    connect(session_.get(), &fennec::domain::Session::chatChanged, this,
            &LinkRunner::chatChanged, Qt::QueuedConnection);
    connect(session_.get(), &fennec::domain::Session::chatAttachmentProgress, this,
            &LinkRunner::chatAttachmentProgress, Qt::QueuedConnection);
}

void LinkRunner::onTransportConnected() {
    const std::uint64_t generation = generation_.load();
    core_.post([this, generation]() {
        if (generation != generation_.load() || !session_) return;
        session_->start();
        session_->updateLanInfo(lan_info_);
    });
    setState(LinkState::Connecting, QStringLiteral("RFCOMM 已连接，握手中…"));
}

void LinkRunner::onHandshake(QString peer, std::uint16_t version, std::uint32_t caps) {
    if (!link_open_) return;
    if (stats_.attempts > 1) ++stats_.reconnects;
    retry_count_ = 0;
    chat_ready_.store(true);
    setState(LinkState::Connected,
             QStringLiteral("已连接 %1 (ver=%2 caps=0x%3)")
                 .arg(peer)
                 .arg(version)
                 .arg(caps, 8, 16, QLatin1Char('0')));
    emit connected(peer, version, caps);
}

void LinkRunner::onTransportError(const QString& message) {
    if (stopping_ || finalizing_ || !link_open_) return;
    emit linkEnded(message);
    emit errorOccurred(message);
    scheduleFinalize(message);
}

void LinkRunner::onTransportDisconnected(const QString& reason) {
    if (stopping_ || finalizing_ || !link_open_) return;
    emit linkEnded(reason);
    scheduleFinalize(reason);
}

void LinkRunner::onSessionClosed(const QString& reason) {
    if (stopping_ || finalizing_ || !link_open_) return;
    emit linkEnded(reason);
    scheduleFinalize(reason);
}

void LinkRunner::scheduleFinalize(const QString& reason) {
    if (!link_open_ || finalizing_ || end_scheduled_) return;
    end_scheduled_ = true;
    pending_end_reason_ = reason;
    QMetaObject::invokeMethod(this, [this]() { runDeferredEnd(); }, Qt::QueuedConnection);
}

void LinkRunner::runDeferredEnd() {
    end_scheduled_ = false;
    if (!link_open_ || stopping_ || finalizing_) return;
    const QString reason = pending_end_reason_;
    finalizeLink(false, reason);
    maybeRetry(reason);
}

void LinkRunner::finalizeLink(bool graceful, const QString& reason, std::uint8_t bye_reason) {
    if (finalizing_) return;
    qInfo().noquote() << "[link] finalize start:" << reason;
    finalizing_ = true;
    link_open_ = false;
    chat_ready_.store(false);
    const std::uint64_t generation = generation_.load();

    if (session_) {
        if (graceful) {
            core_.post([this, generation, bye_reason]() {
                if (generation != generation_.load() || !session_) return;
                session_->stop(bye_reason);
            });
        } else {
            core_.post([this, generation, reason]() {
                if (generation != generation_.load() || !session_) return;
                session_->handleDisconnected(reason);
            });
        }
        core_.flush(std::chrono::milliseconds(1500));
        if (graceful) {
            // BYE must reach the socket thread before the transport closes.
            wait_writer_idle(writer_.get(), 500);
        }
    }

    ++generation_;  // invalidate any callbacks still queued from this link
    core_.flush(std::chrono::milliseconds(500));

    if (writer_) stats_.writer_stats = writer_->stats();
    if (writer_) writer_->stop();
    if (transport_) transport_->stop();
    core_.flush(std::chrono::milliseconds(500));

    session_.reset();
    sender_.reset();
    writer_.reset();
    transport_.reset();
    finalizing_ = false;
    qInfo().noquote() << "[link] finalize done:" << reason;
}

void LinkRunner::maybeRetry(const QString& reason) {
    if (stopping_) {
        setState(LinkState::Stopped, QStringLiteral("已停止"));
        return;
    }
    const bool exhausted =
        config_.max_retries <= 0 || retry_count_ >= config_.max_retries;
    if (exhausted) {
        setState(LinkState::Stopped, QStringLiteral("已停止"));
        emit retryCleared();
        emit gaveUp(reason);
        return;
    }

    ++retry_count_;
    const int delay = backoffDelayMs(retry_count_);
    stats_.last_delay_ms = delay;
    setState(LinkState::Reconnecting,
             QStringLiteral("连接断开（%1）；%2 秒后重试（%3/%4）")
                 .arg(reason)
                 .arg(static_cast<double>(delay) / 1000.0, 0, 'f', 1)
                 .arg(retry_count_)
                 .arg(config_.max_retries));
    emit retryScheduled(retry_count_, delay, config_.max_retries);
    retry_timer_.start(delay);
}

void LinkRunner::stop() {
    if (stopping_) return;
    stopping_ = true;
    retry_timer_.stop();
    emit retryCleared();
    end_scheduled_ = false;
    if (link_open_ || session_ || writer_ || transport_) {
        finalizeLink(true, QStringLiteral("local stop"));
    }
    setState(LinkState::Stopped, QStringLiteral("已停止"));
}

void LinkRunner::stopForTransportSwitch() {
    if (stopping_) return;
    stopping_ = true;
    retry_timer_.stop();
    emit retryCleared();
    end_scheduled_ = false;
    if (link_open_ || session_ || writer_ || transport_) {
        finalizeLink(true, QStringLiteral("transport switch"),
                     fennec::protocol::bye_reason::TransportSwitch);
    }
    setState(LinkState::Stopped, QStringLiteral("已切换到局域网"));
}

void LinkRunner::setState(LinkState state, const QString& text) {
    state_ = state;
    qInfo().noquote() << "[link]" << text;
    emit stateChanged(text);
}

}  // namespace fennec::host