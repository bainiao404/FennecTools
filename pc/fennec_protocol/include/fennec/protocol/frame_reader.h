// Incremental frame reader for a byte stream (RFCOMM/TCP): handles partial frames and
// coalesced frames. Ported from FrameReader.cs.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "fennec/protocol/codec.h"
#include "fennec/result.h"

namespace fennec::protocol {

class FrameReader {
public:
    explicit FrameReader(std::size_t max_payload = kMaxPayloadSize) : max_payload_(max_payload) {}

    // Append bytes received from the transport.
    void append(std::span<const std::uint8_t> bytes);

    // Try to extract one complete frame.
    //   value == ParsedFrame  -> a frame was consumed
    //   value == std::nullopt -> need more bytes
    //   error                 -> malformed stream (caller should close the link)
    Result<std::optional<ParsedFrame>> next();

    [[nodiscard]] std::size_t buffered() const noexcept { return buf_.size() - start_; }
    void clear() noexcept {
        buf_.clear();
        start_ = 0;
    }

private:
    void compact();

    std::vector<std::uint8_t> buf_;
    std::size_t start_ = 0;
    std::size_t max_payload_;
};

}  // namespace fennec::protocol