#include "doctest/doctest.h"

#include <QDir>
#include <QString>
#include <QTemporaryDir>

#include "fennec/domain/config/agent_settings.h"
#include "fennec/host/files/shared_files_controller.h"

TEST_CASE("shared files controller: roots, permissions and save directory") {
    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    fennec::domain::AgentSettings settings;
    int saves = 0;
    int roots_applied = 0;
    int changed = 0;
    QString applied_dir;
    QString opened_path;
    fennec::host::SharedFilesController controller(
        settings,
        [&saves]() {
            ++saves;
            return true;
        },
        [&roots_applied]() { ++roots_applied; },
        [&applied_dir](const QString& dir) { applied_dir = dir; },
        [&opened_path](const QString& path) { opened_path = path; });
    QObject::connect(&controller, &fennec::host::SharedFilesController::changed,
                     [&changed]() { ++changed; });

    QString error;
    const QString first = QDir(temp.path()).filePath(QStringLiteral("first"));
    REQUIRE(QDir().mkpath(first));
    CHECK(controller.addSharedFolder(first, QStringLiteral("First"), &error));
    CHECK(controller.sharedFolders().size() == 1);
    CHECK(controller.sharedFolders().front().name == QStringLiteral("First"));
    CHECK(!controller.addSharedFolder(first, {}, &error));  // duplicate id
    CHECK(!controller.addSharedFolder(QStringLiteral("relative/path"), {}, &error));

    for (int i = 0; i < 7; ++i) {
        const QString path = QDir(temp.path()).filePath(QStringLiteral("dir%1").arg(i));
        REQUIRE(QDir().mkpath(path));
        CHECK(controller.addSharedFolder(path, {}, &error));
    }
    CHECK(controller.sharedFolders().size() == 8);
    const QString overflow = QDir(temp.path()).filePath(QStringLiteral("overflow"));
    REQUIRE(QDir().mkpath(overflow));
    CHECK(!controller.addSharedFolder(overflow, {}, &error));

    const QString id = controller.sharedFolders().front().id;
    CHECK(controller.setSharedFolderSyncWritable(id, true));
    CHECK(controller.sharedFolders().front().sync_writable);
    CHECK(controller.renameSharedFolder(id, QStringLiteral("Renamed")));
    CHECK(controller.sharedFolders().front().name == QStringLiteral("Renamed"));
    controller.openSharedFolder(id);
    CHECK(opened_path == controller.sharedFolders().front().path);

    controller.setFolderAllowOpenExecutable(true);
    CHECK(settings.folder_allow_open_executable);
    controller.setFolderAllowSyncExecutable(true);
    CHECK(settings.folder_allow_sync_executable);

    const QString save_dir = QDir(temp.path()).filePath(QStringLiteral("save"));
    controller.setFileSaveDirectory(save_dir);
    CHECK(controller.fileSaveDirectory() == QDir::cleanPath(save_dir));
    CHECK(applied_dir == settings.file_save_directory);

    CHECK(controller.removeSharedFolder(id));
    CHECK(controller.sharedFolders().size() == 7);
    CHECK(saves > 0);
    CHECK(roots_applied > 0);
    CHECK(changed > 0);
}