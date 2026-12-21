// Shared-files page facade (S2B): shared folder roots, permissions and the received
// file save directory. File transfer itself stays in AppController/LinkRunner.
#pragma once

#include <QObject>
#include <QString>
#include <QVector>

#include <functional>

#include "fennec/domain/config/agent_settings.h"

namespace fennec::host {

class SharedFilesController : public QObject {
    Q_OBJECT

public:
    using SaveSettingsFn = std::function<bool()>;
    using ApplyRootsFn = std::function<void()>;
    using ApplySaveDirFn = std::function<void(const QString&)>;
    using OpenFolderFn = std::function<void(const QString&)>;

    SharedFilesController(fennec::domain::AgentSettings& settings,
                          SaveSettingsFn save_settings, ApplyRootsFn apply_roots,
                          ApplySaveDirFn apply_save_dir, OpenFolderFn open_folder,
                          QObject* parent = nullptr);

    [[nodiscard]] QString fileSaveDirectory() const;
    void setFileSaveDirectory(const QString& path);

    [[nodiscard]] QVector<fennec::domain::AgentSharedFolder> sharedFolders() const {
        return settings_.shared_folders;
    }
    bool addSharedFolder(const QString& path, const QString& name,
                         QString* error = nullptr);
    bool removeSharedFolder(const QString& id);
    bool renameSharedFolder(const QString& id, const QString& name);
    void openSharedFolder(const QString& id);

    [[nodiscard]] bool folderAllowOpenExecutable() const {
        return settings_.folder_allow_open_executable;
    }
    void setFolderAllowOpenExecutable(bool enabled);
    [[nodiscard]] bool folderAllowSyncExecutable() const {
        return settings_.folder_allow_sync_executable;
    }
    void setFolderAllowSyncExecutable(bool enabled);
    bool setSharedFolderSyncWritable(const QString& id, bool enabled);

signals:
    void changed();

private:
    void persist();
    void applyRoots();

    fennec::domain::AgentSettings& settings_;
    SaveSettingsFn save_settings_;
    ApplyRootsFn apply_roots_;
    ApplySaveDirFn apply_save_dir_;
    OpenFolderFn open_folder_;
};

}  // namespace fennec::host