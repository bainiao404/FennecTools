#include "fennec/platform/folder_watcher.h"

#include <QDebug>
#include <QDir>

#include <windows.h>

#include <algorithm>

namespace fennec::platform {
namespace {

constexpr DWORD kNotifyFilter = FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME |
                                FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE;
constexpr DWORD kBufferBytes = 64 * 1024;

}  // namespace

FolderWatcherManager::~FolderWatcherManager() { stop(); }

bool FolderWatcherManager::isSuppressed(const QString& root) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = suppressed_until_.find(root.toStdString());
    if (it == suppressed_until_.end()) return false;
    if (std::chrono::steady_clock::now() < it->second) return true;
    suppressed_until_.erase(it);
    return false;
}

void FolderWatcherManager::suppressPath(const QString& path, int milliseconds) {
    const QString cleaned = QDir::fromNativeSeparators(QDir::cleanPath(path)).toLower();
    std::lock_guard<std::mutex> lock(mutex_);
    ChangeCallback callback = callback_;
    for (const auto& watcher : watchers_) {
        const QString root = QDir::fromNativeSeparators(QDir::cleanPath(watcher.root)).toLower();
        if (cleaned.startsWith(root + QLatin1Char('/')) || cleaned == root) {
            suppressed_until_[watcher.root.toStdString()] =
                std::chrono::steady_clock::now() + std::chrono::milliseconds(milliseconds);
        }
    }
}

void FolderWatcherManager::setRoots(const std::vector<QString>& roots, ChangeCallback callback) {
    stopping_.store(false);
    std::vector<Watcher> stopped;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        callback_ = std::move(callback);
        std::vector<QString> wanted;
        for (const auto& root : roots) {
            wanted.push_back(QDir::fromNativeSeparators(QDir::cleanPath(root)));
        }
        auto is_wanted = [&wanted](const QString& root) {
            return std::find(wanted.begin(), wanted.end(), root) != wanted.end();
        };
        auto it = watchers_.begin();
        while (it != watchers_.end()) {
            if (!is_wanted(it->root)) {
                stopped.push_back(std::move(*it));
                it = watchers_.erase(it);
            } else {
                ++it;
            }
        }
        for (const auto& root : wanted) {
            bool exists = false;
            for (const auto& watcher : watchers_) {
                if (watcher.root == root) {
                    exists = true;
                    break;
                }
            }
            if (exists) continue;
            Watcher watcher;
            watcher.root = root;
            watcher.stop_event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            watchers_.push_back(std::move(watcher));
        }
        for (auto& watcher : watchers_) {
            if (!watcher.thread.joinable()) {
                // watchRoot owns its own copy of the root string and stop handle.
                QString root = watcher.root;
                HANDLE stop = watcher.stop_event;
                watcher.thread = std::thread([this, root, stop]() {
                    watchRootInternal(root, stop);
                });
            }
        }
    }
    for (auto& watcher : stopped) {
        if (watcher.stop_event != nullptr) SetEvent(watcher.stop_event);
        if (watcher.thread.joinable()) watcher.thread.join();
        if (watcher.stop_event != nullptr) CloseHandle(watcher.stop_event);
    }
}

void FolderWatcherManager::stop() {
    std::vector<Watcher> watchers;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_.store(true);
        watchers = std::move(watchers_);
        watchers_.clear();
    }
    for (auto& watcher : watchers) {
        if (watcher.stop_event != nullptr) SetEvent(watcher.stop_event);
        if (watcher.thread.joinable()) watcher.thread.join();
        if (watcher.stop_event != nullptr) CloseHandle(watcher.stop_event);
    }
}

void FolderWatcherManager::watchRootInternal(const QString& root, void* stop_handle) {
    const HANDLE stop_event = static_cast<HANDLE>(stop_handle);
    const std::wstring native = QDir::toNativeSeparators(root).toStdWString();
    HANDLE directory = CreateFileW(native.c_str(), FILE_LIST_DIRECTORY,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                   nullptr, OPEN_EXISTING,
                                   FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
    if (directory == INVALID_HANDLE_VALUE) {
        qWarning().noquote() << "[folder-watcher] open failed" << root;
        return;
    }
    HANDLE change_event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    std::vector<BYTE> buffer(kBufferBytes);
    OVERLAPPED overlapped{};
    overlapped.hEvent = change_event;

    while (!stopping_.load()) {
        ResetEvent(change_event);
        DWORD bytes = 0;
        const BOOL ok = ReadDirectoryChangesW(
            directory, buffer.data(), static_cast<DWORD>(buffer.size()), TRUE, kNotifyFilter,
            &bytes, &overlapped, nullptr);
        if (!ok) {
            qWarning().noquote() << "[folder-watcher] watch failed" << root;
            break;
        }
        HANDLE handles[2] = {stop_event, change_event};
        const DWORD wait = WaitForMultipleObjects(2, handles, FALSE, INFINITE);
        if (wait == WAIT_OBJECT_0) break;
        if (wait != WAIT_OBJECT_0 + 1) continue;
        DWORD transferred = 0;
        if (!GetOverlappedResult(directory, &overlapped, &transferred, FALSE)) break;
        if (transferred == 0) continue;  // buffer overflow; caller rescans periodically
        if (isSuppressed(root)) continue;
        ChangeCallback callback;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            callback = callback_;
        }
        if (callback != nullptr) callback(root);
    }

    CancelIoEx(directory, nullptr);
    if (change_event != nullptr) CloseHandle(change_event);
    CloseHandle(directory);
}

}  // namespace fennec::platform