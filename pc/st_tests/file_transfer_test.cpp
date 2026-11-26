#include "doctest/doctest.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QCryptographicHash>

#include <algorithm>
#include <array>
#include <chrono>
#include <mutex>
#include <thread>
#include <vector>

#include "st/domain/core_executor.h"
#include "st/domain/files/file_transfer_manager.h"
#include "st/protocol/constants.h"

using namespace std::chrono_literals;
using st::domain::FileTransferManager;
using st::protocol::FileAccept;
using st::protocol::FileCancel;
using st::protocol::FileData;
using st::protocol::FileOffer;
using st::protocol::FileResult;

namespace {

struct Harness {
    st::domain::CoreExecutor core;
    mutable std::mutex mutex;
    std::vector<st::protocol::Message> controls;
    std::vector<FileData> data_frames;
    std::vector<st::domain::FileTransferProgress> progress;
    QString save_dir;
    bool fail_data = false;

    Harness() { core.start(); }

    ~Harness() { core.stop(); }

    std::unique_ptr<FileTransferManager> make() {
        return std::make_unique<FileTransferManager>(
            core,
            [this](const st::protocol::Message& message) {
                std::lock_guard lock(mutex);
                controls.push_back(message);
            },
            [this](const st::protocol::Message& message,
                   std::function<void(bool)> done) {
                if (const auto* data = std::get_if<FileData>(&message)) {
                    {
                        std::lock_guard lock(mutex);
                        data_frames.push_back(*data);
                    }
                }
                done(!fail_data);
                return true;
            },
            [this]() { return save_dir; },
            [this](const st::domain::FileTransferProgress& p) {
                std::lock_guard lock(mutex);
                progress.push_back(p);
            });
    }

    void feed(st::protocol::Message message) {
        core.post(
            [this, message = std::move(message)]() mutable { manager->handleFrame(message); });
    }

    void drain() { core.flush(2000ms); }

    std::vector<st::protocol::Message> controlsCopy() const {
        std::lock_guard lock(mutex);
        return controls;
    }

    std::vector<FileData> dataCopy() const {
        std::lock_guard lock(mutex);
        return data_frames;
    }

    std::vector<st::domain::FileTransferProgress> progressCopy() const {
        std::lock_guard lock(mutex);
        return progress;
    }

    std::unique_ptr<FileTransferManager> manager;
};

std::array<std::uint8_t, 32> sha_of(const QByteArray& bytes) {
    const QByteArray hash = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
    std::array<std::uint8_t, 32> out{};
    std::copy(hash.begin(), hash.end(), out.begin());
    return out;
}

bool has_accept(const std::vector<st::protocol::Message>& messages, std::uint8_t tid,
                std::uint8_t result) {
    for (const auto& message : messages) {
        if (const auto* accept = std::get_if<FileAccept>(&message)) {
            if (accept->transfer_id == tid && accept->result == result) return true;
        }
    }
    return false;
}

bool has_result(const std::vector<st::protocol::Message>& messages, std::uint8_t tid,
                std::uint8_t result) {
    for (const auto& message : messages) {
        if (const auto* r = std::get_if<FileResult>(&message)) {
            if (r->transfer_id == tid && r->result == result) return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE("file transfer: receive writes, verifies SHA and renames .stpart") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    Harness harness;
    harness.save_dir = dir.path();
    harness.manager = harness.make();
    const QByteArray content = "hello file transfer payload";
    const auto sha = sha_of(content);

    FileOffer offer;
    offer.transfer_id = 3;
    offer.name = "demo.txt";
    offer.size = content.size();
    offer.sha256 = sha;
    harness.feed(offer);
    harness.drain();
    CHECK(has_accept(harness.controlsCopy(), 3,
                     st::protocol::file_transfer::accept_result::Accepted));

    FileData data;
    data.transfer_id = 3;
    for (int offset = 0; offset < content.size(); offset += 7) {
        const QByteArray part = content.mid(offset, 7);
        data.data.assign(reinterpret_cast<const std::uint8_t*>(part.constData()),
                         reinterpret_cast<const std::uint8_t*>(part.constData() +
                                                              part.size()));
        harness.feed(data);
    }
    harness.drain();
    CHECK(has_result(harness.controlsCopy(), 3,
                     st::protocol::file_transfer::result::Ok));
    QFile saved(QDir(dir.path()).filePath(QStringLiteral("demo.txt")));
    REQUIRE(saved.open(QIODevice::ReadOnly));
    CHECK(saved.readAll() == content);
    CHECK(!QFile::exists(QDir(dir.path()).filePath(QStringLiteral("demo.txt.stpart"))));
    const auto progress = harness.progressCopy();
    REQUIRE(!progress.empty());
    CHECK(progress.back().state == st::domain::FileTransferState::Completed);
}

TEST_CASE("file transfer: receive rejects hash mismatch and deletes the partial file") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    Harness harness;
    harness.save_dir = dir.path();
    harness.manager = harness.make();
    const QByteArray content = "tampered";
    auto sha = sha_of("expected");
    sha[0] ^= 0xFF;

    FileOffer offer;
    offer.transfer_id = 4;
    offer.name = "bad.bin";
    offer.size = content.size();
    offer.sha256 = sha;
    harness.feed(offer);
    FileData data;
    data.transfer_id = 4;
    data.data.assign(reinterpret_cast<const std::uint8_t*>(content.constData()),
                     reinterpret_cast<const std::uint8_t*>(content.constData() +
                                                          content.size()));
    harness.feed(data);
    harness.drain();
    CHECK(has_result(harness.controlsCopy(), 4,
                     st::protocol::file_transfer::result::HashMismatch));
    CHECK(!QFile::exists(QDir(dir.path()).filePath(QStringLiteral("bad.bin"))));
    CHECK(!QFile::exists(QDir(dir.path()).filePath(QStringLiteral("bad.bin.stpart"))));
}

TEST_CASE("file transfer: busy offer is declined with Busy") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    Harness harness;
    harness.save_dir = dir.path();
    harness.manager = harness.make();
    FileOffer first;
    first.transfer_id = 5;
    first.name = "a.bin";
    first.size = 1;
    first.sha256 = sha_of("x");
    harness.feed(first);
    FileOffer second = first;
    second.transfer_id = 6;
    second.name = "b.bin";
    harness.feed(second);
    harness.drain();
    CHECK(has_accept(harness.controlsCopy(), 6,
                     st::protocol::file_transfer::accept_result::Busy));
}

TEST_CASE("file transfer: send hashes, offers, streams and completes on RESULT") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const auto path = QDir(dir.path()).filePath(QStringLiteral("source.bin"));
    QByteArray content;
    for (int i = 0; i < 10000; ++i) content.append(static_cast<char>(i & 0xFF));
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write(content);
    file.close();

    Harness harness;
    harness.save_dir = dir.path();
    harness.manager = harness.make();
    harness.manager->sendFile(path);

    std::vector<st::protocol::Message> controls;
    for (int i = 0; i < 400; ++i) {
        harness.drain();
        controls = harness.controlsCopy();
        const auto offer = std::find_if(controls.begin(), controls.end(),
                                        [](const st::protocol::Message& message) {
                                            return std::holds_alternative<FileOffer>(message);
                                        });
        if (offer != controls.end()) break;
        std::this_thread::sleep_for(10ms);
    }
    REQUIRE(!controls.empty());
    FileOffer offer;
    bool got_offer = false;
    for (const auto& message : controls) {
        if (const auto* value = std::get_if<FileOffer>(&message)) {
            offer = *value;
            got_offer = true;
        }
    }
    REQUIRE(got_offer);
    CHECK(offer.size == content.size());
    CHECK(std::equal(offer.sha256.begin(), offer.sha256.end(), sha_of(content).begin()));

    harness.feed(FileAccept{offer.transfer_id,
                            st::protocol::file_transfer::accept_result::Accepted});
    for (int i = 0; i < 200; ++i) {
        harness.drain();
        if (harness.dataCopy().size() >= 3) break;
        std::this_thread::sleep_for(5ms);
    }
    const auto data = harness.dataCopy();
    std::size_t total = 0;
    for (const auto& frame : data) {
        CHECK(frame.transfer_id == offer.transfer_id);
        total += frame.data.size();
    }
    CHECK(total == content.size());

    harness.feed(FileResult{offer.transfer_id,
                            st::protocol::file_transfer::result::Ok});
    harness.drain();
    const auto progress = harness.progressCopy();
    REQUIRE(!progress.empty());
    CHECK(progress.back().state == st::domain::FileTransferState::Completed);
    CHECK(progress.back().bytes_done == content.size());
}

TEST_CASE("file transfer: filename sanitization and unique paths") {
    CHECK(FileTransferManager::sanitizeFileName(QStringLiteral("../../evil.txt")) ==
          QStringLiteral("evil.txt"));
    CHECK(FileTransferManager::sanitizeFileName(QStringLiteral("bad:name?.txt")) ==
          QStringLiteral("bad_name_.txt"));
    CHECK(FileTransferManager::sanitizeFileName(QStringLiteral("..")) ==
          QStringLiteral("file"));
    CHECK(FileTransferManager::sanitizeFileName(QStringLiteral(" ok.txt ")) ==
          QStringLiteral("ok.txt"));

    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    QFile first(QDir(dir.path()).filePath(QStringLiteral("a.txt")));
    REQUIRE(first.open(QIODevice::WriteOnly));
    first.close();
    const auto unique =
        FileTransferManager::uniquePath(dir.path(), QStringLiteral("a.txt"));
    CHECK(QFileInfo(unique).fileName() == QStringLiteral("a (1).txt"));
}