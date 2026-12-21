#include "fennec/host/connection/lan_session_runner.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QMetaObject>
#include <QThread>

#include <chrono>
#include <utility>

#include "fennec/domain/session.h"
#include "fennec/host/connection/frame_writer_sender.h"
#include "fennec/transport/frame_writer.h"
#include "fennec/transport/lan/tcp_transport.h"

namespace fennec::host {
namespace {

using namespace std::chrono_literals;

bool wait_until_open(fennec::transport::TcpTransport* transport, int timeout_ms) {
    QElapsedTimer timer;
    timer.start();
    while (!transport->isOpen() && timer.elapsed() < timeout_ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    return transport->isOpen();
}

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

LanSessionRunner::LanSessionRunner(fennec::domain::CoreExecutor& core,
                                   fennec::domain::InjectWorker& injection,
                                   const fennec::domain::HotkeyMap& hotkeys,
                                   fennec::domain::IClipboardPort* clipboard,
                                   fennec::domain::IClipboardTableLink* clipboard_tables,
                                   const fennec::domain::IGamepad* gamepad,
                                   fennec::domain::ITaskbarPort* taskbar,
                                   fennec::domain::IAudioStreamPort* audio,
                                   fennec::domain::IMicStreamPort* mic,
                                   fennec::domain::FolderHost folder_host,
                                   std::function<void(fennec::transport::TcpTransport*)>
                                       dispose_transport,
                                   fennec::domain::MessageRepository* messages,
                                   fennec::domain::TileHost tile_host,
                                   QObject* parent)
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
      dispose_transport_(std::move(dispose_transport)),
      messages_(messages),
      tile_host_(std::move(tile_host)) {}

LanSessionRunner::~LanSessionRunner() {
    if (active_) finalize(true, QStringLiteral("runner destroyed"),
                          fennec::protocol::bye_reason::Normal, false);
}

bool LanSessionRunner::start(fennec::transport::TcpTransport* transport, QString device_id,
                             QString device_name, double move_scale) {
    if (transport == nullptr || active_ || session_) return false;

    transport_ = transport;
    device_id_ = std::move(device_id);
    device_name_ = std::move(device_name);
    active_ = true;
    starting_ = true;
    session_started_ = false;
    chat_ready_.store(false);
    end_scheduled_ = false;
    finalizing_ = false;
    pending_end_reason_.clear();
    pending_frames_.clear();
    ++generation_;
    const std::uint64_t generation = generation_;

    writer_ = std::make_unique<fennec::transport::FrameWriter>();
    writer_->start(*transport_);
    sender_ = std::make_unique<FrameWriterSender>(*writer_);
    session_ = std::make_unique<fennec::domain::Session>(
        core_, *sender_, injection_, &hotkeys_, clipboard_, gamepad_, taskbar_, audio_,
        mic_, folder_host_, messages_, tile_host_);
    session_->setClipboardTableLink(clipboard_tables_);
    session_->setPeerIdentity(QStringLiteral("lan:") + device_id_, device_name_);
    session_->setMoveScale(move_scale);
    session_->setHeartbeat(true);
    session_->setClipboardSettings(clipboard_text_enabled_, clipboard_push_on_connect_,
                                   clipboard_image_enabled_, clipboard_image_max_kb_);
    session_->setFileSaveDirectory(file_save_dir_);

    connect(transport_, &fennec::transport::TcpTransport::frameReceived, this,
            [this, generation](fennec::protocol::ParsedFrame frame) {
                if (generation != generation_ || !active_) return;
                onFrame(std::move(frame));
            });
    connect(transport_, &fennec::transport::TcpTransport::error, this,
            [this, generation](const QString& message) {
                if (generation != generation_ || !active_) return;
                scheduleEnd(message);
            });
    connect(transport_, &fennec::transport::TcpTransport::disconnected, this,
            [this, generation](const QString& reason) {
                if (generation != generation_ || !active_) return;
                scheduleEnd(QStringLiteral("lan disconnected: %1").arg(reason));
            });
    connect(session_.get(), &fennec::domain::Session::handshakeCompleted, this,
            [this, generation](const QString& peer, std::uint16_t version,
                               std::uint32_t caps) {
                if (generation != generation_ || !active_) return;
                onHandshake(peer, version, caps);
            });
    connect(session_.get(), &fennec::domain::Session::closed, this,
            [this, generation](const QString& reason) {
                if (generation != generation_ || !active_) return;
                onSessionClosed(reason);
            });
    connect(session_.get(), &fennec::domain::Session::fileTransferProgress, this,
            &LanSessionRunner::fileTransferProgress, Qt::QueuedConnection);
    connect(session_.get(), &fennec::domain::Session::clipboardPushStarted, this,
            &LanSessionRunner::clipboardPushStarted, Qt::QueuedConnection);
    connect(session_.get(), &fennec::domain::Session::clipboardPushFinished, this,
            &LanSessionRunner::clipboardPushFinished, Qt::QueuedConnection);
    connect(session_.get(), &fennec::domain::Session::clipboardPasteApplied, this,
            &LanSessionRunner::clipboardPasteApplied, Qt::QueuedConnection);
    connect(session_.get(), &fennec::domain::Session::chatChanged, this,
            &LanSessionRunner::chatChanged, Qt::QueuedConnection);
    connect(session_.get(), &fennec::domain::Session::chatAttachmentProgress, this,
            &LanSessionRunner::chatAttachmentProgress, Qt::QueuedConnection);

    QMetaObject::invokeMethod(transport_, [transport]() { transport->start(); },
                              Qt::QueuedConnection);
    if (!wait_until_open(transport_, 1500)) {
        starting_ = false;
        qWarning() << "[lan-session] authenticated transport did not open";
        finalize(false,
                 pending_end_reason_.isEmpty() ? QStringLiteral("transport not open")
                                               : pending_end_reason_,
                 fennec::protocol::bye_reason::Normal, false);
        return false;
    }
    if (end_scheduled_) {
        starting_ = false;
        finalize(false, pending_end_reason_, fennec::protocol::bye_reason::Normal, false);
        return false;
    }

    // Session starts before any queued inbound frames are forwarded, so the peer HELLO
    // cannot be dropped during the transport-open handoff.
    session_started_ = true;
    core_.post([this, generation]() {
        if (generation != generation_ || !session_) return;
        session_->start();
    });
    for (auto& frame : pending_frames_) {
        core_.post([this, generation, frame = std::move(frame)]() mutable {
            if (generation != generation_ || !session_) return;
            session_->handleFrame(std::move(frame));
        });
    }
    pending_frames_.clear();
    starting_ = false;
    qInfo().noquote() << "[lan-session] started for" << device_name_ << device_id_;
    return true;
}

void LanSessionRunner::setClipboardSettings(bool text_enabled, bool push_on_connect,
                                            bool image_enabled, int image_max_kb) {
    clipboard_text_enabled_ = text_enabled;
    clipboard_push_on_connect_ = push_on_connect;
    clipboard_image_enabled_ = image_enabled;
    clipboard_image_max_kb_ = image_max_kb;
    if (!session_) return;
    const auto generation = generation_;
    core_.post([this, generation, text_enabled, push_on_connect, image_enabled,
                image_max_kb]() {
        if (generation != generation_ || !session_) return;
        session_->setClipboardSettings(text_enabled, push_on_connect, image_enabled,
                                       image_max_kb);
    });
}

void LanSessionRunner::setFileSaveDirectory(const QString& directory) {
    file_save_dir_ = directory;
    if (!session_) return;
    const auto generation = generation_;
    core_.post([this, generation, directory]() {
        if (generation != generation_ || !session_) return;
        session_->setFileSaveDirectory(directory);
    });
}

void LanSessionRunner::pushClipboardNow() {
    if (!session_) return;
    const auto generation = generation_;
    core_.post([this, generation]() {
        if (generation != generation_ || !session_) return;
        session_->pushClipboardNow();
    });
}

void LanSessionRunner::sendFile(const QString& path) {
    if (!session_) return;
    const auto generation = generation_;
    core_.post([this, generation, path]() {
        if (generation != generation_ || !session_) return;
        if (!session_->sendFile(path)) {
            qWarning() << "[lan-session] send file rejected:" << path;
        }
    });
}

bool LanSessionRunner::sendChatText(const QString& text, QString* error) {
    if (error != nullptr) error->clear();
    if (!active_ || !chat_ready_.load() || session_ == nullptr) {
        if (error != nullptr) *error = QStringLiteral("未连接");
        return false;
    }
    const auto generation = generation_;
    core_.post([this, generation, text]() {
        if (generation != generation_ || !session_) return;
        QString why;
        if (!session_->sendChatText(text, &why)) {
            qWarning().noquote() << "[lan-session] chat text rejected:" << why;
        }
    });
    return true;
}

bool LanSessionRunner::sendChatAttachment(const QString& path, const QString& caption,
                                          QString* error) {
    if (error != nullptr) error->clear();
    if (!active_ || !chat_ready_.load() || session_ == nullptr) {
        if (error != nullptr) *error = QStringLiteral("未连接");
        return false;
    }
    const auto generation = generation_;
    core_.post([this, generation, path, caption]() {
        if (generation != generation_ || !session_) return;
        QString why;
        if (!session_->sendChatAttachment(path, caption, &why)) {
            qWarning().noquote() << "[lan-session] chat attachment rejected:" << why;
        }
    });
    return true;
}

void LanSessionRunner::cancelFileTransfer() {
    if (!session_) return;
    const auto generation = generation_;
    core_.post([this, generation]() {
        if (generation != generation_ || !session_) return;
        session_->cancelFileTransfer();
    });
}

void LanSessionRunner::notifyFolderRootsChanged() {
    notifyFolderRootsChanged(QString());
}

void LanSessionRunner::notifyFolderRootsChanged(const QString& changed_path) {
    if (!session_) return;
    const auto generation = generation_;
    core_.post([this, generation, changed_path]() {
        if (generation != generation_ || !session_) return;
        session_->notifyFolderRootsChanged(changed_path);
    });
}

void LanSessionRunner::notifyTilesChanged() {
    if (!session_) return;
    const auto generation = generation_;
    core_.post([this, generation]() {
        if (generation != generation_ || !session_) return;
        session_->notifyTilesChanged();
    });
}

void LanSessionRunner::stop(std::uint8_t bye_reason) {
    if (!active_) return;
    finalize(true, QStringLiteral("local stop"), bye_reason);
}

fennec::transport::FrameWriterStats LanSessionRunner::writerStats() const {
    return writer_ ? writer_->stats() : fennec::transport::FrameWriterStats{};
}

void LanSessionRunner::onFrame(fennec::protocol::ParsedFrame frame) {
    if (!session_) return;
    if (!session_started_) {
        pending_frames_.push_back(std::move(frame));
        return;
    }
    const std::uint64_t generation = generation_;
    core_.post([this, generation, frame = std::move(frame)]() mutable {
        if (generation != generation_ || !session_) return;
        session_->handleFrame(std::move(frame));
    });
}

void LanSessionRunner::onHandshake(const QString& peer, std::uint16_t version,
                                   std::uint32_t caps) {
    qInfo().noquote() << "[lan-session] handshake with" << peer;
    chat_ready_.store(true);
    emit connected(peer, version, caps);
}

void LanSessionRunner::onSessionClosed(const QString& reason) {
    if (finalizing_) return;
    active_ = false;
    scheduleEnd(reason);
}

void LanSessionRunner::scheduleEnd(const QString& reason) {
    if (end_scheduled_ || finalizing_) return;
    end_scheduled_ = true;
    pending_end_reason_ = reason;
    qWarning().noquote() << "[lan-session] closing:" << reason;
    // start() owns cleanup while it is still opening the transport; finalizing here
    // would null transport_/session_ under its feet.
    if (starting_) return;
    QMetaObject::invokeMethod(
        this, [this, reason]() { runEnd(reason); }, Qt::QueuedConnection);
}

void LanSessionRunner::runEnd(const QString& reason) {
    end_scheduled_ = false;
    if (finalizing_) return;
    if (!active_ && !session_ && !writer_) return;
    finalize(false, reason, fennec::protocol::bye_reason::Normal);
}

void LanSessionRunner::finalize(bool graceful, const QString& reason,
                                std::uint8_t bye_reason, bool notify) {
    if (finalizing_) return;
    finalizing_ = true;
    active_ = false;
    chat_ready_.store(false);
    const std::uint64_t generation = generation_;
    const bool had_session = session_ != nullptr;

    if (session_) {
        if (graceful) {
            core_.post([this, generation, bye_reason]() {
                if (generation != generation_ || !session_) return;
                session_->stop(bye_reason);
            });
        } else {
            core_.post([this, generation, reason]() {
                if (generation != generation_ || !session_) return;
                session_->handleDisconnected(reason);
            });
        }
        core_.flush(1500ms);
        if (graceful) wait_writer_idle(writer_.get(), 500);
    }

    ++generation_;  // invalidate callbacks still queued from this session
    core_.flush(500ms);

    if (writer_) writer_->stop();
    fennec::transport::TcpTransport* disposed = transport_;
    if (transport_) transport_->stopAsync();
    core_.flush(300ms);

    session_.reset();
    sender_.reset();
    writer_.reset();
    transport_ = nullptr;
    pending_frames_.clear();
    finalizing_ = false;

    if (disposed != nullptr && dispose_transport_) dispose_transport_(disposed);
    if (had_session && notify) emit closed(reason);
}

}  // namespace fennec::host