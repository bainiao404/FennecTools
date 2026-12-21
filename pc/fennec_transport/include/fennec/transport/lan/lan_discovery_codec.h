// LAN UDP discovery codec (protocol v1.12 §1.2, magic FTD1, port 47820).
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace fennec::transport {

struct LanDiscoveryQuery {
    std::string device_id;  // 32 lowercase hex
    std::string name;
};

struct LanDiscoveryReply {
    std::string pc_id;  // 32 lowercase hex
    std::uint16_t port = 0;
    std::uint8_t flags = 0;
    std::string name;
};

std::vector<std::uint8_t> encode_discovery_query(std::string_view device_id_hex,
                                                 std::string_view name);
bool decode_discovery_query(std::span<const std::uint8_t> data, LanDiscoveryQuery* out,
                            std::string* error = nullptr);

std::vector<std::uint8_t> encode_discovery_reply(std::string_view pc_id_hex,
                                                 std::uint16_t port, std::uint8_t flags,
                                                 std::string_view name);
bool decode_discovery_reply(std::span<const std::uint8_t> data, LanDiscoveryReply* out,
                            std::string* error = nullptr);

// UTF-8 truncation to <= 64 bytes without splitting a code point.
std::vector<std::uint8_t> clamp_lan_name(std::string_view name);

}  // namespace fennec::transport