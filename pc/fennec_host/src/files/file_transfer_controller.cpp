#include "fennec/host/files/file_transfer_controller.h"

#include <QDateTime>
#include <QFileInfo>
#include <QTimer>

#include <utility>

#include "fennec/domain/attachments/attachment_transfer_service.h"
#include "fennec/host/connection/connection_controller.h"

namespace fennec::host {

FileTransferController::FileTransferController(ConnectionController& connection,
                                               std::function<void()> on_transfer_finished,
                                               QObject* parent)
    : QObject(parent),
      connection_(&connection),
      on_transfer_finished_(std::move(on_transfer_finished)) {
    progress_timer_.setSingleShot(true);
    progress_timer_.setInterval(100);
    connect(&progress_timer_, &QTimer::timeout, this,
            &FileTransferController::flushFileProgress);
    connect(connection_, &ConnectionController::fileTransferProgress, this,
            [this](QString direction, QString name, qint64 done, qint64 total, int state,
                   QString error) {
                onTransferProgress(std::move(direction), std::move(name), done, total, state,
                                   std::move(error));
            });
}

void FileTransferController::sendFileToPhone(const QString& path, QString* error) {
    const bool link_active = connection_ != nullptr &&
                             connection_->linkState() == LinkState::Connected;
    if (!link_active) {
        if (error != nullptr) *error = QStringLiteral("未连接");
        return;
    }
    const QFileInfo info(path);
    if (!info.isFile() || !info.isReadable()) {
        if (error != nullptr) *error = QStringLiteral("文件不存在或不可读");
        return;
    }
    if (current_state_ == static_cast<int>(fennec::domain::AttachmentState::Sending) ||
        current_state_ == static_cast<int>(fennec::domain::AttachmentState::WaitAccept) ||
        current_state_ == static_cast<int>(fennec::domain::AttachmentState::Receiving)) {
        if (error != nullptr) *error = QStringLiteral("已有传输进行中");
        return;
    }
    connection_->sendFile(path);
}

void FileTransferController::cancelFileTransfer() {
    if (connection_ != nullptr) connection_->cancelFileTransfer();
}

void FileTransferController::onTransferProgress(QString direction, QString name,
                                                qint64 bytes_done, qint64 total_bytes,
                                                int state, QString error) {
    current_direction_ = std::move(direction);
    current_name_ = std::move(name);
    current_done_ = bytes_done;
    current_total_ = total_bytes;
    current_state_ = state;
    current_error_ = std::move(error);
    const auto transfer_state = static_cast<fennec::domain::AttachmentState>(state);
    if (transfer_state == fennec::domain::AttachmentState::Completed ||
        transfer_state == fennec::domain::AttachmentState::Failed ||
        transfer_state == fennec::domain::AttachmentState::Cancelled) {
        FileHistoryEntry entry;
        entry.time = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
        entry.direction = current_direction_;
        entry.name = current_name_;
        entry.bytes = current_total_;
        if (transfer_state == fennec::domain::AttachmentState::Completed) {
            entry.result = QStringLiteral("成功");
        } else if (transfer_state == fennec::domain::AttachmentState::Cancelled) {
            entry.result = QStringLiteral("已取消");
        } else {
            entry.result = current_error_.isEmpty() ? QStringLiteral("失败")
                                                    : current_error_;
        }
        history_.prepend(entry);
        if (history_.size() > 100) history_.resize(100);
        emit fileHistoryChanged();
        if (on_transfer_finished_) on_transfer_finished_();
        progress_dirty_ = false;
        progress_timer_.stop();
        emit fileProgressChanged();
        return;
    }

    progress_dirty_ = true;
    if (!progress_timer_.isActive()) {
        // First event of a throttle window goes out immediately so the UI reacts at
        // once; subsequent 32 KiB steps are coalesced into the single-shot timer.
        progress_dirty_ = false;
        emit fileProgressChanged();
        progress_timer_.start();
    }
}

void FileTransferController::flushFileProgress() {
    if (!progress_dirty_) return;
    progress_dirty_ = false;
    emit fileProgressChanged();
}

}  // namespace fennec::host