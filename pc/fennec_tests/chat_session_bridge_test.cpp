#include "doctest/doctest.h"

#include <QFile>
#include <QTemporaryDir>

#include "memory_message_repository.h"
#include "fennec/domain/messages/chat_session_bridge.h"
#include "fennec/domain/messages/message_service.h"
#include "fennec/protocol/constants.h"

namespace {

using namespace fennec::domain;

struct Fixture {
    fennec::test::MemoryMessageRepository repository;
    MessageService messages{repository, []() { return 1'700'000'000'000; }};
    ChatSessionBridge bridge{repository, messages};

    Fixture() { bridge.setPeer(QStringLiteral("bt:AA"), QStringLiteral("Pad")); }
};

AttachmentOffer chat_offer(std::uint64_t message_id, std::uint32_t tid) {
    AttachmentOffer offer;
    offer.message_id = message_id;
    offer.transfer_id = tid;
    offer.sent_at_ms = 1'700'000'000'000;
    offer.purpose = fennec::protocol::attachment::purpose::Chat;
    offer.name = QStringLiteral("报告.txt");
    offer.size = 4096;
    offer.sha256 = QByteArray(32, '\x33');
    offer.caption = QStringLiteral("附件");
    return offer;
}

AttachmentEvent event_for(const AttachmentOffer& offer, AttachmentState state,
                          AttachmentDirection direction = AttachmentDirection::Receive) {
    AttachmentEvent event;
    event.direction = direction;
    event.transfer_id = offer.transfer_id;
    event.message_id = offer.message_id;
    event.purpose = offer.purpose;
    event.file_name = offer.name;
    event.caption = offer.caption;
    event.sha256 = offer.sha256;
    event.total_bytes = offer.size;
    event.state = state;
    if (state == AttachmentState::Completed) {
        event.bytes_done = offer.size;
        event.final_path = QStringLiteral("C:/Downloads/报告.txt");
    }
    return event;
}

}  // namespace

TEST_CASE("bridge: setPeer creates the conversation") {
    Fixture fixture;
    const auto conversation = fixture.repository.conversation(QStringLiteral("bt:AA"));
    REQUIRE(conversation.has_value());
    CHECK(conversation->peer_name == QStringLiteral("Pad"));
}

TEST_CASE("bridge: incoming chat offer creates a receiving row") {
    Fixture fixture;
    const auto offer = chat_offer(9, 3);
    CHECK(fixture.bridge.acceptOffer(offer) ==
          fennec::protocol::attachment::accept_result::Accepted);

    const auto stored = fixture.repository.message(QStringLiteral("bt:AA"), 9);
    REQUIRE(stored.has_value());
    CHECK(stored->direction == MessageDirection::In);
    CHECK(stored->kind == MessageKind::File);
    CHECK(stored->transfer == TransferState::Receiving);
    CHECK(stored->delivery == DeliveryState::Sent);
    REQUIRE(stored->attachment.has_value());
    CHECK(stored->attachment->transfer_id == 3);
    CHECK(stored->attachment->sha256 == offer.sha256);
    CHECK(fixture.repository.conversation(QStringLiteral("bt:AA"))->unread_count == 1);
}

TEST_CASE("bridge: duplicate offer is declined and folder offers skip the repository") {
    Fixture fixture;
    const auto offer = chat_offer(9, 3);
    REQUIRE(fixture.bridge.acceptOffer(offer) ==
            fennec::protocol::attachment::accept_result::Accepted);
    CHECK(fixture.bridge.acceptOffer(offer) ==
          fennec::protocol::attachment::accept_result::Declined);

    auto folder = chat_offer(0, 4);
    folder.purpose = fennec::protocol::attachment::purpose::FolderDownload;
    CHECK(fixture.bridge.acceptOffer(folder) ==
          fennec::protocol::attachment::accept_result::Accepted);
    CHECK(!fixture.repository.message(QStringLiteral("bt:AA"), 0).has_value());
}

TEST_CASE("bridge: receive completion returns an ack and stores the local path") {
    Fixture fixture;
    const auto offer = chat_offer(9, 3);
    REQUIRE(fixture.bridge.acceptOffer(offer) ==
            fennec::protocol::attachment::accept_result::Accepted);
    CHECK(!fixture.bridge.onAttachmentEvent(event_for(offer, AttachmentState::Receiving))
               .ack.has_value());
    const auto update =
        fixture.bridge.onAttachmentEvent(event_for(offer, AttachmentState::Completed));
    REQUIRE(update.ack.has_value());
    CHECK(*update.ack == 9);
    CHECK(update.changed);

    const auto stored = fixture.repository.message(QStringLiteral("bt:AA"), 9);
    CHECK(stored->transfer == TransferState::Completed);
    CHECK(stored->delivery == DeliveryState::Delivered);
    CHECK(stored->attachment->local_path == QStringLiteral("C:/Downloads/报告.txt"));
    CHECK(stored->attachment->transfer_id == 3);
}

TEST_CASE("bridge: failed receive marks the row failed without acking") {
    Fixture fixture;
    const auto offer = chat_offer(9, 3);
    REQUIRE(fixture.bridge.acceptOffer(offer) ==
            fennec::protocol::attachment::accept_result::Accepted);
    CHECK(!fixture.bridge.onAttachmentEvent(event_for(offer, AttachmentState::Failed))
               .ack.has_value());
    const auto stored = fixture.repository.message(QStringLiteral("bt:AA"), 9);
    CHECK(stored->transfer == TransferState::Failed);
    CHECK(stored->delivery == DeliveryState::Failed);
}

TEST_CASE("bridge: outgoing file row is created before enqueue") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString path = QDir(dir.path()).filePath(QStringLiteral("source.bin"));
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write(QByteArray(128, 'x'));
    file.close();

    Fixture fixture;
    QString error;
    const auto request = fixture.bridge.prepareOutgoingFile(
        path, QStringLiteral("caption"), &error);
    REQUIRE(request.has_value());
    CHECK(error.isEmpty());
    CHECK(request->message_id != 0);
    CHECK(request->purpose == fennec::protocol::attachment::purpose::Chat);
    CHECK(request->path == QFileInfo(path).absoluteFilePath());

    const auto stored = fixture.repository.message(QStringLiteral("bt:AA"),
                                                   request->message_id);
    REQUIRE(stored.has_value());
    CHECK(stored->direction == MessageDirection::Out);
    CHECK(stored->transfer == TransferState::Queued);
    CHECK(stored->attachment->name == QStringLiteral("source.bin"));
    CHECK(stored->attachment->local_path == QFileInfo(path).absoluteFilePath());

    fixture.bridge.markFileFailed(request->message_id, QStringLiteral("queue full"));
    CHECK(fixture.repository.message(QStringLiteral("bt:AA"), request->message_id)->transfer ==
          TransferState::Failed);
}

TEST_CASE("bridge: outgoing completion marks delivered without returning an ack") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString path = QDir(dir.path()).filePath(QStringLiteral("out.bin"));
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write(QByteArray(8, 'x'));
    file.close();

    Fixture fixture;
    const auto request = fixture.bridge.prepareOutgoingFile(path, {}, nullptr);
    REQUIRE(request.has_value());
    AttachmentOffer offer;
    offer.message_id = request->message_id;
    offer.transfer_id = 5;
    offer.purpose = fennec::protocol::attachment::purpose::Chat;
    offer.name = QStringLiteral("out.bin");
    offer.size = 8;

    AttachmentEvent completed = event_for(offer, AttachmentState::Completed,
                                          AttachmentDirection::Send);
    completed.final_path.clear();
    CHECK(!fixture.bridge.onAttachmentEvent(completed).ack.has_value());
    const auto stored = fixture.repository.message(QStringLiteral("bt:AA"),
                                                   request->message_id);
    CHECK(stored->transfer == TransferState::Completed);
    CHECK(stored->delivery == DeliveryState::Delivered);
}

TEST_CASE("bridge: outgoing text uses the peer conversation") {
    Fixture fixture;
    const auto outgoing = fixture.bridge.createText(QStringLiteral("hello"), nullptr);
    REQUIRE(outgoing.has_value());
    const auto stored = fixture.repository.message(QStringLiteral("bt:AA"), outgoing->id);
    REQUIRE(stored.has_value());
    CHECK(stored->direction == MessageDirection::Out);
    CHECK(stored->text == QStringLiteral("hello"));
}