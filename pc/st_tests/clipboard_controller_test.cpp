#include "doctest/doctest.h"

#include <QObject>
#include <QString>

#include "st/domain/config/agent_settings.h"
#include "st/host/clipboard_controller.h"
#include "test_support.h"

TEST_CASE("clipboard controller: snapshot, settings, history and push routing") {
    st::test::FakeClipboardPort port;
    st::domain::AgentSettings settings;
    int saves = 0;
    int applies = 0;
    int pushes = 0;
    st::host::ClipboardController controller(
        &port, settings, [&saves]() {
            ++saves;
            return true;
        },
        [&applies]() { ++applies; });

    QString snapshot_text;
    QString snapshot_image;
    QObject::connect(&controller, &st::host::ClipboardController::snapshotChanged,
                     [&snapshot_text, &snapshot_image](QString text, QString image) {
                         snapshot_text = text;
                         snapshot_image = image;
                     });

    port.setReadValue(std::string("hello clipboard"));
    port.emitReady(true);
    CHECK(controller.portReady());
    CHECK(controller.textPreview() == QStringLiteral("hello clipboard"));
    CHECK(snapshot_text == QStringLiteral("hello clipboard"));
    CHECK(snapshot_image.isEmpty());

    controller.setTextEnabled(false);
    controller.setPushOnConnect(false);
    controller.setImageEnabled(false);
    controller.setImageMaxKb(100);
    CHECK(!settings.clipboard_text_enabled);
    CHECK(!settings.clipboard_push_on_connect);
    CHECK(!settings.clipboard_image_enabled);
    CHECK(settings.clipboard_image_max_kb == 512);  // clamped to protocol minimum
    CHECK(saves == 4);
    CHECK(applies == 4);

    controller.pushStarted(QStringLiteral("文本"), 2048);
    CHECK(controller.records().size() == 1);
    CHECK(controller.records().front().state == QStringLiteral("发送中"));
    controller.pushFinished(true, QStringLiteral("ok"));
    CHECK(controller.records().front().state == QStringLiteral("成功"));
    CHECK(controller.records().front().detail == QStringLiteral("ok"));

    controller.pasteApplied(7, 1, 0);
    CHECK(controller.records().size() == 2);
    CHECK(controller.records().front().state == QStringLiteral("已粘贴"));

    controller.setPushNowHandler([&pushes]() { ++pushes; });
    controller.pushNow();
    CHECK(pushes == 1);
}