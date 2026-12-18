#include "media_worker.h"

#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Foundation.h>

#include <QDebug>
#include <QString>
#include <QTimer>
#include <QThread>

#include <utility>

namespace {
using Manager = winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionManager;
using Session = winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession;
QString hstring_to_qstring(const winrt::hstring& value) {
    return QString::fromWCharArray(value.c_str());
}
}

struct MediaWorker::Impl {
    Manager manager{nullptr};
};

void MediaWorker::start() {
    if (started_) return;
    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        impl_ = new Impl();
        impl_->manager = Manager::RequestAsync().get();
        started_ = true;
        auto timer = new QTimer(this);
        timer->setInterval(1000);
        connect(timer, &QTimer::timeout, this, &MediaWorker::refresh);
        timer->start();
        refresh();
    } catch (const winrt::hresult_error& e) {
        qWarning() << "[media] start failed:" << QString::fromWCharArray(e.message().c_str());
    } catch (const std::exception& e) {
        qWarning() << "[media] start failed:" << e.what();
    }
}

void MediaWorker::stop() {
    if (!started_) return;
    started_ = false;
    delete impl_;
    impl_ = nullptr;
    winrt::uninit_apartment();
}

void MediaWorker::refresh() {
    if (!started_ || !impl_) return;
    try {
        const auto session = impl_->manager.GetCurrentSession();
        if (!session) {
            emit nowPlaying(QString(), QString(), false);
            return;
        }
        const auto props = session.TryGetMediaPropertiesAsync().get();
        const auto playback = session.GetPlaybackInfo();
        const bool playing =
            playback.PlaybackStatus() ==
            winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing;
        emit nowPlaying(hstring_to_qstring(props.Title()),
                        hstring_to_qstring(props.Artist()), playing);
    } catch (const winrt::hresult_error& e) {
        qWarning() << "[media] refresh failed:" << QString::fromWCharArray(e.message().c_str());
    } catch (const std::exception& e) {
        qWarning() << "[media] refresh failed:" << e.what();
    }
}

void MediaWorker::playPause() {
    if (!started_ || !impl_) return;
    try {
        const auto session = impl_->manager.GetCurrentSession();
        if (session) session.TryTogglePlayPauseAsync().get();
        refresh();
    } catch (const winrt::hresult_error& e) {
        qWarning() << "[media] playPause failed:" << QString::fromWCharArray(e.message().c_str());
    } catch (const std::exception& e) {
        qWarning() << "[media] playPause failed:" << e.what();
    }
}

void MediaWorker::next() {
    if (!started_ || !impl_) return;
    try {
        const auto session = impl_->manager.GetCurrentSession();
        if (session) session.TrySkipNextAsync().get();
        refresh();
    } catch (const winrt::hresult_error& e) {
        qWarning() << "[media] next failed:" << QString::fromWCharArray(e.message().c_str());
    } catch (const std::exception& e) {
        qWarning() << "[media] next failed:" << e.what();
    }
}

void MediaWorker::previous() {
    if (!started_ || !impl_) return;
    try {
        const auto session = impl_->manager.GetCurrentSession();
        if (session) session.TrySkipPreviousAsync().get();
        refresh();
    } catch (const winrt::hresult_error& e) {
        qWarning() << "[media] previous failed:" << QString::fromWCharArray(e.message().c_str());
    } catch (const std::exception& e) {
        qWarning() << "[media] previous failed:" << e.what();
    }
}