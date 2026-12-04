#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QStringList>
#include <QTimer>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <memory>

#include "app_shell.h"
#include "gate_window.h"
#include "st/host/app_controller.h"
#include "st/host/file_transfer_controller.h"

#ifndef ST_APP_VERSION
#define ST_APP_VERSION "0.44.0"
#endif

namespace {

#if defined(NDEBUG)
bool wantsParentConsole(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        const char* arg = argv[i];
        if (std::strcmp(arg, "--version") == 0 ||
            std::strcmp(arg, "--grab") == 0 ||
            std::strcmp(arg, "--smoke") == 0) {
            return true;
        }
    }
    return false;
}

void reopenIfMissing(DWORD std_handle, FILE* stream) {
    const HANDLE handle = GetStdHandle(std_handle);
    if (handle != nullptr && handle != INVALID_HANDLE_VALUE &&
        GetFileType(handle) != FILE_TYPE_UNKNOWN) {
        return;  // Keep redirected pipes/files.
    }
    FILE* reopened = nullptr;
    freopen_s(&reopened, "CONOUT$", "w", stream);
}
#endif

// Release builds are Windows GUI subsystem, so no console window is ever created.
// For command-style runs (--version/--grab/--smoke) attach to the launching terminal
// so logs are visible; normal tray/background startup stays fully windowless.
void prepareReleaseConsole(int argc, char** argv) {
#if defined(NDEBUG)
    if (!wantsParentConsole(argc, argv)) return;
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) return;
    reopenIfMissing(STD_OUTPUT_HANDLE, stdout);
    reopenIfMissing(STD_ERROR_HANDLE, stderr);
#else
    static_cast<void>(argc);
    static_cast<void>(argv);
#endif
}

}  // namespace

int main(int argc, char** argv) {
    prepareReleaseConsole(argc, argv);
    QApplication app(argc, argv);
    // The window can be destroyed by background mode while the process keeps running.
    // Every exit path quits explicitly (close policy, tray menu, --smoke/--grab).
    app.setQuitOnLastWindowClosed(false);
    const QStringList args = app.arguments();
    if (args.contains(QStringLiteral("--version"))) {
        std::printf("SimpleTouch Agent %s (Qt %s, protocol v2.2)\n", ST_APP_VERSION,
                    qVersion());
        return 0;
    }
    const bool gate_mode = args.contains(QStringLiteral("--gate"));
    const QString mode = gate_mode ? QStringLiteral("Gate") : QStringLiteral("Agent");

    const QString server_name = QStringLiteral("SimpleTouchAgentQt-") + mode +
                                QStringLiteral("-") +
                                qEnvironmentVariable("USERNAME", QStringLiteral("user"));
    QLocalSocket probe;
    probe.connectToServer(server_name);
    if (probe.waitForConnected(200)) {
        probe.write("activate");
        probe.waitForBytesWritten(200);
        std::printf("%s: secondary instance activated the primary window\n",
                    mode.toUtf8().constData());
        return 0;
    }

    QLocalServer::removeServer(server_name);
    QLocalServer server;
    const bool listening = server.listen(server_name);
    if (!listening) {
        std::printf("%s: QLocalServer listen failed (%s); continuing\n",
                    mode.toUtf8().constData(),
                    server.errorString().toUtf8().constData());
    }

    QString config_dir;
    const int config_index = args.indexOf(QStringLiteral("--config-dir"));
    if (config_index >= 0 && config_index + 1 < args.size()) {
        config_dir = args.at(config_index + 1);
    }

    std::unique_ptr<st::host::AppController> controller;
    if (!gate_mode) {
        controller = std::make_unique<st::host::AppController>(config_dir);
        QObject::connect(&app, &QCoreApplication::aboutToQuit, controller.get(),
                         &st::host::AppController::shutdown);
    }

    st::ui::AppShell shell(controller.get());
    QObject::connect(&server, &QLocalServer::newConnection, &shell, [&]() {
        while (auto* connection = server.nextPendingConnection()) {
            connection->readAll();
            connection->deleteLater();
            shell.showWindow();
        }
    });

    int initial_page = 0;
    const int page_index = args.indexOf(QStringLiteral("--page"));
    if (page_index >= 0 && page_index + 1 < args.size()) {
        initial_page = args.at(page_index + 1).toInt();
    }
    QString initial_theme;
    const int theme_index = args.indexOf(QStringLiteral("--theme"));
    if (theme_index >= 0 && theme_index + 1 < args.size()) {
        initial_theme = args.at(theme_index + 1);
    }
    // --background is an agent-only mode; the Phase-0 gate always opens its window.
    const bool background =
        !gate_mode && args.contains(QStringLiteral("--background"));

shell.start(background, initial_page, initial_theme);
    const auto* window = shell.window();
    const QByteArray title =
        window != nullptr ? window->windowTitle().toUtf8() : QByteArrayLiteral("(background)");
    std::printf("%s: %s title='%s' trayAvailable=%d singleInstance=%d\n",
                mode.toUtf8().constData(),
                window != nullptr ? "window ready" : "background ready",
                title.constData(), shell.trayAvailable() ? 1 : 0, listening ? 1 : 0);
    std::fflush(stdout);

    const bool autostart = args.contains(QStringLiteral("--autostart"));
    if (autostart && controller != nullptr) {
        QTimer::singleShot(900, &shell, [&shell]() { shell.startConnection(); });
    }

    const int send_index = args.indexOf(QStringLiteral("--send-file"));
    if (send_index >= 0 && send_index + 1 < args.size() && controller != nullptr) {
        const QString path = args.at(send_index + 1);
        QTimer::singleShot(6500, controller.get(), [controller = controller.get(), path]() {
            QString error;
            controller->fileTransferController()->sendFileToPhone(path, &error);
            std::printf("agent: send-file %s -> %s\n", path.toUtf8().constData(),
                        error.isEmpty() ? "QUEUED" : error.toUtf8().constData());
            std::fflush(stdout);
        });
    }

    const int grab_index = args.indexOf(QStringLiteral("--grab"));
    if (grab_index >= 0 && grab_index + 1 < args.size()) {
        const QString path = args.at(grab_index + 1);
        shell.showWindow();
        QTimer::singleShot(1200, &shell, [&shell, path]() {
            QDir().mkpath(QFileInfo(path).absolutePath());
            auto* grab_window = shell.window();
            const bool ok = grab_window != nullptr && grab_window->grab().save(path);
            std::printf("%s: grab %s -> %s\n",
                        grab_window != nullptr && grab_window->hasController() ? "agent"
                                                                               : "gate",
                        ok ? "PASS" : "FAIL", path.toUtf8().constData());
            std::fflush(stdout);
            QCoreApplication::quit();
        });
    } else {
        const int smoke_index = args.indexOf(QStringLiteral("--smoke"));
        if (smoke_index >= 0 && smoke_index + 1 < args.size()) {
            bool ok = false;
            const int seconds = args.at(smoke_index + 1).toInt(&ok);
            if (ok && seconds > 0) {
                QTimer::singleShot(seconds * 1000, &app, []() { QCoreApplication::quit(); });
            }
        }
    }

    return app.exec();
}