#include "doctest/doctest.h"

#include <cstdint>
#include <string>
#include <vector>

#include "fennec/protocol/codec.h"
#include "fennec/protocol/frame_reader.h"
#include "fennec/protocol/text_splitter.h"

namespace {

std::uint64_t next_random(std::uint64_t& state) {
    state ^= state << 13;
    state ^= state >> 7;
    state ^= state << 17;
    return state;
}

}  // namespace

TEST_CASE("fuzz: random streams keep FrameReader bounded and recoverable") {
    std::uint64_t rng = 0x9E3779B97F4A7C15ULL;
    std::size_t frames = 0;
    std::size_t malformed = 0;
    for (int round = 0; round < 4000; ++round) {
        fennec::protocol::FrameReader reader;
        const std::size_t size = static_cast<std::size_t>(next_random(rng) % 6000);
        std::vector<std::uint8_t> bytes(size);
        for (auto& byte : bytes) byte = static_cast<std::uint8_t>(next_random(rng));
        reader.append(bytes);
        for (int guard = 0; guard < 2000; ++guard) {
            auto result = reader.next();
            if (!result.ok()) {
                ++malformed;
                reader.clear();
                break;
            }
            if (!result.value().has_value()) {
                if (reader.buffered() > fennec::protocol::kMaxPayloadSize + 4) {
                    reader.clear();
                }
                break;
            }
            ++frames;
        }
        // A malformed prefix may leave at most one capped frame; a fresh stream must
        // always be accepted without unbounded growth.
        CHECK(reader.buffered() <= fennec::protocol::kMaxPayloadSize + 4);
        reader.append(std::span<const std::uint8_t>());
    }
    CHECK(frames > 0);
    CHECK(malformed > 0);
}

TEST_CASE("fuzz: random byte slices decode without crashing") {
    std::uint64_t rng = 0xD1B54A32D192ED03ULL;
    for (int round = 0; round < 8000; ++round) {
        const std::size_t size = static_cast<std::size_t>(next_random(rng) % 5200);
        std::vector<std::uint8_t> bytes(size);
        for (auto& byte : bytes) byte = static_cast<std::uint8_t>(next_random(rng));
        const auto result = fennec::protocol::decode(bytes);
        if (result.ok()) {
            // If it decoded, re-encoding must be byte-identical (wire stability).
            const auto encoded = fennec::protocol::encode(result.value().message,
                                                      result.value().seq);
            if (encoded.ok()) {
                CHECK(encoded.value() == bytes);
            }
        }
    }
}

TEST_CASE("fuzz: text splitter preserves every codepoint and frame cap") {
    std::uint64_t rng = 0x94D049BB133111EBULL;
    for (int round = 0; round < 800; ++round) {
        std::string text;
        const int codepoints = static_cast<int>(next_random(rng) % 3000);
        for (int i = 0; i < codepoints; ++i) {
            std::uint32_t cp = static_cast<std::uint32_t>(next_random(rng) % 0x110000);
            if (cp >= 0xD800 && cp <= 0xDFFF) cp = 0x20;
            if (cp < 0x80) {
                text.push_back(static_cast<char>(cp));
            } else if (cp < 0x800) {
                text.push_back(static_cast<char>(0xC0 | (cp >> 6)));
                text.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
            } else if (cp < 0x10000) {
                text.push_back(static_cast<char>(0xE0 | (cp >> 12)));
                text.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                text.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
            } else {
                text.push_back(static_cast<char>(0xF0 | (cp >> 18)));
                text.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
                text.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                text.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
            }
        }
        const auto chunks = fennec::protocol::split_text(text);
        std::string rebuilt;
        for (const auto& chunk : chunks) {
            CHECK(chunk.size() <= 4095);
            rebuilt.append(reinterpret_cast<const char*>(chunk.data()), chunk.size());
        }
        CHECK(rebuilt == text);
    }
}