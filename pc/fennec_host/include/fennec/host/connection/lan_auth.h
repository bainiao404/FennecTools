// LAN TCP authentication preamble (protocol v1.12 §1.1, FTL1/FTL0).
// Blocking handshakes operate on QTcpSocket in the current thread (used by the LAN
// server thread and by PC-side tests); the runtime never calls them on the UI thread.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include <QTcpSocket>

#include "fennec/transport/lan/lan_auth_limiter.h"
#include "fennec/transport/lan/lan_device_book.h"

namespace fennec::host {

struct LanAuthServerOptions {
    std::array<std::uint8_t, 16> pc_id{};
    std::string pc_name;
    std::function<std::string()> pairing_code;  // empty = pairing disabled
    fennec::transport::LanDeviceBook* devices = nullptr;
    std::function<std::string()> active_device_id;  // empty = free
    fennec::transport::LanAuthLimiter* limiter = nullptr;
};

struct LanAuthServerResult {
    bool success = false;
    std::uint8_t error = 0;
    std::string device_id;
    std::string device_name;
    bool pairing = false;
    std::array<std::uint8_t, 32> issued_token{};
    bool token_issued = false;
    std::string failure_reason;
};

LanAuthServerResult lan_server_handshake(QTcpSocket& socket,
                                         const LanAuthServerOptions& options,
                                         const std::string& remote_ip,
                                         int timeout_ms = 5000);

struct LanAuthClientOptions {
    std::array<std::uint8_t, 16> device_id{};
    std::string device_name;
    std::optional<std::array<std::uint8_t, 32>> token;
    std::string pairing_code;
    std::string expected_pc_id;  // 32 lowercase hex; empty = any
    // Diagnostics/tests: pause between ServerHello and ClientAuth so the server's
    // whole preamble deadline (not just one wait slice) is exercised. 0 = disabled.
    int pre_auth_delay_ms = 0;
};

struct LanAuthClientResult {
    bool success = false;
    std::uint8_t error = 0;
    std::string pc_id;
    std::string pc_name;
    bool token_issued = false;
    std::array<std::uint8_t, 32> issued_token{};
    std::string failure_reason;
};

LanAuthClientResult lan_client_handshake(QTcpSocket& socket,
                                         const LanAuthClientOptions& options,
                                         int timeout_ms = 5000);

std::string to_hex_lower(const std::uint8_t* data, std::size_t size);
bool parse_hex16(const std::string& text, std::array<std::uint8_t, 16>* out);

}  // namespace fennec::host