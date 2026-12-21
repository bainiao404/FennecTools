// Single-threaded worker for folder sync filesystem jobs. Jobs are strictly ordered;
// callbacks run on the caller's thread (normally posted back onto the CoreExecutor).
#pragma once

#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>

namespace fennec::domain {

class FolderSyncWorker {
public:
    FolderSyncWorker() = default;
    ~FolderSyncWorker();

    FolderSyncWorker(const FolderSyncWorker&) = delete;
    FolderSyncWorker& operator=(const FolderSyncWorker&) = delete;

    void post(std::function<void()> job);
    void stop();

private:
    void run();

    std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<std::function<void()>> jobs_;
    bool stopping_ = false;
    std::thread thread_;
    bool started_ = false;
};

}  // namespace fennec::domain