// File transfer state machine (protocol v1.2 / FILE_*). One transfer at a time.
// The manager lives on the session core thread; sending is completion-driven through the
// session's FrameWriter, receiving writes 4KB chunks and hashes incrementally.
#pragma once

#include <QByteArray>
#include <QCryptographicHash>
#include <QFile>
#include <QString>

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

#include "st/domain/core_executor.h"
#include "st/protocol/messages.h"

namespace st::domain {

enum class FileTransferDirection { Send, Receive };
enum class FileTransferState { WaitingAccept, Active, Completed, Failed, Cancelled };

struct FileTransferProgress {
    FileTransferDirection direction = FileTransferDirection::Send;
    std::uint8_t transfer_id = 0;
    QString file_name;
    std::int64_t total_bytes = 0;
    std::int64_t bytes_done = 0;
    FileTransferState state = FileTransferState::WaitingAccept;
    QString error;
};

class FileTransferManager {
public:
    using SendControl = std::function<void(const st::protocol::Message&)>;
    using SendData =
        std::function<bool(const st::protocol::Message&, std::function<void(bool)> done)>;

    FileTransferManager(CoreExecutor& core, SendControl send_control, SendData send_data,
                        std::function<QString()> save_dir,
                        std::function<void(const FileTransferProgress&)> progress = {});
    ~FileTransferManager();

    FileTransferManager(const FileTransferManager&) = delete;
    FileTransferManager& operator=(const FileTransferManager&) = delete;

    // Core thread: dispatch a FILE_* frame.
    void handleFrame(const st::protocol::Message& message);

    // Thread-safe: queue an outgoing file (single transfer at a time).
    void sendFile(const QString& path);

    // Core thread: cancel the active transfer and notify the peer.
    void cancel();

    // Core thread/session teardown: drop state and delete partial receive files.
    void abort(const QString& reason);

    [[nodiscard]] bool isBusy() const;

    static QString sanitizeFileName(const QString& raw);
    static QString uniquePath(const QString& directory, const QString& name);
    static QString resultText(std::uint8_t code);

private:
    struct SendState {
        std::uint8_t tid = 0;
        QString name;
        QString path;
        std::int64_t total = 0;
        std::int64_t bytes = 0;
        std::array<std::uint8_t, 32> sha{};
        std::unique_ptr<QFile> file;
        CoreExecutor::TimerId accept_timer = 0;
        CoreExecutor::TimerId result_timer = 0;
        bool cancelled = false;
    };
    struct ReceiveState {
        std::uint8_t tid = 0;
        QString name;
        std::int64_t total = 0;
        std::int64_t bytes = 0;
        std::array<std::uint8_t, 32> sha{};
        std::unique_ptr<QFile> file;
        QCryptographicHash hash{QCryptographicHash::Sha256};
        QString temp_path;
        QString final_path;
    };

    void startSend(const QString& path);
    void onHashReady(std::uint64_t generation, QByteArray sha,
                     std::int64_t size, QString error);
    void onAccept(const st::protocol::FileAccept& accept);
    void sendNextChunk();
    void onResult(const st::protocol::FileResult& result);
    void finishSend(FileTransferState state, const QString& error = {});
    void emitProgress(const FileTransferProgress& progress) const;

    void onOffer(const st::protocol::FileOffer& offer);
    void onData(const st::protocol::FileData& data);
    void completeReceive();
    void failReceive(const QString& error, bool send_cancel);
    void cleanupReceive();
    void finishReceive(FileTransferState state, const QString& error = {});

    CoreExecutor& core_;
    SendControl send_control_;
    SendData send_data_;
    std::function<QString()> save_dir_;
    std::function<void(const FileTransferProgress&)> progress_callback_;
    std::shared_ptr<std::atomic<bool>> alive_;
    std::unique_ptr<SendState> send_;
    std::unique_ptr<ReceiveState> receive_;
    std::uint64_t generation_ = 0;
    std::uint8_t next_tid_ = 1;
};

}  // namespace st::domain