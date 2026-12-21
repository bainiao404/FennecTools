#include "doctest/doctest.h"

#include <QDir>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>

#include <chrono>
#include <mutex>
#include <thread>
#include <vector>

#include "fennec/domain/core_executor.h"
#include "fennec/domain/folders/folder_session.h"
#include "fennec/protocol/constants.h"

using namespace std::chrono_literals;
using fennec::domain::FolderRoot;
using fennec::domain::FolderSession;
using fennec::protocol::FolderAction;
using fennec::protocol::FolderList;
using fennec::protocol::FolderListRequest;
using fennec::protocol::FolderPreview;
using fennec::protocol::FolderPreviewRequest;
using fennec::protocol::FolderResult;
using fennec::protocol::FolderSync;
using fennec::protocol::FolderThumb;
using fennec::protocol::FolderThumbRequest;

namespace {

const QString kRootId = QStringLiteral("00112233445566778899aabbccddeeff");

struct Harness {
    fennec::domain::CoreExecutor core;
    mutable std::mutex mutex;
    std::vector<fennec::protocol::Message> controls;
    std::vector<fennec::protocol::Message> data;
    std::vector<QString> opened;
    bool download_ok = true;
    QString root_path;
    std::unique_ptr<FolderSession> session;

    Harness() { core.start(); }
    ~Harness() { core.stop(); }

    void make() {
        fennec::domain::FolderHost host;
        host.roots = [this]() {
            return std::vector<FolderRoot>{FolderRoot{kRootId, QStringLiteral("Root"),
                                                      root_path}};
        };
        host.allow_executable = []() { return false; };
        host.open_path = [this](const QString& path, bool reveal) {
            std::lock_guard lock(mutex);
            opened.push_back((reveal ? QStringLiteral("reveal:") : QString()) + path);
        };
        host.thumbnail_png = [](const QString&, int) {
            return QByteArray(5000, '\x42');
        };
        host.preview_jpeg = [](const QString&, int, int) {
            return QByteArray(300, '\x11');
        };
        session = std::make_unique<FolderSession>(
            core,
            [this](const fennec::protocol::Message& message) {
                std::lock_guard lock(mutex);
                controls.push_back(message);
            },
            [this](const fennec::protocol::Message& message,
                   std::function<void(bool)> done) {
                {
                    std::lock_guard lock(mutex);
                    data.push_back(message);
                }
                done(true);
                return true;
            },
            std::move(host),
            [this](const QString&) { return download_ok; });
        core.post([this]() { session->setSessionActive(true); });
        core.flush(2000ms);
    }

    void feed(fennec::protocol::Message message) {
        core.post([this, message = std::move(message)]() mutable {
            session->handleFrame(message);
        });
    }

    void drain() { core.flush(2000ms); }

    std::vector<fennec::protocol::Message> controlsCopy() const {
        std::lock_guard lock(mutex);
        return controls;
    }

    std::vector<fennec::protocol::Message> dataCopy() const {
        std::lock_guard lock(mutex);
        return data;
    }

    std::vector<QString> openedCopy() const {
        std::lock_guard lock(mutex);
        return opened;
    }
};

FolderList last_list(const std::vector<fennec::protocol::Message>& messages) {
    for (auto it = messages.rbegin(); it != messages.rend(); ++it) {
        if (const auto* list = std::get_if<FolderList>(&*it)) return *list;
    }
    return {};
}

FolderResult last_result(const std::vector<fennec::protocol::Message>& messages) {
    for (auto it = messages.rbegin(); it != messages.rend(); ++it) {
        if (const auto* result = std::get_if<FolderResult>(&*it)) return *result;
    }
    return {};
}

}  // namespace

TEST_CASE("folder: session sync and list are sorted with thumbnail metadata") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    REQUIRE(QDir(dir.path()).mkdir(QStringLiteral("adir")));
    for (const char* name : {"b.txt", "a.txt", "pic.png", "run.exe"}) {
        QFile file(QDir(dir.path()).filePath(QString::fromLatin1(name)));
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write(name);
        file.close();
    }
    {
        QImage image(4, 4, QImage::Format_ARGB32);
        image.fill(Qt::red);
        REQUIRE(image.save(QDir(dir.path()).filePath(QStringLiteral("pic.png"))));
    }

    Harness harness;
    harness.root_path = dir.path();
    harness.make();
    const auto controls = harness.controlsCopy();
    REQUIRE(!controls.empty());
    const auto* sync = std::get_if<FolderSync>(&controls.front());
    REQUIRE(sync != nullptr);
    REQUIRE(sync->roots.size() == 1);
    CHECK(sync->roots[0].id == kRootId.toStdString());
    CHECK(sync->roots[0].available);
    CHECK(sync->roots[0].item_count == 5);

    FolderListRequest request;
    request.req_id = 7;
    request.root_id = kRootId.toStdString();
    request.relative_path = "";
    harness.feed(request);
    harness.drain();
    const auto list = last_list(harness.controlsCopy());
    REQUIRE(list.result == fennec::protocol::folder::list_result::Ok);
    REQUIRE(list.entries.size() == 5);
    CHECK(list.entries[0].name == "adir");
    CHECK((list.entries[0].flags & fennec::protocol::folder::EntryFlagDir) != 0);
    CHECK(list.entries[1].name == "a.txt");
    CHECK(list.entries[2].name == "b.txt");
    bool pic_thumb = false;
    bool exe_preview = false;
    for (const auto& entry : list.entries) {
        if (entry.name == "pic.png") {
            pic_thumb = (entry.flags & fennec::protocol::folder::EntryFlagThumb) != 0;
            CHECK((entry.flags & fennec::protocol::folder::EntryFlagPreviewImage) != 0);
        }
        if (entry.name == "run.exe") {
            exe_preview = (entry.flags & fennec::protocol::folder::EntryFlagPreviewText) != 0;
        }
    }
    CHECK(pic_thumb);
    CHECK(!exe_preview);

    FolderThumbRequest thumb_request;
    for (const auto& entry : list.entries) {
        if (entry.name == "pic.png") thumb_request.thumb_id = entry.thumb_id;
    }
    REQUIRE(thumb_request.thumb_id.size() == 32);
    harness.feed(thumb_request);
    for (int i = 0; i < 8; ++i) harness.drain();
    int frames = 0;
    for (const auto& message : harness.dataCopy()) {
        if (const auto* thumb = std::get_if<FolderThumb>(&message)) {
            frames += 1;
            CHECK(thumb->thumb_id == thumb_request.thumb_id);
            if (thumb->fin) CHECK(thumb->data.size() == 5000 - 4079);
        }
    }
    CHECK(frames == 2);
}

TEST_CASE("folder: path escape is denied, actions and previews are dispatched") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    QFile text(QDir(dir.path()).filePath(QStringLiteral("note.txt")));
    REQUIRE(text.open(QIODevice::WriteOnly));
    text.write("hello folder preview");
    text.close();
    QFile exe(QDir(dir.path()).filePath(QStringLiteral("run.exe")));
    REQUIRE(exe.open(QIODevice::WriteOnly));
    exe.write("MZ");
    exe.close();

    Harness harness;
    harness.root_path = dir.path();
    harness.make();

    FolderListRequest escape;
    escape.req_id = 8;
    escape.root_id = kRootId.toStdString();
    escape.relative_path = "../";
    harness.feed(escape);
    harness.drain();
    const auto denied = last_list(harness.controlsCopy());
    CHECK(denied.req_id == 8);
    CHECK(denied.result == fennec::protocol::folder::list_result::Denied);

    FolderAction open_exe;
    open_exe.req_id = 9;
    open_exe.root_id = kRootId.toStdString();
    open_exe.action = fennec::protocol::folder::action::Open;
    open_exe.relative_path = "run.exe";
    harness.feed(open_exe);
    harness.drain();
    CHECK(last_result(harness.controlsCopy()).result ==
          fennec::protocol::folder::result::Denied);

    FolderAction open_text;
    open_text.req_id = 10;
    open_text.root_id = kRootId.toStdString();
    open_text.action = fennec::protocol::folder::action::Open;
    open_text.relative_path = "note.txt";
    harness.feed(open_text);
    harness.drain();
    CHECK(last_result(harness.controlsCopy()).result ==
          fennec::protocol::folder::result::Ok);
    CHECK(!harness.openedCopy().empty());

    FolderAction download;
    download.req_id = 11;
    download.root_id = kRootId.toStdString();
    download.action = fennec::protocol::folder::action::Download;
    download.relative_path = "note.txt";
    harness.feed(download);
    harness.drain();
    CHECK(last_result(harness.controlsCopy()).result ==
          fennec::protocol::folder::result::Ok);

    FolderPreviewRequest preview;
    preview.req_id = 12;
    preview.root_id = kRootId.toStdString();
    preview.kind = fennec::protocol::folder::preview_kind::Text;
    preview.relative_path = "note.txt";
    harness.feed(preview);
    harness.drain();
    bool previewed = false;
    for (const auto& message : harness.dataCopy()) {
        if (const auto* p = std::get_if<FolderPreview>(&message)) {
            CHECK(p->req_id == 12);
            CHECK(p->kind == fennec::protocol::folder::preview_kind::Text);
            CHECK(p->fin);
            CHECK(QByteArray(reinterpret_cast<const char*>(p->data.data()),
                             static_cast<qsizetype>(p->data.size())) ==
                  "hello folder preview");
            previewed = true;
        }
    }
    CHECK(previewed);
}