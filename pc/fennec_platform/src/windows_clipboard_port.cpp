#include "fennec/platform/windows_clipboard_port.h"

#include <QDebug>
#include <QMetaObject>
#include <QObject>
#include <QThread>

#include <cstdio>
#include <mutex>
#include <unordered_map>
#include <utility>

#include "fennec/platform/windows_clipboard.h"

namespace fennec::platform {
namespace {

class ClipboardWorker final : public QObject {
    Q_OBJECT

public slots:
    void initialize() {
        clipboard_ = new WindowsClipboard(this);
        QString error;
        const bool ok = clipboard_->startMonitoring(&error);
        connect(clipboard_, &WindowsClipboard::contentChanged, this,
                [this](ClipboardSnapshot snapshot) {
                    if (snapshot.kind == ClipboardSnapshot::Kind::Text) {
                        emit textChanged(snapshot.text);
                    } else if (snapshot.kind == ClipboardSnapshot::Kind::Image) {
                        emit imageChanged(snapshot.png);
                    }
                });
        qInfo().noquote() << "[clipboard] monitor mode:" << clipboard_->monitorMode()
                          << (ok ? "" : ("error: " + error));
        emit ready(ok, error);
    }

    void writeText(const QString& text, quint64 request) {
        const bool ok = clipboard_ != nullptr && clipboard_->setText(text);
        if (!ok) qWarning() << "[clipboard] setText failed (clipboard busy?)";
        emit writeResult(request, ok);
    }

    void writeImage(const QByteArray& png, quint64 request) {
        const bool ok = clipboard_ != nullptr && clipboard_->setImagePng(png);
        if (!ok) qWarning() << "[clipboard] setImagePng failed (clipboard busy/invalid PNG?)";
        emit writeResult(request, ok);
    }

    void readTextRequest(quint64 request) {
        if (clipboard_ == nullptr) {
            emit readResult(request, QString(), false);
            return;
        }
        const auto snapshot = clipboard_->readContent();
        const bool has_text = snapshot.kind == ClipboardSnapshot::Kind::Text;
        emit readResult(request, has_text ? snapshot.text : QString(), has_text);
    }

    void readImageRequest(quint64 request) {
        if (clipboard_ == nullptr) {
            emit imageReadResult(request, QByteArray(), false);
            return;
        }
        const auto snapshot = clipboard_->readContent();
        const bool has_image = snapshot.kind == ClipboardSnapshot::Kind::Image;
        emit imageReadResult(request, has_image ? snapshot.png : QByteArray(), has_image);
    }

    void shutdown() {
        if (clipboard_ != nullptr) {
            clipboard_->stopMonitoring();
            clipboard_->deleteLater();
            clipboard_ = nullptr;
        }
    }

signals:
    void textChanged(QString text);
    void imageChanged(QByteArray png);
    void readResult(quint64 request, QString text, bool has);
    void imageReadResult(quint64 request, QByteArray png, bool has);
    void writeResult(quint64 request, bool ok);
    void ready(bool ok, QString error);

private:
    WindowsClipboard* clipboard_ = nullptr;
};

class WindowsClipboardPort final : public QObject, public fennec::domain::IClipboardPort {
    Q_OBJECT

public:
    WindowsClipboardPort() = default;
    ~WindowsClipboardPort() override { stop(); }

    void setTextChangedCallback(TextCallback callback) override {
        text_callback_ = std::move(callback);
    }
    void setImageChangedCallback(ImageCallback callback) override {
        image_callback_ = std::move(callback);
    }
    void setReadyCallback(ReadyCallback callback) override {
        ready_callback_ = std::move(callback);
    }

    void start() override {
        if (started_) return;
        worker_ = new ClipboardWorker;
        worker_->moveToThread(&thread_);
        connect(&thread_, &QThread::finished, worker_, &QObject::deleteLater);
        connect(&thread_, &QThread::started, worker_, &ClipboardWorker::initialize);
        connect(worker_, &ClipboardWorker::textChanged, this,
                &WindowsClipboardPort::onTextChanged, Qt::QueuedConnection);
        connect(worker_, &ClipboardWorker::imageChanged, this,
                &WindowsClipboardPort::onImageChanged, Qt::QueuedConnection);
        connect(worker_, &ClipboardWorker::readResult, this,
                &WindowsClipboardPort::onReadResult, Qt::QueuedConnection);
        connect(worker_, &ClipboardWorker::imageReadResult, this,
                &WindowsClipboardPort::onImageReadResult, Qt::QueuedConnection);
        connect(worker_, &ClipboardWorker::writeResult, this,
                &WindowsClipboardPort::onWriteResult, Qt::QueuedConnection);
        connect(worker_, &ClipboardWorker::ready, this, &WindowsClipboardPort::onReady,
                Qt::QueuedConnection);
        thread_.start();
        started_ = true;
    }

    void stop() override {
        if (!started_) return;
        if (thread_.isRunning()) {
            QMetaObject::invokeMethod(worker_, &ClipboardWorker::shutdown,
                                      Qt::BlockingQueuedConnection);
        }
        thread_.quit();
        thread_.wait();
        worker_ = nullptr;
        started_ = false;

        std::unordered_map<quint64, ReadCallback> pending;
        {
            std::lock_guard lock(read_mutex_);
            pending.swap(reads_);
        }
        for (auto& [id, callback] : pending) {
            Q_UNUSED(id);
            if (callback) callback(std::nullopt);
        }
        std::unordered_map<quint64, ReadImageCallback> pending_images;
        {
            std::lock_guard lock(read_mutex_);
            pending_images.swap(image_reads_);
        }
        for (auto& [id, callback] : pending_images) {
            Q_UNUSED(id);
            if (callback) callback(std::nullopt);
        }
        std::unordered_map<quint64, WriteCallback> pending_writes;
        {
            std::lock_guard lock(read_mutex_);
            pending_writes.swap(writes_);
        }
        for (auto& [id, callback] : pending_writes) {
            Q_UNUSED(id);
            if (callback) callback(false);
        }
    }

    void writeText(std::string utf8, WriteCallback done) override {
        writeRequest(std::move(done), [text = QString::fromStdString(utf8)](
                                          ClipboardWorker* worker, quint64 request) {
            worker->writeText(text, request);
        });
    }

    void writeImage(std::string png, WriteCallback done) override {
        const QByteArray bytes(reinterpret_cast<const char*>(png.data()),
                               static_cast<qsizetype>(png.size()));
        writeRequest(std::move(done), [bytes](ClipboardWorker* worker, quint64 request) {
            worker->writeImage(bytes, request);
        });
    }

    void readText(ReadCallback callback) override {
        if (!started_ || worker_ == nullptr) {
            if (callback) callback(std::nullopt);
            return;
        }
        const quint64 request = next_request_++;
        {
            std::lock_guard lock(read_mutex_);
            reads_[request] = std::move(callback);
        }
        const bool queued = QMetaObject::invokeMethod(
            worker_,
            [worker = worker_, request]() { worker->readTextRequest(request); },
            Qt::QueuedConnection);
        if (!queued) {
            ReadCallback lost;
            {
                std::lock_guard lock(read_mutex_);
                auto it = reads_.find(request);
                if (it != reads_.end()) {
                    lost = std::move(it->second);
                    reads_.erase(it);
                }
            }
            if (lost) lost(std::nullopt);
        }
    }

    void readImage(ReadImageCallback callback) override {
        if (!started_ || worker_ == nullptr) {
            if (callback) callback(std::nullopt);
            return;
        }
        const quint64 request = next_request_++;
        {
            std::lock_guard lock(read_mutex_);
            image_reads_[request] = std::move(callback);
        }
        const bool queued = QMetaObject::invokeMethod(
            worker_,
            [worker = worker_, request]() { worker->readImageRequest(request); },
            Qt::QueuedConnection);
        if (!queued) {
            ReadImageCallback lost;
            {
                std::lock_guard lock(read_mutex_);
                auto it = image_reads_.find(request);
                if (it != image_reads_.end()) {
                    lost = std::move(it->second);
                    image_reads_.erase(it);
                }
            }
            if (lost) lost(std::nullopt);
        }
    }

private:
    void writeRequest(WriteCallback done,
                      std::function<void(ClipboardWorker*, quint64)> action) {
        if (!started_ || worker_ == nullptr) {
            if (done) done(false);
            return;
        }
        const quint64 request = next_request_++;
        if (done) {
            std::lock_guard lock(read_mutex_);
            writes_[request] = std::move(done);
        }
        const bool queued = QMetaObject::invokeMethod(
            worker_,
            [worker = worker_, request, action = std::move(action)]() {
                action(worker, request);
            },
            Qt::QueuedConnection);
        if (!queued) {
            WriteCallback lost;
            {
                std::lock_guard lock(read_mutex_);
                auto it = writes_.find(request);
                if (it != writes_.end()) {
                    lost = std::move(it->second);
                    writes_.erase(it);
                }
            }
            if (lost) lost(false);
        }
    }

private slots:
    void onTextChanged(const QString& text) {
        if (text_callback_) text_callback_(text.toStdString());
    }

    void onImageChanged(const QByteArray& png) {
        if (image_callback_) {
            image_callback_(std::string(png.constData(), static_cast<std::size_t>(png.size())));
        }
    }

    void onReady(bool ok, const QString& error) {
        if (ready_callback_) ready_callback_(ok, error.toStdString());
    }

    void onReadResult(quint64 request, const QString& text, bool has) {
        ReadCallback callback;
        {
            std::lock_guard lock(read_mutex_);
            auto it = reads_.find(request);
            if (it == reads_.end()) return;
            callback = std::move(it->second);
            reads_.erase(it);
        }
        if (!callback) return;
        if (has) {
            callback(text.toStdString());
        } else {
            callback(std::nullopt);
        }
    }

    void onImageReadResult(quint64 request, const QByteArray& png, bool has) {
        ReadImageCallback callback;
        {
            std::lock_guard lock(read_mutex_);
            auto it = image_reads_.find(request);
            if (it == image_reads_.end()) return;
            callback = std::move(it->second);
            image_reads_.erase(it);
        }
        if (!callback) return;
        if (has) {
            callback(std::string(png.constData(), static_cast<std::size_t>(png.size())));
        } else {
            callback(std::nullopt);
        }
    }

    void onWriteResult(quint64 request, bool ok) {
        WriteCallback callback;
        {
            std::lock_guard lock(read_mutex_);
            auto it = writes_.find(request);
            if (it == writes_.end()) return;
            callback = std::move(it->second);
            writes_.erase(it);
        }
        if (callback) callback(ok);
    }

private:
    QThread thread_;
    ClipboardWorker* worker_ = nullptr;
    TextCallback text_callback_;
    ImageCallback image_callback_;
    ReadyCallback ready_callback_;
    std::mutex read_mutex_;
    std::unordered_map<quint64, ReadCallback> reads_;
    std::unordered_map<quint64, ReadImageCallback> image_reads_;
    std::unordered_map<quint64, WriteCallback> writes_;
    quint64 next_request_ = 1;
    bool started_ = false;
};

}  // namespace

std::unique_ptr<fennec::domain::IClipboardPort> create_windows_clipboard_port() {
    return std::make_unique<WindowsClipboardPort>();
}

}  // namespace fennec::platform

#include "windows_clipboard_port.moc"