// TEXT/CLIPBOARD_SET splitter — code-point boundary, final fragment carries FIN.
// Ported from TextFrameSplitter.cs (protocol.md §4).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace fennec::protocol {

// Splits UTF-8 text into chunks of at most (maxPayload - 1) bytes without cutting a
// multi-byte code point. An empty input yields one empty chunk (same as the C# path).
std::vector<std::vector<std::uint8_t>> split_text(std::string_view text,
                                                  std::size_t max_payload = 4096);

}  // namespace fennec::protocol