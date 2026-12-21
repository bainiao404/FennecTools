#include "doctest/doctest.h"

#include <QByteArray>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "fennec/transport/lan/lan_addresses.h"
#include "fennec/transport/lan/lan_auth_limiter.h"
#include "fennec/transport/lan/lan_device_book.h"
#include "fennec/transport/lan/lan_discovery_codec.h"
#include "fennec/transport/lan/lan_discovery_limiter.h"
#include "fennec/transport/lan/lan_pairing_code.h"

#include <array>
#include <string>
#include <vector>

using namespace fennec::transport;

namespace {

std::vector<std::uint8_t> from_hex(const QString& text) {
    const auto raw = QByteArray::fromHex(text.toLatin1());
    return {reinterpret_cast<const std::uint8_t*>(raw.constData()),
            reinterpret_cast<const std::uint8_t*>(raw.constData()) + raw.size()};
}

QString to_hex(const std::vector<std::uint8_t>& bytes) {
    return QString::fromLatin1(
        QByteArray(reinterpret_cast<const char*>(bytes.data()),
                   static_cast<qsizetype>(bytes.size()))
            .toHex());
}

QJsonArray discovery_vectors() {
    QFile file(QStringLiteral(FENNEC_LAN_DISCOVERY_PATH));
    REQUIRE(file.open(QIODevice::ReadOnly));
    return QJsonDocument::fromJson(file.readAll())
        .object()
        .value(QStringLiteral("vectors"))
        .toArray();
}

std::array<std::uint8_t, 32> token(std::uint8_t seed) {
    std::array<std::uint8_t, 32> out{};
    for (std::size_t i = 0; i < out.size(); ++i) out[i] = static_cast<std::uint8_t>(seed + i);
    return out;
}

}  // namespace

TEST_CASE("lan discovery: shared vectors decode and re-encode") {
    for (const auto value : discovery_vectors()) {
        const auto vector = value.toObject();
        const auto name = vector.value(QStringLiteral("name")).toString();
        const auto bytes = from_hex(vector.value(QStringLiteral("hex")).toString());
        const bool valid = vector.value(QStringLiteral("valid")).toBool();
        INFO("vector: " << name.toStdString());

        if (name == QStringLiteral("query")) {
            LanDiscoveryQuery query;
            std::string error;
            CHECK(decode_discovery_query(bytes, &query, &error));
            CHECK(query.device_id == "ffeeddccbbaa99887766554433221100");
            CHECK(query.name == "Xiaomi Pad 5 Pro");
            CHECK(to_hex(encode_discovery_query(query.device_id, query.name)) ==
                  vector.value(QStringLiteral("hex")).toString());
        } else if (name == QStringLiteral("reply")) {
            LanDiscoveryReply reply;
            std::string error;
            CHECK(decode_discovery_reply(bytes, &reply, &error));
            CHECK(reply.pc_id == "00112233445566778899aabbccddeeff");
            CHECK(reply.port == 47821);
            CHECK(reply.flags == 0x07);
            CHECK(reply.name == "DESKTOP-X");
            CHECK(to_hex(encode_discovery_reply(reply.pc_id, reply.port, reply.flags,
                                                reply.name)) ==
                  vector.value(QStringLiteral("hex")).toString());
        } else {
            LanDiscoveryQuery query;
            LanDiscoveryReply reply;
            const bool decoded = decode_discovery_query(bytes, &query, nullptr) ||
                                 decode_discovery_reply(bytes, &reply, nullptr);
            CHECK(decoded == valid);
        }
    }
}

TEST_CASE("lan pairing code: validity and generation") {
    CHECK(LanPairingCode::is_valid("ABC234"));
    CHECK(LanPairingCode::is_valid("aB12cd34"));
    CHECK(!LanPairingCode::is_valid("abc"));
    CHECK(!LanPairingCode::is_valid("abc-123"));
    CHECK(!LanPairingCode::is_valid(std::string(33, 'A')));
    const auto code = LanPairingCode::generate();
    CHECK(code.size() == 8);
    CHECK(LanPairingCode::is_valid(code));
}

TEST_CASE("lan device book: token update and LRU eviction") {
    LanDeviceBook book;
    for (std::uint8_t i = 0; i < 9; ++i) {
        const std::string id(32, 'a');
        std::string unique = id;
        unique[30] = static_cast<char>('0' + i);
        book.add_or_update(unique, "device", token(i), i);
    }
    CHECK(book.count() == LanDeviceBook::kMaxDevices);
    // Device "a0" was least recently seen and must be evicted.
    std::string first = std::string(32, 'a');
    first[30] = '0';
    CHECK(!book.find(first).has_value());

    std::string keep = std::string(32, 'a');
    keep[30] = '1';
    auto found = book.find(keep);
    REQUIRE(found.has_value());
    CHECK(found->token[0] == 1);
    book.touch(keep, 100);
    book.add_or_update(keep, "renamed", token(9), 200);
    found = book.find(keep);
    REQUIRE(found.has_value());
    CHECK(found->name == "renamed");
    CHECK(found->token[0] == 9);
    CHECK(found->last_seen_at == 200);
    CHECK(book.snapshot().size() == LanDeviceBook::kMaxDevices);
}

TEST_CASE("lan limiters: windows and per-source caps") {
    LanAuthLimiter auth;
    CHECK(!auth.is_limited("ip|dev", 1000));
    for (int i = 0; i < LanAuthLimiter::kMaxFailures; ++i) auth.record_failure("ip|dev", 1000 + i);
    CHECK(auth.is_limited("ip|dev", 2000));
    CHECK(!auth.is_limited("ip|other", 2000));
    CHECK(!auth.is_limited("ip|dev", 1000 + LanAuthLimiter::kWindowMs + 10));
    auth.reset("ip|dev");
    CHECK(!auth.is_limited("ip|dev", 2000));

    LanDiscoveryLimiter discovery;
    CHECK(discovery.try_acquire("1.2.3.4", 0));
    CHECK(discovery.try_acquire("1.2.3.4", 100));
    CHECK(discovery.try_acquire("1.2.3.4", 200));
    CHECK(discovery.try_acquire("1.2.3.4", 300));
    CHECK(discovery.try_acquire("1.2.3.4", 400));
    CHECK(!discovery.try_acquire("1.2.3.4", 500));
    CHECK(discovery.try_acquire("1.2.3.4", 1000));
    CHECK(discovery.try_acquire("5.6.7.8", 1000));
}

TEST_CASE("lan addresses: candidate ordering is deterministic") {
    const auto ordered = order_lan_candidates({
        LanAddressCandidate{QStringLiteral("192.168.1.3"), false, true, 0},
        LanAddressCandidate{QStringLiteral("10.0.0.2"), true, false, 1},
        LanAddressCandidate{QStringLiteral("192.168.1.4"), false, true, 2},
        LanAddressCandidate{QStringLiteral("10.0.0.2"), true, false, 3},
        LanAddressCandidate{QStringLiteral("172.16.0.2"), false, false, 4},
    });
    REQUIRE(ordered.size() == 4);
    CHECK(ordered[0] == QStringLiteral("10.0.0.2"));
    CHECK(ordered[1] == QStringLiteral("192.168.1.3"));
    CHECK(ordered[2] == QStringLiteral("192.168.1.4"));
    CHECK(ordered[3] == QStringLiteral("172.16.0.2"));
}