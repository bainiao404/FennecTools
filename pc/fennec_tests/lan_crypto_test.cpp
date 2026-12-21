#include "doctest/doctest.h"

#include <QByteArray>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <span>
#include <string>
#include <vector>

#include "fennec/platform/lan_crypto.h"

using Bytes = std::vector<std::uint8_t>;
using fennec::platform::aes256_gcm_decrypt;
using fennec::platform::aes256_gcm_encrypt;
using fennec::platform::constant_time_equal;
using fennec::platform::hmac_sha256;
using fennec::platform::pbkdf2_sha256;

namespace {

Bytes from_hex(const QString& text) {
    const auto raw = QByteArray::fromHex(text.toLatin1());
    return Bytes(reinterpret_cast<const std::uint8_t*>(raw.constData()),
                 reinterpret_cast<const std::uint8_t*>(raw.constData()) + raw.size());
}

QString to_hex(std::span<const std::uint8_t> bytes) {
    return QString::fromLatin1(QByteArray(reinterpret_cast<const char*>(bytes.data()),
                                          static_cast<qsizetype>(bytes.size()))
                                   .toHex());
}

Bytes concat(std::initializer_list<std::span<const std::uint8_t>> parts) {
    Bytes out;
    for (const auto part : parts) out.insert(out.end(), part.begin(), part.end());
    return out;
}

Bytes ascii(const QString& text) {
    const auto bytes = text.toLatin1();
    return Bytes(bytes.begin(), bytes.end());
}

QJsonObject vector_by_name(const QString& name) {
    QFile file(QStringLiteral(FENNEC_LAN_AUTH_PATH));
    REQUIRE(file.open(QIODevice::ReadOnly));
    const auto doc = QJsonDocument::fromJson(file.readAll());
    for (const auto value : doc.object().value(QStringLiteral("vectors")).toArray()) {
        const auto object = value.toObject();
        if (object.value(QStringLiteral("name")).toString() == name) return object;
    }
    return {};
}

}  // namespace

TEST_CASE("lan crypto: token authentication HMAC vectors") {
    const auto vector = vector_by_name(QStringLiteral("token_auth"));
    REQUIRE(!vector.isEmpty());
    const auto token = from_hex(vector.value(QStringLiteral("tokenHex")).toString());
    const auto nonce_s = from_hex(vector.value(QStringLiteral("nonceSHex")).toString());
    const auto nonce_c = from_hex(vector.value(QStringLiteral("nonceCHex")).toString());
    const auto device_id = from_hex(vector.value(QStringLiteral("deviceIdHex")).toString());

    const auto client_data = concat({ascii(QStringLiteral("ST-AUTH-C")), nonce_s, nonce_c,
                                     device_id});
    const auto proof_c = hmac_sha256(token, client_data);
    REQUIRE(proof_c.has_value());
    CHECK(to_hex(*proof_c) == vector.value(QStringLiteral("proofClientHex")).toString());

    const auto server_data = concat({ascii(QStringLiteral("ST-AUTH-S")), nonce_s, nonce_c,
                                     device_id});
    const auto proof_s = hmac_sha256(token, server_data);
    REQUIRE(proof_s.has_value());
    CHECK(to_hex(*proof_s) == vector.value(QStringLiteral("proofServerHex")).toString());

    CHECK(constant_time_equal(*proof_c, *proof_c));
    auto broken = *proof_c;
    broken[0] ^= 0x01;
    CHECK(!constant_time_equal(*proof_c, broken));
}

TEST_CASE("lan crypto: pairing PBKDF2/HMAC/AES-GCM vectors") {
    const auto vector = vector_by_name(QStringLiteral("pairing"));
    REQUIRE(!vector.isEmpty());
    const auto code = vector.value(QStringLiteral("code")).toString();
    const auto nonce_s = from_hex(vector.value(QStringLiteral("nonceSHex")).toString());
    const auto nonce_c = from_hex(vector.value(QStringLiteral("nonceCHex")).toString());
    const auto device_id = from_hex(vector.value(QStringLiteral("deviceIdHex")).toString());
    const auto pc_id = from_hex(vector.value(QStringLiteral("pcIdHex")).toString());

    const auto salt = concat({nonce_s, nonce_c});
    const auto pair_key = pbkdf2_sha256(code.toStdString(), salt,
                                        vector.value(QStringLiteral("pbkdf2Iterations")).toInt(),
                                        32);
    REQUIRE(pair_key.has_value());
    CHECK(to_hex(*pair_key) == vector.value(QStringLiteral("pairKeyHex")).toString());

    const auto proof_c = hmac_sha256(
        *pair_key, concat({ascii(QStringLiteral("ST-PAIR-C")), nonce_s, nonce_c, device_id}));
    const auto proof_s = hmac_sha256(
        *pair_key, concat({ascii(QStringLiteral("ST-PAIR-S")), nonce_s, nonce_c, device_id}));
    REQUIRE(proof_c.has_value());
    REQUIRE(proof_s.has_value());
    CHECK(to_hex(*proof_c) == vector.value(QStringLiteral("proofClientHex")).toString());
    CHECK(to_hex(*proof_s) == vector.value(QStringLiteral("proofServerHex")).toString());

    const auto token_key = hmac_sha256(
        *pair_key, concat({ascii(QStringLiteral("ST-TOKEN-KEY")), nonce_s, nonce_c}));
    REQUIRE(token_key.has_value());
    CHECK(to_hex(*token_key) == vector.value(QStringLiteral("tokenKeyHex")).toString());

    const auto aad = concat({ascii(QStringLiteral("ST-TOKEN")), pc_id, device_id, nonce_s,
                             nonce_c});
    CHECK(to_hex(aad) == vector.value(QStringLiteral("aadHex")).toString());

    const auto gcm_nonce = from_hex(vector.value(QStringLiteral("gcmNonceHex")).toString());
    const auto token = from_hex(vector.value(QStringLiteral("issuedTokenHex")).toString());
    const auto wrapped = aes256_gcm_encrypt(*token_key, gcm_nonce, aad, token);
    REQUIRE(wrapped.has_value());
    CHECK(to_hex(*wrapped) == vector.value(QStringLiteral("wrappedTokenHex")).toString());

    const auto unwrapped = aes256_gcm_decrypt(*token_key, gcm_nonce, aad, *wrapped);
    REQUIRE(unwrapped.has_value());
    CHECK(*unwrapped == token);

    auto tampered = *wrapped;
    tampered[0] ^= 0xFF;
    CHECK(!aes256_gcm_decrypt(*token_key, gcm_nonce, aad, tampered).has_value());
}