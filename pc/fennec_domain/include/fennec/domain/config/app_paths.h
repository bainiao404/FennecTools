// Config directory resolution (plan v2 D10): %LOCALAPPDATA%\FennecTools\Agent by default,
// with a one-time import of files from the legacy portable `config/` next to the agent.
#pragma once

#include <QString>

namespace fennec::domain {

// Empty `explicit_dir` -> %LOCALAPPDATA%/FennecTools/Agent (fallback: home/AppData/Local).
QString defaultConfigDir();
QString legacyConfigDir();

// One-time copy from %LOCALAPPDATA%/SimpleTouch/Agent into the new FennecTools
// directory. No-op when the new directory already contains data.
void migrateLegacyConfigDir(const QString& new_dir);

// One-time copy of the old QSettings org/app pair ("SimpleTouch"/"AgentUi").
void migrateLegacyUiSettings();

QString resolveConfigDir(const QString& explicit_dir, QString* error = nullptr);

// Copies <applicationDir>/config/<filename> to <config_dir>/<filename> when the target
// does not exist. Returns the imported target path, or an empty string when nothing was
// imported (already present / legacy missing).
QString importLegacyConfigFile(const QString& config_dir, const QString& filename);

}  // namespace fennec::domain