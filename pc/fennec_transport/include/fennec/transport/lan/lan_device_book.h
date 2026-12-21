// Paired LAN device book (max 8, LRU by lastSeenAt, tokens are 32 bytes).
#pragma once

#include <array>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace fennec::transport {

struct LanPairedDevice {
    std::string device_id;  // 32 lowercase hex
    std::string name;
    std::array<std::uint8_t, 32> token{};
    std::int64_t paired_at = 0;
    std::int64_t last_seen_at = 0;
};

class LanDeviceBook {
public:
    static constexpr std::size_t kMaxDevices = 8;

    [[nodiscard]] std::size_t count() const;
    [[nodiscard]] std::optional<LanPairedDevice> find(const std::string& device_id) const;
    void add_or_update(const std::string& device_id, const std::string& name,
                       const std::array<std::uint8_t, 32>& token, std::int64_t now_ms);
    void touch(const std::string& device_id, std::int64_t now_ms);
    bool remove(const std::string& device_id);
    void clear();

    // Newest lastSeenAt first.
    [[nodiscard]] std::vector<LanPairedDevice> snapshot() const;

private:
    mutable std::mutex mutex_;
    std::vector<LanPairedDevice> devices_;
};

}  // namespace fennec::transport