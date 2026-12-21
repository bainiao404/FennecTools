#include "fennec/platform/lan_crypto.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <bcrypt.h>

#include <array>
#include <cstring>

namespace fennec::platform {
namespace {

class AlgHandle {
public:
    AlgHandle() = default;
    ~AlgHandle() {
        if (handle_ != nullptr) BCryptCloseAlgorithmProvider(handle_, 0);
    }
    AlgHandle(const AlgHandle&) = delete;
    AlgHandle& operator=(const AlgHandle&) = delete;

    bool open(LPCWSTR algorithm, ULONG flags) {
        return BCryptOpenAlgorithmProvider(&handle_, algorithm, nullptr, flags) >= 0;
    }
    [[nodiscard]] BCRYPT_ALG_HANDLE get() const { return handle_; }

private:
    BCRYPT_ALG_HANDLE handle_ = nullptr;
};

class KeyHandle {
public:
    KeyHandle() = default;
    ~KeyHandle() {
        if (handle_ != nullptr) BCryptDestroyKey(handle_);
    }
    KeyHandle(const KeyHandle&) = delete;
    KeyHandle& operator=(const KeyHandle&) = delete;

    [[nodiscard]] BCRYPT_KEY_HANDLE* out() { return &handle_; }
    [[nodiscard]] BCRYPT_KEY_HANDLE get() const { return handle_; }

private:
    BCRYPT_KEY_HANDLE handle_ = nullptr;
};

bool aes_key(AlgHandle* alg, KeyHandle* key, std::span<const std::uint8_t> key_bytes) {
    if (!alg->open(BCRYPT_AES_ALGORITHM, 0)) return false;
    auto* mode = const_cast<PUCHAR>(
        reinterpret_cast<const UCHAR*>(BCRYPT_CHAIN_MODE_GCM));
    if (BCryptSetProperty(alg->get(), BCRYPT_CHAINING_MODE, mode,
                          sizeof(BCRYPT_CHAIN_MODE_GCM), 0) < 0) {
        return false;
    }
    return BCryptGenerateSymmetricKey(alg->get(), key->out(), nullptr, 0,
                                      const_cast<PUCHAR>(key_bytes.data()),
                                      static_cast<ULONG>(key_bytes.size()), 0) >= 0;
}

void auth_info(BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO* info,
               std::span<const std::uint8_t> nonce, std::span<const std::uint8_t> aad,
               std::uint8_t* tag) {
    BCRYPT_INIT_AUTH_MODE_INFO(*info);
    info->pbNonce = const_cast<PUCHAR>(nonce.data());
    info->cbNonce = static_cast<ULONG>(nonce.size());
    info->pbAuthData = const_cast<PUCHAR>(aad.data());
    info->cbAuthData = static_cast<ULONG>(aad.size());
    info->pbTag = tag;
    info->cbTag = 16;
    info->dwFlags = 0;
}

}  // namespace

std::optional<Bytes> hmac_sha256(std::span<const std::uint8_t> key,
                                 std::span<const std::uint8_t> data) {
    AlgHandle alg;
    if (!alg.open(BCRYPT_SHA256_ALGORITHM, BCRYPT_ALG_HANDLE_HMAC_FLAG)) {
        return std::nullopt;
    }
    Bytes out(32);
    const auto status = BCryptHash(
        alg.get(), const_cast<PUCHAR>(key.data()), static_cast<ULONG>(key.size()),
        const_cast<PUCHAR>(data.data()), static_cast<ULONG>(data.size()), out.data(),
        static_cast<ULONG>(out.size()));
    if (status < 0) return std::nullopt;
    return out;
}

std::optional<Bytes> pbkdf2_sha256(std::string_view password,
                                   std::span<const std::uint8_t> salt,
                                   std::uint32_t iterations, std::size_t out_length) {
    AlgHandle alg;
    if (!alg.open(BCRYPT_SHA256_ALGORITHM, BCRYPT_ALG_HANDLE_HMAC_FLAG)) {
        return std::nullopt;
    }
    Bytes out(out_length);
    const auto status = BCryptDeriveKeyPBKDF2(
        alg.get(), reinterpret_cast<PUCHAR>(const_cast<char*>(password.data())),
        static_cast<ULONG>(password.size()), const_cast<PUCHAR>(salt.data()),
        static_cast<ULONG>(salt.size()), iterations, out.data(),
        static_cast<ULONG>(out.size()), 0);
    if (status < 0) return std::nullopt;
    return out;
}

std::optional<Bytes> aes256_gcm_encrypt(std::span<const std::uint8_t> key,
                                        std::span<const std::uint8_t> nonce,
                                        std::span<const std::uint8_t> aad,
                                        std::span<const std::uint8_t> plaintext) {
    if (key.size() != 32 || nonce.size() != 12) return std::nullopt;
    AlgHandle alg;
    KeyHandle key_handle;
    if (!aes_key(&alg, &key_handle, key)) return std::nullopt;

    Bytes cipher(plaintext.size());
    std::array<std::uint8_t, 16> tag{};
    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
    auth_info(&info, nonce, aad, tag.data());
    ULONG written = 0;
    const auto status = BCryptEncrypt(
        key_handle.get(), const_cast<PUCHAR>(plaintext.data()),
        static_cast<ULONG>(plaintext.size()), &info, nullptr, 0, cipher.data(),
        static_cast<ULONG>(cipher.size()), &written, 0);
    if (status < 0) return std::nullopt;
    cipher.insert(cipher.end(), tag.begin(), tag.end());
    return cipher;
}

std::optional<Bytes> aes256_gcm_decrypt(std::span<const std::uint8_t> key,
                                        std::span<const std::uint8_t> nonce,
                                        std::span<const std::uint8_t> aad,
                                        std::span<const std::uint8_t> wrapped) {
    if (key.size() != 32 || nonce.size() != 12 || wrapped.size() < 16) {
        return std::nullopt;
    }
    const std::size_t cipher_len = wrapped.size() - 16;
    AlgHandle alg;
    KeyHandle key_handle;
    if (!aes_key(&alg, &key_handle, key)) return std::nullopt;

    Bytes plain(cipher_len);
    std::array<std::uint8_t, 16> tag{};
    std::memcpy(tag.data(), wrapped.data() + cipher_len, tag.size());
    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
    auth_info(&info, nonce, aad, tag.data());
    ULONG written = 0;
    const auto status = BCryptDecrypt(
        key_handle.get(), const_cast<PUCHAR>(wrapped.data()),
        static_cast<ULONG>(cipher_len), &info, nullptr, 0, plain.data(),
        static_cast<ULONG>(plain.size()), &written, 0);
    if (status < 0) return std::nullopt;
    return plain;
}

bool secure_random(std::span<std::uint8_t> out) {
    if (out.empty()) return true;
    return BCryptGenRandom(nullptr, out.data(), static_cast<ULONG>(out.size()),
                           BCRYPT_USE_SYSTEM_PREFERRED_RNG) >= 0;
}

bool constant_time_equal(std::span<const std::uint8_t> a,
                         std::span<const std::uint8_t> b) {
    if (a.size() != b.size()) return false;
    std::uint8_t diff = 0;
    for (std::size_t i = 0; i < a.size(); ++i) diff |= static_cast<std::uint8_t>(a[i] ^ b[i]);
    return diff == 0;
}

}  // namespace fennec::platform