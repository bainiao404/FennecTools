// Windows recursive folder watcher for two-way folder sync (protocol v2.1). One thread
// per writable root; changes are reported through the supplied callback. Sync writes are
// suppressed by path prefix for a short window to avoid self-triggering loops.
#pragma once

#include <QString>

#include <atomic>
#include <chrono>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace fennec::platform {

class FolderWatcherManager {
public:
    using ChangeCallback = std::function<void(const QString& root_path)>;

    FolderWatcherManager() = default;
    ~FolderWatcherManager();

    FolderWatcherManager(const FolderWatcherManager&) = delete;
    FolderWatcherManager& operator=(const FolderWatcherManager&) = delete;

    // Replaces the watched root set (absolute native paths). Roots that are already
    // watched keep their thread; missing roots are stopped.
    void setRoots(const std::vector<QString>& roots, ChangeCallback callback);
    void stop();
    // Suppresses the root that contains path for `milliseconds`.
    void suppressPath(const QString& path, int milliseconds = 5000);

private:
    struct Watcher {
        QString root;
        void* stop_event = nullptr;
        std::thread thread;
    };

    void watchRoot(Watcher& watcher);
    void watchRootInternal(const QString& root, void* stop_event);
    bool isSuppressed(const QString& root);

    std::mutex mutex_;
    std::vector<Watcher> watchers_;
    ChangeCallback callback_;
    std::unordered_map<std::string, std::chrono::steady_clock::time_point> suppressed_until_;
    std::atomic<bool> stopping_{false};
};

}  // namespace fennec::platform