// A2 probe (Phase-0 D9): MF AAC decode -> WASAPI render to CABLE Input, capture CABLE Output.
#pragma once

#include <QString>

namespace fennec::platform {

struct AudioDecodeProbeResult {
    bool ok = false;
    QString error;
    int decoded_frames = 0;
    qint64 decoded_samples = 0;  // per-channel frames
    double decoded_rms = 0.0;
    qint64 captured_frames = 0;
    double captured_rms = 0.0;
    double render_seconds = 0.0;
    QString render_endpoint;
    QString capture_endpoint;
};

// frames_path: a0.frames format [u32 LE length][AAC bytes]...
AudioDecodeProbeResult run_audio_decode_a2(const QString& frames_path, const QString& asc_hex,
                                           int sample_rate, int channels,
                                           const QString& render_name,
                                           const QString& capture_name);

}  // namespace fennec::platform