#include "fennec/transport/lan/lan_discovery_limiter.h"

namespace fennec::transport {

bool LanDiscoveryLimiter::try_acquire(const std::string& source_ip, std::int64_t now_ms) {
    std::lock_guard lock(mutex_);
    prune(&global_, now_ms);
    auto& source = per_source_[source_ip];
    prune(&source, now_ms);
    if (source.size() >= kPerSourcePerSecond || global_.size() >= kGlobalPerSecond) {
        return false;
    }
    source.push_back(now_ms);
    global_.push_back(now_ms);
    return true;
}

void LanDiscoveryLimiter::prune(std::deque<std::int64_t>* queue, std::int64_t now_ms) {
    while (!queue->empty() && now_ms - queue->front() >= 1000) queue->pop_front();
}

}  // namespace fennec::transport