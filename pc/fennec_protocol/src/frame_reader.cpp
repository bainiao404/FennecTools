#include "fennec/protocol/frame_reader.h"

#include <algorithm>
#include <optional>
#include <span>

namespace fennec::protocol {

void FrameReader::append(std::span<const std::uint8_t> bytes) {
    buf_.insert(buf_.end(), bytes.begin(), bytes.end());
}

Result<std::optional<ParsedFrame>> FrameReader::next() {
    const auto available = buffered();
    if (available < kFrameHeaderSize) return std::optional<ParsedFrame>{};

    const auto* p = buf_.data() + start_;
    const auto len = static_cast<std::size_t>(p[0] | (p[1] << 8));
    if (len > max_payload_) {
        return make_error("payload " + std::to_string(len) + " exceeds " +
                          std::to_string(max_payload_));
    }
    const auto total = kFrameHeaderSize + len;
    if (available < total) return std::optional<ParsedFrame>{};

    auto decoded = decode(std::span<const std::uint8_t>(p, total));
    if (!decoded.ok()) return make_error(decoded.error());

    start_ += total;
    if (start_ == buf_.size()) {
        buf_.clear();
        start_ = 0;
    } else {
        compact();
    }
    return std::optional<ParsedFrame>{std::move(decoded).value()};
}

void FrameReader::compact() {
    // Avoid O(n^2) erases when many small frames are buffered: only compact when the
    // consumed prefix is large relative to the remaining bytes.
    if (start_ >= 8192 && start_ >= buf_.size() / 2) {
        buf_.erase(buf_.begin(), buf_.begin() + static_cast<std::ptrdiff_t>(start_));
        start_ = 0;
    }
}

}  // namespace fennec::protocol