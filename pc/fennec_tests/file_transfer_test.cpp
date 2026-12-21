#include "doctest/doctest.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QCryptographicHash>

#include <algorithm>
#include <array>
#include <chrono>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

#include "fennec/domain/attachments/attachment_transfer_service.h"
#include "fennec/domain/core_executor.h"
#include "fennec/protocol/constants.h"

using namespace std::chrono_literals;
using fennec::domain::AttachmentDirection;
using fennec::domain::AttachmentEvent;
using fennec::domain::AttachmentOffer;
using fennec::domain::AttachmentRequest;
using fennec::domain::AttachmentState;
using fennec::domain::AttachmentTransferService;
using fennec::protocol::MsgFileAccept;
using fennec::protocol::MsgFileCancel;
using fennec::protocol::MsgFileData;
using fennec::protocol::MsgFileOffer;
using fennec::protocol::MsgFileResult;

namespace {

struct Harness {
    fennec::domain::CoreExecutor core;
    mutable std::mutex mutex;
    std::vector<fennec::protocol::Message> controls;
    std::vector<MsgFileData> data_frames;
    std::vector<AttachmentEvent> events;
    QString save_dir;
    bool fail_data = false;
    std::uint8_t offer_decision = fennec::protocol::attachment::accept_result::Accepted;

    Harness() { core.start(); }
    ~Harness() { core.stop(); }

    std::unique_ptr<AttachmentTransferService> make() {
        return std::make_unique<AttachmentTransferService>(
            core,
            [this](const fennec::protocol::Message& message) {
                std::lock_guard lock(mutex);
                controls.push_back(message);
            },
            [this](const fennec::protocol::Message& message,
                   std::function<void(bool)> done) {
                if (const auto* data = std::get_if<MsgFileData>(&message)) {
                    std::lock_guard lock(mutex);
                    data_frames.push_back(*data);
                }
                done(!fail_data);
                return true;
            },
            [this]() { return save_dir; },
            [this](const AttachmentOffer& offer) {
                last_offer = offer;
                return offer_decision;
            },
            [this](const AttachmentEvent& event) {
                std::lock_guard lock(mutex);
                events.push_back(event);
            });
    }

    void feed(fennec::protocol::Message message) {
        core.post(
            [this, message = std::move(message)]() mutable { service->handleFrame(message); });
    }

    void drain() { core.flush(2000ms); }

    std::vector<fennec::protocol::Message> controlsCopy() const {
        std::lock_guard lock(mutex);
        return controls;
    }
    std::vector<MsgFileData> dataCopy() const {
        std::lock_guard lock(mutex);
        return data_frames;
    }
    std::vector<AttachmentEvent> eventsCopy() const {
        std::lock_guard lock(mutex);
        return events;
    }

    std::unique_ptr<AttachmentTransferService> service;
    AttachmentOffer last_offer;
};

std::array<std::uint8_t, 32> sha_of(const QByteArray& bytes) {
    const QByteArray hash = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
    std::array<std::uint8_t, 32> out{};
    std::copy(hash.begin(), hash.end(), out.begin());
    return out;
}

bool has_accept(const std::vector<fennec::protocol::Message>& messages, std::uint32_t tid,
                std::uint8_t result) {
    for (const auto& message : messages) {
        if (const auto* accept = std::get_if<MsgFileAccept>(&message)) {
            if (accept->transfer_id == tid && accept->result == result) return true;
        }
    }
    return false;
}

bool has_result(const std::vector<fennec::protocol::Message>& messages, std::uint32_t tid,
                std::uint8_t result) {
    for (const auto& message : messages) {
        if (const auto* value = std::get_if<MsgFileResult>(&message)) {
            if (value->transfer_id == tid && value->result == result) return true;
        }
    }
    return false;
}

MsgFileOffer make_offer(std::uint32_t tid, std::string name, std::int64_t size,
                        std::array<std::uint8_t, 32> sha, std::uint8_t purpose = 0,
                        std::uint64_t message_id = 9) {
    MsgFileOffer offer;
    offer.message_id = message_id;
    offer.transfer_id = tid;
    offer.sent_at_ms = 1700000000000;
    offer.purpose = purpose;
    offer.name = std::move(name);
    offer.size = size;
    offer.sha256 = sha;
    offer.caption = "caption";
    return offer;
}

template <typename Predicate>
bool wait_for(Harness& harness, Predicate predicate, int iterations = 400) {
    for (int i = 0; i < iterations; ++i) {
        harness.drain();
        if (predicate()) return true;
        std::this_thread::sleep_for(10ms);
    }
    return false;
}

MsgFileOffer last_offer(const Harness& harness) {
    MsgFileOffer out;
    for (const auto& message : harness.controlsCopy()) {
        if (const auto* value = std::get_if<MsgFileOffer>(&message)) out = *value;
    }
    return out;
}

}  // namespace

TEST_CASE("attachment: receive writes, verifies SHA and renames .stpart") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    Harness harness;
    harness.save_dir = dir.path();
    harness.service = harness.make();
    const QByteArray content = "hello file transfer payload";
    const auto sha = sha_of(content);

    harness.feed(make_offer(3, "demo.txt", content.size(), sha));
    harness.drain();
    CHECK(has_accept(harness.controlsCopy(), 3,
                     fennec::protocol::attachment::accept_result::Accepted));

    MsgFileData data;
    data.transfer_id = 3;
    for (int offset = 0; offset < content.size(); offset += 7) {
        const QByteArray part = content.mid(offset, 7);
        data.data.assign(reinterpret_cast<const std::uint8_t*>(part.constData()),
                         reinterpret_cast<const std::uint8_t*>(part.constData() +
                                                              part.size()));
        harness.feed(data);
    }
    harness.drain();
    CHECK(has_result(harness.controlsCopy(), 3, fennec::protocol::attachment::result::Ok));
    QFile saved(QDir(dir.path()).filePath(QStringLiteral("demo.txt")));
    REQUIRE(saved.open(QIODevice::ReadOnly));
    CHECK(saved.readAll() == content);
    CHECK(!QFile::exists(QDir(dir.path()).filePath(QStringLiteral("demo.txt.stpart"))));

    const auto events = harness.eventsCopy();
    REQUIRE(!events.empty());
    const auto& last = events.back();
    CHECK(last.state == AttachmentState::Completed);
    CHECK(last.message_id == 9);
    CHECK(last.purpose == fennec::protocol::attachment::purpose::Chat);
    CHECK(last.final_path.endsWith(QStringLiteral("demo.txt")));
}

TEST_CASE("attachment: receive rejects hash mismatch and deletes the partial file") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    Harness harness;
    harness.save_dir = dir.path();
    harness.service = harness.make();
    const QByteArray content = "tampered";
    auto sha = sha_of("expected");
    sha[0] ^= 0xFF;

    harness.feed(make_offer(4, "bad.bin", content.size(), sha));
    MsgFileData data;
    data.transfer_id = 4;
    data.data.assign(reinterpret_cast<const std::uint8_t*>(content.constData()),
                     reinterpret_cast<const std::uint8_t*>(content.constData() +
                                                          content.size()));
    harness.feed(data);
    harness.drain();
    CHECK(has_result(harness.controlsCopy(), 4,
                     fennec::protocol::attachment::result::HashMismatch));
    CHECK(!QFile::exists(QDir(dir.path()).filePath(QStringLiteral("bad.bin"))));
    CHECK(!QFile::exists(QDir(dir.path()).filePath(QStringLiteral("bad.bin.stpart"))));
    REQUIRE(!harness.eventsCopy().empty());
    CHECK(harness.eventsCopy().back().state == AttachmentState::Failed);
}

TEST_CASE("attachment: busy offer is declined without invoking the policy") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    Harness harness;
    harness.save_dir = dir.path();
    harness.service = harness.make();
    harness.feed(make_offer(5, "a.bin", 1, sha_of("x")));
    harness.feed(make_offer(6, "b.bin", 1, sha_of("x")));
    harness.drain();
    CHECK(has_accept(harness.controlsCopy(), 6,
                     fennec::protocol::attachment::accept_result::Busy));
}

TEST_CASE("attachment: policy decline sends DECLINED") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    Harness harness;
    harness.save_dir = dir.path();
    harness.offer_decision = fennec::protocol::attachment::accept_result::Declined;
    harness.service = harness.make();
    harness.feed(make_offer(7, "dup.bin", 1, sha_of("x")));
    harness.drain();
    CHECK(has_accept(harness.controlsCopy(), 7,
                     fennec::protocol::attachment::accept_result::Declined));
    CHECK(harness.eventsCopy().empty());
}

TEST_CASE("attachment: send hashes, offers, streams and completes on RESULT") {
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
    harness.service = harness.make();
    AttachmentRequest request;
    request.path = path;
    request.message_id = 42;
    request.caption = QStringLiteral("测试附件");
    harness.core.post([&harness, request]() { harness.service->enqueue(request); });

    REQUIRE(wait_for(harness, [&]() {
        for (const auto& message : harness.controlsCopy()) {
            if (std::holds_alternative<MsgFileOffer>(message)) return true;
        }
        return false;
    }));
    const MsgFileOffer offer = last_offer(harness);
    CHECK(offer.message_id == 42);
    CHECK(offer.purpose == fennec::protocol::attachment::purpose::Chat);
    CHECK(offer.caption == QStringLiteral("测试附件").toStdString());
    CHECK(offer.size == content.size());
    CHECK(std::equal(offer.sha256.begin(), offer.sha256.end(), sha_of(content).begin()));

    harness.feed(MsgFileAccept{offer.transfer_id,
                               fennec::protocol::attachment::accept_result::Accepted});
    REQUIRE(wait_for(harness, [&]() { return harness.dataCopy().size() >= 3; }));
    const auto data = harness.dataCopy();
    std::size_t total = 0;
    for (const auto& frame : data) {
        CHECK(frame.transfer_id == offer.transfer_id);
        total += frame.data.size();
    }
    CHECK(total == content.size());

    harness.feed(MsgFileResult{offer.transfer_id, fennec::protocol::attachment::result::Ok});
    harness.drain();
    const auto events = harness.eventsCopy();
    REQUIRE(!events.empty());
    CHECK(events.back().state == AttachmentState::Completed);
    CHECK(events.back().bytes_done == content.size());
    CHECK(events.back().message_id == 42);
}

TEST_CASE("attachment: FIFO queue runs one transfer at a time") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    QStringList paths;
    for (int i = 0; i < 2; ++i) {
        const auto path = QDir(dir.path()).filePath(QStringLiteral("q%1.bin").arg(i));
        QFile file(path);
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write(QByteArray(64, 'q'));
        file.close();
        paths << path;
    }

    Harness harness;
    harness.save_dir = dir.path();
    harness.service = harness.make();
    harness.core.post([&harness, &paths]() {
        for (int i = 0; i < paths.size(); ++i) {
            AttachmentRequest request;
            request.path = paths[i];
            request.message_id = static_cast<std::uint64_t>(100 + i);
            harness.service->enqueue(request);
        }
    });

    REQUIRE(wait_for(harness, [&]() {
        const auto controls = harness.controlsCopy();
        return !controls.empty() && std::holds_alternative<MsgFileOffer>(controls.back());
    }));
    const MsgFileOffer first = last_offer(harness);
    CHECK(first.message_id == 100);
    const auto first_events = harness.eventsCopy();
    REQUIRE(!first_events.empty());
    CHECK(first_events.back().state == AttachmentState::WaitAccept);

    harness.feed(MsgFileAccept{first.transfer_id,
                               fennec::protocol::attachment::accept_result::Accepted});
    harness.feed(MsgFileResult{first.transfer_id, fennec::protocol::attachment::result::Ok});
    REQUIRE(wait_for(harness, [&]() {
        const auto controls = harness.controlsCopy();
        int offers = 0;
        MsgFileOffer latest;
        for (const auto& message : controls) {
            if (const auto* value = std::get_if<MsgFileOffer>(&message)) {
                ++offers;
                latest = *value;
            }
        }
        return offers == 2 && latest.message_id == 101;
    }));
    const MsgFileOffer second = last_offer(harness);
    CHECK(second.message_id == 101);
}

TEST_CASE("attachment: peer cancel stops the send and starts the next queue item") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    QStringList paths;
    for (int i = 0; i < 2; ++i) {
        const auto path = QDir(dir.path()).filePath(QStringLiteral("c%1.bin").arg(i));
        QFile file(path);
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write(QByteArray(1024, 'x'));
        file.close();
        paths << path;
    }

    Harness harness;
    harness.save_dir = dir.path();
    harness.service = harness.make();
    harness.core.post([&harness, &paths]() {
        for (int i = 0; i < paths.size(); ++i) {
            AttachmentRequest request;
            request.path = paths[i];
            request.message_id = static_cast<std::uint64_t>(200 + i);
            harness.service->enqueue(request);
        }
    });
    REQUIRE(wait_for(harness, [&]() {
        for (const auto& message : harness.controlsCopy()) {
            if (std::holds_alternative<MsgFileOffer>(message)) return true;
        }
        return false;
    }));
    const MsgFileOffer first = last_offer(harness);
    REQUIRE(first.transfer_id != 0);
    harness.feed(MsgFileCancel{first.transfer_id,
                               fennec::protocol::attachment::cancel_reason::UserCancel});
    REQUIRE(wait_for(harness, [&]() {
        const auto events = harness.eventsCopy();
        return std::any_of(events.begin(), events.end(), [](const AttachmentEvent& event) {
            return event.state == AttachmentState::Cancelled && event.message_id == 200;
        });
    }));
    REQUIRE(wait_for(harness, [&]() {
        const auto controls = harness.controlsCopy();
        int offers = 0;
        for (const auto& message : controls) {
            if (std::holds_alternative<MsgFileOffer>(message)) ++offers;
        }
        return offers >= 2;
    }));
}

TEST_CASE("attachment: two engines loopback over queued frames") {
    QTemporaryDir send_dir;
    QTemporaryDir recv_dir;
    REQUIRE(send_dir.isValid());
    REQUIRE(recv_dir.isValid());
    const QString source = QDir(send_dir.path()).filePath(QStringLiteral("loopback.bin"));
    QByteArray content;
    for (int i = 0; i < 200000; ++i) content.append(static_cast<char>(i * 7 & 0xFF));
    QFile file(source);
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write(content);
    file.close();

    fennec::domain::CoreExecutor core;
    core.start();
    std::mutex mutex;
    std::vector<AttachmentEvent> received_events;

    AttachmentTransferService* sender = nullptr;
    AttachmentTransferService* receiver = nullptr;
    sender = new AttachmentTransferService(
        core,
        [&core, &receiver](const fennec::protocol::Message& message) {
            core.post([&receiver, message]() { receiver->handleFrame(message); });
        },
        [&core, &receiver](const fennec::protocol::Message& message,
                           std::function<void(bool)> done) {
            core.post([&receiver, message]() { receiver->handleFrame(message); });
            done(true);
            return true;
        },
        [&send_dir]() { return send_dir.path(); },
        [](const AttachmentOffer&) { return fennec::protocol::attachment::accept_result::Accepted; },
        [](const AttachmentEvent&) {});
    receiver = new AttachmentTransferService(
        core,
        [&core, &sender](const fennec::protocol::Message& message) {
            core.post([&sender, message]() { sender->handleFrame(message); });
        },
        [&core, &sender](const fennec::protocol::Message& message,
                         std::function<void(bool)> done) {
            core.post([&sender, message]() { sender->handleFrame(message); });
            done(true);
            return true;
        },
        [&recv_dir]() { return recv_dir.path(); },
        [](const AttachmentOffer&) { return fennec::protocol::attachment::accept_result::Accepted; },
        [&mutex, &received_events](const AttachmentEvent& event) {
            std::lock_guard lock(mutex);
            received_events.push_back(event);
        });

    AttachmentRequest request;
    request.path = source;
    request.message_id = 77;
    core.post([&sender, request]() { sender->enqueue(request); });

    bool completed = false;
    for (int i = 0; i < 600; ++i) {
        core.flush(2000ms);
        {
            std::lock_guard lock(mutex);
            if (!received_events.empty() &&
                received_events.back().state == AttachmentState::Completed) {
                completed = true;
            }
        }
        if (completed) break;
        std::this_thread::sleep_for(10ms);
    }
    core.flush(2000ms);
    core.stop();
    delete receiver;
    delete sender;

    REQUIRE(completed);
    const QString received = QDir(recv_dir.path()).filePath(QStringLiteral("loopback.bin"));
    QFile saved(received);
    REQUIRE(saved.open(QIODevice::ReadOnly));
    CHECK(saved.readAll() == content);
    CHECK(!QFile::exists(received + QStringLiteral(".stpart")));
}

TEST_CASE("attachment: filename sanitization and unique paths") {
    CHECK(AttachmentTransferService::sanitizeFileName(QStringLiteral("../../evil.txt")) ==
          QStringLiteral("evil.txt"));
    CHECK(AttachmentTransferService::sanitizeFileName(QStringLiteral("bad:name?.txt")) ==
          QStringLiteral("bad_name_.txt"));
    CHECK(AttachmentTransferService::sanitizeFileName(QStringLiteral("..")) ==
          QStringLiteral("file"));
    CHECK(AttachmentTransferService::sanitizeFileName(QStringLiteral(" ok.txt ")) ==
          QStringLiteral("ok.txt"));

    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    QFile first(QDir(dir.path()).filePath(QStringLiteral("a.txt")));
    REQUIRE(first.open(QIODevice::WriteOnly));
    first.close();
    const auto unique =
        AttachmentTransferService::uniquePath(dir.path(), QStringLiteral("a.txt"));
    CHECK(QFileInfo(unique).fileName() == QStringLiteral("a (1).txt"));
}