#include "doctest/doctest.h"

#include <QEventLoop>
#include <QString>
#include <QTimer>

#include "st/domain/attachments/attachment_transfer_service.h"
#include "st/host/connection_controller.h"
#include "st/host/file_transfer_controller.h"

namespace {

st::host::ConnectionController makeConnection(st::domain::AgentSettings& settings) {
    st::host::ConnectionControllerDeps deps{settings};
    deps.save_settings = []() { return true; };
    return st::host::ConnectionController(std::move(deps));
}

}  // namespace

TEST_CASE("file transfer controller: throttled progress and history") {
    st::domain::AgentSettings settings;
    auto connection = makeConnection(settings);
    int finished = 0;
    st::host::FileTransferController controller(connection, [&finished]() { ++finished; });

    int progress = 0;
    int history_changes = 0;
    QObject::connect(&controller, &st::host::FileTransferController::fileProgressChanged,
                     [&progress]() { ++progress; });
    QObject::connect(&controller, &st::host::FileTransferController::fileHistoryChanged,
                     [&history_changes]() { ++history_changes; });

    QString error = QStringLiteral("stale");
    controller.sendFileToPhone(QStringLiteral("C:/missing.bin"), &error);
    CHECK(error == QStringLiteral("未连接"));

    controller.onTransferProgress(QStringLiteral("send"), QStringLiteral("a.bin"), 0, 100,
                                  static_cast<int>(
                                      st::domain::AttachmentState::Sending),
                                  QString());
    CHECK(progress == 1);
    CHECK(controller.fileProgressName() == QStringLiteral("a.bin"));
    CHECK(controller.fileProgressDone() == 0);
    CHECK(controller.fileProgressTotal() == 100);

    // Second event inside the 100 ms window is coalesced.
    controller.onTransferProgress(QStringLiteral("send"), QStringLiteral("a.bin"), 32, 100,
                                  static_cast<int>(
                                      st::domain::AttachmentState::Sending),
                                  QString());
    CHECK(progress == 1);
    QEventLoop loop;
    QTimer::singleShot(160, &loop, &QEventLoop::quit);
    loop.exec();
    CHECK(progress == 2);

    controller.onTransferProgress(QStringLiteral("send"), QStringLiteral("a.bin"), 100, 100,
                                  static_cast<int>(
                                      st::domain::AttachmentState::Completed),
                                  QString());
    CHECK(progress == 3);
    CHECK(history_changes == 1);
    CHECK(finished == 1);
    REQUIRE(controller.fileHistory().size() == 1);
    CHECK(controller.fileHistory().front().name == QStringLiteral("a.bin"));
    CHECK(controller.fileHistory().front().result == QStringLiteral("成功"));
    CHECK(controller.fileHistory().front().bytes == 100);

    controller.onTransferProgress(QStringLiteral("recv"), QStringLiteral("b.bin"), 10, 10,
                                  static_cast<int>(
                                      st::domain::AttachmentState::Failed),
                                  QStringLiteral("boom"));
    REQUIRE(controller.fileHistory().size() == 2);
    CHECK(controller.fileHistory().front().name == QStringLiteral("b.bin"));
    CHECK(controller.fileHistory().front().result == QStringLiteral("boom"));
    CHECK(finished == 2);
    controller.cancelFileTransfer();
}

TEST_CASE("file transfer controller: cancelled transfers are recorded") {
    st::domain::AgentSettings settings;
    auto connection = makeConnection(settings);
    st::host::FileTransferController controller(connection);
    controller.onTransferProgress(QStringLiteral("send"), QStringLiteral("c.bin"), 4, 100,
                                  static_cast<int>(
                                      st::domain::AttachmentState::Cancelled),
                                  QString());
    REQUIRE(controller.fileHistory().size() == 1);
    CHECK(controller.fileHistory().front().result == QStringLiteral("已取消"));
}