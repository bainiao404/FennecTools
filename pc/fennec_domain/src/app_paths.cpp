#include "fennec/domain/config/app_paths.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

namespace fennec::domain {

QString defaultConfigDir() {
    const auto local_app_data = qEnvironmentVariable("LOCALAPPDATA");
    if (!local_app_data.isEmpty()) {
        return QDir(local_app_data).filePath(QStringLiteral("FennecTools/Agent"));
    }
    const auto fallback = QStandardPaths::writableLocation(
        QStandardPaths::AppLocalDataLocation);
    if (!fallback.isEmpty()) return fallback;
    return QDir::home().filePath(QStringLiteral("FennecTools/Agent"));
}

QString legacyConfigDir() {
    const auto local_app_data = qEnvironmentVariable("LOCALAPPDATA");
    if (!local_app_data.isEmpty()) {
        return QDir(local_app_data).filePath(QStringLiteral("SimpleTouch/Agent"));
    }
    return QDir::home().filePath(QStringLiteral("SimpleTouch/Agent"));
}

void migrateLegacyConfigDir(const QString& new_dir) {
    if (new_dir.isEmpty()) return;
    const QString old_dir = legacyConfigDir();
    if (old_dir == new_dir || !QDir(old_dir).exists()) return;

    const QDir target(new_dir);
    if (target.exists() && !target.isEmpty()) return;
    if (!QDir().mkpath(new_dir)) {
        qWarning().noquote() << "[config] cannot create new config dir" << new_dir;
        return;
    }

    const QDir source(old_dir);
    int copied = 0;
    QDirIterator it(old_dir, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const QFileInfo info = it.fileInfo();
        const QString rel = source.relativeFilePath(info.filePath());
        if (rel == QStringLiteral("runtime.lock")) continue;  // stale lock would pause add-ons
        const QString dst = target.filePath(rel);
        if (info.isDir()) {
            QDir().mkpath(dst);
            continue;
        }
        QDir().mkpath(QFileInfo(dst).path());
        if (QFile::copy(info.filePath(), dst)) ++copied;
    }
    qInfo().noquote() << "[config] migrated" << copied << "file(s) from" << old_dir << "to"
                      << new_dir;
}

void migrateLegacyUiSettings() {
    QSettings legacy(QSettings::IniFormat, QSettings::UserScope,
                     QStringLiteral("SimpleTouch"), QStringLiteral("AgentUi"));
    QSettings current(QSettings::IniFormat, QSettings::UserScope,
                      QStringLiteral("FennecTools"), QStringLiteral("AgentUi"));
    if (!current.allKeys().isEmpty() || legacy.allKeys().isEmpty()) return;
    for (const QString& key : legacy.allKeys()) {
        current.setValue(key, legacy.value(key));
    }
    current.setValue(QStringLiteral("migration/from"), QStringLiteral("SimpleTouch"));
    current.sync();
    qInfo().noquote() << "[settings] migrated UI settings from SimpleTouch/AgentUi";
}

QString resolveConfigDir(const QString& explicit_dir, QString* error) {
    const bool use_default = explicit_dir.isEmpty();
    const QString dir = use_default ? defaultConfigDir() : explicit_dir;
    if (use_default) migrateLegacyConfigDir(dir);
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

}  // namespace fennec::domain