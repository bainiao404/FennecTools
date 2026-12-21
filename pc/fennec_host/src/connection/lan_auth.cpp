#include "fennec/host/connection/lan_auth.h"

#include <QDateTime>
#include <QElapsedTimer>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <span>
#include <thread>
#include <vector>

#include "fennec/platform/lan_crypto.h"
#include "fennec/protocol/constants.h"
#include "fennec/transport/lan/lan_pairing_code.h"

namespace fennec::host {
namespace {

using Bytes = std::vector<std::uint8_t>;
constexpr std::size_t kNonceBytes = 16;
constexpr std::size_t kGcmNonceBytes = 12;
constexpr std::size_t kTokenBytes = 32;
constexpr std::size_t kProofBytes = 32;
constexpr std::size_t kWrappedTokenBytes = 48;

std::int64_t now_ms() { return QDateTime::currentMSecsSinceEpoch(); }

Bytes concat(std::initializer_list<std::span<const std::uint8_t>> parts) {
    Bytes out;
    std::size_t total = 0;
    for (const auto part : parts) total += part.size();
    out.reserve(total);
    for (const auto part : parts) out.insert(out.end(), part.begin(), part.end());
    return out;
}

Bytes ascii(const char* text) {
    const auto size = std::strlen(text);
    return Bytes(reinterpret_cast<const std::uint8_t*>(text),
                 reinterpret_cast<const std::uint8_t*>(text) + size);
}

bool read_exact(QTcpSocket& socket, std::span<std::uint8_t> out, QElapsedTimer& timer,
                int timeout_ms) {
    std::size_t offset = 0;
    while (offset < out.size()) {
        if (socket.bytesAvailable() == 0) {
            const int remaining = timeout_ms - static_cast<int>(timer.elapsed());
            if (remaining <= 0) return false;
            // waitForReadyRead() also returns false on a short timeout; keep waiting
            // until the overall deadline or a real disconnect (phone PBKDF2 can take
            // longer than one 500 ms slice).
            if (!socket.waitForReadyRead(std::min(remaining, 500))) {
                if (socket.state() != QAbstractSocket::ConnectedState) return false;
                if (timer.elapsed() >= timeout_ms) return false;
                continue;
            }
        }
        const qint64 got = socket.read(reinterpret_cast<char*>(out.data() + offset),
                                       static_cast<qint64>(out.size() - offset));
        if (got <= 0) return false;
        offset += static_cast<std::size_t>(got);
    }
    return true;
}

bool write_all(QTcpSocket& socket, std::span<const std::uint8_t> data,
               QElapsedTimer& timer, int timeout_ms) {
    std::size_t offset = 0;
    while (offset < data.size()) {
        const qint64 written = socket.write(
            reinterpret_cast<const char*>(data.data() + offset),
            static_cast<qint64>(data.size() - offset));
        if (written < 0) return false;
        offset += static_cast<std::size_t>(written);
        while (socket.bytesToWrite() > 0) {
            const int remaining = timeout_ms - static_cast<int>(timer.elapsed());
            if (remaining <= 0) return false;
            if (!socket.waitForBytesWritten(std::min(remaining, 500))) return false;
        }
    }
    return true;
}

bool read_name(QTcpSocket& socket, std::string* name, QElapsedTimer& timer, int timeout_ms) {
    std::uint8_t length = 0;
    if (!read_exact(socket, std::span(&length, 1), timer, timeout_ms)) return false;
    if (length > fennec::protocol::lan::MaxNameBytes) return false;
    Bytes bytes(length);
    if (length > 0 && !read_exact(socket, bytes, timer, timeout_ms)) return false;
    name->assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    return true;
}

Bytes clamped_name(const std::string& name) {
    Bytes bytes(name.begin(), name.end());
    if (bytes.size() <= fennec::protocol::lan::MaxNameBytes) return bytes;
    std::size_t len = fennec::protocol::lan::MaxNameBytes;
    while (len > 0 && (bytes[len] & 0xC0) == 0x80) --len;
    bytes.resize(len);
    return bytes;
}

LanAuthServerResult fail_server(QTcpSocket& socket, std::uint8_t code,
                                const std::string& reason, QElapsedTimer& timer,
                                int timeout_ms) {
    const Bytes reply = concat({ascii(fennec::protocol::lan::ErrorMagic),
                                std::span<const std::uint8_t>(&code, 1)});
    write_all(socket, reply, timer, timeout_ms);
    LanAuthServerResult result;
    result.error = code;
    result.failure_reason = reason;
    return result;
}

bool proof_matches(std::span<const std::uint8_t> key, const char* domain,
                   std::span<const std::uint8_t> nonce_s,
                   std::span<const std::uint8_t> nonce_c,
                   std::span<const std::uint8_t> device_id,
                   std::span<const std::uint8_t> proof) {
    const Bytes data = concat({ascii(domain), nonce_s, nonce_c, device_id});
    const auto expected = fennec::platform::hmac_sha256(key, data);
    return expected.has_value() && fennec::platform::constant_time_equal(*expected, proof);
}

}  // namespace

std::string to_hex_lower(const std::uint8_t* data, std::size_t size) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(size * 2);
    for (std::size_t i = 0; i < size; ++i) {
        out.push_back(kHex[data[i] >> 4]);
        out.push_back(kHex[data[i] & 0x0F]);
    }
    return out;
}

bool parse_hex16(const std::string& text, std::array<std::uint8_t, 16>* out) {
    if (text.size() != 32 || out == nullptr) return false;
    auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return -1;
    };
    for (std::size_t i = 0; i < 16; ++i) {
        const int hi = nibble(text[i * 2]);
        const int lo = nibble(text[i * 2 + 1]);
        if (hi < 0 || lo < 0) return false;
        (*out)[i] = static_cast<std::uint8_t>((hi << 4) | lo);
    }
    return true;
}

LanAuthServerResult lan_server_handshake(QTcpSocket& socket,
                                         const LanAuthServerOptions& options,
                                         const std::string& remote_ip,
                                         int timeout_ms) {
    QElapsedTimer timer;
    timer.start();

    std::array<std::uint8_t, kNonceBytes> nonce_s{};
    if (!fennec::platform::secure_random(nonce_s)) {
        return fail_server(socket, fennec::protocol::lan::auth_error::Protocol, "RNG failed",
                           timer, timeout_ms);
    }
    const std::string pairing_code =
        options.pairing_code ? options.pairing_code() : std::string();
    const bool pairing_enabled = fennec::transport::LanPairingCode::is_valid(pairing_code);

    Bytes hello;
    hello.reserve(4 + 2 + 16 + 16 + 1 + options.pc_name.size());
    const Bytes magic = ascii(fennec::protocol::lan::InfoMagic);
    hello.insert(hello.end(), magic.begin(), magic.end());
    hello.push_back(fennec::protocol::lan::PrefaceVersion);
    hello.push_back(pairing_enabled ? fennec::protocol::lan::FlagPairingEnabled : 0);
    hello.insert(hello.end(), options.pc_id.begin(), options.pc_id.end());
    hello.insert(hello.end(), nonce_s.begin(), nonce_s.end());
    const Bytes name = clamped_name(options.pc_name);
    hello.push_back(static_cast<std::uint8_t>(name.size()));
    hello.insert(hello.end(), name.begin(), name.end());
    if (!write_all(socket, hello, timer, timeout_ms)) {
        return LanAuthServerResult{false, 0, {}, {}, false, {}, false, "hello write failed"};
    }

    std::array<std::uint8_t, 4> client_magic{};
    const bool got_client_magic = read_exact(socket, client_magic, timer, timeout_ms);
    if (!got_client_magic ||
        std::memcmp(client_magic.data(), fennec::protocol::lan::InfoMagic, 4) != 0) {
        qWarning().noquote()
            << "[lan-auth] bad client magic"
            << (got_client_magic ? "bytes" : "read-failed")
            << QString::fromLatin1(QByteArray(reinterpret_cast<const char*>(client_magic.data()),
                                              static_cast<qsizetype>(client_magic.size()))
                                       .toHex());
        return fail_server(socket, fennec::protocol::lan::auth_error::Protocol,
                           "bad client magic", timer, timeout_ms);
    }
    std::uint8_t mode = 0;
    if (!read_exact(socket, std::span(&mode, 1), timer, timeout_ms)) {
        return LanAuthServerResult{false, 0, {}, {}, false, {}, false, "mode read failed"};
    }
    std::array<std::uint8_t, kNonceBytes> nonce_c{};
    std::array<std::uint8_t, 16> device_id{};
    if (!read_exact(socket, nonce_c, timer, timeout_ms) ||
        !read_exact(socket, device_id, timer, timeout_ms)) {
        return LanAuthServerResult{false, 0, {}, {}, false, {}, false, "client fields read failed"};
    }
    std::string device_name;
    if (!read_name(socket, &device_name, timer, timeout_ms)) {
        return fail_server(socket, fennec::protocol::lan::auth_error::Protocol, "bad name",
                           timer, timeout_ms);
    }
    std::array<std::uint8_t, kProofBytes> proof{};
    if (!read_exact(socket, proof, timer, timeout_ms)) {
        return LanAuthServerResult{false, 0, {}, {}, false, {}, false, "proof read failed"};
    }

    const std::string device_id_hex = to_hex_lower(device_id.data(), device_id.size());
    const std::string limiter_key = remote_ip + "|" + device_id_hex;
    if (options.limiter != nullptr && options.limiter->is_limited(limiter_key, now_ms())) {
        return fail_server(socket, fennec::protocol::lan::auth_error::RateLimited,
                           "too many pairing failures", timer, timeout_ms);
    }

    const std::string active =
        options.active_device_id ? options.active_device_id() : std::string();
    if (!active.empty() && active != device_id_hex) {
        return fail_server(socket, fennec::protocol::lan::auth_error::Busy,
                           "another device is active", timer, timeout_ms);
    }

    if (mode == fennec::protocol::lan::ModeToken) {
        const auto paired = options.devices != nullptr ? options.devices->find(device_id_hex)
                                                       : std::nullopt;
        if (!paired.has_value()) {
            if (options.limiter) options.limiter->record_failure(limiter_key, now_ms());
            return fail_server(socket, fennec::protocol::lan::auth_error::AuthFailed,
                               "unknown device token", timer, timeout_ms);
        }
        if (!proof_matches(paired->token, "FT-AUTH-C", nonce_s, nonce_c, device_id, proof)) {
            if (options.limiter) options.limiter->record_failure(limiter_key, now_ms());
            return fail_server(socket, fennec::protocol::lan::auth_error::AuthFailed,
                               "token proof mismatch", timer, timeout_ms);
        }
        const Bytes data = concat({ascii("FT-AUTH-S"), nonce_s, nonce_c, device_id});
        const auto proof_s = fennec::platform::hmac_sha256(paired->token, data);
        if (!proof_s.has_value()) {
            return fail_server(socket, fennec::protocol::lan::auth_error::Protocol, "HMAC failed",
                               timer, timeout_ms);
        }
        Bytes reply = magic;
        reply.push_back(0);
        reply.insert(reply.end(), proof_s->begin(), proof_s->end());
        if (!write_all(socket, reply, timer, timeout_ms)) {
            return LanAuthServerResult{false, 0, {}, {}, false, {}, false,
                                       "server proof write failed"};
        }
        if (options.devices) options.devices->touch(device_id_hex, now_ms());
        if (options.limiter) options.limiter->reset(limiter_key);
        LanAuthServerResult result;
        result.success = true;
        result.device_id = device_id_hex;
        result.device_name = device_name;
        result.pairing = false;
        return result;
    }

    if (mode != fennec::protocol::lan::ModePairing) {
        return fail_server(socket, fennec::protocol::lan::auth_error::Protocol, "bad mode",
                           timer, timeout_ms);
    }
    if (!pairing_enabled) {
        return fail_server(socket, fennec::protocol::lan::auth_error::PairingDisabled,
                           "pairing disabled", timer, timeout_ms);
    }

    const Bytes salt = concat({nonce_s, nonce_c});
    const auto pair_key = fennec::platform::pbkdf2_sha256(
        pairing_code, salt, fennec::protocol::lan::PairingPbkdf2Iterations, kTokenBytes);
    if (!pair_key.has_value()) {
        return fail_server(socket, fennec::protocol::lan::auth_error::Protocol, "PBKDF2 failed",
                           timer, timeout_ms);
    }
    if (!proof_matches(*pair_key, "FT-PAIR-C", nonce_s, nonce_c, device_id, proof)) {
        if (options.limiter) options.limiter->record_failure(limiter_key, now_ms());
        return fail_server(socket, fennec::protocol::lan::auth_error::AuthFailed,
                           "pairing code mismatch", timer, timeout_ms);
    }

    std::array<std::uint8_t, kTokenBytes> token{};
    std::array<std::uint8_t, kGcmNonceBytes> gcm_nonce{};
    if (!fennec::platform::secure_random(token) || !fennec::platform::secure_random(gcm_nonce)) {
        return fail_server(socket, fennec::protocol::lan::auth_error::Protocol, "RNG failed",
                           timer, timeout_ms);
    }
    const Bytes server_data =
        concat({ascii("FT-PAIR-S"), nonce_s, nonce_c, device_id});
    const auto proof_s = fennec::platform::hmac_sha256(*pair_key, server_data);
    const Bytes token_key_data = concat({ascii("FT-TOKEN-KEY"), nonce_s, nonce_c});
    const auto token_key = fennec::platform::hmac_sha256(*pair_key, token_key_data);
    if (!proof_s.has_value() || !token_key.has_value()) {
        return fail_server(socket, fennec::protocol::lan::auth_error::Protocol, "HMAC failed",
                           timer, timeout_ms);
    }
    const Bytes aad =
        concat({ascii("FT-TOKEN"), std::span<const std::uint8_t>(options.pc_id),
                std::span<const std::uint8_t>(device_id), nonce_s, nonce_c});
    const auto wrapped = fennec::platform::aes256_gcm_encrypt(*token_key, gcm_nonce, aad, token);
    if (!wrapped.has_value()) {
        return fail_server(socket, fennec::protocol::lan::auth_error::Protocol, "GCM failed",
                           timer, timeout_ms);
    }

    Bytes reply = magic;
    reply.push_back(1);
    reply.insert(reply.end(), proof_s->begin(), proof_s->end());
    reply.insert(reply.end(), gcm_nonce.begin(), gcm_nonce.end());
    reply.insert(reply.end(), wrapped->begin(), wrapped->end());
    if (!write_all(socket, reply, timer, timeout_ms)) {
        return LanAuthServerResult{false, 0, {}, {}, false, {}, false,
                                   "pairing reply write failed"};
    }
    if (options.devices) {
        options.devices->add_or_update(device_id_hex, device_name, token, now_ms());
    }
    if (options.limiter) options.limiter->reset(limiter_key);
    LanAuthServerResult result;
    result.success = true;
    result.device_id = device_id_hex;
    result.device_name = device_name;
    result.pairing = true;
    result.issued_token = token;
    result.token_issued = true;
    return result;
}

LanAuthClientResult lan_client_handshake(QTcpSocket& socket,
                                         const LanAuthClientOptions& options,
                                         int timeout_ms) {
    QElapsedTimer timer;
    timer.start();
    auto fail = [](std::uint8_t code, const std::string& reason) {
        LanAuthClientResult result;
        result.error = code;
        result.failure_reason = reason;
        return result;
    };

    std::array<std::uint8_t, 4> magic{};
    if (!read_exact(socket, magic, timer, timeout_ms) ||
        std::memcmp(magic.data(), fennec::protocol::lan::InfoMagic, 4) != 0) {
        return fail(fennec::protocol::lan::auth_error::Protocol, "bad server magic");
    }
    std::array<std::uint8_t, 2> version_flags{};
    if (!read_exact(socket, version_flags, timer, timeout_ms)) {
        return fail(fennec::protocol::lan::auth_error::Protocol, "version read failed");
    }
    if (version_flags[0] != fennec::protocol::lan::PrefaceVersion) {
        return fail(fennec::protocol::lan::auth_error::Protocol, "bad preface version");
    }
    if ((version_flags[1] & ~fennec::protocol::lan::FlagPairingEnabled) != 0) {
        return fail(fennec::protocol::lan::auth_error::Protocol, "reserved hello flags");
    }
    std::array<std::uint8_t, 16> pc_id{};
    std::array<std::uint8_t, kNonceBytes> nonce_s{};
    if (!read_exact(socket, pc_id, timer, timeout_ms) ||
        !read_exact(socket, nonce_s, timer, timeout_ms)) {
        return fail(fennec::protocol::lan::auth_error::Protocol, "server fields read failed");
    }
    std::string pc_name;
    if (!read_name(socket, &pc_name, timer, timeout_ms)) {
        return fail(fennec::protocol::lan::auth_error::Protocol, "bad server name");
    }
    const std::string pc_id_hex = to_hex_lower(pc_id.data(), pc_id.size());
    if (!options.expected_pc_id.empty() && options.expected_pc_id != pc_id_hex) {
        return fail(fennec::protocol::lan::auth_error::AuthFailed, "pc id mismatch");
    }

    const bool token_mode = options.token.has_value();
    if (!token_mode && !fennec::transport::LanPairingCode::is_valid(options.pairing_code)) {
        return fail(fennec::protocol::lan::auth_error::AuthFailed, "missing pairing code");
    }

    std::array<std::uint8_t, kNonceBytes> nonce_c{};
    if (!fennec::platform::secure_random(nonce_c)) {
        return fail(fennec::protocol::lan::auth_error::Protocol, "RNG failed");
    }
    Bytes key;
    const char* domain = nullptr;
    if (token_mode) {
        key.assign(options.token->begin(), options.token->end());
        domain = "FT-AUTH-C";
    } else {
        const Bytes salt = concat({nonce_s, nonce_c});
        const auto pair_key = fennec::platform::pbkdf2_sha256(
            options.pairing_code, salt, fennec::protocol::lan::PairingPbkdf2Iterations,
            kTokenBytes);
        if (!pair_key.has_value()) {
            return fail(fennec::protocol::lan::auth_error::Protocol, "PBKDF2 failed");
        }
        key = *pair_key;
        domain = "FT-PAIR-C";
    }
    const Bytes proof_data =
        concat({ascii(domain), nonce_s, nonce_c, options.device_id});
    const auto proof = fennec::platform::hmac_sha256(key, proof_data);
    if (!proof.has_value()) return fail(fennec::protocol::lan::auth_error::Protocol, "HMAC failed");

    if (options.pre_auth_delay_ms > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(options.pre_auth_delay_ms));
    }

    Bytes auth;
    const Bytes info_magic = ascii(fennec::protocol::lan::InfoMagic);
    auth.insert(auth.end(), info_magic.begin(), info_magic.end());
    auth.push_back(token_mode ? fennec::protocol::lan::ModeToken
                              : fennec::protocol::lan::ModePairing);
    auth.insert(auth.end(), nonce_c.begin(), nonce_c.end());
    auth.insert(auth.end(), options.device_id.begin(), options.device_id.end());
    const Bytes device_name = clamped_name(options.device_name);
    auth.push_back(static_cast<std::uint8_t>(device_name.size()));
    auth.insert(auth.end(), device_name.begin(), device_name.end());
    auth.insert(auth.end(), proof->begin(), proof->end());
    if (!write_all(socket, auth, timer, timeout_ms)) {
        return fail(fennec::protocol::lan::auth_error::Protocol, "auth write failed");
    }

    std::array<std::uint8_t, 4> result_magic{};
    if (!read_exact(socket, result_magic, timer, timeout_ms)) {
        return fail(fennec::protocol::lan::auth_error::Protocol, "result magic read failed");
    }
    if (std::memcmp(result_magic.data(), fennec::protocol::lan::ErrorMagic, 4) == 0) {
        std::uint8_t code = 0;
        read_exact(socket, std::span(&code, 1), timer, timeout_ms);
        return fail(code, "server rejected authentication");
    }
    if (std::memcmp(result_magic.data(), fennec::protocol::lan::InfoMagic, 4) != 0) {
        return fail(fennec::protocol::lan::auth_error::Protocol, "bad result magic");
    }
    std::uint8_t result_flags = 0;
    std::array<std::uint8_t, kProofBytes> proof_s{};
    if (!read_exact(socket, std::span(&result_flags, 1), timer, timeout_ms) ||
        !read_exact(socket, proof_s, timer, timeout_ms)) {
        return fail(fennec::protocol::lan::auth_error::Protocol, "result fields read failed");
    }
    if ((result_flags & ~1) != 0) {
        return fail(fennec::protocol::lan::auth_error::Protocol, "reserved result flags");
    }
    const char* server_domain = token_mode ? "FT-AUTH-S" : "FT-PAIR-S";
    const Bytes server_data =
        concat({ascii(server_domain), nonce_s, nonce_c, options.device_id});
    const auto expected_s = fennec::platform::hmac_sha256(key, server_data);
    if (!expected_s.has_value() ||
        !fennec::platform::constant_time_equal(*expected_s, proof_s)) {
        return fail(fennec::protocol::lan::auth_error::AuthFailed, "server proof mismatch");
    }

    LanAuthClientResult result;
    result.success = true;
    result.pc_id = pc_id_hex;
    result.pc_name = pc_name;
    if ((result_flags & 1) != 0) {
        if (token_mode) {
            return fail(fennec::protocol::lan::auth_error::Protocol, "token issued in token mode");
        }
        std::array<std::uint8_t, kGcmNonceBytes> gcm_nonce{};
        std::array<std::uint8_t, kWrappedTokenBytes> wrapped{};
        if (!read_exact(socket, gcm_nonce, timer, timeout_ms) ||
            !read_exact(socket, wrapped, timer, timeout_ms)) {
            return fail(fennec::protocol::lan::auth_error::Protocol, "wrapped token read failed");
        }
        const Bytes token_key_data = concat({ascii("FT-TOKEN-KEY"), nonce_s, nonce_c});
        const auto token_key = fennec::platform::hmac_sha256(key, token_key_data);
        if (!token_key.has_value()) {
            return fail(fennec::protocol::lan::auth_error::Protocol, "token key HMAC failed");
        }
        const Bytes aad =
            concat({ascii("FT-TOKEN"), std::span<const std::uint8_t>(pc_id),
                    std::span<const std::uint8_t>(options.device_id), nonce_s, nonce_c});
        const auto token = fennec::platform::aes256_gcm_decrypt(*token_key, gcm_nonce, aad,
                                                            wrapped);
        if (!token.has_value() || token->size() != kTokenBytes) {
            return fail(fennec::protocol::lan::auth_error::AuthFailed, "token unwrap failed");
        }
        std::copy(token->begin(), token->end(), result.issued_token.begin());
        result.token_issued = true;
    }
    return result;
}

}  // namespace fennec::host