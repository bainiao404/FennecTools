#include "fennec/protocol/text_splitter.h"

#include <algorithm>
#include <vector>

namespace fennec::protocol {

std::vector<std::vector<std::uint8_t>> split_text(std::string_view text,
                                                  std::size_t max_payload) {
    using Bytes = std::vector<std::uint8_t>;
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(text.data());
    const std::size_t size = text.size();
    const std::size_t max_data = max_payload > 0 ? max_payload - 1 : 0;

    if (size <= max_data) return {Bytes(bytes, bytes + size)};

    std::vector<Bytes> frames;
    std::size_t start = 0;
    while (start < size) {
        auto end = std::min(start + max_data, size);
        // If the cut lands on a UTF-8 continuation byte, move back to the code-point start.
        while (end > start && end < size && (bytes[end] & 0xC0) == 0x80) --end;
        if (end == start) end = std::min(start + 4, size);  // defensive: single code point > max
        frames.emplace_back(bytes + start, bytes + end);
        start = end;
    }
    return frames;
}

}  // namespace fennec::protocol