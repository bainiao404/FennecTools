// LAN pairing failure limiter: 5 failures per (source IP + deviceId) in 10 minutes.
#pragma once

#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <unordered_map>

namespace fennec::transport {

class LanAuthLimiter {
public:
    static constexpr int kMaxFailures = 5;
    static constexpr std::int64_t kWindowMs = 10 * 60 * 1000;

    bool is_limited(const std::string& key, std::int64_t now_ms) const;
    void record_failure(const std::string& key, std::int64_t now_ms);
    void reset(const std::string& key);

private:
    static void prune(std::deque<std::int64_t>* queue, std::int64_t now_ms);

    mutable std::mutex mutex_;
    std::unordered_map<std::string, std::deque<std::int64_t>> failures_;
};

}  // namespace fennec::transport