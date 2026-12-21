// File transfer bookkeeping: send/cancel on the active link, 10 Hz progress
// coalescing, transfer history and the completion hook used to refresh the
// clipboard snapshot. Transport selection lives in ConnectionController.
#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <QVector>

#include <functional>

namespace fennec::host {

class ConnectionController;

struct FileHistoryEntry {
    QString time;
    QString direction;
    QString name;
    qint64 bytes = 0;
    QString result;
};

class FileTransferController : public QObject {
    Q_OBJECT

public:
    explicit FileTransferController(ConnectionController& connection,
                                    std::function<void()> on_transfer_finished = {},
                                    QObject* parent = nullptr);

    FileTransferController(const FileTransferController&) = delete;
    FileTransferController& operator=(const FileTransferController&) = delete;

    void sendFileToPhone(const QString& path, QString* error = nullptr);
    void cancelFileTransfer();

    [[nodiscard]] QVector<FileHistoryEntry> fileHistory() const { return history_; }
    [[nodiscard]] QString fileProgressName() const { return current_name_; }
    [[nodiscard]] QString fileProgressDirection() const { return current_direction_; }
    [[nodiscard]] QString fileProgressError() const { return current_error_; }
    [[nodiscard]] qint64 fileProgressDone() const { return current_done_; }
    [[nodiscard]] qint64 fileProgressTotal() const { return current_total_; }
    [[nodiscard]] int fileProgressState() const { return current_state_; }

    // Public so the connection signal and tests can feed progress events.
    void onTransferProgress(QString direction, QString name, qint64 bytes_done,
                            qint64 total_bytes, int state, QString error);

signals:
    void fileProgressChanged();
    void fileHistoryChanged();

private:
    void flushFileProgress();

    ConnectionController* connection_ = nullptr;
    std::function<void()> on_transfer_finished_;
    QVector<FileHistoryEntry> history_;
    QString current_name_;
    QString current_direction_;
    QString current_error_;
    qint64 current_done_ = 0;
    qint64 current_total_ = 0;
    int current_state_ = -1;
    QTimer progress_timer_;
    bool progress_dirty_ = false;
};

}  // namespace fennec::host