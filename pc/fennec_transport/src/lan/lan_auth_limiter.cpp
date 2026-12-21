#include "fennec/transport/lan/lan_auth_limiter.h"

namespace fennec::transport {

bool LanAuthLimiter::is_limited(const std::string& key, std::int64_t now_ms) const {
    std::lock_guard lock(mutex_);
    const auto it = failures_.find(key);
    if (it == failures_.end()) return false;
    auto queue = it->second;
    prune(&queue, now_ms);
    return queue.size() >= kMaxFailures;
}

void LanAuthLimiter::record_failure(const std::string& key, std::int64_t now_ms) {
    std::lock_guard lock(mutex_);
    auto& queue = failures_[key];
    queue.push_back(now_ms);
    prune(&queue, now_ms);
}

void LanAuthLimiter::reset(const std::string& key) {
    std::lock_guard lock(mutex_);
    failures_.erase(key);
}

void LanAuthLimiter::prune(std::deque<std::int64_t>* queue, std::int64_t now_ms) {
    while (!queue->empty() && now_ms - queue->front() > kWindowMs) queue->pop_front();
}

}  // namespace fennec::transport