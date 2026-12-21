#include "fennec/domain/core_executor.h"

#include <cstdio>
#include <memory>
#include <utility>

namespace fennec::domain {

CoreExecutor::CoreExecutor(std::size_t max_queue) : max_queue_(max_queue == 0 ? 1 : max_queue) {}

CoreExecutor::~CoreExecutor() { stop(); }

void CoreExecutor::start() {
    std::lock_guard lock(mutex_);
    if (started_) return;
    started_ = true;
    running_ = true;
    stopping_ = false;
    thread_ = std::thread([this]() { loop(); });
}

void CoreExecutor::run() {
    {
        std::lock_guard lock(mutex_);
        if (started_) return;
        started_ = true;
        running_ = true;
        stopping_ = false;
        thread_id_ = std::this_thread::get_id();
    }
    loop();
}

void CoreExecutor::stop() {
    std::vector<std::shared_ptr<Barrier>> abandoned;
    std::thread to_join;
    {
        std::lock_guard lock(mutex_);
        if (!started_) return;
        if (stopping_) {
            // Another thread is already stopping; join outside the lock if possible.
            if (thread_.joinable() && thread_.get_id() != std::this_thread::get_id()) {
                to_join = std::move(thread_);
            }
        } else {
            stopping_ = true;
            running_ = false;
            timers_ = {};
            cancelled_timers_.clear();
            abandoned.swap(barrier_queue_);
            if (thread_.joinable() && thread_.get_id() != std::this_thread::get_id()) {
                to_join = std::move(thread_);
            }
        }
        cv_.notify_all();
    }
    for (const auto& barrier : abandoned) completeBarrier(barrier, true);
    if (to_join.joinable()) to_join.join();
}

bool CoreExecutor::post(Task task) {
    if (!task) return false;
    std::lock_guard lock(mutex_);
    if (stopping_ || !started_) return false;
    if (tasks_.size() >= max_queue_) return false;
    tasks_.push_back(std::move(task));
    cv_.notify_one();
    return true;
}

CoreExecutor::TimerId CoreExecutor::postAfter(std::chrono::milliseconds delay, Task task) {
    if (!task) return 0;
    if (delay.count() <= 0) return post(std::move(task)) ? 0 : 0;

    std::lock_guard lock(mutex_);
    if (stopping_ || !started_) return 0;
    const TimerId id = next_timer_id_++;
    timers_.push(TimerEntry{Clock::now() + delay, id, std::move(task)});
    cv_.notify_one();
    return id;
}

bool CoreExecutor::cancel(TimerId id) {
    if (id == 0) return false;
    std::lock_guard lock(mutex_);
    if (stopping_) return false;
    return cancelled_timers_.insert(id).second;
}

bool CoreExecutor::flush(std::chrono::milliseconds timeout) {
    if (isCoreThread()) return false;
    auto barrier = std::make_shared<Barrier>();
    {
        std::lock_guard lock(mutex_);
        if (stopping_ || !started_) return false;
        tasks_.push_back([this, barrier]() { completeBarrier(barrier, false); });
        barrier_queue_.push_back(barrier);
        cv_.notify_one();
    }
    std::unique_lock lock(barrier->mutex);
    return barrier->cv.wait_for(lock, timeout, [&]() { return barrier->done; }) && !barrier->abandoned;
}

bool CoreExecutor::isCoreThread() const noexcept {
    std::lock_guard lock(mutex_);
    return started_ && thread_id_ == std::this_thread::get_id();
}

bool CoreExecutor::isRunning() const noexcept {
    std::lock_guard lock(mutex_);
    return running_;
}

std::size_t CoreExecutor::queued() const {
    std::lock_guard lock(mutex_);
    return tasks_.size();
}

std::size_t CoreExecutor::timerCount() const {
    std::lock_guard lock(mutex_);
    return timers_.size();
}

void CoreExecutor::setSlowTaskThreshold(std::chrono::milliseconds threshold) {
    std::lock_guard lock(mutex_);
    slow_task_threshold_ = threshold;
}

void CoreExecutor::loop() {
    for (;;) {
        Task task;
        {
            std::unique_lock lock(mutex_);
            // Always record the actual loop thread: start() sets started_ before the
            // thread exists, so keying this off !started_ left thread_id_ zero and made
            // isCoreThread() always false (M2 test-isolation bug).
            thread_id_ = std::this_thread::get_id();
            for (;;) {
                const auto now = Clock::now();
                fireDueTimers(now);

                // Drop lazily-cancelled timers from the top so an empty queue is accurate.
                while (!timers_.empty() &&
                       cancelled_timers_.erase(timers_.top().id) > 0) {
                    timers_.pop();
                }

                if (!tasks_.empty()) {
                    task = std::move(tasks_.front());
                    tasks_.pop_front();
                    break;
                }
                if (stopping_) return;
                if (!timers_.empty()) {
                    cv_.wait_until(lock, timers_.top().when);
                } else {
                    cv_.wait(lock);
                }
            }
        }

        const auto started = Clock::now();
        task();
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            Clock::now() - started);
        if (slow_task_threshold_.count() > 0 && elapsed > slow_task_threshold_) {
            std::fprintf(stderr, "[core] slow task: %lld ms\n",
                         static_cast<long long>(elapsed.count()));
        }
    }
}

void CoreExecutor::fireDueTimers(Clock::time_point now) {
    // Called with mutex_ held.
    while (!timers_.empty() && timers_.top().when <= now) {
        TimerEntry entry = timers_.top();
        timers_.pop();
        if (cancelled_timers_.erase(entry.id) > 0) continue;
        tasks_.push_back(std::move(entry.task));
    }
}

void CoreExecutor::completeBarrier(const std::shared_ptr<Barrier>& barrier, bool abandoned) {
    if (!barrier) return;
    {
        std::lock_guard lock(barrier->mutex);
        barrier->done = true;
        barrier->abandoned = abandoned;
    }
    barrier->cv.notify_all();

    if (!abandoned) {
        std::lock_guard lock(mutex_);
        for (auto it = barrier_queue_.begin(); it != barrier_queue_.end(); ++it) {
            if (it->get() == barrier.get()) {
                barrier_queue_.erase(it);
                break;
            }
        }
    }
}

void CoreExecutor::notifyIdle() { cv_.notify_all(); }

}  // namespace fennec::domain