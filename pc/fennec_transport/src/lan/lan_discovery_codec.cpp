#include "fennec/transport/lan/lan_discovery_codec.h"

#include <QByteArray>
#include <QString>

#include <algorithm>
#include <cstring>

#include "fennec/protocol/constants.h"

namespace fennec::transport {
namespace {

constexpr std::size_t kHeader = 6;

bool valid_hex32(std::string_view text) {
    if (text.size() != 32) return false;
    for (const char c : text) {
        const bool digit = c >= '0' && c <= '9';
        const bool lower = c >= 'a' && c <= 'f';
        if (!digit && !lower) return false;
    }
    return true;
}

std::vector<std::uint8_t> hex16(std::string_view text) {
    std::vector<std::uint8_t> out(16);
    for (std::size_t i = 0; i < 16; ++i) {
        auto nibble = [](char c) -> std::uint8_t {
            if (c >= '0' && c <= '9') return static_cast<std::uint8_t>(c - '0');
            return static_cast<std::uint8_t>(c - 'a' + 10);
        };
        out[i] = static_cast<std::uint8_t>((nibble(text[i * 2]) << 4) | nibble(text[i * 2 + 1]));
    }
    return out;
}

std::string to_hex(std::span<const std::uint8_t> bytes) {
    return QString::fromLatin1(QByteArray(reinterpret_cast<const char*>(bytes.data()),
                                          static_cast<qsizetype>(bytes.size()))
                                   .toHex())
        .toStdString();
}

bool valid_utf8(std::string_view text) {
    const QString decoded = QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
    return decoded.toUtf8() == QByteArray(text.data(), static_cast<qsizetype>(text.size()));
}

bool check_header(std::span<const std::uint8_t> data, std::uint8_t expected_type,
                  std::size_t min_length, std::string* error) {
    if (data.size() < min_length) {
        if (error) *error = "message too short";
        return false;
    }
    if (std::memcmp(data.data(), fennec::protocol::lan::DiscoveryMagic, 4) != 0) {
        if (error) *error = "bad magic";
        return false;
    }
    if (data[4] != fennec::protocol::lan::DiscoveryVersion) {
        if (error) *error = "bad version";
        return false;
    }
    if (data[5] != expected_type) {
        if (error) *error = "bad type";
        return false;
    }
    return true;
}

std::vector<std::uint8_t> ascii_magic() {
    return {0x53, 0x54, 0x44, 0x31};  // "STD1"
}

}  // namespace

std::vector<std::uint8_t> clamp_lan_name(std::string_view name) {
    std::vector<std::uint8_t> bytes(name.begin(), name.end());
    if (bytes.size() <= fennec::protocol::lan::MaxNameBytes) return bytes;
    std::size_t len = fennec::protocol::lan::MaxNameBytes;
    while (len > 0 && (bytes[len] & 0xC0) == 0x80) --len;
    bytes.resize(len);
    return bytes;
}

std::vector<std::uint8_t> encode_discovery_query(std::string_view device_id_hex,
                                                 std::string_view name) {
    if (!valid_hex32(device_id_hex)) return {};
    const auto id = hex16(device_id_hex);
    const auto name_bytes = clamp_lan_name(name);
    std::vector<std::uint8_t> out;
    out.reserve(kHeader + id.size() + 1 + name_bytes.size());
    const auto magic = ascii_magic();
    out.insert(out.end(), magic.begin(), magic.end());
    out.push_back(fennec::protocol::lan::DiscoveryVersion);
    out.push_back(fennec::protocol::lan::discovery_type::Query);
    out.insert(out.end(), id.begin(), id.end());
    out.push_back(static_cast<std::uint8_t>(name_bytes.size()));
    out.insert(out.end(), name_bytes.begin(), name_bytes.end());
    return out;
}

bool decode_discovery_query(std::span<const std::uint8_t> data, LanDiscoveryQuery* out,
                            std::string* error) {
    if (!check_header(data, fennec::protocol::lan::discovery_type::Query, 23, error)) return false;
    const std::size_t name_len = data[22];
    if (name_len > fennec::protocol::lan::MaxNameBytes) {
        if (error) *error = "name too long";
        return false;
    }
    if (data.size() != 23 + name_len) {
        if (error) *error = "length mismatch";
        return false;
    }
    const std::string name(reinterpret_cast<const char*>(data.data() + 23), name_len);
    if (!valid_utf8(name)) {
        if (error) *error = "name is not UTF-8";
        return false;
    }
    if (out) {
        out->device_id = to_hex(data.subspan(6, 16));
        out->name = name;
    }
    return true;
}

std::vector<std::uint8_t> encode_discovery_reply(std::string_view pc_id_hex,
                                                 std::uint16_t port, std::uint8_t flags,
                                                 std::string_view name) {
    if (!valid_hex32(pc_id_hex)) return {};
    if ((flags & ~fennec::protocol::lan::DiscoveryFlagsMask) != 0) return {};
    const auto id = hex16(pc_id_hex);
    const auto name_bytes = clamp_lan_name(name);
    std::vector<std::uint8_t> out;
    out.reserve(kHeader + id.size() + 4 + name_bytes.size());
    const auto magic = ascii_magic();
    out.insert(out.end(), magic.begin(), magic.end());
    out.push_back(fennec::protocol::lan::DiscoveryVersion);
    out.push_back(fennec::protocol::lan::discovery_type::Reply);
    out.insert(out.end(), id.begin(), id.end());
    out.push_back(static_cast<std::uint8_t>(port & 0xFF));
    out.push_back(static_cast<std::uint8_t>(port >> 8));
    out.push_back(flags);
    out.push_back(static_cast<std::uint8_t>(name_bytes.size()));
    out.insert(out.end(), name_bytes.begin(), name_bytes.end());
    return out;
}

bool decode_discovery_reply(std::span<const std::uint8_t> data, LanDiscoveryReply* out,
                            std::string* error) {
    if (!check_header(data, fennec::protocol::lan::discovery_type::Reply, 26, error)) return false;
    const std::size_t name_len = data[25];
    if (name_len > fennec::protocol::lan::MaxNameBytes) {
        if (error) *error = "name too long";
        return false;
    }
    if (data.size() != 26 + name_len) {
        if (error) *error = "length mismatch";
        return false;
    }
    const std::uint8_t flags = data[24];
    if ((flags & ~fennec::protocol::lan::DiscoveryFlagsMask) != 0) {
        if (error) *error = "reserved flags";
        return false;
    }
    const std::string name(reinterpret_cast<const char*>(data.data() + 26), name_len);
    if (!valid_utf8(name)) {
        if (error) *error = "name is not UTF-8";
        return false;
    }
    if (out) {
        out->pc_id = to_hex(data.subspan(6, 16));
        out->port = static_cast<std::uint16_t>(data[22] | (data[23] << 8));
        out->flags = flags;
        out->name = name;
    }
    return true;
}

}  // namespace fennec::transport