// Clipboard collaboration for Session: PC→phone text/image push, phone→PC
// CLIPBOARD_SET, and quick-paste (write clipboard + Ctrl+V + ACK). All methods
// run on the CoreExecutor thread; clipboard port callbacks are posted there.
#pragma once

#include <QObject>
#include <QString>

#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "fennec/domain/core_executor.h"
#include "fennec/domain/inject_worker.h"
#include "fennec/domain/ports/i_clipboard_port.h"
#include "fennec/domain/ports/i_message_sender.h"
#include "fennec/protocol/messages.h"

namespace fennec::domain {

class ClipboardSession : public QObject {
public:
    using ControlSend = std::function<void(const fennec::protocol::Message&)>;
    using PushStarted = std::function<void(QString kind, int bytes)>;
    using PushFinished = std::function<void(bool ok, QString detail)>;
    using PasteApplied = std::function<void(quint32 id, quint8 kind, quint8 result)>;
    using ImageBusyChanged = std::function<void(bool busy)>;

    ClipboardSession(CoreExecutor& core, IMessageSender& sender, InjectWorker& injector,
                     IClipboardPort* clipboard, ControlSend send_control,
                     QObject* parent = nullptr);
    ~ClipboardSession() override;

    ClipboardSession(const ClipboardSession&) = delete;
    ClipboardSession& operator=(const ClipboardSession&) = delete;

    // Session start/close: reset clears volatile transfer state and marks active.
    void reset();
    void close();

    void setPeerCaps(std::uint32_t caps) { peer_caps_ = caps; }
    void setSettings(bool text_enabled, bool push_on_connect, bool image_enabled,
                     int image_max_kb);
    // Handshake completed: performs the one-shot push-on-connect when enabled.
    void onConnected();
    void pushNow();

    void handleIncomingBytes(const std::vector<std::uint8_t>& data, bool fin);
    void handleImageAck(std::uint32_t id, std::uint8_t result);
    void handlePaste(const fennec::protocol::ClipboardPaste& message);

    [[nodiscard]] bool imageBusy() const { return image_busy_; }

    PushStarted on_push_started;
    PushFinished on_push_finished;
    PasteApplied on_paste_applied;
    ImageBusyChanged on_image_busy_changed;

private:
    void onPhoneClipboardBytes(const std::vector<std::uint8_t>& data, bool fin);
    void handleLocalClipboardText(std::string utf8);
    void startClipboardPush();
    void sendClipboardFrame(std::uint64_t generation);

    void handleLocalClipboardImage(std::string png);
    void startClipboardImagePush();
    void sendClipboardImageFrame(std::uint64_t generation);
    void onClipboardImageAck(std::uint32_t id, std::uint8_t result);

    struct PasteJob {
        std::uint32_t id = 0;
        std::uint8_t kind = 0;
        std::string data;
    };
    void onPhoneClipboardPaste(const fennec::protocol::ClipboardPaste& message);
    void startNextPaste();
    void applyPaste(PasteJob job);
    void ackPaste(std::uint32_t id, std::uint8_t result);
    void setImageBusy(bool busy);
    void resetTransfers();

    CoreExecutor& core_;
    IMessageSender& sender_;
    InjectWorker& injector_;
    IClipboardPort* clipboard_ = nullptr;
    ControlSend send_control_;
    bool active_ = false;
    std::uint32_t peer_caps_ = 0;

    std::vector<std::uint8_t> pending_clipboard_;
    std::string last_from_phone_text_;
    std::string last_sent_text_;
    bool text_enabled_ = true;
    bool push_on_connect_ = true;
    std::optional<std::string> pending_push_;
    std::vector<std::vector<std::uint8_t>> push_frames_;
    std::size_t push_index_ = 0;
    std::uint64_t push_generation_ = 0;
    bool pushing_ = false;
    bool push_on_connect_done_ = false;

    std::optional<std::string> pending_image_;
    std::string image_png_;
    std::size_t image_offset_ = 0;
    std::uint32_t image_id_ = 0;
    std::uint32_t inflight_image_id_ = 0;
    std::uint64_t image_generation_ = 0;
    bool image_pushing_ = false;
    bool image_busy_ = false;
    bool image_enabled_ = true;
    std::size_t image_max_bytes_ = 2u * 1024u * 1024u;
    std::string last_sent_image_fingerprint_;
    std::string last_from_phone_image_fingerprint_;

    std::uint32_t paste_id_ = 0;
    std::uint8_t paste_kind_ = 0;
    std::uint32_t paste_total_ = 0;
    std::uint32_t paste_rejected_id_ = 0;
    std::vector<std::uint8_t> paste_buffer_;
    std::deque<PasteJob> paste_queue_;
    bool paste_busy_ = false;
};

}  // namespace fennec::domain