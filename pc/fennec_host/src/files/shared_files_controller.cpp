#include "fennec/host/files/shared_files_controller.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

#include <algorithm>
#include <utility>

namespace fennec::host {

SharedFilesController::SharedFilesController(fennec::domain::AgentSettings& settings,
                                             SaveSettingsFn save_settings,
                                             ApplyRootsFn apply_roots,
                                             ApplySaveDirFn apply_save_dir,
                                             OpenFolderFn open_folder, QObject* parent)
    : QObject(parent),
      settings_(settings),
      save_settings_(std::move(save_settings)),
      apply_roots_(std::move(apply_roots)),
      apply_save_dir_(std::move(apply_save_dir)),
      open_folder_(std::move(open_folder)) {}

void SharedFilesController::persist() {
    if (save_settings_) save_settings_();
}

void SharedFilesController::applyRoots() {
    if (apply_roots_) apply_roots_();
}

QString SharedFilesController::fileSaveDirectory() const {
    if (!settings_.file_save_directory.trimmed().isEmpty()) {
        return QDir::cleanPath(settings_.file_save_directory);
    }
    QString base = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (base.isEmpty()) base = QDir::homePath();
    return QDir(base).filePath(QStringLiteral("FennecTools"));
}

void SharedFilesController::setFileSaveDirectory(const QString& path) {
    settings_.file_save_directory = QDir::cleanPath(path.trimmed());
    if (apply_save_dir_) apply_save_dir_(settings_.file_save_directory);
    persist();
}

bool SharedFilesController::addSharedFolder(const QString& path, const QString& name,
                                            QString* error) {
    if (settings_.shared_folders.size() >= 8) {
        if (error != nullptr) *error = QStringLiteral("最多 8 个共享文件夹");
        return false;
    }
    const QFileInfo info(path);
    if (!info.isDir() || !QDir::isAbsolutePath(path)) {
        if (error != nullptr) *error = QStringLiteral("目录不存在或不是绝对路径");
        return false;
    }
    const QString clean_path = QDir::cleanPath(info.absoluteFilePath());
    const QString normalized = clean_path.toLower();
    const QByteArray hash =
        QCryptographicHash::hash(normalized.toUtf8(), QCryptographicHash::Md5);
    const QString id = QString::fromLatin1(hash.left(16).toHex());
    for (const auto& folder : settings_.shared_folders) {
        if (folder.id == id) {
            if (error != nullptr) *error = QStringLiteral("该目录已添加");
            return false;
        }
    }
    fennec::domain::AgentSharedFolder folder;
    folder.id = id;
    folder.path = clean_path;
    folder.name = name.trimmed();
    if (folder.name.isEmpty()) folder.name = QFileInfo(clean_path).fileName();
    if (folder.name.isEmpty()) folder.name = QStringLiteral("文件夹");
    folder.name = folder.name.left(64);
    settings_.shared_folders.push_back(folder);
    persist();
    applyRoots();
    emit changed();
    return true;
}

bool SharedFilesController::removeSharedFolder(const QString& id) {
    const auto before = settings_.shared_folders.size();
    settings_.shared_folders.erase(
        std::remove_if(settings_.shared_folders.begin(), settings_.shared_folders.end(),
                       [&id](const fennec::domain::AgentSharedFolder& folder) {
                           return folder.id == id;
                       }),
        settings_.shared_folders.end());
    if (settings_.shared_folders.size() == before) return false;
    persist();
    applyRoots();
    emit changed();
    return true;
}

bool SharedFilesController::renameSharedFolder(const QString& id, const QString& name) {
    for (auto& folder : settings_.shared_folders) {
        if (folder.id != id) continue;
        QString clean = name.trimmed();
        if (clean.isEmpty()) clean = QFileInfo(folder.path).fileName();
        if (clean.isEmpty()) clean = QStringLiteral("文件夹");
        folder.name = clean.left(64);
        persist();
        applyRoots();
        emit changed();
        return true;
    }
    return false;
}

void SharedFilesController::openSharedFolder(const QString& id) {
    for (const auto& folder : settings_.shared_folders) {
        if (folder.id != id) continue;
        if (open_folder_) open_folder_(folder.path);
        return;
    }
}

void SharedFilesController::setFolderAllowOpenExecutable(bool enabled) {
    settings_.folder_allow_open_executable = enabled;
    persist();
    emit changed();
}

void SharedFilesController::setFolderAllowSyncExecutable(bool enabled) {
    settings_.folder_allow_sync_executable = enabled;
    persist();
    emit changed();
}

bool SharedFilesController::setSharedFolderSyncWritable(const QString& id, bool enabled) {
    for (auto& folder : settings_.shared_folders) {
        if (folder.id != id) continue;
        if (folder.sync_writable == enabled) return true;
        folder.sync_writable = enabled;
        persist();
        applyRoots();
        emit changed();
        return true;
    }
    return false;
}

}  // namespace fennec::host