#include "doctest/doctest.h"

#include <QByteArray>
#include <QString>

#include <cstdint>
#include <limits>
#include <vector>

#include "memory_message_repository.h"
#include "fennec/domain/messages/message_service.h"
#include "fennec/protocol/codec.h"
#include "fennec/protocol/constants.h"
#include "fennec/protocol/messages.h"

namespace {

using fennec::domain::ChatMessage;
using fennec::domain::DeliveryState;
using fennec::domain::MessageDirection;
using fennec::domain::MessageKind;
using fennec::domain::MessageService;
using fennec::domain::TransferState;
using fennec::protocol::MsgDelivered;
using fennec::protocol::MsgText;

constexpr std::int64_t kNow = 1'700'000'000'000;

MessageService make_service(fennec::test::MemoryMessageRepository& repository) {
    return MessageService(repository, []() { return kNow; });
}

QByteArray bytes_of(const QString& text) { return text.toUtf8(); }

MsgText text_frame(std::uint64_t id, const QByteArray& data, std::uint32_t total, bool fin) {
    MsgText frame;
    frame.id = id;
    frame.sent_at_ms = static_cast<std::uint64_t>(kNow);
    frame.total = total;
    frame.fin = fin;
    frame.data.assign(reinterpret_cast<const std::uint8_t*>(data.constData()),
                      reinterpret_cast<const std::uint8_t*>(data.constData() + data.size()));
    return frame;
}

}  // namespace

TEST_CASE("messages: single FIN text is stored once as unread") {
    fennec::test::MemoryMessageRepository repository;
    auto service = make_service(repository);
    const QByteArray data = bytes_of(QStringLiteral("你好"));
    const auto incoming = service.acceptTextFrame(
        QStringLiteral("bt:AA"), QStringLiteral("Pad"),
        text_frame(7, data, static_cast<std::uint32_t>(data.size()), true));
    REQUIRE(incoming.has_value());
    CHECK(incoming->id == 7);
    CHECK(incoming->text == QStringLiteral("你好"));

    const auto stored = repository.message(QStringLiteral("bt:AA"), 7);
    REQUIRE(stored.has_value());
    CHECK(stored->direction == MessageDirection::In);
    CHECK(stored->kind == MessageKind::Text);
    CHECK(stored->delivery == DeliveryState::Delivered);
    CHECK(stored->transfer == TransferState::None);
    CHECK(!stored->seen);
    const auto conversation = repository.conversation(QStringLiteral("bt:AA"));
    REQUIRE(conversation.has_value());
    CHECK(conversation->unread_count == 1);
    CHECK(conversation->peer_name == QStringLiteral("Pad"));
}

TEST_CASE("messages: duplicate id is dropped silently") {
    fennec::test::MemoryMessageRepository repository;
    auto service = make_service(repository);
    const QByteArray data = bytes_of(QStringLiteral("hi"));
    const MsgText frame = text_frame(9, data, 2, true);
    REQUIRE(service.acceptTextFrame(QStringLiteral("p"), QStringLiteral("P"), frame));
    CHECK(!service.acceptTextFrame(QStringLiteral("p"), QStringLiteral("P"), frame));
    CHECK(repository.messages(QStringLiteral("p"), 0, 10).size() == 1);
    CHECK(repository.conversation(QStringLiteral("p"))->unread_count == 1);
}

TEST_CASE("messages: fragmented text is stored only after FIN") {
    fennec::test::MemoryMessageRepository repository;
    auto service = make_service(repository);
    const QByteArray you = bytes_of(QStringLiteral("你"));
    const QByteArray hao = bytes_of(QStringLiteral("好"));
    const auto total = static_cast<std::uint32_t>(you.size() + hao.size());
    QString error;
    CHECK(!service.acceptTextFrame(QStringLiteral("p"), QStringLiteral("P"),
                                   text_frame(1, you, total, false), &error));
    CHECK(error.isEmpty());
    CHECK(repository.messages(QStringLiteral("p"), 0, 10).empty());
    const auto incoming = service.acceptTextFrame(QStringLiteral("p"), QStringLiteral("P"),
                                                  text_frame(1, hao, total, true), &error);
    REQUIRE(incoming.has_value());
    CHECK(incoming->text == QStringLiteral("你好"));
}

TEST_CASE("messages: interleaved id replaces the stale partial") {
    fennec::test::MemoryMessageRepository repository;
    auto service = make_service(repository);
    const QByteArray first = bytes_of(QStringLiteral("abc"));
    CHECK(!service.acceptTextFrame(QStringLiteral("p"), QStringLiteral("P"),
                                   text_frame(1, first, 6, false)));
    const QByteArray second = bytes_of(QStringLiteral("xyz"));
    const auto incoming = service.acceptTextFrame(QStringLiteral("p"), QStringLiteral("P"),
                                                  text_frame(2, second, 3, true));
    REQUIRE(incoming.has_value());
    CHECK(incoming->id == 2);
    CHECK(repository.messages(QStringLiteral("p"), 0, 10).size() == 1);
}

TEST_CASE("messages: invalid UTF-8, short FIN and inconsistent total are rejected") {
    fennec::test::MemoryMessageRepository repository;
    auto service = make_service(repository);
    QString error;

    QByteArray invalid;
    invalid.append(static_cast<char>(0xC3));
    invalid.append(static_cast<char>(0x28));
    CHECK(!service.acceptTextFrame(QStringLiteral("p"), QStringLiteral("P"),
                                   text_frame(1, invalid, 2, true), &error));
    CHECK(!error.isEmpty());
    CHECK(repository.messages(QStringLiteral("p"), 0, 10).empty());

    const QByteArray two = bytes_of(QStringLiteral("ab"));
    CHECK(!service.acceptTextFrame(QStringLiteral("p"), QStringLiteral("P"),
                                   text_frame(2, two, 4, true), &error));
    CHECK(!error.isEmpty());

    CHECK(!service.acceptTextFrame(QStringLiteral("p"), QStringLiteral("P"),
                                   text_frame(3, two, 4, false), &error));
    CHECK(error.isEmpty());
    CHECK(!service.acceptTextFrame(QStringLiteral("p"), QStringLiteral("P"),
                                   text_frame(3, two, 5, true), &error));
    CHECK(!error.isEmpty());
    CHECK(repository.messages(QStringLiteral("p"), 0, 10).empty());
}

TEST_CASE("messages: outgoing text splits on UTF-8 boundaries and tracks delivery") {
    fennec::test::MemoryMessageRepository repository;
    auto service = make_service(repository);
    QString text;
    for (int i = 0; i < 5000; ++i) text.append(QChar(0x4F60));  // 你, 15000 bytes

    QString error;
    const auto outgoing = service.createText(QStringLiteral("p"), QStringLiteral("P"), text,
                                             &error);
    REQUIRE(outgoing.has_value());
    CHECK(error.isEmpty());
    REQUIRE(outgoing->frames.size() > 1);
    std::size_t total = 0;
    for (int i = 0; i < outgoing->frames.size(); ++i) {
        const auto& frame = outgoing->frames[i];
        CHECK(frame.id == outgoing->id);
        CHECK(frame.total == static_cast<std::uint32_t>(text.toUtf8().size()));
        CHECK(frame.data.size() <= fennec::protocol::message::MaxTextChunkBytes);
        CHECK(frame.fin == (i + 1 == outgoing->frames.size()));
        total += frame.data.size();
    }
    CHECK(total == static_cast<std::size_t>(text.toUtf8().size()));

    const auto stored = repository.message(QStringLiteral("p"), outgoing->id);
    REQUIRE(stored.has_value());
    CHECK(stored->direction == MessageDirection::Out);
    CHECK(stored->delivery == DeliveryState::Sent);

    MsgDelivered delivered;
    delivered.ids = {outgoing->id};
    service.onDelivered(QStringLiteral("p"), delivered);
    CHECK(repository.message(QStringLiteral("p"), outgoing->id)->delivery ==
          DeliveryState::Delivered);

    service.markSent(QStringLiteral("p"), outgoing->id, false);
    CHECK(repository.message(QStringLiteral("p"), outgoing->id)->delivery ==
          DeliveryState::Failed);
}

TEST_CASE("messages: delivery receipts ignore inbound and unknown ids") {
    fennec::test::MemoryMessageRepository repository;
    auto service = make_service(repository);
    const QByteArray data = bytes_of(QStringLiteral("hi"));
    REQUIRE(service.acceptTextFrame(QStringLiteral("p"), QStringLiteral("P"),
                                    text_frame(11, data, 2, true)));
    MsgDelivered delivered;
    delivered.ids = {11, 12, 0};
    service.onDelivered(QStringLiteral("p"), delivered);
    CHECK(repository.message(QStringLiteral("p"), 11)->delivery == DeliveryState::Delivered);
    CHECK(!repository.message(QStringLiteral("p"), 12).has_value());
}

TEST_CASE("messages: empty and oversized outgoing text is rejected") {
    fennec::test::MemoryMessageRepository repository;
    auto service = make_service(repository);
    QString error;
    CHECK(!service.createText(QStringLiteral("p"), QStringLiteral("P"), QString(), &error));
    CHECK(!error.isEmpty());
    error.clear();
    QString huge(6000, QChar(0x4F60));  // 18000 bytes > 16384
    CHECK(!service.createText(QStringLiteral("p"), QStringLiteral("P"), huge, &error));
    CHECK(!error.isEmpty());
}

TEST_CASE("messages: allocated ids are unique and monotonic") {
    fennec::test::MemoryMessageRepository repository;
    auto service = make_service(repository);
    const auto first = service.allocateId();
    const auto second = service.allocateId();
    CHECK(first != 0);
    CHECK(second > first);
    CHECK((first & 0xFFFFu) != 0);
}

TEST_CASE("messages: codec loopback delivers a fragmented text and ack") {
    fennec::test::MemoryMessageRepository sender_repository;
    fennec::test::MemoryMessageRepository receiver_repository;
    auto sender = make_service(sender_repository);
    auto receiver = make_service(receiver_repository);

    QString text;
    for (int i = 0; i < 5000; ++i) text.append(QChar(0x4F60));
    const auto outgoing = sender.createText(QStringLiteral("bt:BB"),
                                            QStringLiteral("Phone"), text, nullptr);
    REQUIRE(outgoing.has_value());

    std::optional<MessageService::IncomingText> delivered;
    std::uint8_t seq = 0;
    for (const auto& frame : outgoing->frames) {
        const auto encoded = fennec::protocol::encode(frame, ++seq);
        REQUIRE(encoded.ok());
        const auto decoded = fennec::protocol::decode(encoded.value());
        REQUIRE(decoded.ok());
        const auto* wire = std::get_if<MsgText>(&decoded.value().message);
        REQUIRE(wire != nullptr);
        auto incoming = receiver.acceptTextFrame(QStringLiteral("bt:BB"),
                                                 QStringLiteral("Phone"), *wire);
        if (incoming.has_value()) delivered = std::move(incoming);
    }
    REQUIRE(delivered.has_value());
    CHECK(delivered->id == outgoing->id);
    CHECK(delivered->text == text);
    CHECK(receiver_repository.messages(QStringLiteral("bt:BB"), 0, 10).size() == 1);

    MsgDelivered ack;
    ack.ids = {delivered->id};
    const auto ack_frame = fennec::protocol::encode(ack, ++seq);
    REQUIRE(ack_frame.ok());
    const auto decoded_ack = fennec::protocol::decode(ack_frame.value());
    REQUIRE(decoded_ack.ok());
    sender.onDelivered(QStringLiteral("bt:BB"),
                       std::get<MsgDelivered>(decoded_ack.value().message));
    CHECK(sender_repository.message(QStringLiteral("bt:BB"), outgoing->id)->delivery ==
          DeliveryState::Delivered);
}