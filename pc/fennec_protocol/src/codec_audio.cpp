#include "codec_detail.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fennec::protocol::codec_detail {

Bytes encode_audio_req(const AudioReq& m) { return Bytes{m.on ? std::uint8_t{1} : std::uint8_t{0}}; }

Bytes encode_audio_cfg(const AudioCfg& m) {
    if (m.codec != audio::CodecAacLc) throw EncodeError("AUDIO_CFG codec must be AAC-LC=1");
    require_range(static_cast<int>(m.asc.size()), 1,
                  static_cast<int>(audio::MaxAscBytes), "AUDIO_CFG asc");
    if (m.sample_rate == 0) throw EncodeError("AUDIO_CFG sampleRate must be positive");
    require_range(m.channels, 1, 2, "AUDIO_CFG channels");
    Writer w;
    w.u8(m.codec);
    w.u32(m.sample_rate);
    w.u8(m.channels);
    w.u16(m.bitrate_kbps);
    w.u8(static_cast<std::uint8_t>(m.asc.size()));
    w.raw(m.asc);
    return std::move(w).take();
}

Bytes encode_audio_data(const AudioData& m) {
    require_range(static_cast<int>(m.data.size()), 1,
                  static_cast<int>(audio::MaxDataBytes), "AUDIO_DATA data");
    Writer w;
    w.u8(0x00);
    w.raw(m.data);
    return std::move(w).take();
}

Bytes encode_audio_stat(const AudioStat& m) {
    Writer w;
    w.u16(m.buffered_ms);
    w.u16(m.underrun_count);
    w.u16(m.dropped_frames);
    return std::move(w).take();
}

Bytes encode_audio_stop(const AudioStop& m) {
    Writer w;
    w.u8(m.reason);
    return std::move(w).take();
}

Bytes encode_mic_req(const MicReq& m) { return Bytes{m.on ? std::uint8_t{1} : std::uint8_t{0}}; }

Bytes encode_mic_cfg(const MicCfg& m) {
    if (m.codec != mic::CodecAacLc) throw EncodeError("MIC_CFG codec must be AAC-LC=1");
    require_range(static_cast<int>(m.asc.size()), 1, static_cast<int>(mic::MaxAscBytes),
                  "MIC_CFG asc");
    if (m.sample_rate == 0) throw EncodeError("MIC_CFG sampleRate must be positive");
    require_range(m.channels, 1, 2, "MIC_CFG channels");
    Writer w;
    w.u8(m.codec);
    w.u32(m.sample_rate);
    w.u8(m.channels);
    w.u16(m.bitrate_kbps);
    w.u8(static_cast<std::uint8_t>(m.asc.size()));
    w.raw(m.asc);
    return std::move(w).take();
}

Bytes encode_mic_data(const MicData& m) {
    require_range(static_cast<int>(m.data.size()), 1, static_cast<int>(mic::MaxDataBytes),
                  "MIC_DATA data");
    Writer w;
    w.u8(0x00);
    w.raw(m.data);
    return std::move(w).take();
}

Bytes encode_mic_stat(const MicStat& m) {
    Writer w;
    w.u16(m.buffered_ms);
    w.u16(m.underrun_count);
    w.u16(m.dropped_frames);
    return std::move(w).take();
}

Bytes encode_mic_stop(const MicStop& m) {
    Writer w;
    w.u8(m.reason);
    return std::move(w).take();
}

AudioReq decode_audio_req(Reader& r) {
    r.expect_size(1, "AUDIO_REQ");
    const auto on = r.u8();
    if (on > 1) throw DecodeError("AUDIO_REQ on must be 0/1");
    return AudioReq{on == 1};
}

AudioCfg decode_audio_cfg(Reader& r) {
    if (r.remaining() < 10) throw DecodeError("AUDIO_CFG too short");
    AudioCfg m;
    m.codec = r.u8();
    if (m.codec != audio::CodecAacLc) throw DecodeError("AUDIO_CFG codec must be AAC-LC=1");
    m.sample_rate = r.u32();
    m.channels = r.u8();
    m.bitrate_kbps = r.u16();
    const auto asc_len = r.u8();
    if (asc_len < 1 || asc_len > audio::MaxAscBytes) throw DecodeError("AUDIO_CFG ascLen out of range");
    if (r.remaining() != asc_len) throw DecodeError("AUDIO_CFG length mismatch");
    if (m.channels < 1 || m.channels > 2) throw DecodeError("AUDIO_CFG channels out of range");
    m.asc = decode_rest(r);
    return m;
}

AudioData decode_audio_data(Reader& r) {
    if (r.remaining() < 2) throw DecodeError("AUDIO_DATA too short");
    if (r.u8() != 0x00) throw DecodeError("AUDIO_DATA flags reserved bits set");
    return AudioData{decode_rest(r)};
}

AudioStat decode_audio_stat(Reader& r) {
    r.expect_size(6, "AUDIO_STAT");
    return AudioStat{r.u16(), r.u16(), r.u16()};
}

AudioStop decode_audio_stop(Reader& r) {
    r.expect_size(1, "AUDIO_STOP");
    return AudioStop{r.u8()};
}

MicReq decode_mic_req(Reader& r) {
    r.expect_size(1, "MIC_REQ");
    const auto on = r.u8();
    if (on > 1) throw DecodeError("MIC_REQ on must be 0/1");
    return MicReq{on == 1};
}

MicCfg decode_mic_cfg(Reader& r) {
    if (r.remaining() < 10) throw DecodeError("MIC_CFG too short");
    MicCfg m;
    m.codec = r.u8();
    if (m.codec != mic::CodecAacLc) throw DecodeError("MIC_CFG codec must be AAC-LC=1");
    m.sample_rate = r.u32();
    if (m.sample_rate == 0) throw DecodeError("MIC_CFG sampleRate must be positive");
    m.channels = r.u8();
    m.bitrate_kbps = r.u16();
    const auto asc_len = r.u8();
    if (asc_len < 1 || asc_len > mic::MaxAscBytes) throw DecodeError("MIC_CFG ascLen out of range");
    if (r.remaining() != asc_len) throw DecodeError("MIC_CFG length mismatch");
    if (m.channels < 1 || m.channels > 2) throw DecodeError("MIC_CFG channels out of range");
    m.asc = decode_rest(r);
    return m;
}

MicData decode_mic_data(Reader& r) {
    if (r.remaining() < 2) throw DecodeError("MIC_DATA too short");
    if (r.u8() != 0x00) throw DecodeError("MIC_DATA flags reserved bits set");
    return MicData{decode_rest(r)};
}

MicStat decode_mic_stat(Reader& r) {
    r.expect_size(6, "MIC_STAT");
    return MicStat{r.u16(), r.u16(), r.u16()};
}

MicStop decode_mic_stop(Reader& r) {
    r.expect_size(1, "MIC_STOP");
    return MicStop{r.u8()};
}


}  // namespace fennec::protocol::codec_detail
