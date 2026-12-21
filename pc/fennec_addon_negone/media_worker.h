// C++/WinRT SMTC worker. Lives on a dedicated MTA thread; UI only receives signals.
#pragma once

#include <QObject>
#include <QString>

class MediaWorker final : public QObject {
    Q_OBJECT

public slots:
    void start();
    void stop();
    void refresh();
    void playPause();
    void next();
    void previous();

signals:
    void nowPlaying(QString title, QString artist, bool playing);

private:
    struct Impl;
    Impl* impl_ = nullptr;
    bool started_ = false;
};