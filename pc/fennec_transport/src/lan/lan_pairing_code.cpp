#include "fennec/transport/lan/lan_pairing_code.h"

#include <QRandomGenerator>

namespace fennec::transport {
namespace {

constexpr char kAlphabet[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
constexpr int kDefaultLength = 8;

}  // namespace

bool LanPairingCode::is_valid(std::string_view code) {
    if (code.size() < kMinLength || code.size() > kMaxLength) return false;
    for (const char c : code) {
        const bool digit = c >= '0' && c <= '9';
        const bool upper = c >= 'A' && c <= 'Z';
        const bool lower = c >= 'a' && c <= 'z';
        if (!digit && !upper && !lower) return false;
    }
    return true;
}

std::string LanPairingCode::generate() {
    std::string code;
    code.reserve(kDefaultLength);
    for (int i = 0; i < kDefaultLength; ++i) {
        const auto value = QRandomGenerator::system()->generate() % (sizeof(kAlphabet) - 1);
        code.push_back(kAlphabet[value]);
    }
    return code;
}

}  // namespace fennec::transport