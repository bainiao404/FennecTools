#include "doctest/doctest.h"

#include <QByteArray>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "st/protocol/codec.h"
#include "st/protocol/constants.h"
#include "st/protocol/frame_reader.h"
#include "st/protocol/text_splitter.h"

#ifndef ST_VECTORS_PATH
#define ST_VECTORS_PATH "docs/protocol/test-vectors.json"
#endif

namespace {

using Bytes = std::vector<std::uint8_t>;

struct Vector {
    std::string name;
    Bytes bytes;
};

Bytes from_hex(const char* hex) {
    const QByteArray raw = QByteArray::fromHex(QByteArray(hex));
    return Bytes(reinterpret_cast<const std::uint8_t*>(raw.constData()),
                 reinterpret_cast<const std::uint8_t*>(raw.constData()) + raw.size());
}

std::vector<Vector> load_vectors() {
    QFile file(QString::fromUtf8(ST_VECTORS_PATH));
    REQUIRE_MESSAGE(file.exists(), "test-vectors.json not found at " << ST_VECTORS_PATH);
    REQUIRE_MESSAGE(file.open(QIODevice::ReadOnly), "cannot open test-vectors.json");

    QJsonParseError parse_error{};
    const auto doc = QJsonDocument::fromJson(file.readAll(), &parse_error);
    REQUIRE_MESSAGE(parse_error.error == QJsonParseError::NoError,
                    "test-vectors.json parse error: " << parse_error.errorString().toStdString());
    REQUIRE(doc.isObject());

    const auto array = doc.object().value(QStringLiteral("vectors")).toArray();
    REQUIRE(!array.isEmpty());

    std::vector<Vector> out;
    out.reserve(static_cast<std::size_t>(array.size()));
    for (const QJsonValue value : array) {
        const auto obj = value.toObject();
        const auto name = obj.value(QStringLiteral("name")).toString();
        const auto hex = obj.value(QStringLiteral("hex")).toString();
        const auto raw = QByteArray::fromHex(hex.toLatin1());
        out.push_back(Vector{
            name.toStdString(),
            Bytes(reinterpret_cast<const std::uint8_t*>(raw.constData()),
                  reinterpret_cast<const std::uint8_t*>(raw.constData()) + raw.size()),
        });
    }
    return out;
}

std::string hex_of(const Bytes& bytes) {
    return st::protocol::bytes_to_hex(bytes);
}

}  // namespace

TEST_SUITE("protocol") {
    TEST_CASE("all vectors: decode then re-encode is byte-identical") {
        const auto vectors = load_vectors();
        CHECK(vectors.size() == 78);

        for (const auto& vector : vectors) {
            CAPTURE(vector.name);
            const auto frame = st::protocol::decode(vector.bytes);
            if (!frame.ok()) {
                CHECK_MESSAGE(false, "decode failed: " << frame.error()
                                                       << " hex=" << hex_of(vector.bytes));
                continue;
            }
            const auto encoded = st::protocol::encode(frame.value().message, frame.value().seq);
            if (!encoded.ok()) {
                CHECK_MESSAGE(false, "encode failed: " << encoded.error());
                continue;
            }
            CHECK_MESSAGE(encoded.value() == vector.bytes,
                          "re-encoded bytes differ; got " << hex_of(encoded.value()));
        }
    }

    TEST_CASE("HELLO fields") {
        const auto result = st::protocol::decode(from_hex(
            "1800010101000F0000001153696D706C65546F7563682E4167656E74"));
        REQUIRE(result.ok());
        const auto& hello = std::get<st::protocol::Hello>(result.value().message);
        CHECK(hello.version == 1);
        CHECK(hello.caps == 0x0F);
        CHECK(hello.name == "SimpleTouch.Agent");
        CHECK(result.value().seq == 0x01);
    }

    TEST_CASE("MOUSE_MOVE negative delta") {
        const auto result = st::protocol::decode(from_hex("040010040F00E2FF"));
        REQUIRE(result.ok());
        const auto& move = std::get<st::protocol::MouseMove>(result.value().message);
        CHECK(move.dx == 15);
        CHECK(move.dy == -30);
    }

    TEST_CASE("TEXT Chinese final fragment") {
        const auto result = st::protocol::decode(from_hex("0700210801E4BDA0E5A5BD"));
        REQUIRE(result.ok());
        const auto& text = std::get<st::protocol::Text>(result.value().message);
        CHECK(text.fin);
        CHECK(std::string(text.data.begin(), text.data.end()) == "你好");
    }

    TEST_CASE("CLIPBOARD_SET Chinese content") {
        const auto result = st::protocol::decode(from_hex("0A00300C01E589AAE8B4B4E69DBF"));
        REQUIRE(result.ok());
        const auto& clip = std::get<st::protocol::ClipboardSet>(result.value().message);
        CHECK(clip.fin);
        CHECK(std::string(clip.data.begin(), clip.data.end()) == "剪贴板");
    }

    TEST_CASE("LAN_INFO listening and unavailable") {
        const auto ready = st::protocol::decode(from_hex(
            "2600513003CDBA00112233445566778899AABBCCDDEEFF094445534B544F502D5802C0A8010A0A000005"));
        REQUIRE(ready.ok());
        const auto& info = std::get<st::protocol::LanInfo>(ready.value().message);
        CHECK(info.flags == 0x03);
        CHECK(info.port == 47821);
        CHECK(info.pc_id == "00112233445566778899aabbccddeeff");
        CHECK(info.name == "DESKTOP-X");
        REQUIRE(info.addresses.size() == 2);
        CHECK(info.addresses[0] == "192.168.1.10");
        CHECK(info.addresses[1] == "10.0.0.5");

        const auto unavailable = st::protocol::decode(from_hex(
            "1E00513100000000112233445566778899AABBCCDDEEFF094445534B544F502D5800"));
        REQUIRE(unavailable.ok());
        const auto& off = std::get<st::protocol::LanInfo>(unavailable.value().message);
        CHECK(off.flags == 0);
        CHECK(off.port == 0);
        CHECK(off.addresses.empty());
    }

    TEST_CASE("unknown type decodes as Unknown and re-encodes") {
        const auto bytes = from_hex("01007F012A");
        const auto result = st::protocol::decode(bytes);
        REQUIRE(result.ok());
        const auto& unknown = std::get<st::protocol::Unknown>(result.value().message);
        CHECK(unknown.type == 0x7F);
        REQUIRE(unknown.payload.size() == 1);
        CHECK(unknown.payload[0] == 0x2A);
        const auto encoded = st::protocol::encode(result.value().message, result.value().seq);
        REQUIRE(encoded.ok());
        CHECK(encoded.value() == bytes);
    }

    TEST_CASE("HOTKEY_KEYS two-step fields") {
        const auto result = st::protocol::decode(from_hex("050023110201530150"));
        REQUIRE(result.ok());
        const auto& keys = std::get<st::protocol::HotkeyKeys>(result.value().message);
        REQUIRE(keys.steps.size() == 2);
        CHECK(keys.steps[0].mods == 0x01);
        CHECK(keys.steps[0].vk == 0x53);
        CHECK(keys.steps[1].mods == 0x01);
        CHECK(keys.steps[1].vk == 0x50);
    }

    TEST_CASE("GAMEPAD_TAP full value range round-trips") {
        for (std::uint8_t button = st::protocol::gamepad_button::Min;
             button <= st::protocol::gamepad_button::Max; ++button) {
            const auto encoded =
                st::protocol::encode(st::protocol::GamepadTap{button}, 0x2A);
            REQUIRE(encoded.ok());
            const auto decoded = st::protocol::decode(encoded.value());
            REQUIRE(decoded.ok());
            const auto& tap = std::get<st::protocol::GamepadTap>(decoded.value().message);
            CHECK(tap.button == button);
            CHECK(decoded.value().seq == 0x2A);
        }
    }

    TEST_CASE("TASKBAR_SYNC vector fields") {
        const auto result = st::protocol::decode(from_hex(
            "4400272a020402010000000000020123456789abcdef0123456789abcdef074e6f7465706164"
            "0502010000000000010123456789abcdef0123456789abcdef084578706c6f726572"));
        REQUIRE(result.ok());
        const auto& sync = std::get<st::protocol::TaskbarSync>(result.value().message);
        REQUIRE(sync.items.size() == 2);
        CHECK(sync.items[0].id == 0x00010204);
        CHECK(sync.items[0].state == st::protocol::taskbar::item_state::Foreground);
        CHECK(sync.items[0].title == "Notepad");
        CHECK(sync.items[1].title == "Explorer");
    }

    TEST_CASE("CLIPBOARD_IMAGE/Paste vectors") {
        const auto image = st::protocol::decode(
            from_hex("11003B3A01000000080000000189504E470D0A1A0A"));
        REQUIRE(image.ok());
        const auto& img = std::get<st::protocol::ClipboardImage>(image.value().message);
        CHECK(img.id == 1);
        CHECK(img.total == 8);
        CHECK(img.fin);
        REQUIRE(img.data.size() == 8);

        const auto paste = st::protocol::decode(
            from_hex("10003D2B01000000010600000001E4BDA0E5A5BD"));
        REQUIRE(paste.ok());
        const auto& p = std::get<st::protocol::ClipboardPaste>(paste.value().message);
        CHECK(p.id == 1);
        CHECK(p.kind == st::protocol::clipboard_paste::KindText);
        CHECK(p.total == 6);
        CHECK(p.fin);
        CHECK(std::string(p.data.begin(), p.data.end()) == "你好");
    }

    TEST_CASE("FOLDER_LIST vector fields") {
        const auto result = st::protocol::decode(from_hex(
            "610048330100000102030405060708090A0B0C0D0E0F000002000200000003737263"
            "01000000000000000000F1536500000000000000000000000000000000086C6F676F2E706E67"
            "0640E201000000000064F15365A0A1A2A3A4A5A6A7A8A9AAABACADAEAF"));
        REQUIRE(result.ok());
        const auto& list = std::get<st::protocol::FolderList>(result.value().message);
        CHECK(list.req_id == 1);
        CHECK(list.total == 2);
        CHECK(list.result == 0);
        REQUIRE(list.entries.size() == 2);
        CHECK(list.entries[0].name == "src");
        CHECK(list.entries[0].flags == st::protocol::folder::EntryFlagDir);
        CHECK(list.entries[1].name == "logo.png");
        CHECK(list.entries[1].size == 123456);
        CHECK(list.entries[1].mtime == 1700000100);
    }
}

TEST_SUITE("negative") {
    TEST_CASE("truncated frame is rejected") {
        CHECK(!st::protocol::decode(from_hex("080040")).ok());
    }

    TEST_CASE("payload over 4096 is rejected") {
        Bytes bytes = {0x01, 0x10, 0x7F, 0x00};  // len=0x1001
        CHECK(!st::protocol::decode(bytes).ok());
    }

    TEST_CASE("HOTKEY_KEYS count 0 and >8 are rejected") {
        CHECK(!st::protocol::decode(from_hex("0100231000")).ok());
        Bytes step9(1 + 9 * 2, 0);
        step9[0] = 9;
        Bytes frame = {0x13, 0x00, 0x23, 0x01};
        frame.insert(frame.end(), step9.begin(), step9.end());
        CHECK(!st::protocol::decode(frame).ok());
    }

    TEST_CASE("LAN_INFO listening without address is rejected") {
        const auto payload = from_hex(
            "01CDBA00112233445566778899AABBCCDDEEFF014100");
        Bytes frame = {static_cast<std::uint8_t>(payload.size() & 0xFF),
                       static_cast<std::uint8_t>(payload.size() >> 8), 0x51, 0x01};
        frame.insert(frame.end(), payload.begin(), payload.end());
        CHECK(!st::protocol::decode(frame).ok());
    }

    TEST_CASE("invalid enum and reserved bits are rejected") {
        CHECK(!st::protocol::decode(from_hex("0100240100")).ok());  // GAMEPAD button 0
        CHECK(!st::protocol::decode(from_hex("0100240211")).ok());  // GAMEPAD button 0x11
        CHECK(!st::protocol::decode(from_hex("020025180102")).ok());  // down=2
        CHECK(!st::protocol::decode(from_hex("05003C100100000005")).ok());  // ACK=5
    }
}

TEST_SUITE("text splitter") {
    TEST_CASE("short text is one frame") {
        const std::string text = "你好 SimpleTouch";
        const auto frames = st::protocol::split_text(text);
        REQUIRE(frames.size() == 1);
        CHECK(std::string(frames[0].begin(), frames[0].end()) == text);
    }

    TEST_CASE("Chinese long text never cuts a code point") {
        std::string text;
        for (int i = 0; i < 10; ++i) text += "剪贴板同步测试";
        const auto frames = st::protocol::split_text(text, 16);
        REQUIRE(frames.size() > 1);
        std::string joined;
        for (const auto& frame : frames) {
            CHECK(frame.size() <= 15);
            REQUIRE(!frame.empty());
            CHECK((frame[0] & 0xC0) != 0x80);
            joined.append(frame.begin(), frame.end());
        }
        CHECK(joined == text);
    }

    TEST_CASE("emoji 4-byte code points stay intact") {
        std::string text;
        for (int i = 0; i < 3; ++i) text += "ab🚀cd🚀ef";
        const auto frames = st::protocol::split_text(text, 8);
        REQUIRE(frames.size() > 1);
        std::string joined;
        for (const auto& frame : frames) {
            REQUIRE(!frame.empty());
            CHECK((frame[0] & 0xC0) != 0x80);
            joined.append(frame.begin(), frame.end());
        }
        CHECK(joined == text);
    }

    TEST_CASE("cut exactly before a code point backs off") {
        const auto frames = st::protocol::split_text("aaa你", 5);
        REQUIRE(frames.size() == 2);
        CHECK(std::string(frames[0].begin(), frames[0].end()) == "aaa");
        CHECK(std::string(frames[1].begin(), frames[1].end()) == "你");
    }

    TEST_CASE("empty text yields one empty frame") {
        const auto frames = st::protocol::split_text("");
        REQUIRE(frames.size() == 1);
        CHECK(frames[0].empty());
    }
}

TEST_SUITE("frame reader") {
    TEST_CASE("partial header and payload wait for more bytes") {
        st::protocol::FrameReader reader;
        const auto bytes = from_hex("040010040F00E2FF");
        reader.append(std::span<const std::uint8_t>(bytes).first(2));
        auto first = reader.next();
        REQUIRE(first.ok());
        CHECK(!first.value().has_value());
        reader.append(std::span<const std::uint8_t>(bytes).subspan(2));
        auto second = reader.next();
        REQUIRE(second.ok());
        REQUIRE(second.value().has_value());
        CHECK(std::holds_alternative<st::protocol::MouseMove>(second.value()->message));
    }

    TEST_CASE("coalesced frames are consumed in order") {
        st::protocol::FrameReader reader;
        auto bytes = from_hex("040010040F00E2FF");
        const auto second = from_hex("020011050000");
        bytes.insert(bytes.end(), second.begin(), second.end());
        reader.append(bytes);
        const auto one = reader.next();
        REQUIRE(one.ok());
        REQUIRE(one.value().has_value());
        const auto two = reader.next();
        REQUIRE(two.ok());
        REQUIRE(two.value().has_value());
        CHECK(std::holds_alternative<st::protocol::MouseButton>(two.value()->message));
        const auto empty = reader.next();
        REQUIRE(empty.ok());
        CHECK(!empty.value().has_value());
    }

    TEST_CASE("oversized length is an error") {
        st::protocol::FrameReader reader;
        const Bytes header = {0x01, 0x10, 0x7F, 0x00};
        reader.append(header);
        const auto result = reader.next();
        CHECK(!result.ok());
    }
}