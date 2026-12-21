#include "fennec/domain/audio/audio_session.h"

#include <QDebug>
#include <QPointer>
#include <QString>

#include <algorithm>
#include <chrono>
#include <utility>

#include "fennec/protocol/constants.h"

namespace fennec::domain {
namespace {

constexpr std::chrono::milliseconds kFastRetryDelay{10};

}  // namespace

AudioSession::AudioSession(CoreExecutor& core, IMessageSender& sender,
                           IAudioStreamPort* audio, IMicStreamPort* mic,
                           ControlSend send_control, BulkBusy bulk_busy, QObject* parent)
    : QObject(parent),
      core_(core),
      sender_(sender),
      audio_(audio),
      mic_(mic),
      send_control_(std::move(send_control)),
      bulk_busy_(std::move(bulk_busy)) {
    if (audio_ != nullptr) {
        auto* core_ptr = &core_;
        const QPointer<AudioSession> guard(this);
        audio_->setConfigCallback([guard, core_ptr](AudioStreamInfo info) {
            if (!guard) return;
            if (core_ptr->isCoreThread()) {
                guard->handleConfig(std::move(info));
            } else {
                core_ptr->post([guard, info = std::move(info)]() mutable {
                    if (!guard) return;
                    guard->handleConfig(std::move(info));
                });
            }
        });
        audio_->setFrameCallback([guard, core_ptr](std::string aac) {
            if (!guard) return;
            if (core_ptr->isCoreThread()) {
                guard->handleFrame(std::move(aac));
            } else {
                core_ptr->post([guard, aac = std::move(aac)]() mutable {
                    if (!guard) return;
                    guard->handleFrame(std::move(aac));
                });
            }
        });
        audio_->setFailedCallback([guard, core_ptr](std::string error) {
            if (!guard) return;
            if (core_ptr->isCoreThread()) {
                guard->handleFailed(std::move(error));
            } else {
                core_ptr->post([guard, error = std::move(error)]() mutable {
                    if (!guard) return;
                    guard->handleFailed(std::move(error));
                });
            }
        });
    }
    if (mic_ != nullptr) {
        auto* core_ptr = &core_;
        const QPointer<AudioSession> guard(this);
        mic_->setStatCallback([guard, core_ptr](std::uint16_t buffered,
                                                std::uint16_t underruns,
                                                std::uint16_t dropped) {
            if (!guard || !guard->handshake_done_ || !guard->active_) return;
            const fennec::protocol::MicStat stat{buffered, underruns, dropped};
            if (core_ptr->isCoreThread()) {
                guard->sender_.send(stat, SendLane::Interactive);
            } else {
                core_ptr->post([guard, stat]() {
                    if (!guard || !guard->active_ || !guard->handshake_done_) return;
                    guard->sender_.send(stat, SendLane::Interactive);
                });
            }
        });
        mic_->setStopCallback([guard, core_ptr](std::uint8_t reason, std::string error) {
            if (!guard) return;
            if (core_ptr->isCoreThread()) {
                guard->handleMicStop(reason, std::move(error));
            } else {
                core_ptr->post([guard, reason, error = std::move(error)]() mutable {
                    if (!guard) return;
                    guard->handleMicStop(reason, std::move(error));
                });
            }
        });
    }
}

AudioSession::~AudioSession() {
    if (audio_ != nullptr) {
        audio_->setConfigCallback({});
        audio_->setFrameCallback({});
        audio_->setFailedCallback({});
        audio_->stop();
    }
    if (mic_ != nullptr) {
        mic_->setStatCallback({});
        mic_->setStopCallback({});
        mic_->stop();
    }
}

void AudioSession::reset() {
    active_ = true;
    handshake_done_ = false;
    peer_caps_ = 0;
    resetAudioState();
    resetMicState();
}

void AudioSession::close() {
    resetAudioState();
    resetMicState();
    active_ = false;
    handshake_done_ = false;
    peer_caps_ = 0;
}

void AudioSession::updateSuspend() {
    if (!active_ || audio_ == nullptr) return;
    const bool bulk_busy = bulk_busy_ && bulk_busy_();
    if (bulk_busy) {
        if (!audio_requested_ || audio_suspended_ ||
            (!audio_running_ && !audio_starting_)) {
            return;
        }
        audio_cfg_sent_ = false;
        audio_suspended_ = true;
        audio_->stop(false);
        qInfo() << "[session] bulk transfer started → audio suspended";
        sendAudioStop(fennec::protocol::audio::stop_reason::Suspended);
        return;
    }
    if (audio_suspended_ && audio_requested_) {
        audio_suspended_ = false;
        audio_running_ = false;
        audio_starting_ = true;
        audio_cfg_sent_ = false;
        audio_->start();
        qInfo() << "[session] bulk transfer ended → resuming audio";
    }
}

void AudioSession::handleRequest(bool on) {
    if (!active_ || !handshake_done_) return;
    if (!on) {
        if (!audio_requested_ && !audio_running_ && !audio_starting_) return;
        audio_requested_ = false;
        audio_suspended_ = false;
        audio_running_ = false;
        audio_starting_ = false;
        audio_cfg_sent_ = false;
        if (audio_ != nullptr) audio_->stop();
        qInfo() << "[session] AUDIO_REQ on=0 → audio stream stopped";
        return;
    }
    if (audio_ == nullptr || !audio_->available()) {
        qWarning() << "[session] AUDIO_REQ on=1 but no AAC encoder available";
        sendAudioStop(fennec::protocol::audio::stop_reason::Failed);
        return;
    }
    if (audio_requested_ && (audio_running_ || audio_starting_ || audio_suspended_)) {
        return;
    }
    audio_requested_ = true;
    if (bulk_busy_ && bulk_busy_()) {
        audio_suspended_ = true;
        qInfo() << "[session] AUDIO_REQ on=1 while bulk transfer busy; suspend";
        sendAudioStop(fennec::protocol::audio::stop_reason::Suspended);
        return;
    }
    audio_starting_ = true;
    audio_cfg_sent_ = false;
    audio_->start();
    qInfo() << "[session] AUDIO_REQ on=1 → starting mirror stream";
}

void AudioSession::handleConfig(AudioStreamInfo info) {
    if (!active_ || !audio_requested_ || audio_suspended_) return;
    if (info.sample_rate <= 0 || info.channels < 1 || info.channels > 2 ||
        info.asc.empty()) {
        handleFailed("invalid audio configuration");
        return;
    }
    audio_starting_ = false;
    audio_running_ = true;
    audio_cfg_sent_ = false;
    qInfo() << "[session] AUDIO_CFG" << info.sample_rate << "Hz" << info.channels << "ch"
            << info.bitrate_kbps << "kbps asc=" << info.asc.size() << "B";
    sendAudioConfig(std::move(info));
}

void AudioSession::sendAudioConfig(AudioStreamInfo info, int attempt) {
    if (!active_ || !audio_requested_ || audio_suspended_) return;
    fennec::protocol::AudioCfg cfg;
    cfg.codec = fennec::protocol::audio::CodecAacLc;
    cfg.sample_rate = static_cast<std::uint32_t>(info.sample_rate);
    cfg.channels = static_cast<std::uint8_t>(info.channels);
    cfg.bitrate_kbps = static_cast<std::uint16_t>(info.bitrate_kbps);
    cfg.asc.assign(info.asc.begin(), info.asc.end());
    const auto status = sender_.send(cfg, SendLane::Control);
    if (status == SendStatus::Queued) {
        audio_cfg_sent_ = true;
        return;
    }
    if ((status == SendStatus::Busy || status == SendStatus::Backpressured) &&
        attempt < 5) {
        core_.postAfter(kFastRetryDelay, [this, info = std::move(info), attempt]() mutable {
            sendAudioConfig(std::move(info), attempt + 1);
        });
        return;
    }
    qWarning() << "[session] AUDIO_CFG enqueue failed:" << static_cast<int>(status);
    handleFailed("AUDIO_CFG enqueue failed");
}

void AudioSession::handleFrame(std::string aac) {
    if (!active_ || !audio_requested_ || !audio_running_ || audio_suspended_ ||
        !audio_cfg_sent_) {
        return;
    }
    if (aac.empty()) return;
    if (aac.size() > fennec::protocol::audio::MaxDataBytes) {
        ++audio_dropped_;
        return;
    }
    fennec::protocol::AudioData message;
    message.data.assign(reinterpret_cast<const std::uint8_t*>(aac.data()),
                        reinterpret_cast<const std::uint8_t*>(aac.data() + aac.size()));
    const auto status = sender_.send(message, SendLane::Interactive);
    if (status == SendStatus::Queued) {
        ++audio_frames_;
        if (audio_frames_ == 1 || audio_frames_ % 500 == 0) {
            qInfo() << "[session] AUDIO_DATA frames=" << audio_frames_
                    << "dropped=" << audio_dropped_ << "bytes=" << aac.size();
        }
        return;
    }
    ++audio_dropped_;
    if (audio_dropped_ == 1 || audio_dropped_ % 100 == 0) {
        qWarning() << "[session] AUDIO_DATA dropped:" << audio_dropped_
                   << "status=" << static_cast<int>(status);
    }
}

void AudioSession::handleFailed(std::string error) {
    if (!audio_requested_ && !audio_starting_) return;
    qWarning().noquote() << "[session] audio stream failed:"
                         << QString::fromStdString(error);
    sendAudioStop(fennec::protocol::audio::stop_reason::Failed);
    audio_requested_ = false;
    audio_suspended_ = false;
    audio_running_ = false;
    audio_starting_ = false;
    audio_cfg_sent_ = false;
    if (audio_ != nullptr) audio_->stop();
}

void AudioSession::sendAudioStop(std::uint8_t reason) {
    if (!active_ || !handshake_done_) return;
    if (send_control_) send_control_(fennec::protocol::AudioStop{reason});
    qInfo() << "[session] AUDIO_STOP reason=" << reason;
}

void AudioSession::handleMicRequest(bool on) {
    if (!active_ || !handshake_done_) return;
    if (!on) {
        mic_requested_ = false;
        if (mic_ != nullptr) mic_->stop();
        qInfo() << "[session] MIC_REQ on=0 → microphone stopped";
        return;
    }
    if (mic_ == nullptr || !mic_->available()) {
        qWarning() << "[session] MIC_REQ on=1 but mic pipeline is unavailable";
        if (send_control_) {
            send_control_(fennec::protocol::MicStop{fennec::protocol::mic::stop_reason::Failed});
        }
        return;
    }
    if ((peer_caps_ & fennec::protocol::caps::Mic) == 0) {
        qWarning() << "[session] MIC_REQ on=1 but peer lacks caps.Mic";
        if (send_control_) {
            send_control_(fennec::protocol::MicStop{fennec::protocol::mic::stop_reason::Failed});
        }
        return;
    }
    if (mic_requested_) return;
    mic_requested_ = true;
    mic_->request(true);
    if (mic_requested_) qInfo() << "[session] MIC_REQ on=1 → microphone ready";
}

void AudioSession::handleMicConfig(const fennec::protocol::MicCfg& config) {
    if (!active_ || !mic_requested_ || mic_ == nullptr) return;
    fennec::domain::MicStreamConfig cfg;
    cfg.codec = config.codec;
    cfg.sample_rate = config.sample_rate;
    cfg.channels = config.channels;
    cfg.bitrate_kbps = config.bitrate_kbps;
    cfg.asc = config.asc;
    mic_->configure(cfg);
    qInfo() << "[session] MIC_CFG ← phone" << config.sample_rate << "Hz" << config.channels
            << "ch asc=" << config.asc.size();
}

void AudioSession::handleMicData(const fennec::protocol::MicData& data) {
    if (!active_ || !mic_requested_ || mic_ == nullptr) return;
    mic_->data(data.data);
}

void AudioSession::handleMicStop(std::uint8_t reason, std::string error) {
    if (!mic_requested_) return;
    mic_requested_ = false;
    if (!error.empty()) {
        qWarning().noquote() << "[session] microphone stopped:"
                             << QString::fromStdString(error);
    }
    if (active_ && handshake_done_ && send_control_) {
        send_control_(fennec::protocol::MicStop{reason});
    }
    qInfo() << "[session] MIC_STOP reason=" << reason;
}

void AudioSession::resetAudioState() {
    if (audio_frames_ > 0 || audio_dropped_ > 0) {
        qInfo() << "[session] audio totals: frames=" << audio_frames_
                << "dropped=" << audio_dropped_;
    }
    const bool active = audio_requested_ || audio_running_ || audio_starting_ ||
                        audio_suspended_;
    if (audio_ != nullptr && active) audio_->stop();
    audio_requested_ = false;
    audio_running_ = false;
    audio_starting_ = false;
    audio_suspended_ = false;
    audio_cfg_sent_ = false;
    audio_frames_ = 0;
    audio_dropped_ = 0;
}

void AudioSession::resetMicState() {
    if (mic_requested_ && mic_ != nullptr) mic_->stop();
    mic_requested_ = false;
}

}  // namespace fennec::domain