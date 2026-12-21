#include "fennec/domain/clipboard/clipboard_session.h"

#include <QDebug>
#include <QPointer>
#include <QString>

#include <algorithm>
#include <chrono>
#include <utility>

#include "fennec/protocol/constants.h"
#include "fennec/protocol/text_splitter.h"

namespace fennec::domain {
namespace {

constexpr std::chrono::milliseconds kClipboardRetryDelay{10};
constexpr std::size_t kMaxClipboardTextBytes = 512 * 1024;
constexpr std::size_t kClipboardPayload = 4096;

std::string image_fingerprint(const std::string& png) {
    if (png.empty()) return {};
    const auto head = png.substr(0, std::min<std::size_t>(32, png.size()));
    const auto tail = png.substr(png.size() > 32 ? png.size() - 32 : 0);
    auto hex = [](const std::string& bytes) {
        static constexpr char kDigits[] = "0123456789abcdef";
        std::string out;
        out.reserve(bytes.size() * 2);
        for (const unsigned char c : bytes) {
            out.push_back(kDigits[c >> 4]);
            out.push_back(kDigits[c & 0x0F]);
        }
        return out;
    };
    return "I:" + std::to_string(png.size()) + ":" + hex(head) + ":" + hex(tail);
}

}  // namespace

ClipboardSession::ClipboardSession(CoreExecutor& core, IMessageSender& sender,
                                   InjectWorker& injector, IClipboardPort* clipboard,
                                   ControlSend send_control, QObject* parent)
    : QObject(parent),
      core_(core),
      sender_(sender),
      injector_(injector),
      clipboard_(clipboard),
      send_control_(std::move(send_control)) {
    if (clipboard_ == nullptr) return;
    clipboard_->setTextChangedCallback([this](std::string text) {
        if (core_.isCoreThread()) {
            handleLocalClipboardText(std::move(text));
        } else {
            core_.post([this, text = std::move(text)]() mutable {
                handleLocalClipboardText(std::move(text));
            });
        }
    });
    clipboard_->setImageChangedCallback([this](std::string png) {
        if (core_.isCoreThread()) {
            handleLocalClipboardImage(std::move(png));
        } else {
            core_.post([this, png = std::move(png)]() mutable {
                handleLocalClipboardImage(std::move(png));
            });
        }
    });
}

ClipboardSession::~ClipboardSession() {
    if (clipboard_ != nullptr) {
        clipboard_->setTextChangedCallback({});
        clipboard_->setImageChangedCallback({});
    }
}

void ClipboardSession::reset() {
    active_ = true;
    peer_caps_ = 0;
    resetTransfers();
    push_on_connect_done_ = false;
    paste_id_ = 0;
    paste_rejected_id_ = 0;
    paste_buffer_.clear();
    paste_queue_.clear();
    paste_busy_ = false;
}

void ClipboardSession::close() {
    active_ = false;
    resetTransfers();
    paste_id_ = 0;
    paste_rejected_id_ = 0;
    paste_buffer_.clear();
    paste_queue_.clear();
    paste_busy_ = false;
}

void ClipboardSession::resetTransfers() {
    pending_clipboard_.clear();
    pending_push_.reset();
    push_frames_.clear();
    push_index_ = 0;
    ++push_generation_;
    pushing_ = false;
    pending_image_.reset();
    image_png_.clear();
    image_offset_ = 0;
    inflight_image_id_ = 0;
    ++image_generation_;
    image_pushing_ = false;
    setImageBusy(false);
}

void ClipboardSession::setSettings(bool text_enabled, bool push_on_connect,
                                   bool image_enabled, int image_max_kb) {
    text_enabled_ = text_enabled;
    push_on_connect_ = push_on_connect;
    image_enabled_ = image_enabled;
    image_max_bytes_ =
        static_cast<std::size_t>(std::clamp(image_max_kb, 512, 4096)) * 1024;
}

void ClipboardSession::onConnected() {
    if (!active_ || clipboard_ == nullptr || !push_on_connect_ || push_on_connect_done_) {
        return;
    }
    push_on_connect_done_ = true;
    qInfo() << "[session] clipboard: push current PC clipboard after connect";
    const QPointer<ClipboardSession> guard(this);
    clipboard_->readText([this, guard](std::optional<std::string> text) {
        if (!guard) return;
        if (text.has_value()) {
            if (core_.isCoreThread()) {
                handleLocalClipboardText(std::move(*text));
            } else {
                core_.post([this, guard, text = std::move(*text)]() mutable {
                    if (!guard) return;
                    handleLocalClipboardText(std::move(text));
                });
            }
            return;
        }
        // Text-first (same as .NET): fall back to an image when no text is present.
        guard->clipboard_->readImage([this, guard](std::optional<std::string> png) {
            if (!guard || !png.has_value()) return;
            if (core_.isCoreThread()) {
                handleLocalClipboardImage(std::move(*png));
            } else {
                core_.post([this, guard, png = std::move(*png)]() mutable {
                    if (!guard) return;
                    handleLocalClipboardImage(std::move(png));
                });
            }
        });
    });
}

void ClipboardSession::pushNow() {
    if (!active_ || clipboard_ == nullptr) return;
    const QPointer<ClipboardSession> guard(this);
    clipboard_->readText([this, guard](std::optional<std::string> text) {
        if (!guard) return;
        if (text.has_value() && !text->empty()) {
            if (core_.isCoreThread()) {
                last_sent_text_.clear();
                handleLocalClipboardText(std::move(*text));
            } else {
                core_.post([this, guard, text = std::move(*text)]() mutable {
                    if (!guard) return;
                    last_sent_text_.clear();
                    handleLocalClipboardText(std::move(text));
                });
            }
            return;
        }
        guard->clipboard_->readImage([this, guard](std::optional<std::string> png) {
            if (!guard) return;
            if (!png.has_value() || png->empty()) {
                if (on_push_finished) {
                    on_push_finished(false, QStringLiteral("当前剪贴板为空"));
                }
                return;
            }
            if (core_.isCoreThread()) {
                last_sent_image_fingerprint_.clear();
                handleLocalClipboardImage(std::move(*png));
            } else {
                core_.post([this, guard, png = std::move(*png)]() mutable {
                    if (!guard) return;
                    last_sent_image_fingerprint_.clear();
                    handleLocalClipboardImage(std::move(png));
                });
            }
        });
    });
}

void ClipboardSession::handleIncomingBytes(const std::vector<std::uint8_t>& data, bool fin) {
    if (!active_) return;
    onPhoneClipboardBytes(data, fin);
}

void ClipboardSession::handleImageAck(std::uint32_t id, std::uint8_t result) {
    if (!active_) return;
    onClipboardImageAck(id, result);
}

void ClipboardSession::handlePaste(const fennec::protocol::ClipboardPaste& message) {
    if (!active_) return;
    onPhoneClipboardPaste(message);
}

void ClipboardSession::onPhoneClipboardBytes(const std::vector<std::uint8_t>& data,
                                             bool fin) {
    pending_clipboard_.insert(pending_clipboard_.end(), data.begin(), data.end());
    if (pending_clipboard_.size() > kMaxClipboardTextBytes) {
        qWarning() << "[session] CLIPBOARD_SET exceeded 512KiB; dropping";
        pending_clipboard_.clear();
        return;
    }
    if (!fin) return;

    std::string text(reinterpret_cast<const char*>(pending_clipboard_.data()),
                     pending_clipboard_.size());
    pending_clipboard_.clear();
    last_from_phone_text_ = text;
    if (clipboard_ != nullptr) clipboard_->writeText(std::move(text));
    qInfo().noquote() << "[session] CLIPBOARD_SET ← phone ("
                      << QString::fromUtf8(last_from_phone_text_.data(),
                                           static_cast<qsizetype>(
                                               last_from_phone_text_.size()))
                             .size()
                      << "chars) → PC clipboard";
}

void ClipboardSession::handleLocalClipboardText(std::string utf8) {
    if (!active_ || clipboard_ == nullptr) return;
    if (!text_enabled_) {
        qInfo() << "[session] clipboard text disabled; skip push";
        return;
    }
    if (utf8.empty()) return;
    if (utf8.size() > kMaxClipboardTextBytes) {
        qWarning() << "[session] local clipboard text exceeds 512KiB; not pushed";
        return;
    }
    if (!last_from_phone_text_.empty() && utf8 == last_from_phone_text_) {
        qInfo() << "[session] clipboard change equals phone push; skip echo";
        return;
    }
    if (utf8 == last_sent_text_) return;

    pending_push_ = std::move(utf8);
    if (!pushing_) startClipboardPush();
}

void ClipboardSession::startClipboardPush() {
    if (!pending_push_.has_value() || !active_) {
        pushing_ = false;
        return;
    }
    pushing_ = true;
    ++push_generation_;
    std::string text = std::move(*pending_push_);
    pending_push_.reset();
    last_sent_text_ = text;
    if (on_push_started) on_push_started(QStringLiteral("文本"), static_cast<int>(text.size()));
    push_frames_ = fennec::protocol::split_text(text, kClipboardPayload);
    push_index_ = 0;
    qInfo().noquote() << "[session] PC clipboard → CLIPBOARD_SET ("
                      << QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()))
                             .size()
                      << "chars," << push_frames_.size() << "frames)";
    sendClipboardFrame(push_generation_);
}

void ClipboardSession::sendClipboardFrame(std::uint64_t generation) {
    if (!active_ || generation != push_generation_ || !pushing_) return;
    if (push_index_ >= push_frames_.size()) {
        pushing_ = false;
        if (on_push_finished) {
            on_push_finished(true, QStringLiteral("已发送 %1 帧").arg(push_frames_.size()));
        }
        if (pending_push_.has_value()) startClipboardPush();
        return;
    }

    const bool fin = push_index_ + 1 == push_frames_.size();
    fennec::protocol::ClipboardSet message{fin, push_frames_[push_index_]};
    const auto status = sender_.send(
        message, SendLane::Interactive,
        [this, generation](WriteStatus written) {
            core_.post([this, generation, written]() {
                if (!active_ || generation != push_generation_) return;
                if (written == WriteStatus::Ok) {
                    ++push_index_;
                    sendClipboardFrame(generation);
                    return;
                }
                qWarning() << "[session] clipboard push aborted:"
                           << static_cast<int>(written);
                if (on_push_finished) {
                    on_push_finished(false, QStringLiteral("链路写入失败"));
                }
                ++push_generation_;
                pushing_ = false;
                push_frames_.clear();
                pending_push_.reset();
            });
        });

    if (status == SendStatus::Queued) return;
    if (status == SendStatus::Busy || status == SendStatus::Backpressured) {
        core_.postAfter(kClipboardRetryDelay,
                        [this, generation]() { sendClipboardFrame(generation); });
        return;
    }
    qWarning() << "[session] clipboard push failed: status=" << static_cast<int>(status);
    if (on_push_finished) on_push_finished(false, QStringLiteral("发送队列已满"));
    ++push_generation_;
    pushing_ = false;
    push_frames_.clear();
    pending_push_.reset();
}

void ClipboardSession::handleLocalClipboardImage(std::string png) {
    if (!active_ || clipboard_ == nullptr || png.empty()) return;
    if (!image_enabled_) {
        qInfo() << "[session] clipboard images disabled; skip push";
        return;
    }
    if (!(peer_caps_ & fennec::protocol::caps::ClipboardImage)) {
        qInfo() << "[session] peer lacks CLIPBOARD_IMAGE caps; skip push";
        return;
    }
    if (png.size() > image_max_bytes_) {
        qWarning() << "[session] clipboard image" << png.size() << "B exceeds local limit"
                   << image_max_bytes_ << "B; skip push";
        return;
    }
    if (png.size() > fennec::protocol::clipboard_image::MaxTotalBytes) {
        qWarning() << "[session] clipboard image exceeds protocol 4MiB; skip push";
        return;
    }
    const std::string fingerprint = image_fingerprint(png);
    if (!last_from_phone_image_fingerprint_.empty() &&
        fingerprint == last_from_phone_image_fingerprint_) {
        qInfo() << "[session] clipboard image equals phone push; skip echo";
        return;
    }
    if (fingerprint == last_sent_image_fingerprint_) return;

    pending_image_ = std::move(png);
    if (!image_pushing_) startClipboardImagePush();
}

void ClipboardSession::startClipboardImagePush() {
    if (!pending_image_.has_value() || !active_) {
        image_pushing_ = false;
        setImageBusy(false);
        return;
    }
    image_png_ = std::move(*pending_image_);
    pending_image_.reset();
    if (!(peer_caps_ & fennec::protocol::caps::ClipboardImage) ||
        image_png_.size() > image_max_bytes_ ||
        image_png_.size() > fennec::protocol::clipboard_image::MaxTotalBytes) {
        image_png_.clear();
        image_pushing_ = false;
        setImageBusy(false);
        return;
    }
    if (++image_id_ == 0) image_id_ = 1;
    inflight_image_id_ = image_id_;
    last_sent_image_fingerprint_ = image_fingerprint(image_png_);
    image_offset_ = 0;
    image_pushing_ = true;
    setImageBusy(true);
    ++image_generation_;
    qInfo() << "[session] PC clipboard image → CLIPBOARD_IMAGE id=" << image_id_
            << "bytes=" << image_png_.size();
    if (on_push_started) {
        on_push_started(QStringLiteral("图片"), static_cast<int>(image_png_.size()));
    }
    sendClipboardImageFrame(image_generation_);
}

void ClipboardSession::sendClipboardImageFrame(std::uint64_t generation) {
    if (!active_ || generation != image_generation_ || !image_pushing_) return;
    if (image_offset_ >= image_png_.size()) {
        image_pushing_ = false;
        image_png_.clear();
        if (pending_image_.has_value()) {
            startClipboardImagePush();
        } else {
            setImageBusy(false);
        }
        return;
    }

    const std::size_t remaining = image_png_.size() - image_offset_;
    const std::size_t chunk =
        std::min(remaining, fennec::protocol::clipboard_image::MaxChunkDataBytes);
    const bool fin = chunk == remaining;
    fennec::protocol::ClipboardImage message;
    message.id = image_id_;
    message.total = static_cast<std::uint32_t>(image_png_.size());
    message.fin = fin;
    message.data.assign(
        reinterpret_cast<const std::uint8_t*>(image_png_.data() + image_offset_),
        reinterpret_cast<const std::uint8_t*>(image_png_.data() + image_offset_ + chunk));

    const auto status = sender_.send(
        message, SendLane::Interactive,
        [this, generation, chunk](WriteStatus written) {
            core_.post([this, generation, chunk, written]() {
                if (!active_ || generation != image_generation_) return;
                if (written == WriteStatus::Ok) {
                    image_offset_ += chunk;
                    sendClipboardImageFrame(generation);
                    return;
                }
                qWarning() << "[session] clipboard image push aborted:"
                           << static_cast<int>(written);
                ++image_generation_;
                image_pushing_ = false;
                image_png_.clear();
                pending_image_.reset();
                inflight_image_id_ = 0;
                setImageBusy(false);
                if (on_push_finished) {
                    on_push_finished(false, QStringLiteral("链路写入失败"));
                }
            });
        });
    if (status == SendStatus::Queued) return;
    if (status == SendStatus::Busy || status == SendStatus::Backpressured) {
        core_.postAfter(kClipboardRetryDelay,
                        [this, generation]() { sendClipboardImageFrame(generation); });
        return;
    }
    qWarning() << "[session] clipboard image push failed: status=" << static_cast<int>(status);
    ++image_generation_;
    image_pushing_ = false;
    image_png_.clear();
    pending_image_.reset();
    inflight_image_id_ = 0;
    setImageBusy(false);
    if (on_push_finished) on_push_finished(false, QStringLiteral("发送队列已满"));
}

void ClipboardSession::onClipboardImageAck(std::uint32_t id, std::uint8_t result) {
    if (id != inflight_image_id_) {
        qInfo() << "[session] CLIPBOARD_IMAGE_ACK for stale id=" << id;
        return;
    }
    inflight_image_id_ = 0;
    qInfo() << "[session] CLIPBOARD_IMAGE_ACK id=" << id << "result=" << result;
    if (!on_push_finished) return;
    if (result == 0) {
        on_push_finished(true, QStringLiteral("图片已送达"));
    } else {
        on_push_finished(false, QStringLiteral("图片接收失败 result=%1").arg(result));
    }
}

void ClipboardSession::onPhoneClipboardPaste(
    const fennec::protocol::ClipboardPaste& message) {
    if (message.id == paste_rejected_id_) return;
    if (paste_id_ != 0 && message.id != paste_id_) {
        if (!paste_buffer_.empty()) {
            qWarning() << "[session] CLIPBOARD_PASTE id=" << paste_id_
                       << "superseded by id=" << message.id;
            paste_buffer_.clear();
            ackPaste(paste_id_, fennec::protocol::clipboard_paste::result::Superseded);
        }
        paste_id_ = 0;
    }
    if (message.id != paste_id_) {
        paste_id_ = message.id;
        paste_kind_ = message.kind;
        paste_total_ = message.total;
        paste_buffer_.clear();
        const bool kind_ok = fennec::protocol::clipboard_paste::is_valid_kind(message.kind);
        const bool total_ok =
            kind_ok && message.total >= 1 &&
            message.total <= fennec::protocol::clipboard_paste::max_total_for(message.kind);
        if (!total_ok) {
            qWarning() << "[session] CLIPBOARD_PASTE id=" << message.id
                       << "invalid kind/total" << message.kind << message.total;
            paste_rejected_id_ = message.id;
            paste_id_ = 0;
            paste_buffer_.clear();
            ackPaste(message.id, fennec::protocol::clipboard_paste::result::Dropped);
            return;
        }
    } else if (message.kind != paste_kind_ || message.total != paste_total_) {
        qWarning() << "[session] CLIPBOARD_PASTE id=" << message.id
                   << "kind/total changed; dropping";
        const auto id = paste_id_;
        paste_id_ = 0;
        paste_buffer_.clear();
        paste_rejected_id_ = id;
        ackPaste(id, fennec::protocol::clipboard_paste::result::Dropped);
        return;
    }

    paste_buffer_.insert(paste_buffer_.end(), message.data.begin(), message.data.end());
    if (paste_buffer_.size() > paste_total_) {
        qWarning() << "[session] CLIPBOARD_PASTE id=" << message.id
                   << "overflows total; dropping";
        const auto id = paste_id_;
        paste_id_ = 0;
        paste_buffer_.clear();
        paste_rejected_id_ = id;
        ackPaste(id, fennec::protocol::clipboard_paste::result::Dropped);
        return;
    }
    if (!message.fin) return;

    const auto id = paste_id_;
    const auto kind = paste_kind_;
    if (paste_buffer_.size() != paste_total_) {
        qWarning() << "[session] CLIPBOARD_PASTE id=" << id << "length mismatch";
        paste_id_ = 0;
        paste_buffer_.clear();
        ackPaste(id, fennec::protocol::clipboard_paste::result::Dropped);
        return;
    }
    std::string data(reinterpret_cast<const char*>(paste_buffer_.data()),
                     paste_buffer_.size());
    paste_id_ = 0;
    paste_buffer_.clear();
    qInfo() << "[session] CLIPBOARD_PASTE id=" << id
            << "kind=" << static_cast<int>(kind) << "bytes=" << data.size();
    paste_queue_.push_back(PasteJob{id, kind, std::move(data)});
    if (!paste_busy_) startNextPaste();
}

void ClipboardSession::startNextPaste() {
    if (paste_busy_ || paste_queue_.empty() || !active_) return;
    paste_busy_ = true;
    PasteJob job = std::move(paste_queue_.front());
    paste_queue_.pop_front();
    applyPaste(std::move(job));
}

void ClipboardSession::applyPaste(PasteJob job) {
    if (clipboard_ == nullptr) {
        paste_busy_ = false;
        ackPaste(job.id, fennec::protocol::clipboard_paste::result::WriteFailed);
        startNextPaste();
        return;
    }

    const auto id = job.id;
    const auto kind = job.kind;
    auto finish = [this, id, kind](bool ok) {
        if (ok) {
            injector_.tapKey(0x56, fennec::protocol::key_mods::Ctrl, 30);  // Ctrl+V
            ackPaste(id, fennec::protocol::clipboard_paste::result::Ok);
        } else {
            ackPaste(id, kind == fennec::protocol::clipboard_paste::KindImage
                             ? fennec::protocol::clipboard_paste::result::DecodeFailed
                             : fennec::protocol::clipboard_paste::result::WriteFailed);
        }
        paste_busy_ = false;
        startNextPaste();
    };

    if (kind == fennec::protocol::clipboard_paste::KindText) {
        last_from_phone_text_ = job.data;
        clipboard_->writeText(std::move(job.data), [this, finish = std::move(finish)](
                                                       bool ok) mutable {
            if (core_.isCoreThread()) {
                finish(ok);
            } else {
                core_.post([this, finish = std::move(finish), ok]() mutable {
                    finish(ok);
                });
            }
        });
        return;
    }

    if (kind == fennec::protocol::clipboard_paste::KindImage) {
        last_from_phone_image_fingerprint_ = image_fingerprint(job.data);
        clipboard_->writeImage(std::move(job.data), [this, finish = std::move(finish)](
                                                        bool ok) mutable {
            if (core_.isCoreThread()) {
                finish(ok);
            } else {
                core_.post([this, finish = std::move(finish), ok]() mutable {
                    finish(ok);
                });
            }
        });
        return;
    }

    paste_busy_ = false;
    ackPaste(id, fennec::protocol::clipboard_paste::result::Dropped);
    startNextPaste();
}

void ClipboardSession::ackPaste(std::uint32_t id, std::uint8_t result) {
    if (send_control_) send_control_(fennec::protocol::ClipboardPasteAck{id, result});
    qInfo() << "[session] CLIPBOARD_PASTE_ACK id=" << id << "result=" << result;
    if (on_paste_applied) on_paste_applied(id, paste_kind_, result);
}

void ClipboardSession::setImageBusy(bool busy) {
    if (image_busy_ == busy) return;
    image_busy_ = busy;
    if (on_image_busy_changed) on_image_busy_changed(busy);
}

}  // namespace fennec::domain