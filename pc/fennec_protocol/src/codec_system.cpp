#include "codec_detail.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fennec::protocol::codec_detail {

Bytes encode_hello(const Hello& m) {
    const auto name = m.name;
    require_max(name.size(), 255, "HELLO name");
    Writer w;
    w.u16(m.version);
    w.u32(m.caps);
    w.u8(static_cast<std::uint8_t>(name.size()));
    w.str(name);
    return std::move(w).take();
}

Bytes encode_ready(const Ready&) { return {}; }

Bytes encode_lan_info(const LanInfo& m) {
    constexpr std::uint8_t allowed = lan::FlagListening | lan::FlagPairingEnabled;
    if ((m.flags & ~allowed) != 0) throw EncodeError("LAN_INFO flags reserved bits set");
    const bool listening = (m.flags & lan::FlagListening) != 0;
    if (listening) {
        if (m.port == 0) throw EncodeError("LAN_INFO listening port must not be 0");
        if (m.addresses.empty() || m.addresses.size() > lan::MaxAddresses) {
            throw EncodeError("LAN_INFO address count out of range [1..4]");
        }
    } else if (m.port != 0 || !m.addresses.empty()) {
        throw EncodeError("LAN_INFO not listening requires port=0 and no addresses");
    }
    require_max(m.name.size(), lan::MaxNameBytes, "LAN_INFO name");
    std::array<std::array<std::uint8_t, 4>, lan::MaxAddresses> addrs{};
    for (std::size_t i = 0; i < m.addresses.size(); ++i) {
        addrs[i] = parse_ipv4(m.addresses[i], "LAN_INFO address");
    }
    Writer w;
    w.u8(m.flags);
    w.u16(m.port);
    w.hex16(m.pc_id, "LAN_INFO pcId");
    w.u8(static_cast<std::uint8_t>(m.name.size()));
    w.str(m.name);
    w.u8(static_cast<std::uint8_t>(m.addresses.size()));
    for (std::size_t i = 0; i < m.addresses.size(); ++i) w.raw(addrs[i]);
    return std::move(w).take();
}

Bytes encode_lan_info_request(const LanInfoRequest&) { return {}; }

Bytes encode_ping(const Ping& m) {
    Writer w;
    w.i64(m.timestamp);
    return std::move(w).take();
}

Bytes encode_pong(const Pong& m) {
    Writer w;
    w.i64(m.timestamp);
    return std::move(w).take();
}

Bytes encode_bye(const Bye& m) {
    Writer w;
    w.u8(m.reason);
    return std::move(w).take();
}

Bytes encode_unknown(const Unknown& m) { return m.payload; }

Hello decode_hello(Reader& r) {
    if (r.remaining() < 7) throw DecodeError("HELLO payload shorter than 7");
    Hello m;
    m.version = r.u16();
    m.caps = r.u32();
    const auto name_len = r.u8();
    if (name_len > 255) throw DecodeError("HELLO nameLen exceeds 255");
    if (r.remaining() != name_len) throw DecodeError("HELLO name length mismatch");
    m.name = r.str(name_len);
    return m;
}

LanInfo decode_lan_info(Reader& r) {
    if (r.remaining() < 21) throw DecodeError("LAN_INFO too short");
    LanInfo m;
    m.flags = r.u8();
    constexpr std::uint8_t allowed = lan::FlagListening | lan::FlagPairingEnabled;
    if ((m.flags & ~allowed) != 0) throw DecodeError("LAN_INFO flags reserved bits set");
    m.port = r.u16();
    m.pc_id = r.hex16();
    const auto name_len = r.u8();
    if (name_len > lan::MaxNameBytes) throw DecodeError("LAN_INFO name too long");
    if (r.remaining() < static_cast<std::size_t>(name_len) + 1) {
        throw DecodeError("LAN_INFO truncated before addrCount");
    }
    m.name = r.str(name_len);
    const auto addr_count = r.u8();
    if (addr_count > lan::MaxAddresses) throw DecodeError("LAN_INFO addrCount exceeds 4");
    if (r.remaining() != static_cast<std::size_t>(addr_count) * 4) {
        throw DecodeError("LAN_INFO length mismatch");
    }
    const bool listening = (m.flags & lan::FlagListening) != 0;
    if (listening) {
        if (m.port == 0) throw DecodeError("LAN_INFO listening port must not be 0");
        if (addr_count == 0) throw DecodeError("LAN_INFO listening requires at least 1 address");
    } else if (m.port != 0 || addr_count != 0) {
        throw DecodeError("LAN_INFO not listening requires port=0 and no addresses");
    }
    for (std::uint8_t i = 0; i < addr_count; ++i) {
        const auto b = r.take(4);
        m.addresses.push_back(format_ipv4(std::span<const std::uint8_t, 4>(b.data(), 4)));
    }
    return m;
}


}  // namespace fennec::protocol::codec_detail
