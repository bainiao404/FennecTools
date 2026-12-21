#include "doctest/doctest.h"

#include <QDir>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>

#include <cstdint>

#include "fennec/domain/messages/chat_models.h"
#include "fennec/host/chat/chat_controller.h"
#include "fennec/host/chat/sqlite_message_repository.h"

namespace {

using namespace fennec::domain;
using fennec::host::ChatController;
using fennec::host::SqliteMessageRepository;

ChatMessage incoming_text(std::uint64_t id, const QString& peer, const QString& text) {
    ChatMessage message;
    message.id = id;
    message.peer_key = peer;
    message.direction = MessageDirection::In;
    message.kind = MessageKind::Text;
    message.sent_at_ms = 1'700'000'000'000;
    message.text = text;
    message.delivery = DeliveryState::Delivered;
    message.seen = false;
    return message;
}

}  // namespace

TEST_CASE("chat controller: conversations and one notification per incoming message") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    SqliteMessageRepository repository(QDir(dir.path()).filePath(QStringLiteral("messages.db")));
    REQUIRE(repository.ensureReady());
    ChatController chat(repository, QDir(dir.path()).filePath(QStringLiteral("thumbs")));

    repository.ensureConversation(QStringLiteral("bt:AA"), QStringLiteral("Pad"));
    REQUIRE(repository.appendMessage(
                incoming_text(1, QStringLiteral("bt:AA"), QStringLiteral("hello")) ) == 1);

    int conversations_changed = 0;
    int messages_changed = 0;
    int received = 0;
    QString preview;
    QObject::connect(&chat, &ChatController::conversationsChanged,
                     [&conversations_changed]() { ++conversations_changed; });
    QObject::connect(&chat, &ChatController::messagesChanged,
                     [&messages_changed](const QString&) { ++messages_changed; });
    QObject::connect(&chat, &ChatController::messageReceived,
                     [&received, &preview](const QString& peer, const QString& name,
                                           const QString& text) {
                         ++received;
                         CHECK(peer == QStringLiteral("bt:AA"));
                         CHECK(name == QStringLiteral("Pad"));
                         preview = text;
                     });

    chat.onPeerActivity(QStringLiteral("bt:AA"));
    CHECK(conversations_changed == 1);
    CHECK(messages_changed == 1);
    CHECK(received == 1);
    CHECK(preview == QStringLiteral("hello"));

    chat.onPeerActivity(QStringLiteral("bt:AA"));
    CHECK(received == 1);  // same unseen id must not notify twice

    const auto conversations = chat.conversations();
    REQUIRE(conversations.size() == 1);
    CHECK(conversations[0].peer_name == QStringLiteral("Pad"));
    CHECK(conversations[0].unread_count == 1);

    chat.markSeen(QStringLiteral("bt:AA"));
    CHECK(repository.conversation(QStringLiteral("bt:AA"))->unread_count == 0);
    CHECK(repository.message(QStringLiteral("bt:AA"), 1)->seen);
}

TEST_CASE("chat controller: send handlers receive peer key and validate files") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    SqliteMessageRepository repository(QDir(dir.path()).filePath(QStringLiteral("messages.db")));
    REQUIRE(repository.ensureReady());
    ChatController chat(repository, QDir(dir.path()).filePath(QStringLiteral("thumbs")));

    QString sent_peer;
    QString sent_text;
    QString sent_path;
    chat.setSendHandlers(
        [&](const QString& peer, const QString& text, QString* error) {
            sent_peer = peer;
            sent_text = text;
            if (error != nullptr) error->clear();
            return true;
        },
        [&](const QString&, const QString& path, const QString&, QString* error) {
            sent_path = path;
            if (error != nullptr) error->clear();
            return true;
        });

    QString error;
    CHECK(chat.sendText(QStringLiteral("bt:AA"), QStringLiteral("hello"), &error));
    CHECK(error.isEmpty());
    CHECK(sent_peer == QStringLiteral("bt:AA"));
    CHECK(sent_text == QStringLiteral("hello"));

    const QString file_path = QDir(dir.path()).filePath(QStringLiteral("a.txt"));
    QFile file(file_path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write("x");
    file.close();
    CHECK(chat.sendAttachment(QStringLiteral("bt:AA"), file_path, QStringLiteral("cap"),
                              &error));
    CHECK(sent_path == QFileInfo(file_path).absoluteFilePath());

    CHECK(!chat.sendAttachment(QStringLiteral("bt:AA"),
                               QDir(dir.path()).filePath(QStringLiteral("missing")),
                               {}, &error));
    CHECK(!error.isEmpty());

    chat.setSendHandlers({}, {});
    CHECK(!chat.sendText(QStringLiteral("bt:AA"), QStringLiteral("hi"), &error));
    CHECK(!error.isEmpty());
}

TEST_CASE("chat controller: messages() adds thumbnails for image attachments") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    SqliteMessageRepository repository(QDir(dir.path()).filePath(QStringLiteral("messages.db")));
    REQUIRE(repository.ensureReady());
    ChatController chat(repository, QDir(dir.path()).filePath(QStringLiteral("thumbs")));

    const QString image_path = QDir(dir.path()).filePath(QStringLiteral("photo.png"));
    QImage image(320, 200, QImage::Format_ARGB32);
    image.fill(Qt::red);
    REQUIRE(image.save(image_path, "PNG"));

    ChatMessage message;
    message.id = 5;
    message.peer_key = QStringLiteral("bt:AA");
    message.direction = MessageDirection::In;
    message.kind = MessageKind::File;
    message.sent_at_ms = 1'700'000'000'000;
    message.delivery = DeliveryState::Delivered;
    message.transfer = TransferState::Completed;
    AttachmentMeta attachment;
    attachment.name = QStringLiteral("photo.png");
    attachment.size = QFileInfo(image_path).size();
    attachment.sha256 = QByteArray(32, '\x44');
    attachment.local_path = image_path;
    message.attachment = attachment;
    REQUIRE(repository.appendMessage(message) == 1);

    const auto messages = chat.messages(QStringLiteral("bt:AA"));
    REQUIRE(messages.size() == 1);
    REQUIRE(messages[0].attachment.has_value());
    CHECK(!messages[0].attachment->thumbnail_path.isEmpty());
    CHECK(QFileInfo::exists(messages[0].attachment->thumbnail_path));
}
TEST_CASE("chat controller: transient attachment progress emits clamped percent") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    SqliteMessageRepository repository(QDir(dir.path()).filePath(QStringLiteral("messages.db")));
    REQUIRE(repository.ensureReady());
    ChatController chat(repository, QDir(dir.path()).filePath(QStringLiteral("thumbs")));

    QString peer;
    quint64 message_id = 0;
    int percent = -1;
    int emissions = 0;
    QObject::connect(&chat, &ChatController::attachmentProgress,
                     [&](const QString& p, quint64 id, int value) {
                         peer = p;
                         message_id = id;
                         percent = value;
                         ++emissions;
                     });

    chat.onAttachmentProgress(QStringLiteral("bt:AA"), 42, 62, 100);
    CHECK(emissions == 1);
    CHECK(peer == QStringLiteral("bt:AA"));
    CHECK(message_id == 42);
    CHECK(percent == 62);

    chat.onAttachmentProgress(QStringLiteral("bt:AA"), 43, 200, 100);
    CHECK(emissions == 2);
    CHECK(percent == 100);

    chat.onAttachmentProgress(QStringLiteral("bt:AA"), 44, 10, 0);
    CHECK(emissions == 2);  // 未知总大小不上报
}
