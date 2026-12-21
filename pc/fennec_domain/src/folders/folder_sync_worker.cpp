#include "fennec/domain/folders/folder_sync_worker.h"

namespace fennec::domain {

FolderSyncWorker::~FolderSyncWorker() { stop(); }

void FolderSyncWorker::post(std::function<void()> job) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stopping_) return;
        jobs_.push_back(std::move(job));
        if (!started_) {
            started_ = true;
            thread_ = std::thread([this]() { run(); });
        }
    }
    cv_.notify_one();
}

void FolderSyncWorker::stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stopping_) return;
        stopping_ = true;
    }
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
}

void FolderSyncWorker::run() {
    while (true) {
        std::function<void()> job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this]() { return stopping_ || !jobs_.empty(); });
            if (jobs_.empty()) return;
            job = std::move(jobs_.front());
            jobs_.pop_front();
        }
        if (job) job();
    }
}

}  // namespace fennec::domain