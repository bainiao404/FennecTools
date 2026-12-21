#include "fennec/domain/session.h"

#include <QDebug>

namespace fennec::domain {

void Session::registerAudioHandlers() {
    frame_router_.on<fennec::protocol::AudioReq>([this](const fennec::protocol::AudioReq& req) {
        if (audio_session_ != nullptr) audio_session_->handleRequest(req.on);
    });
    frame_router_.on<fennec::protocol::AudioStat>([this](const fennec::protocol::AudioStat& stat) {
        qInfo() << "[session] AUDIO_STAT bufferedMs=" << stat.buffered_ms
                << "underruns=" << stat.underrun_count
                << "dropped=" << stat.dropped_frames;
    });
    frame_router_.on<fennec::protocol::AudioStop>([](const fennec::protocol::AudioStop&) {
        qInfo() << "[session] AUDIO_STOP ← phone (ignored for mirror)";
    });
    frame_router_.on<fennec::protocol::MicReq>([this](const fennec::protocol::MicReq& req) {
        if (audio_session_ != nullptr) audio_session_->handleMicRequest(req.on);
    });
    frame_router_.on<fennec::protocol::MicCfg>([this](const fennec::protocol::MicCfg& cfg) {
        if (audio_session_ != nullptr) audio_session_->handleMicConfig(cfg);
    });
    frame_router_.on<fennec::protocol::MicData>([this](const fennec::protocol::MicData& data) {
        if (audio_session_ != nullptr) audio_session_->handleMicData(data);
    });
    frame_router_.on<fennec::protocol::MicStat>([](const fennec::protocol::MicStat& stat) {
        qInfo() << "[session] MIC_STAT ← phone bufferedMs=" << stat.buffered_ms;
    });
    frame_router_.on<fennec::protocol::MicStop>(
        [](const fennec::protocol::MicStop&) { qInfo() << "[session] MIC_STOP ← phone"; });
}

}  // namespace fennec::domain
