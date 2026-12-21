// Audio collaboration for Session: PC→phone AAC mirror stream (AUDIO_REQ/CFG/
// DATA/STOP), phone→PC microphone uplink (MIC_REQ/CFG/DATA/STAT/STOP), and bulk
// transfer suspension. All methods run on the CoreExecutor thread; port
// callbacks are posted there.
#pragma once

#include <QObject>

#include <cstdint>
#include <functional>
#include <string>

#include "fennec/domain/core_executor.h"
#include "fennec/domain/ports/i_audio_stream_port.h"
#include "fennec/domain/ports/i_message_sender.h"
#include "fennec/domain/ports/i_mic_stream_port.h"
#include "fennec/protocol/messages.h"

namespace fennec::domain {

class AudioSession : public QObject {
public:
    using ControlSend = std::function<void(const fennec::protocol::Message&)>;
    using BulkBusy = std::function<bool()>;

    AudioSession(CoreExecutor& core, IMessageSender& sender, IAudioStreamPort* audio,
                 IMicStreamPort* mic, ControlSend send_control, BulkBusy bulk_busy,
                 QObject* parent = nullptr);
    ~AudioSession() override;

    AudioSession(const AudioSession&) = delete;
    AudioSession& operator=(const AudioSession&) = delete;

    // Session start/close: reset sockets; bulk suspension follows the callback.
    void reset();
    void close();
    void setHandshakeDone(bool done) { handshake_done_ = done; }
    void setPeerCaps(std::uint32_t caps) { peer_caps_ = caps; }
    [[nodiscard]] bool audioAvailable() const {
        return audio_ != nullptr && audio_->available();
    }
    [[nodiscard]] bool micAvailable() const { return mic_ != nullptr && mic_->available(); }
    // Shared-folder/file/clipboard bulk state may have changed.
    void updateSuspend();

    void handleRequest(bool on);
    void handleConfig(AudioStreamInfo info);
    void handleFrame(std::string aac);
    void handleFailed(std::string error);
    void handleMicRequest(bool on);
    void handleMicConfig(const fennec::protocol::MicCfg& config);
    void handleMicData(const fennec::protocol::MicData& data);

private:
    void handleMicStop(std::uint8_t reason, std::string error);
    void sendAudioConfig(AudioStreamInfo info, int attempt = 0);
    void sendAudioStop(std::uint8_t reason);
    void resetAudioState();
    void resetMicState();

    CoreExecutor& core_;
    IMessageSender& sender_;
    IAudioStreamPort* audio_ = nullptr;
    IMicStreamPort* mic_ = nullptr;
    ControlSend send_control_;
    BulkBusy bulk_busy_;
    bool active_ = false;
    bool handshake_done_ = false;
    std::uint32_t peer_caps_ = 0;

    bool audio_requested_ = false;
    bool audio_running_ = false;
    bool audio_starting_ = false;
    bool audio_suspended_ = false;
    bool audio_cfg_sent_ = false;
    std::uint64_t audio_frames_ = 0;
    std::uint64_t audio_dropped_ = 0;
    bool mic_requested_ = false;
};

}  // namespace fennec::domain