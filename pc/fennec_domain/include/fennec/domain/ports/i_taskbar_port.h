// Taskbar mirror port (plan v2 §5.8, protocol v1.6). Implementations run their own
// polling thread and expose a cached snapshot plus async icon extraction/actions.
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace fennec::domain {

struct TaskbarItem {
    std::int64_t id = 0;
    std::uint8_t state = 0;  // 0 normal, 1 minimized, 2 foreground, 3 pinned-not-running
    std::string icon_id;     // 32 lowercase hex
    std::string title;       // UTF-8, <=60 bytes
};

class ITaskbarPort {
public:
    using SnapshotCallback = std::function<void(std::vector<TaskbarItem> items)>;
    using IconCallback =
        std::function<void(std::string icon_id, std::optional<std::string> png)>;

    virtual ~ITaskbarPort() = default;

    // Callbacks are set by the session; may be invoked on any thread.
    virtual void setSnapshotCallback(SnapshotCallback callback) = 0;
    virtual void setIconCallback(IconCallback callback) = 0;

    virtual void start() = 0;
    virtual void stop() = 0;

    // Session lifecycle: reset the diff baseline / stop advertising snapshots.
    virtual void setSessionActive(bool active) = 0;

    // Async PNG fetch for a 32-hex icon id; nullopt when unknown/extraction failed.
    virtual void requestIcon(std::string icon_id) = 0;

    // TASKBAR_ACTION: activate/close/launch. Unknown or stale ids are ignored.
    virtual void performAction(std::int64_t id, std::uint8_t action) = 0;
};

}  // namespace fennec::domain