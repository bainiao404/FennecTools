// UI-facing chat facade (P3): conversation/message queries, lazy thumbnails, send routing
// and notification detection. Lives on the UI thread; repository calls block on the DB
// worker thread, which is acceptable for page-sized queries.
#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QVector>

#include <cstdint>
#include <functional>
#include <optional>

#include "st/domain/messages/chat_models.h"
#include "st/domain/messages/message_repository.h"
#include "st/host/chat/thumbnail_service.h"

namespace st::host {

class ChatController : public QObject {
    Q_OBJECT

public:
    using SendTextFn =
        std::function<bool(const QString& peer_key, const QString& text, QString* error)>;
    using SendAttachmentFn = std::function<bool(const QString& peer_key, const QString& path,
                                                const QString& caption, QString* error)>;

    ChatController(st::domain::MessageRepository& repository, QString thumbnail_dir,
                   QObject* parent = nullptr);

    void setSendHandlers(SendTextFn send_text, SendAttachmentFn send_attachment);

    [[nodiscard]] QVector<st::domain::Conversation> conversations() const;

    // Newest first. Lazily generates image thumbnails and persists their cache paths.
    QVector<st::domain::ChatMessage> messages(const QString& peer_key,
                                              std::uint64_t before_local_seq = 0,
                                              int limit = 100);

    void markSeen(const QString& peer_key);

    bool sendText(const QString& peer_key, const QString& text, QString* error = nullptr);
    bool sendAttachment(const QString& peer_key, const QString& path,
                        const QString& caption = {}, QString* error = nullptr);

    // 0.46.0: transient attachment progress (not persisted). Emits attachmentProgress.
    void onAttachmentProgress(const QString& peer_key, std::uint64_t message_id,
                              qint64 bytes_done, qint64 total_bytes);

    // Called on the UI thread when a live session reports chat activity. Emits list/thread
    // refreshes and at most one notification per unseen inbound message id.
    void onPeerActivity(const QString& peer_key);

signals:
    void conversationsChanged();
    void messagesChanged(QString peer_key);
    void messageReceived(QString peer_key, QString peer_name, QString preview);
    void errorOccurred(QString message);
    void attachmentProgress(QString peer_key, quint64 message_id, int percent);

private:
    st::domain::MessageRepository& repository_;
    ThumbnailService thumbnails_;
    SendTextFn send_text_;
    SendAttachmentFn send_attachment_;
    QHash<QString, std::uint64_t> last_notified_;
};

}  // namespace st::host