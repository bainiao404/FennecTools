// The "logs" page (stack index 7): runtime log ring buffer, filters and diagnostics.
// Extracted from GateWindow so the shell no longer owns log rendering state.
#pragma once

#include <QString>
#include <QStringList>
#include <QWidget>

class QLineEdit;
class QTextEdit;
class QTimer;

namespace st::host {
class AppController;
}

namespace st::ui {

class LogsPage : public QWidget {
public:
    explicit LogsPage(st::host::AppController* controller, QWidget* parent = nullptr);

    void appendLogLine(const QString& line);

private:
    void flushLogs();
    void renderLogs();
    void clearLogBuffer();

    st::host::AppController* controller_ = nullptr;
    QTextEdit* logText_ = nullptr;
    QLineEdit* logSearch_ = nullptr;
    QTimer* logFlushTimer_ = nullptr;
    QStringList logLines_;
    QStringList pendingLogLines_;
    QString logFilter_ = QStringLiteral("ALL");
};

}  // namespace st::ui