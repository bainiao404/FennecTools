#include "st/domain/config/app_paths.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

namespace st::domain {

QString defaultConfigDir() {
    const auto local_app_data = qEnvironmentVariable("LOCALAPPDATA");
    if (!local_app_data.isEmpty()) {
        return QDir(local_app_data).filePath(QStringLiteral("SimpleTouch/Agent"));
    }
    const auto fallback = QStandardPaths::writableLocation(
        QStandardPaths::AppLocalDataLocation);
    if (!fallback.isEmpty()) return fallback;
    return QDir::home().filePath(QStringLiteral("SimpleTouch/Agent"));
}

QString resolveConfigDir(const QString& explicit_dir, QString* error) {
    const QString dir = explicit_dir.isEmpty() ? defaultConfigDir() : explicit_dir;
    if (!QDir().mkpath(dir)) {
        if (error) *error = QStringLiteral("cannot create config directory: %1").arg(dir);
        return dir;
    }
    return dir;
}

QString importLegacyConfigFile(const QString& config_dir, const QString& filename) {
    if (config_dir.isEmpty() || filename.isEmpty()) return {};
    const QString target = QDir(config_dir).filePath(filename);
    if (QFile::exists(target)) return {};

    const QString legacy =
        QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("config/") +
                                                              filename);
    if (!QFile::exists(legacy)) return {};
    if (!QFile::copy(legacy, target)) return {};

    qInfo().noquote() << "[config] imported legacy" << legacy << "->" << target;
    return target;
}

}  // namespace st::domain