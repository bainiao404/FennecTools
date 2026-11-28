#include <ostream>
#include "doctest/doctest.h"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "st/protocol/codec.h"
#include "st/protocol/constants.h"
#include "st/protocol/messages.h"

namespace {

using Bytes = std::vector<std::uint8_t>;
constexpr std::string_view kRootId = "00112233445566778899aabbccddeeff";

std::array<std::uint8_t, 32> sha() {
    std::array<std::uint8_t, 32> out{};
    for (std::size_t i = 0; i < out.size(); ++i) out[i] = static_cast<std::uint8_t>(i * 3);
    return out;
}

const st::protocol::ParsedFrame& decode_ok(const st::protocol::Message& m, std::uint8_t seq = 0x5A) {
    static st::protocol::ParsedFrame frame;
    const auto encoded = st::protocol::encode(m, seq);
    REQUIRE(encoded.ok());
    const auto decoded = st::protocol::decode(encoded.value());
    REQUIRE(decoded.ok());
    frame = decoded.value();
    return frame;
}

}  // namespace

TEST_SUITE("sync_protocol") {
    TEST_CASE("SYNC_CHANGED exact bytes and fields") {
        const auto encoded = st::protocol::encode(
            st::protocol::SyncChanged{std::string(kRootId), 0x01020304}, 1);
        REQUIRE(encoded.ok());
        CHECK(st::protocol::bytes_to_hex(encoded.value()) ==
              "1400680100112233445566778899aabbccddeeff04030201");
        const auto decoded = st::protocol::decode(encoded.value());
        REQUIRE(decoded.ok());
        const auto& m = std::get<st::protocol::SyncChanged>(decoded.value().message);
        CHECK(m.root_id == kRootId);
        CHECK(m.generation == 0x01020304);
    }

    TEST_CASE("SYNC_BEGIN/ACK roundtrip") {
        const auto begin = decode_ok(st::protocol::SyncBegin{0x11223344, std::string(kRootId), 0});
        const auto& b = std::get<st::protocol::SyncBegin>(begin.message);
        CHECK(b.session_id == 0x11223344);
        CHECK(b.root_id == kRootId);
        CHECK(b.flags == 0);

        const auto ack = decode_ok(st::protocol::SyncBeginAck{
            0x11223344, std::string(kRootId), st::protocol::sync::begin_result::Denied, 9});
        const auto& a = std::get<st::protocol::SyncBeginAck>(ack.message);
        CHECK(a.result == st::protocol::sync::begin_result::Denied);
        CHECK(a.generation == 9);
    }

    TEST_CASE("SYNC_MANIFEST pagination roundtrip") {
        const auto manifest = decode_ok(st::protocol::SyncManifest{
            7,
            3,
            2,
            3,
            true,
            false,
            true,
            {
                {"docs/计划.md", false, 1234, 1700000000123},
                {"photos", true, 0, 0},
                {"中文/长文件名-0123456789.txt", false, 0, 0},
            },
        });
        const auto& m = std::get<st::protocol::SyncManifest>(manifest.message);
        CHECK(m.session_id == 7);
        CHECK(m.generation == 3);
        CHECK(m.seq == 2);
        CHECK(m.total == 3);
        CHECK(m.fin);
        CHECK(!m.truncated);
        CHECK(m.case_collision);
        REQUIRE(m.entries.size() == 3);
        CHECK(m.entries[0].path == "docs/计划.md");
        CHECK(m.entries[0].size == 1234);
        CHECK(m.entries[1].is_dir);
    }

    TEST_CASE("SYNC_HASH request/response roundtrip") {
        const auto req = decode_ok(st::protocol::SyncHashReq{
            1, 9, {"a.txt", "目录/b.bin"}});
        const auto& q = std::get<st::protocol::SyncHashReq>(req.message);
        REQUIRE(q.paths.size() == 2);
        CHECK(q.paths[1] == "目录/b.bin");

        const auto resp = decode_ok(st::protocol::SyncHash{
            1, 9, {{"a.txt", sha()}, {"目录/b.bin", {}}}});
        const auto& h = std::get<st::protocol::SyncHash>(resp.message);
        REQUIRE(h.items.size() == 2);
        CHECK(h.items[0].sha256 == sha());
    }

    TEST_CASE("SYNC_MKDIR/DELETE/OP_RESULT roundtrip") {
        const std::vector<std::string> paths{"a", "a/b", "a/b/c"};
        const auto mkdir = decode_ok(st::protocol::SyncMkdir{1, 2, paths});
        CHECK(std::get<st::protocol::SyncMkdir>(mkdir.message).paths.size() == 3);
        const auto del = decode_ok(st::protocol::SyncDelete{1, 3, paths});
        CHECK(std::get<st::protocol::SyncDelete>(del.message).req_id == 3);

        const auto result = decode_ok(st::protocol::SyncOpResult{
            1, 3, st::protocol::sync::op::Delete, st::protocol::sync::op_result::Changed, 2});
        const auto& r = std::get<st::protocol::SyncOpResult>(result.message);
        CHECK(r.op == st::protocol::sync::op::Delete);
        CHECK(r.result == st::protocol::sync::op_result::Changed);
        CHECK(r.failed == 2);
    }

    TEST_CASE("SYNC_PULL/PUSH/FILE roundtrip") {
        const auto pull_req = decode_ok(st::protocol::SyncPullReq{
            1, 0x10203040, "a/b.txt", 99, 123456789});
        const auto& pr = std::get<st::protocol::SyncPullReq>(pull_req.message);
        CHECK(pr.path == "a/b.txt");
        CHECK(pr.expected_size == 99);
        CHECK(pr.expected_mtime_ms == 123456789);

        const auto pull_begin = decode_ok(st::protocol::SyncPullBegin{
            1, 0x10203040, "a/b.txt", 99, 123456789, sha(), 0});
        const auto& pb = std::get<st::protocol::SyncPullBegin>(pull_begin.message);
        CHECK(pb.sha256 == sha());
        CHECK(pb.offset == 0);

        const auto push = decode_ok(st::protocol::SyncPushBegin{
            1, 8, "目录/文件.bin", 42, 1000, sha(), 0});
        const auto& pu = std::get<st::protocol::SyncPushBegin>(push.message);
        CHECK(pu.size == 42);
        CHECK(pu.flags == 0);

        const auto accept = decode_ok(st::protocol::SyncFileAccept{
            1, 8, st::protocol::sync::file_accept::Changed});
        CHECK(std::get<st::protocol::SyncFileAccept>(accept.message).result ==
              st::protocol::sync::file_accept::Changed);

        const auto result = decode_ok(st::protocol::SyncFileResult{
            1, 8, st::protocol::sync::file_result::HashMismatch, "SHA 不符"});
        const auto& fr = std::get<st::protocol::SyncFileResult>(result.message);
        CHECK(fr.result == st::protocol::sync::file_result::HashMismatch);
        CHECK(fr.detail == "SHA 不符");
    }

    TEST_CASE("SYNC_FILE_DATA roundtrip with FIN and max chunk") {
        Bytes data(st::protocol::sync::MaxFileChunkBytes, 7);
        const auto decoded = decode_ok(st::protocol::SyncFileData{
            1, 0x10203040, 0, false, data});
        const auto& d = std::get<st::protocol::SyncFileData>(decoded.message);
        CHECK(!d.fin);
        CHECK(d.offset == 0);
        CHECK(d.data == data);

        const auto zero = decode_ok(st::protocol::SyncFileData{
            1, 0x10203040, 4079, true, {}});
        const auto& z = std::get<st::protocol::SyncFileData>(zero.message);
        CHECK(z.fin);
        CHECK(z.offset == 4079);
        CHECK(z.data.empty());
    }

    TEST_CASE("SYNC_END and CANCEL roundtrip") {
        const auto end = decode_ok(st::protocol::SyncEnd{
            1, st::protocol::sync::end_result::Done, 1, 2, 3, 4, 5});
        const auto& e = std::get<st::protocol::SyncEnd>(end.message);
        CHECK(e.added == 1);
        CHECK(e.updated == 2);
        CHECK(e.deleted == 3);
        CHECK(e.conflicts == 4);
        CHECK(e.failed == 5);

        const auto cancel = decode_ok(st::protocol::SyncCancel{1});
        CHECK(std::get<st::protocol::SyncCancel>(cancel.message).session_id == 1);
    }

    TEST_CASE("SYNC path validation") {
        CHECK_FALSE(st::protocol::encode(st::protocol::SyncMkdir{1, 1, {""}}, 0).ok());
        CHECK_FALSE(st::protocol::encode(st::protocol::SyncMkdir{1, 1, {"/abs"}}, 0).ok());
        CHECK_FALSE(st::protocol::encode(st::protocol::SyncMkdir{1, 1, {"../x"}}, 0).ok());
        CHECK_FALSE(st::protocol::encode(st::protocol::SyncMkdir{1, 1, {"a//b"}}, 0).ok());
    }

    TEST_CASE("SYNC reserved flags rejected on decode") {
        auto encoded = st::protocol::encode(
            st::protocol::SyncFileData{1, 1, 0, true, {0x42}}, 0);
        REQUIRE(encoded.ok());
        encoded.value()[4 + 16] = 0x02;  // flags byte
        CHECK_FALSE(st::protocol::decode(encoded.value()).ok());

        auto accept = st::protocol::encode(
            st::protocol::SyncFileAccept{1, 1, st::protocol::sync::file_accept::Ok}, 0);
        REQUIRE(accept.ok());
        accept.value()[4 + 8] = 5;
        CHECK_FALSE(st::protocol::decode(accept.value()).ok());
    }

    TEST_CASE("FOLDER_SYNC root sync flags roundtrip") {
        st::protocol::FolderRootInfo root;
        root.id = std::string(kRootId);
        root.available = true;
        root.writable = true;
        root.sync_ready = true;
        root.name = "共享";
        root.path = "D:/share";
        root.item_count = 3;
        const auto decoded = decode_ok(st::protocol::FolderSync{{root}});
        const auto& r = std::get<st::protocol::FolderSync>(decoded.message).roots.at(0);
        CHECK(r.available);
        CHECK(r.writable);
        CHECK(r.sync_ready);
    }
}