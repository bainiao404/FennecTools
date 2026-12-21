#include "fennec/transport/lan/lan_device_book.h"

#include <algorithm>
#include <cctype>

namespace fennec::transport {
namespace {

std::string lower_ascii(std::string text) {
    for (auto& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

}  // namespace

std::size_t LanDeviceBook::count() const {
    std::lock_guard lock(mutex_);
    return devices_.size();
}

std::optional<LanPairedDevice> LanDeviceBook::find(const std::string& device_id) const {
    const auto id = lower_ascii(device_id);
    std::lock_guard lock(mutex_);
    for (const auto& device : devices_) {
        if (device.device_id == id) return device;
    }
    return std::nullopt;
}

void LanDeviceBook::add_or_update(const std::string& device_id, const std::string& name,
                                  const std::array<std::uint8_t, 32>& token,
                                  std::int64_t now_ms) {
    const auto id = lower_ascii(device_id);
    std::lock_guard lock(mutex_);
    for (auto& device : devices_) {
        if (device.device_id == id) {
            device.name = name;
            device.token = token;
            device.last_seen_at = now_ms;
            return;
        }
    }
    if (devices_.size() >= kMaxDevices) {
        auto oldest = std::min_element(devices_.begin(), devices_.end(),
                                       [](const auto& a, const auto& b) {
                                           return a.last_seen_at < b.last_seen_at;
                                       });
        devices_.erase(oldest);
    }
    LanPairedDevice device;
    device.device_id = id;
    device.name = name;
    device.token = token;
    device.paired_at = now_ms;
    device.last_seen_at = now_ms;
    devices_.push_back(std::move(device));
}

void LanDeviceBook::touch(const std::string& device_id, std::int64_t now_ms) {
    const auto id = lower_ascii(device_id);
    std::lock_guard lock(mutex_);
    for (auto& device : devices_) {
        if (device.device_id == id) {
            device.last_seen_at = now_ms;
            return;
        }
    }
}

bool LanDeviceBook::remove(const std::string& device_id) {
    const auto id = lower_ascii(device_id);
    std::lock_guard lock(mutex_);
    const auto before = devices_.size();
    devices_.erase(std::remove_if(devices_.begin(), devices_.end(),
                                  [&](const auto& d) { return d.device_id == id; }),
                   devices_.end());
    return devices_.size() != before;
}

void LanDeviceBook::clear() {
    std::lock_guard lock(mutex_);
    devices_.clear();
}

std::vector<LanPairedDevice> LanDeviceBook::snapshot() const {
    std::lock_guard lock(mutex_);
    auto copy = devices_;
    std::sort(copy.begin(), copy.end(), [](const auto& a, const auto& b) {
        return a.last_seen_at > b.last_seen_at;
    });
    return copy;
}

}  // namespace fennec::transport