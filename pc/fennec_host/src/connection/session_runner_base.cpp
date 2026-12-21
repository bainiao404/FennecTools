#include "fennec/host/connection/session_runner_base.h"

#include <QDebug>

#include <algorithm>
#include <utility>

#include "fennec/domain/session.h"
#include "fennec/host/connection/frame_writer_sender.h"
#include "fennec/transport/frame_writer.h"

namespace fennec::host {

SessionRunnerBase::SessionRunnerBase(
    fennec::domain::CoreExecutor& core, fennec::domain::InjectWorker& injection,
    const fennec::domain::HotkeyMap& hotkeys, fennec::domain::IClipboardPort* clipboard,
    fennec::domain::IClipboardTableLink* clipboard_tables,
    const fennec::domain::IGamepad* gamepad, fennec::domain::ITaskbarPort* taskbar,
    fennec::domain::IAudioStreamPort* audio, fennec::domain::IMicStreamPort* mic,
    fennec::domain::FolderHost folder_host, fennec::domain::MessageRepository* messages,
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
      tile_host_(std::move(tile_host)) {}

SessionRunnerBase::~SessionRunnerBase() = default;

bool SessionRunnerBase::startSession(fennec::transport::IFrameSink& sink,
                                     const QString& peer_key, const QString& peer_name,
                                     double move_scale, bool heartbeat) {
    if (session_) return false;
    ++generation_;
    writer_ = std::make_unique<fennec::transport::FrameWriter>();
    writer_->start(sink);
    sender_ = std::make_unique<FrameWriterSender>(*writer_);
    session_ = std::make_unique<fennec::domain::Session>(
        core_, *sender_, injection_, &hotkeys_, clipboard_, gamepad_, taskbar_, audio_,
        mic_, folder_host_, messages_, tile_host_);
    session_->setClipboardTableLink(clipboard_tables_);
    session_->setPeerIdentity(peer_key, peer_name);
    move_scale_ = std::clamp(move_scale, 0.1, 3.0);
    session_->setMoveScale(move_scale_);
    session_->setHeartbeat(heartbeat);
    session_->setClipboardSettings(clipboard_text_enabled_, clipboard_push_on_connect_,
                                   clipboard_image_enabled_, clipboard_image_max_kb_);
    session_->setFileSaveDirectory(file_save_dir_);
    chat_ready_.store(false);
    const std::uint64_t generation = generation_.load();
    Q_UNUSED(generation);

    // Core-thread signals are delivered queued to this host-thread object.
    connect(session_.get(), &fennec::domain::Session::fileTransferProgress, this,
            &SessionRunnerBase::fileTransferProgress, Qt::QueuedConnection);
    connect(session_.get(), &fennec::domain::Session::clipboardPushStarted, this,
            &SessionRunnerBase::clipboardPushStarted, Qt::QueuedConnection);
    connect(session_.get(), &fennec::domain::Session::clipboardPushFinished, this,
            &SessionRunnerBase::clipboardPushFinished, Qt::QueuedConnection);
    connect(session_.get(), &fennec::domain::Session::clipboardPasteApplied, this,
            &SessionRunnerBase::clipboardPasteApplied, Qt::QueuedConnection);
    connect(session_.get(), &fennec::domain::Session::chatChanged, this,
            &SessionRunnerBase::chatChanged, Qt::QueuedConnection);
    connect(session_.get(), &fennec::domain::Session::chatAttachmentProgress, this,
            &SessionRunnerBase::chatAttachmentProgress, Qt::QueuedConnection);
    return true;
}

void SessionRunnerBase::postSessionStart() {
    const std::uint64_t generation = generation_.load();
    core_.post([this, generation]() {
        if (generation != generation_.load() || !session_) return;
        session_->start();
    });
}

void SessionRunnerBase::postSession(std::function<void(fennec::domain::Session&)> fn) {
    if (!session_) return;
    const std::uint64_t generation = generation_.load();
    core_.post([this, generation, fn = std::move(fn)]() mutable {
        if (generation != generation_.load() || !session_) return;
        fn(*session_);
    });
}

void SessionRunnerBase::postFrame(fennec::protocol::ParsedFrame frame) {
    if (!session_) return;
    const std::uint64_t generation = generation_.load();
    core_.post([this, generation, frame = std::move(frame)]() mutable {
        if (generation != generation_.load() || !session_) return;
        session_->handleFrame(std::move(frame));
    });
}

void SessionRunnerBase::setClipboardSettings(bool text_enabled, bool push_on_connect,
                                             bool image_enabled, int image_max_kb) {
    clipboard_text_enabled_ = text_enabled;
    clipboard_push_on_connect_ = push_on_connect;
    clipboard_image_enabled_ = image_enabled;
    clipboard_image_max_kb_ = image_max_kb;
    postSession([text_enabled, push_on_connect, image_enabled, image_max_kb](
                    fennec::domain::Session& session) {
        session.setClipboardSettings(text_enabled, push_on_connect, image_enabled,
                                     image_max_kb);
    });
}

void SessionRunnerBase::setFileSaveDirectory(const QString& directory) {
    file_save_dir_ = directory;
    postSession([directory](fennec::domain::Session& session) {
        session.setFileSaveDirectory(directory);
    });
}

void SessionRunnerBase::pushClipboardNow() {
    postSession([](fennec::domain::Session& session) { session.pushClipboardNow(); });
}

void SessionRunnerBase::sendFile(const QString& path) {
    postSession([path](fennec::domain::Session& session) {
        if (!session.sendFile(path)) {
            qWarning() << "[host] send file rejected (busy/disconnected):" << path;
        }
    });
}

bool SessionRunnerBase::sendChatText(const QString& text, QString* error) {
    if (error != nullptr) error->clear();
    if (!chatReady() || !session_) {
        if (error != nullptr) *error = QStringLiteral("未连接");
        return false;
    }
    postSession([text](fennec::domain::Session& session) {
        QString why;
        if (!session.sendChatText(text, &why)) {
            qWarning().noquote() << "[host] chat text rejected:" << why;
        }
    });
    return true;
}

bool SessionRunnerBase::sendChatAttachment(const QString& path, const QString& caption,
                                           QString* error) {
    if (error != nullptr) error->clear();
    if (!chatReady() || !session_) {
        if (error != nullptr) *error = QStringLiteral("未连接");
        return false;
    }
    postSession([path, caption](fennec::domain::Session& session) {
        QString why;
        if (!session.sendChatAttachment(path, caption, &why)) {
            qWarning().noquote() << "[host] chat attachment rejected:" << why;
        }
    });
    return true;
}

void SessionRunnerBase::cancelFileTransfer() {
    postSession([](fennec::domain::Session& session) { session.cancelFileTransfer(); });
}

void SessionRunnerBase::notifyFolderRootsChanged() {
    notifyFolderRootsChanged(QString());
}

void SessionRunnerBase::notifyFolderRootsChanged(const QString& changed_path) {
    postSession([changed_path](fennec::domain::Session& session) {
        session.notifyFolderRootsChanged(changed_path);
    });
}

void SessionRunnerBase::notifyTilesChanged() {
    postSession([](fennec::domain::Session& session) { session.notifyTilesChanged(); });
}

void SessionRunnerBase::setMoveScale(double scale) {
    move_scale_ = std::clamp(scale, 0.1, 3.0);
    const double value = move_scale_;
    postSession([value](fennec::domain::Session& session) {
        session.setMoveScale(value);
    });
}

}  // namespace fennec::host