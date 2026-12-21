// Frame codec: [len:u16 LE][type:u8][seq:u8][payload] (protocol.md §2).
#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "fennec/protocol/constants.h"
#include "fennec/protocol/messages.h"
#include "fennec/result.h"

namespace fennec::protocol {

// Encode a message into a complete frame (header + payload).
// Returns Error on invalid field values (length limits, ranges, reserved bits).
Result<std::vector<std::uint8_t>> encode(const Message& message, std::uint8_t seq);

// Decode one complete frame. The span must contain exactly one frame.
Result<ParsedFrame> decode(std::span<const std::uint8_t> frame);

// Decode from a slice of a larger buffer.
Result<ParsedFrame> decode(std::span<const std::uint8_t> buffer, std::size_t offset,
                           std::size_t count);

// Hex helpers shared by the wire format (iconId/rootId/thumbId are lowercase hex).
std::string bytes_to_hex(std::span<const std::uint8_t> bytes);
Result<std::vector<std::uint8_t>> hex_to_16(std::string_view hex, std::string_view what);

}  // namespace fennec::protocol