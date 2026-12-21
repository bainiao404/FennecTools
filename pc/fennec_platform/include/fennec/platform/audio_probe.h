// Audio A0 probe (Phase-0 D9): WASAPI loopback capture -> MF AAC-LC encode.
// Measures frame rate/ASC/CPU; writes a0.wav / a0.asc / a0.aac for inspection.
#pragma once

#include <QByteArray>
#include <QString>

namespace fennec::platform {

struct AudioProbeResult {
    bool ok = false;
    QString error;
    int sample_rate = 0;
    int channels = 0;
    int mix_format_tag = 0;
    qint64 captured_frames = 0;
    qint64 pcm_bytes = 0;
    int aac_frames = 0;
    qint64 aac_bytes = 0;
    QByteArray asc;
    double wall_seconds = 0.0;
    double cpu_seconds = 0.0;
    double cpu_percent = 0.0;
};

// seconds: capture duration. out_dir: optional output directory for a0.wav/.asc/.aac.
AudioProbeResult run_audio_a0(int seconds, const QString& out_dir);

}  // namespace fennec::platform