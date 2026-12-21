// Single-writer core executor (plan v2 §4.1).
//
// All service state lives on ONE serial thread. Cross-thread code only posts tasks;
// timers go through the same executor so they are ordered with commands and can be
// cancelled deterministically. No mutex is exposed to service code.
#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <queue>
#include <thread>
#include <unordered_set>
#include <vector>

namespace fennec::domain {

class CoreExecutor {
public:
    using Task = std::function<void()>;
    using TimerId = std::uint64_t;
    using Clock = std::chrono::steady_clock;

    explicit CoreExecutor(std::size_t max_queue = 8192);
    ~CoreExecutor();

    CoreExecutor(const CoreExecutor&) = delete;
    CoreExecutor& operator=(const CoreExecutor&) = delete;

    // Starts the dedicated core thread. Idempotent.
    void start();

    // Blocks the caller: runs the loop on the current thread. For tests and hosts that
    // want to own the thread themselves.
    void run();

    // Cancels timers, rejects new tasks and posts, drains already queued tasks, then
    // joins the thread. Safe to call from any thread except the core thread itself
    // (from there it only initiates shutdown and returns).
    void stop();

    // Thread-safe. Returns false when the executor is stopping/stopped or the bounded
    // queue is full.
    bool post(Task task);

    // Thread-safe timer. Returns 0 when the executor is stopping. A cancelled timer may
    // still be in the heap; it is skipped lazily.
    TimerId postAfter(std::chrono::milliseconds delay, Task task);
    bool cancel(TimerId id);

    // Barrier: completes when every task/timer queued before it has run. Useful for
    // tests, shutdown sequencing and draining state changes. Returns false on timeout,
    // when the executor is stopped, or when called from the core thread.
    bool flush(std::chrono::milliseconds timeout = std::chrono::milliseconds(1000));

    [[nodiscard]] bool isCoreThread() const noexcept;
    [[nodiscard]] bool isRunning() const noexcept;
    [[nodiscard]] std::size_t queued() const;
    [[nodiscard]] std::size_t timerCount() const;

    // Task execution guard: tasks that exceed this log a warning (plan §4.1: 2ms budget,
    // measured in debug builds only to keep production overhead at zero).
    void setSlowTaskThreshold(std::chrono::milliseconds threshold);

private:
    struct TimerEntry {
        Clock::time_point when;
        TimerId id;
        Task task;

        bool operator>(const TimerEntry& other) const noexcept { return when > other.when; }
    };

    struct Barrier {
        std::mutex mutex;
        std::condition_variable cv;
        bool done = false;
        bool abandoned = false;
    };

    void loop();
    bool popNext(Task* out);
    void fireDueTimers(Clock::time_point now);
    void completeBarrier(const std::shared_ptr<Barrier>& barrier, bool abandoned);
    void notifyIdle();

    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<Task> tasks_;
    std::priority_queue<TimerEntry, std::vector<TimerEntry>, std::greater<>> timers_;
    std::unordered_set<TimerId> cancelled_timers_;
    std::vector<std::shared_ptr<Barrier>> barrier_queue_;
    TimerId next_timer_id_ = 1;
    std::size_t max_queue_ = 8192;
    std::thread::id thread_id_{};
    std::thread thread_;
    bool running_ = false;
    bool stopping_ = false;
    bool started_ = false;
    std::chrono::milliseconds slow_task_threshold_{2};
};

}  // namespace fennec::domain