#include "doctest/doctest.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QImage>
#include <QObject>
#include <QString>

#include "fennec/domain/config/agent_settings.h"
#include "fennec/host/clipboard/clipboard_controller.h"
#include "test_support.h"

TEST_CASE("clipboard controller: snapshot, settings, history and push routing") {
    fennec::test::FakeClipboardPort port;
    fennec::domain::AgentSettings settings;
    int saves = 0;
    int applies = 0;
    int pushes = 0;
    fennec::host::ClipboardController controller(
        &port, settings, [&saves]() {
            ++saves;
            return true;
        },
        [&applies]() { ++applies; });

    QString snapshot_text;
    QString snapshot_image;
    QObject::connect(&controller, &fennec::host::ClipboardController::snapshotChanged,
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

TEST_CASE("clipboard controller: image limit, thumbnails and v3 operation records") {
    fennec::test::FakeClipboardPort port;
    fennec::domain::AgentSettings settings;
    settings.clipboard_image_enabled = true;
    settings.clipboard_image_max_kb = 512;
    fennec::host::ClipboardController controller(&port, settings, []() { return true; },
                                             []() {});

    // Over the configured capture limit: the entry is skipped and recorded.
    const QByteArray oversized(600 * 1024, 'x');
    port.emitImage(std::string(oversized.constData(), oversized.size()));
    QCoreApplication::processEvents();
    CHECK(controller.tableStore().entries(fennec::host::ClipboardTableId::Pc).isEmpty());
    REQUIRE(!controller.records().isEmpty());
    CHECK(controller.records().front().state == QStringLiteral("跳过"));
    CHECK(controller.records().front().detail.contains(QStringLiteral("512")));

    QImage image(200, 100, QImage::Format_RGB32);
    image.fill(QColor(QStringLiteral("#3482FF")));
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    REQUIRE(image.save(&buffer, "PNG"));
    port.emitImage(std::string(png.constData(), png.size()));
    QCoreApplication::processEvents();
    const auto& entries = controller.tableStore().entries(fennec::host::ClipboardTableId::Pc);
    REQUIRE(entries.size() == 1);
    const auto id = entries.front().id;

    const QByteArray thumb = controller.thumbnailPng(fennec::host::ClipboardTableId::Pc, id, 64);
    CHECK(!thumb.isEmpty());
    CHECK(controller.thumbnailPng(fennec::host::ClipboardTableId::Pc, id, 64) == thumb);

    const auto before_copy = controller.records().size();
    CHECK(controller.copyEntryToPc(fennec::host::ClipboardTableId::Pc, id));
    CHECK(controller.records().size() == before_copy + 1);
    CHECK(controller.records().front().state == QStringLiteral("成功"));
    CHECK(!port.imageWrites().empty());

    CHECK(controller.pinEntry(fennec::host::ClipboardTableId::Pc, id));
    CHECK(controller.records().front().state == QStringLiteral("成功"));
    CHECK(controller.deleteEntry(fennec::host::ClipboardTableId::Pc, id));
    CHECK(controller.records().front().state == QStringLiteral("成功"));
    CHECK(controller.tableStore().entries(fennec::host::ClipboardTableId::Pc).isEmpty());
}