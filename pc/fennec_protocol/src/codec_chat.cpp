#include "codec_detail.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fennec::protocol::codec_detail {

Bytes encode_msg_text(const MsgText& m) {
    if (m.id == 0) throw EncodeError("MSG_TEXT id must be non-zero");
    require_range(static_cast<int>(m.total), 1,
                  static_cast<int>(message::MaxTextBytes), "MSG_TEXT total");
    require_range(static_cast<int>(m.data.size()), 0,
                  static_cast<int>(message::MaxTextChunkBytes), "MSG_TEXT chunk");
    if (m.data.size() > m.total) throw EncodeError("MSG_TEXT chunk exceeds total");
    Writer w;
    w.u64(m.id);
    w.u64(m.sent_at_ms);
    w.u32(m.total);
    w.u8(m.fin ? message::FlagFin : 0x00);
    w.raw(m.data);
    return std::move(w).take();
}

Bytes encode_msg_delivered(const MsgDelivered& m) {
    require_range(static_cast<int>(m.ids.size()), 1,
                  static_cast<int>(message::MaxDeliveredPerFrame), "MSG_DELIVERED count");
    Writer w;
    w.u8(static_cast<std::uint8_t>(m.ids.size()));
    for (const auto id : m.ids) {
        if (id == 0) throw EncodeError("MSG_DELIVERED id must be non-zero");
        w.u64(id);
    }
    return std::move(w).take();
}

Bytes encode_msg_file_offer(const MsgFileOffer& m) {
    require_range(static_cast<int>(m.name.size()), 1,
                  static_cast<int>(attachment::MaxNameBytes), "MSG_FILE_OFFER name");
    require_range(static_cast<int>(m.caption.size()), 0,
                  static_cast<int>(attachment::MaxCaptionBytes),
                  "MSG_FILE_OFFER caption");
    require_range(static_cast<int>(m.purpose), attachment::purpose::Chat,
                  attachment::purpose::FolderDownload, "MSG_FILE_OFFER purpose");
    if (m.size < 0) throw EncodeError("MSG_FILE_OFFER size must not be negative");
    Writer w;
    w.u64(m.message_id);
    w.u32(m.transfer_id);
    w.u64(m.sent_at_ms);
    w.u8(m.purpose);
    w.u8(static_cast<std::uint8_t>(m.name.size()));
    w.str(m.name);
    w.u64(static_cast<std::uint64_t>(m.size));
    w.raw(m.sha256);
    w.u8(static_cast<std::uint8_t>(m.caption.size()));
    w.str(m.caption);
    return std::move(w).take();
}

Bytes encode_msg_file_accept(const MsgFileAccept& m) {
    require_range(static_cast<int>(m.result), attachment::accept_result::Accepted,
                  attachment::accept_result::Busy, "MSG_FILE_ACCEPT result");
    Writer w;
    w.u32(m.transfer_id);
    w.u8(m.result);
    return std::move(w).take();
}

Bytes encode_msg_file_data(const MsgFileData& m) {
    require_range(static_cast<int>(m.data.size()), 1,
                  static_cast<int>(attachment::MaxChunkDataBytes), "MSG_FILE_DATA chunk");
    Writer w;
    w.u32(m.transfer_id);
    w.raw(m.data);
    return std::move(w).take();
}

Bytes encode_msg_file_cancel(const MsgFileCancel& m) {
    require_range(static_cast<int>(m.reason), attachment::cancel_reason::UserCancel,
                  attachment::cancel_reason::Timeout, "MSG_FILE_CANCEL reason");
    Writer w;
    w.u32(m.transfer_id);
    w.u8(m.reason);
    return std::move(w).take();
}

Bytes encode_msg_file_result(const MsgFileResult& m) {
    require_range(static_cast<int>(m.result), attachment::result::Ok,
                  attachment::result::SizeMismatch, "MSG_FILE_RESULT result");
    Writer w;
    w.u32(m.transfer_id);
    w.u8(m.result);
    return std::move(w).take();
}

Bytes encode_msg_typing(const MsgTyping& m) {
    return Bytes{m.typing ? std::uint8_t{1} : std::uint8_t{0}};
}

MsgText decode_msg_text(Reader& r) {
    constexpr std::size_t kFixed = 8 + 8 + 4 + 1;
    if (r.remaining() < kFixed) throw DecodeError("MSG_TEXT too short");
    MsgText m;
    m.id = r.u64();
    if (m.id == 0) throw DecodeError("MSG_TEXT id must be non-zero");
    m.sent_at_ms = r.u64();
    m.total = r.u32();
    if (m.total < 1 || m.total > message::MaxTextBytes) {
        throw DecodeError("MSG_TEXT total out of range");
    }
    const auto flags = r.u8();
    m.fin = (flags & message::FlagFin) != 0;
    m.data = decode_rest(r);
    if (m.data.size() > message::MaxTextChunkBytes) {
        throw DecodeError("MSG_TEXT chunk too large");
    }
    if (m.data.size() > m.total) throw DecodeError("MSG_TEXT chunk exceeds total");
    return m;
}

MsgDelivered decode_msg_delivered(Reader& r) {
    if (r.remaining() < 1) throw DecodeError("MSG_DELIVERED missing count");
    const auto count = r.u8();
    if (count < 1 || count > message::MaxDeliveredPerFrame) {
        throw DecodeError("MSG_DELIVERED count out of range");
    }
    if (r.remaining() != static_cast<std::size_t>(count) * 8) {
        throw DecodeError("MSG_DELIVERED length mismatch");
    }
    MsgDelivered m;
    m.ids.reserve(count);
    for (std::uint8_t i = 0; i < count; ++i) {
        const auto id = r.u64();
        if (id == 0) throw DecodeError("MSG_DELIVERED id must be non-zero");
        m.ids.push_back(id);
    }
    return m;
}

MsgFileOffer decode_msg_file_offer(Reader& r) {
    constexpr std::size_t kMinFixed = 8 + 4 + 8 + 1 + 1 + 8 + attachment::Sha256Bytes + 1;
    if (r.remaining() < kMinFixed) throw DecodeError("MSG_FILE_OFFER too short");
    MsgFileOffer m;
    m.message_id = r.u64();
    m.transfer_id = r.u32();
    m.sent_at_ms = r.u64();
    m.purpose = r.u8();
    if (m.purpose < attachment::purpose::Chat ||
        m.purpose > attachment::purpose::FolderDownload) {
        throw DecodeError("MSG_FILE_OFFER purpose out of range");
    }
    const auto name_len = r.u8();
    if (name_len == 0) throw DecodeError("MSG_FILE_OFFER nameLen out of range");
    if (r.remaining() < static_cast<std::size_t>(name_len) + 8 +
                            attachment::Sha256Bytes + 1) {
        throw DecodeError("MSG_FILE_OFFER name truncated");
    }
    m.name = r.str(name_len);
    const auto size = r.u64();
    if (size > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        throw DecodeError("MSG_FILE_OFFER size exceeds int64");
    }
    m.size = static_cast<std::int64_t>(size);
    const auto sha = r.take(attachment::Sha256Bytes);
    std::copy(sha.begin(), sha.end(), m.sha256.begin());
    const auto caption_len = r.u8();
    if (r.remaining() != caption_len) throw DecodeError("MSG_FILE_OFFER length mismatch");
    m.caption = r.str(caption_len);
    return m;
}

MsgFileAccept decode_msg_file_accept(Reader& r) {
    r.expect_size(5, "MSG_FILE_ACCEPT");
    MsgFileAccept m{r.u32(), r.u8()};
    if (m.result > attachment::accept_result::Busy) {
        throw DecodeError("MSG_FILE_ACCEPT result out of range");
    }
    return m;
}

MsgFileData decode_msg_file_data(Reader& r) {
    if (r.remaining() < 5) throw DecodeError("MSG_FILE_DATA missing tid");
    MsgFileData m;
    m.transfer_id = r.u32();
    m.data = decode_rest(r);
    if (m.data.size() > attachment::MaxChunkDataBytes) {
        throw DecodeError("MSG_FILE_DATA chunk too large");
    }
    return m;
}

MsgFileCancel decode_msg_file_cancel(Reader& r) {
    r.expect_size(5, "MSG_FILE_CANCEL");
    MsgFileCancel m{r.u32(), r.u8()};
    if (m.reason > attachment::cancel_reason::Timeout) {
        throw DecodeError("MSG_FILE_CANCEL reason out of range");
    }
    return m;
}

MsgFileResult decode_msg_file_result(Reader& r) {
    r.expect_size(5, "MSG_FILE_RESULT");
    MsgFileResult m{r.u32(), r.u8()};
    if (m.result > attachment::result::SizeMismatch) {
        throw DecodeError("MSG_FILE_RESULT result out of range");
    }
    return m;
}

MsgTyping decode_msg_typing(Reader& r) {
    r.expect_size(1, "MSG_TYPING");
    const auto typing = r.u8();
    if (typing > 1) throw DecodeError("MSG_TYPING value must be 0/1");
    return MsgTyping{typing == 1};
}


}  // namespace fennec::protocol::codec_detail
