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

#include "fennec/protocol/codec.h"
#include "fennec/protocol/constants.h"
#include "fennec/protocol/frame_reader.h"
#include "fennec/protocol/text_splitter.h"

#ifndef FENNEC_VECTORS_PATH
#define FENNEC_VECTORS_PATH "docs/protocol/test-vectors.json"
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
    QFile file(QString::fromUtf8(FENNEC_VECTORS_PATH));
    REQUIRE_MESSAGE(file.exists(), "test-vectors.json not found at " << FENNEC_VECTORS_PATH);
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
    return fennec::protocol::bytes_to_hex(bytes);
}

}  // namespace

TEST_SUITE("protocol") {
    TEST_CASE("all vectors: decode then re-encode is byte-identical") {
        const auto vectors = load_vectors();
        CHECK(vectors.size() == 98);

        for (const auto& vector : vectors) {
            CAPTURE(vector.name);
            const auto frame = fennec::protocol::decode(vector.bytes);
            if (!frame.ok()) {
                CHECK_MESSAGE(false, "decode failed: " << frame.error()
                                                       << " hex=" << hex_of(vector.bytes));
                continue;
            }
            const auto encoded = fennec::protocol::encode(frame.value().message, frame.value().seq);
            if (!encoded.ok()) {
                CHECK_MESSAGE(false, "encode failed: " << encoded.error());
                continue;
            }
            CHECK_MESSAGE(encoded.value() == vector.bytes,
                          "re-encoded bytes differ; got " << hex_of(encoded.value()));
        }
    }

    TEST_CASE("HELLO fields") {
        const auto result = fennec::protocol::decode(from_hex(
            "1800010104000F0000001146656E6E6563546F6F6C732E4167656E74"));
        REQUIRE(result.ok());
        const auto& hello = std::get<fennec::protocol::Hello>(result.value().message);
        CHECK(hello.version == 4);
        CHECK(hello.caps == 0x0F);
        CHECK(hello.name == "FennecTools.Agent");
        CHECK(result.value().seq == 0x01);
    }

    TEST_CASE("MOUSE_MOVE negative delta") {
        const auto result = fennec::protocol::decode(from_hex("040010040F00E2FF"));
        REQUIRE(result.ok());
        const auto& move = std::get<fennec::protocol::MouseMove>(result.value().message);
        CHECK(move.dx == 15);
        CHECK(move.dy == -30);
    }

    TEST_CASE("TEXT Chinese final fragment") {
        const auto result = fennec::protocol::decode(from_hex("0700210801E4BDA0E5A5BD"));
        REQUIRE(result.ok());
        const auto& text = std::get<fennec::protocol::Text>(result.value().message);
        CHECK(text.fin);
        CHECK(std::string(text.data.begin(), text.data.end()) == "你好");
    }

    TEST_CASE("CLIPBOARD_SET Chinese content") {
        const auto result = fennec::protocol::decode(from_hex("0A00300C01E589AAE8B4B4E69DBF"));
        REQUIRE(result.ok());
        const auto& clip = std::get<fennec::protocol::ClipboardSet>(result.value().message);
        CHECK(clip.fin);
        CHECK(std::string(clip.data.begin(), clip.data.end()) == "剪贴板");
    }

    TEST_CASE("LAN_INFO listening and unavailable") {
        const auto ready = fennec::protocol::decode(from_hex(
            "2600513003CDBA00112233445566778899AABBCCDDEEFF094445534B544F502D5802C0A8010A0A000005"));
        REQUIRE(ready.ok());
        const auto& info = std::get<fennec::protocol::LanInfo>(ready.value().message);
        CHECK(info.flags == 0x03);
        CHECK(info.port == 47821);
        CHECK(info.pc_id == "00112233445566778899aabbccddeeff");
        CHECK(info.name == "DESKTOP-X");
        REQUIRE(info.addresses.size() == 2);
        CHECK(info.addresses[0] == "192.168.1.10");
        CHECK(info.addresses[1] == "10.0.0.5");

        const auto unavailable = fennec::protocol::decode(from_hex(
            "1E00513100000000112233445566778899AABBCCDDEEFF094445534B544F502D5800"));
        REQUIRE(unavailable.ok());
        const auto& off = std::get<fennec::protocol::LanInfo>(unavailable.value().message);
        CHECK(off.flags == 0);
        CHECK(off.port == 0);
        CHECK(off.addresses.empty());
    }

    TEST_CASE("unknown type decodes as Unknown and re-encodes") {
        const auto bytes = from_hex("01007F012A");
        const auto result = fennec::protocol::decode(bytes);
        REQUIRE(result.ok());
        const auto& unknown = std::get<fennec::protocol::Unknown>(result.value().message);
        CHECK(unknown.type == 0x7F);
        REQUIRE(unknown.payload.size() == 1);
        CHECK(unknown.payload[0] == 0x2A);
        const auto encoded = fennec::protocol::encode(result.value().message, result.value().seq);
        REQUIRE(encoded.ok());
        CHECK(encoded.value() == bytes);
    }

    TEST_CASE("HOTKEY_KEYS two-step fields") {
        const auto result = fennec::protocol::decode(from_hex("050023110201530150"));
        REQUIRE(result.ok());
        const auto& keys = std::get<fennec::protocol::HotkeyKeys>(result.value().message);
        REQUIRE(keys.steps.size() == 2);
        CHECK(keys.steps[0].mods == 0x01);
        CHECK(keys.steps[0].vk == 0x53);
        CHECK(keys.steps[1].mods == 0x01);
        CHECK(keys.steps[1].vk == 0x50);
    }

    TEST_CASE("GAMEPAD_TAP full value range round-trips") {
        for (std::uint8_t button = fennec::protocol::gamepad_button::Min;
             button <= fennec::protocol::gamepad_button::Max; ++button) {
            const auto encoded =
                fennec::protocol::encode(fennec::protocol::GamepadTap{button}, 0x2A);
            REQUIRE(encoded.ok());
            const auto decoded = fennec::protocol::decode(encoded.value());
            REQUIRE(decoded.ok());
            const auto& tap = std::get<fennec::protocol::GamepadTap>(decoded.value().message);
            CHECK(tap.button == button);
            CHECK(decoded.value().seq == 0x2A);
        }
    }

    TEST_CASE("TASKBAR_SYNC vector fields") {
        const auto result = fennec::protocol::decode(from_hex(
            "4400272a020402010000000000020123456789abcdef0123456789abcdef074e6f7465706164"
            "0502010000000000010123456789abcdef0123456789abcdef084578706c6f726572"));
        REQUIRE(result.ok());
        const auto& sync = std::get<fennec::protocol::TaskbarSync>(result.value().message);
        REQUIRE(sync.items.size() == 2);
        CHECK(sync.items[0].id == 0x00010204);
        CHECK(sync.items[0].state == fennec::protocol::taskbar::item_state::Foreground);
        CHECK(sync.items[0].title == "Notepad");
        CHECK(sync.items[1].title == "Explorer");
    }

    TEST_CASE("CLIPBOARD_IMAGE/Paste vectors") {
        const auto image = fennec::protocol::decode(
            from_hex("11003B3A01000000080000000189504E470D0A1A0A"));
        REQUIRE(image.ok());
        const auto& img = std::get<fennec::protocol::ClipboardImage>(image.value().message);
        CHECK(img.id == 1);
        CHECK(img.total == 8);
        CHECK(img.fin);
        REQUIRE(img.data.size() == 8);

        const auto paste = fennec::protocol::decode(
            from_hex("10003D2B01000000010600000001E4BDA0E5A5BD"));
        REQUIRE(paste.ok());
        const auto& p = std::get<fennec::protocol::ClipboardPaste>(paste.value().message);
        CHECK(p.id == 1);
        CHECK(p.kind == fennec::protocol::clipboard_paste::KindText);
        CHECK(p.total == 6);
        CHECK(p.fin);
        CHECK(std::string(p.data.begin(), p.data.end()) == "你好");
    }

    TEST_CASE("FOLDER_LIST vector fields") {
        const auto result = fennec::protocol::decode(from_hex(
            "610048330100000102030405060708090A0B0C0D0E0F000002000200000003737263"
            "01000000000000000000F1536500000000000000000000000000000000086C6F676F2E706E67"
            "0640E201000000000064F15365A0A1A2A3A4A5A6A7A8A9AAABACADAEAF"));
        REQUIRE(result.ok());
        const auto& list = std::get<fennec::protocol::FolderList>(result.value().message);
        CHECK(list.req_id == 1);
        CHECK(list.total == 2);
        CHECK(list.result == 0);
        REQUIRE(list.entries.size() == 2);
        CHECK(list.entries[0].name == "src");
        CHECK(list.entries[0].flags == fennec::protocol::folder::EntryFlagDir);
        CHECK(list.entries[1].name == "logo.png");
        CHECK(list.entries[1].size == 123456);
        CHECK(list.entries[1].mtime == 1700000100);
    }
}

TEST_SUITE("negative") {
    TEST_CASE("truncated frame is rejected") {
        CHECK(!fennec::protocol::decode(from_hex("080040")).ok());
    }

    TEST_CASE("payload over 4096 is rejected") {
        Bytes bytes = {0x01, 0x10, 0x7F, 0x00};  // len=0x1001
        CHECK(!fennec::protocol::decode(bytes).ok());
    }

    TEST_CASE("HOTKEY_KEYS count 0 and >8 are rejected") {
        CHECK(!fennec::protocol::decode(from_hex("0100231000")).ok());
        Bytes step9(1 + 9 * 2, 0);
        step9[0] = 9;
        Bytes frame = {0x13, 0x00, 0x23, 0x01};
        frame.insert(frame.end(), step9.begin(), step9.end());
        CHECK(!fennec::protocol::decode(frame).ok());
    }

    TEST_CASE("LAN_INFO listening without address is rejected") {
        const auto payload = from_hex(
            "01CDBA00112233445566778899AABBCCDDEEFF014100");
        Bytes frame = {static_cast<std::uint8_t>(payload.size() & 0xFF),
                       static_cast<std::uint8_t>(payload.size() >> 8), 0x51, 0x01};
        frame.insert(frame.end(), payload.begin(), payload.end());
        CHECK(!fennec::protocol::decode(frame).ok());
    }

    TEST_CASE("invalid enum and reserved bits are rejected") {
        CHECK(!fennec::protocol::decode(from_hex("0100240100")).ok());  // GAMEPAD button 0
        CHECK(!fennec::protocol::decode(from_hex("0100240211")).ok());  // GAMEPAD button 0x11
        CHECK(!fennec::protocol::decode(from_hex("020025180102")).ok());  // down=2
        CHECK(!fennec::protocol::decode(from_hex("05003C100100000005")).ok());  // ACK=5
    }
}

TEST_SUITE("message center codec") {
    TEST_CASE("MSG_TEXT roundtrip keeps id, timestamps, total, FIN and UTF-8") {
        fennec::protocol::MsgText text;
        text.id = 0x1234567890ABCDEFULL;
        text.sent_at_ms = 1700000000123ULL;
        text.total = 7;
        text.fin = true;
        const QByteArray data = QStringLiteral("你好").toUtf8();
        text.data.assign(reinterpret_cast<const std::uint8_t*>(data.constData()),
                         reinterpret_cast<const std::uint8_t*>(data.constData() +
                                                              data.size()));
        const auto encoded = fennec::protocol::encode(text, 7);
        REQUIRE(encoded.ok());
        const auto decoded = fennec::protocol::decode(encoded.value());
        REQUIRE(decoded.ok());
        CHECK(decoded.value().seq == 7);
        const auto& back = std::get<fennec::protocol::MsgText>(decoded.value().message);
        CHECK(back.id == text.id);
        CHECK(back.sent_at_ms == text.sent_at_ms);
        CHECK(back.total == text.total);
        CHECK(back.fin);
        CHECK(back.data == text.data);
        CHECK(fennec::protocol::type_of(text) == 0x60);
    }

    TEST_CASE("MSG_TEXT rejects zero id, bad total and oversized chunks") {
        fennec::protocol::MsgText text;
        text.id = 1;
        text.sent_at_ms = 1;
        text.total = 4;
        text.data = {1, 2, 3, 4};
        REQUIRE(fennec::protocol::encode(text, 0).ok());
        text.id = 0;
        CHECK(!fennec::protocol::encode(text, 0).ok());
        text.id = 1;
        text.total = 0;
        CHECK(!fennec::protocol::encode(text, 0).ok());
        text.total = 16385;
        CHECK(!fennec::protocol::encode(text, 0).ok());
        text.total = 5000;
        text.data.assign(4071, 0x41);
        CHECK(!fennec::protocol::encode(text, 0).ok());
        text.data.assign(4070, 0x41);
        CHECK(fennec::protocol::encode(text, 0).ok());
    }

    TEST_CASE("MSG_DELIVERED batches up to 32 ids") {
        fennec::protocol::MsgDelivered delivered;
        delivered.ids = {1, 2, 0xFFFFFFFFFFFFFFFFULL};
        const auto encoded = fennec::protocol::encode(delivered, 1);
        REQUIRE(encoded.ok());
        const auto decoded = fennec::protocol::decode(encoded.value());
        REQUIRE(decoded.ok());
        CHECK(std::get<fennec::protocol::MsgDelivered>(decoded.value().message).ids ==
              delivered.ids);
        CHECK(fennec::protocol::type_of(delivered) == 0x61);

        delivered.ids.assign(0, 0);
        CHECK(!fennec::protocol::encode(delivered, 1).ok());
        delivered.ids.assign(33, 1);
        CHECK(!fennec::protocol::encode(delivered, 1).ok());
        delivered.ids.assign(32, 1);
        CHECK(fennec::protocol::encode(delivered, 1).ok());
    }

    TEST_CASE("MSG_FILE_OFFER roundtrip for chat and folder purposes") {
        fennec::protocol::MsgFileOffer offer;
        offer.message_id = 77;
        offer.transfer_id = 0xDEADBEEF;
        offer.sent_at_ms = 1700000000456ULL;
        offer.purpose = fennec::protocol::attachment::purpose::FolderDownload;
        offer.name = QStringLiteral("报告 2026.pdf").toStdString();
        offer.size = 123456;
        for (int i = 0; i < 32; ++i) offer.sha256[static_cast<std::size_t>(i)] = i;
        offer.caption = QStringLiteral("附件说明").toStdString();
        const auto encoded = fennec::protocol::encode(offer, 2);
        REQUIRE(encoded.ok());
        const auto decoded = fennec::protocol::decode(encoded.value());
        REQUIRE(decoded.ok());
        const auto& back = std::get<fennec::protocol::MsgFileOffer>(decoded.value().message);
        CHECK(back.message_id == offer.message_id);
        CHECK(back.transfer_id == offer.transfer_id);
        CHECK(back.sent_at_ms == offer.sent_at_ms);
        CHECK(back.purpose == offer.purpose);
        CHECK(back.name == offer.name);
        CHECK(back.size == offer.size);
        CHECK(back.sha256 == offer.sha256);
        CHECK(back.caption == offer.caption);
        CHECK(fennec::protocol::type_of(offer) == 0x62);

        offer.purpose = fennec::protocol::attachment::purpose::Chat;
        offer.caption.clear();
        const auto chat = fennec::protocol::encode(offer, 2);
        REQUIRE(chat.ok());
        const auto chat_back = fennec::protocol::decode(chat.value());
        REQUIRE(chat_back.ok());
        CHECK(std::get<fennec::protocol::MsgFileOffer>(chat_back.value().message).caption.empty());
    }

    TEST_CASE("MSG_FILE_OFFER rejects bad purpose and empty name") {
        fennec::protocol::MsgFileOffer offer;
        offer.transfer_id = 1;
        offer.purpose = 2;
        offer.name = "a.bin";
        offer.size = 1;
        CHECK(!fennec::protocol::encode(offer, 0).ok());
        offer.purpose = fennec::protocol::attachment::purpose::Chat;
        offer.name.clear();
        CHECK(!fennec::protocol::encode(offer, 0).ok());
        offer.name = std::string(256, 'a');
        CHECK(!fennec::protocol::encode(offer, 0).ok());
        offer.name = "a.bin";
        offer.size = -1;
        CHECK(!fennec::protocol::encode(offer, 0).ok());
    }

    TEST_CASE("MSG_FILE_* preserve u32 tid and validate enums") {
        fennec::protocol::MsgFileAccept accept{0x01020304, 2};
        const auto encoded_accept = fennec::protocol::encode(accept, 0);
        REQUIRE(encoded_accept.ok());
        const auto back_accept = fennec::protocol::decode(encoded_accept.value());
        REQUIRE(back_accept.ok());
        CHECK(std::get<fennec::protocol::MsgFileAccept>(back_accept.value().message).transfer_id ==
              0x01020304);
        CHECK(fennec::protocol::type_of(accept) == 0x63);
        CHECK(!fennec::protocol::encode(fennec::protocol::MsgFileAccept{1, 3}, 0).ok());

        fennec::protocol::MsgFileResult result{7, 4};
        const auto encoded_result = fennec::protocol::encode(result, 0);
        REQUIRE(encoded_result.ok());
        CHECK(fennec::protocol::decode(encoded_result.value()).ok());
        CHECK(fennec::protocol::type_of(result) == 0x66);
        CHECK(!fennec::protocol::encode(fennec::protocol::MsgFileResult{1, 5}, 0).ok());

        fennec::protocol::MsgFileCancel cancel{9, 3};
        const auto encoded_cancel = fennec::protocol::encode(cancel, 0);
        REQUIRE(encoded_cancel.ok());
        CHECK(fennec::protocol::decode(encoded_cancel.value()).ok());
        CHECK(fennec::protocol::type_of(cancel) == 0x65);
        CHECK(!fennec::protocol::encode(fennec::protocol::MsgFileCancel{1, 4}, 0).ok());
    }

    TEST_CASE("MSG_FILE_DATA chunk limit is 4092 bytes") {
        fennec::protocol::MsgFileData data;
        data.transfer_id = 0xAABBCCDD;
        data.data.assign(4092, 0x5A);
        const auto encoded = fennec::protocol::encode(data, 0);
        REQUIRE(encoded.ok());
        const auto decoded = fennec::protocol::decode(encoded.value());
        REQUIRE(decoded.ok());
        CHECK(std::get<fennec::protocol::MsgFileData>(decoded.value().message).data == data.data);
        CHECK(fennec::protocol::type_of(data) == 0x64);
        data.data.assign(4093, 0x5A);
        CHECK(!fennec::protocol::encode(data, 0).ok());
        data.data.clear();
        CHECK(!fennec::protocol::encode(data, 0).ok());
    }

    TEST_CASE("MSG_TYPING roundtrip and reserved value rejected") {
        const auto encoded = fennec::protocol::encode(fennec::protocol::MsgTyping{true}, 0);
        REQUIRE(encoded.ok());
        const auto decoded = fennec::protocol::decode(encoded.value());
        REQUIRE(decoded.ok());
        CHECK(std::get<fennec::protocol::MsgTyping>(decoded.value().message).typing);
        CHECK(fennec::protocol::type_of(fennec::protocol::MsgTyping{false}) == 0x67);
        CHECK(!fennec::protocol::decode(from_hex("01006702")).ok());
    }
}

TEST_SUITE("text splitter") {
    TEST_CASE("short text is one frame") {
        const std::string text = "你好 FennecTools";
        const auto frames = fennec::protocol::split_text(text);
        REQUIRE(frames.size() == 1);
        CHECK(std::string(frames[0].begin(), frames[0].end()) == text);
    }

    TEST_CASE("Chinese long text never cuts a code point") {
        std::string text;
        for (int i = 0; i < 10; ++i) text += "剪贴板同步测试";
        const auto frames = fennec::protocol::split_text(text, 16);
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
        const auto frames = fennec::protocol::split_text(text, 8);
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
        const auto frames = fennec::protocol::split_text("aaa你", 5);
        REQUIRE(frames.size() == 2);
        CHECK(std::string(frames[0].begin(), frames[0].end()) == "aaa");
        CHECK(std::string(frames[1].begin(), frames[1].end()) == "你");
    }

    TEST_CASE("empty text yields one empty frame") {
        const auto frames = fennec::protocol::split_text("");
        REQUIRE(frames.size() == 1);
        CHECK(frames[0].empty());
    }
}

TEST_SUITE("frame reader") {
    TEST_CASE("partial header and payload wait for more bytes") {
        fennec::protocol::FrameReader reader;
        const auto bytes = from_hex("040010040F00E2FF");
        reader.append(std::span<const std::uint8_t>(bytes).first(2));
        auto first = reader.next();
        REQUIRE(first.ok());
        CHECK(!first.value().has_value());
        reader.append(std::span<const std::uint8_t>(bytes).subspan(2));
        auto second = reader.next();
        REQUIRE(second.ok());
        REQUIRE(second.value().has_value());
        CHECK(std::holds_alternative<fennec::protocol::MouseMove>(second.value()->message));
    }

    TEST_CASE("coalesced frames are consumed in order") {
        fennec::protocol::FrameReader reader;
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
        CHECK(std::holds_alternative<fennec::protocol::MouseButton>(two.value()->message));
        const auto empty = reader.next();
        REQUIRE(empty.ok());
        CHECK(!empty.value().has_value());
    }

    TEST_CASE("oversized length is an error") {
        fennec::protocol::FrameReader reader;
        const Bytes header = {0x01, 0x10, 0x7F, 0x00};
        reader.append(header);
        const auto result = reader.next();
        CHECK(!result.ok());
    }
}