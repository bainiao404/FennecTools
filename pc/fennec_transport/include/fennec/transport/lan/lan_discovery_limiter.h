// LAN UDP discovery rate limiter: per source 5/s, global 50/s (1s sliding window).
#pragma once

#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <unordered_map>

namespace fennec::transport {

class LanDiscoveryLimiter {
public:
    static constexpr int kPerSourcePerSecond = 5;
    static constexpr int kGlobalPerSecond = 50;

    bool try_acquire(const std::string& source_ip, std::int64_t now_ms);

private:
    static void prune(std::deque<std::int64_t>* queue, std::int64_t now_ms);

    std::mutex mutex_;
    std::unordered_map<std::string, std::deque<std::int64_t>> per_source_;
    std::deque<std::int64_t> global_;
};

}  // namespace fennec::transport