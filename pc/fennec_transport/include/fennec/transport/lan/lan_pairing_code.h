// PC pairing code (6–32 ASCII alphanumerics, default 8 unambiguous chars).
#pragma once

#include <string>
#include <string_view>

namespace fennec::transport {

class LanPairingCode {
public:
    static constexpr int kMinLength = 6;
    static constexpr int kMaxLength = 32;

    static bool is_valid(std::string_view code);
    static std::string generate();
};

}  // namespace fennec::transport