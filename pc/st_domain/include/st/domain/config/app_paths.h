// Config directory resolution (plan v2 D10): %LOCALAPPDATA%\SimpleTouch\Agent by default,
// with a one-time import of files from the legacy portable `config/` next to the agent.
#pragma once

#include <QString>

namespace st::domain {

// Empty `explicit_dir` -> %LOCALAPPDATA%/SimpleTouch/Agent (fallback: home/AppData/Local).
QString defaultConfigDir();
QString resolveConfigDir(const QString& explicit_dir, QString* error = nullptr);

// Copies <applicationDir>/config/<filename> to <config_dir>/<filename> when the target
// does not exist. Returns the imported target path, or an empty string when nothing was
// imported (already present / legacy missing).
QString importLegacyConfigFile(const QString& config_dir, const QString& filename);

}  // namespace st::domain