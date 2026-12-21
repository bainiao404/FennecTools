// LAN authentication primitives backed by Windows CNG (bcrypt.dll):
// HMAC-SHA256, PBKDF2-HMAC-SHA256, AES-256-GCM, CSPRNG, constant-time compare.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace fennec::platform {

using Bytes = std::vector<std::uint8_t>;

std::optional<Bytes> hmac_sha256(std::span<const std::uint8_t> key,
                                 std::span<const std::uint8_t> data);
std::optional<Bytes> pbkdf2_sha256(std::string_view password,
                                   std::span<const std::uint8_t> salt,
                                   std::uint32_t iterations, std::size_t out_length);

// Output is ciphertext || 16-byte GCM tag.
std::optional<Bytes> aes256_gcm_encrypt(std::span<const std::uint8_t> key,
                                        std::span<const std::uint8_t> nonce,
                                        std::span<const std::uint8_t> aad,
                                        std::span<const std::uint8_t> plaintext);
// Input is ciphertext || 16-byte GCM tag; returns nullopt on tag mismatch.
std::optional<Bytes> aes256_gcm_decrypt(std::span<const std::uint8_t> key,
                                        std::span<const std::uint8_t> nonce,
                                        std::span<const std::uint8_t> aad,
                                        std::span<const std::uint8_t> wrapped);

bool secure_random(std::span<std::uint8_t> out);
bool constant_time_equal(std::span<const std::uint8_t> a,
                         std::span<const std::uint8_t> b);

}  // namespace fennec::platform