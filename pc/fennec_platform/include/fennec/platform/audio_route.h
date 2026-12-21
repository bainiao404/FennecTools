// Default-output route state machine (Phase-0 D9 A1).
// Mirrors AudioOutputRouter.cs: persist previous/target before switching, restore only if the
// current default is still the target, recover stale state on startup.
#pragma once

#include <QString>

namespace fennec::platform {

class AudioOutputRouter {
public:
    explicit AudioOutputRouter(QString state_path);

    // Switch the default render endpoint to target_id. Writes state {previous,target} first.
    bool apply(const QString& target_id, QString* error = nullptr);

    // Restore the previous endpoint if the current default is still the target.
    // If the user changed the default meanwhile, only clears the state file.
    bool restore(QString* error = nullptr);

    // Startup recovery (same semantics as restore).
    bool recoverStale(QString* error = nullptr);

    [[nodiscard]] bool isApplied() const;
    [[nodiscard]] QString statePath() const { return state_path_; }
    [[nodiscard]] QString previousId() const;
    [[nodiscard]] QString targetId() const;

private:
    bool writeState(const QString& previous, const QString& target, QString* error);
    bool clearState();
    bool readState(QString* previous, QString* target) const;

    QString state_path_;
};

}  // namespace fennec::platform