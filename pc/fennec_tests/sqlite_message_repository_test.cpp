#include "doctest/doctest.h"

#include <QDir>
#include <QTemporaryDir>

#include <cstdint>

#include "fennec/domain/messages/chat_models.h"
#include "fennec/host/chat/sqlite_message_repository.h"

namespace {

using namespace fennec::domain;
using fennec::host::SqliteMessageRepository;

ChatMessage text_message(std::uint64_t id, const QString& peer, MessageDirection direction,
                         const QString& text, std::int64_t sent_at, bool seen = false) {
    ChatMessage message;
    message.id = id;
    message.peer_key = peer;
    message.direction = direction;
    message.kind = MessageKind::Text;
    message.sent_at_ms = sent_at;
    message.text = text;
    message.delivery = direction == MessageDirection::In ? DeliveryState::Delivered
                                                         : DeliveryState::Sent;
    message.seen = seen;
    return message;
}

ChatMessage file_message(std::uint64_t id, const QString& peer, MessageDirection direction) {
    ChatMessage message;
    message.id = id;
    message.peer_key = peer;
    message.direction = direction;
    message.kind = MessageKind::File;
    message.sent_at_ms = 1'700'000'000'500;
    message.delivery = DeliveryState::Sent;
    message.transfer = TransferState::Queued;
    message.seen = direction == MessageDirection::Out;
    AttachmentMeta attachment;
    attachment.name = QStringLiteral("报告.txt");
    attachment.size = 1234;
    attachment.sha256 = QByteArray(32, '\x11');
    attachment.caption = QStringLiteral("说明");
    attachment.purpose = 0;
    message.attachment = attachment;
    return message;
}

}  // namespace

TEST_CASE("sqlite: schema, append and conversation counters") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    SqliteMessageRepository repository(QDir(dir.path()).filePath(QStringLiteral("messages.db")));
    REQUIRE(repository.ensureReady());
    CHECK(repository.isOpen());

    repository.ensureConversation(QStringLiteral("bt:AA"), QStringLiteral("Pad"));
    CHECK(repository.appendMessage(
              text_message(1, QStringLiteral("bt:AA"), MessageDirection::In,
                           QStringLiteral("你好"), 1'700'000'000'000)) == 1);
    CHECK(repository.appendMessage(
              text_message(2, QStringLiteral("bt:AA"), MessageDirection::Out,
                           QStringLiteral("hi"), 1'700'000'001'000)) == 2);
    CHECK(repository.appendMessage(
              text_message(2, QStringLiteral("bt:AA"), MessageDirection::Out,
                           QStringLiteral("dup"), 1'700'000'002'000)) == 0);

    const auto conversation = repository.conversation(QStringLiteral("bt:AA"));
    REQUIRE(conversation.has_value());
    CHECK(conversation->peer_name == QStringLiteral("Pad"));
    CHECK(conversation->unread_count == 1);
    CHECK(conversation->last_message_at_ms == 1'700'000'001'000);

    const auto newest = repository.messages(QStringLiteral("bt:AA"), 0, 10);
    REQUIRE(newest.size() == 2);
    CHECK(newest[0].id == 2);
    CHECK(newest[0].text == QStringLiteral("hi"));
    CHECK(newest[1].id == 1);
    CHECK(newest[1].direction == MessageDirection::In);
    CHECK(!newest[1].seen);

    const auto page = repository.messages(QStringLiteral("bt:AA"), 2, 10);
    REQUIRE(page.size() == 1);
    CHECK(page[0].id == 1);

    repository.markConversationSeen(QStringLiteral("bt:AA"));
    CHECK(repository.conversation(QStringLiteral("bt:AA"))->unread_count == 0);
    CHECK(repository.message(QStringLiteral("bt:AA"), 1)->seen);
}

TEST_CASE("sqlite: attachments, transfer ids and state updates") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    SqliteMessageRepository repository(QDir(dir.path()).filePath(QStringLiteral("messages.db")));
    REQUIRE(repository.ensureReady());

    ChatMessage file = file_message(9, QStringLiteral("lan:PC"), MessageDirection::In);
    const auto file_seq = repository.appendMessage(file);
    CAPTURE(repository.lastError().toStdString());
    REQUIRE(file_seq == 1);
    CHECK(repository.messageIdForTransfer(QStringLiteral("lan:PC"), 0) == 0);

    auto stored = repository.message(QStringLiteral("lan:PC"), 9);
    REQUIRE(stored.has_value());
    REQUIRE(stored->attachment.has_value());
    CHECK(stored->attachment->name == QStringLiteral("报告.txt"));
    CHECK(stored->attachment->caption == QStringLiteral("说明"));
    CHECK(stored->attachment->sha256 == QByteArray(32, '\x11'));

    // Outgoing attachments have no hash until the transfer completes; a null
    // QByteArray must persist as an empty/NULL blob instead of failing NOT NULL.
    ChatMessage outgoing = file_message(10, QStringLiteral("lan:PC"), MessageDirection::Out);
    outgoing.attachment->sha256 = QByteArray();
    const auto outgoing_seq = repository.appendMessage(outgoing);
    CAPTURE(repository.lastError().toStdString());
    REQUIRE(outgoing_seq == 2);
    const auto outgoing_stored = repository.message(QStringLiteral("lan:PC"), 10);
    REQUIRE(outgoing_stored.has_value());
    REQUIRE(outgoing_stored->attachment.has_value());
    CHECK(outgoing_stored->attachment->sha256.isEmpty());

    auto updated = *stored->attachment;
    updated.transfer_id = 0x01020304;
    updated.local_path = QStringLiteral("C:/Downloads/report.txt");
    updated.mime = QStringLiteral("text/plain");
    repository.updateAttachment(QStringLiteral("lan:PC"), 9, updated);
    CHECK(repository.messageIdForTransfer(QStringLiteral("lan:PC"), 0x01020304) == 9);

    repository.updateTransfer(QStringLiteral("lan:PC"), 9, TransferState::Completed);
    repository.updateDelivery(QStringLiteral("lan:PC"), 9, DeliveryState::Delivered);
    stored = repository.message(QStringLiteral("lan:PC"), 9);
    CHECK(stored->transfer == TransferState::Completed);
    CHECK(stored->delivery == DeliveryState::Delivered);
    CHECK(stored->attachment->local_path == QStringLiteral("C:/Downloads/report.txt"));
}

TEST_CASE("sqlite: conversations sort unread first then newest") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    SqliteMessageRepository repository(QDir(dir.path()).filePath(QStringLiteral("messages.db")));
    REQUIRE(repository.ensureReady());

    repository.ensureConversation(QStringLiteral("a"), QStringLiteral("A"));
    repository.ensureConversation(QStringLiteral("b"), QStringLiteral("B"));
    repository.ensureConversation(QStringLiteral("c"), QStringLiteral("C"));
    repository.appendMessage(
        text_message(1, QStringLiteral("a"), MessageDirection::Out, QStringLiteral("a1"),
                     1'700'000'003'000, true));
    repository.appendMessage(
        text_message(2, QStringLiteral("b"), MessageDirection::In, QStringLiteral("b1"),
                     1'700'000'001'000));
    repository.appendMessage(
        text_message(3, QStringLiteral("b"), MessageDirection::In, QStringLiteral("b2"),
                     1'700'000'002'000));
    repository.appendMessage(
        text_message(4, QStringLiteral("c"), MessageDirection::In, QStringLiteral("c1"),
                     1'700'000'004'000, true));

    const auto conversations = repository.conversations();
    REQUIRE(conversations.size() == 3);
    CHECK(conversations[0].peer_key == QStringLiteral("b"));
    CHECK(conversations[0].unread_count == 2);
    CHECK(conversations[1].peer_key == QStringLiteral("c"));
    CHECK(conversations[2].peer_key == QStringLiteral("a"));
}

TEST_CASE("sqlite: database survives reopen and keeps peer-scoped ids") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString path = QDir(dir.path()).filePath(QStringLiteral("messages.db"));
    {
        SqliteMessageRepository repository(path);
        REQUIRE(repository.ensureReady());
        repository.ensureConversation(QStringLiteral("p1"), QStringLiteral("P1"));
        repository.ensureConversation(QStringLiteral("p2"), QStringLiteral("P2"));
        REQUIRE(repository.appendMessage(text_message(
                    7, QStringLiteral("p1"), MessageDirection::In, QStringLiteral("one"),
                    1'700'000'000'000)) == 1);
        REQUIRE(repository.appendMessage(text_message(
                    7, QStringLiteral("p2"), MessageDirection::In, QStringLiteral("two"),
                    1'700'000'001'000)) == 1);
    }
    SqliteMessageRepository reopened(path);
    REQUIRE(reopened.ensureReady());
    CHECK(reopened.isOpen());
    CHECK(reopened.message(QStringLiteral("p1"), 7)->text == QStringLiteral("one"));
    CHECK(reopened.message(QStringLiteral("p2"), 7)->text == QStringLiteral("two"));
    CHECK(reopened.conversations().size() == 2);
}

TEST_CASE("sqlite: attachment updates reject unknown parents without crashing") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    SqliteMessageRepository repository(QDir(dir.path()).filePath(QStringLiteral("messages.db")));
    REQUIRE(repository.ensureReady());
    AttachmentMeta attachment;
    attachment.name = QStringLiteral("ghost.bin");
    attachment.size = 1;
    attachment.sha256 = QByteArray(32, '\x22');
    repository.updateAttachment(QStringLiteral("p"), 999, attachment);
    CHECK(!repository.message(QStringLiteral("p"), 999).has_value());
    CHECK(repository.messageIdForTransfer(QStringLiteral("p"), 1) == 0);
}