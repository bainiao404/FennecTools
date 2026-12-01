// The "messages" page (stack index 2): conversation list, chat thread, file tab,
// composer and new-message notification. Extracted from GateWindow.
#pragma once

#include <QString>
#include <QWidget>

#include <functional>

class QLabel;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QScrollArea;
class QTabWidget;
class QTableWidget;
class QVBoxLayout;

namespace st::domain {
struct ChatMessage;
}

namespace st::host {
class ChatController;
}

namespace st::ui {

class ChatPage : public QWidget {
public:
    using LogCallback =
        std::function<void(const QString& event, const QString& result)>;
    using NotifyCallback =
        std::function<void(const QString& title, const QString& body)>;

    explicit ChatPage(st::host::ChatController* controller, LogCallback log,
                      NotifyCallback notify, QWidget* parent = nullptr);

    void refresh();
    void refreshThread();
    // Link state drives the composer; called from GateWindow::refreshControllerState.
    void setLinkReady(bool ready);

private:
    void selectPeer(const QString& peer_key, const QString& peer_name, bool mark_seen);
    void updateComposerEnabled();
    void appendMessage(const st::domain::ChatMessage& message);
    void sendInput();
    void sendAttachmentFile(const QString& path);
    void onMessageReceived(const QString& peer_key, const QString& peer_name,
                           const QString& preview);

    st::host::ChatController* controller_ = nullptr;
    LogCallback log_;
    NotifyCallback notify_;
    QString peer_key_;
    bool link_ready_ = false;
    QListWidget* conversations_ = nullptr;
    QLabel* peer_name_ = nullptr;
    QLabel* peer_meta_ = nullptr;
    QTabWidget* tabs_ = nullptr;
    QScrollArea* scroll_ = nullptr;
    QWidget* messages_host_ = nullptr;
    QVBoxLayout* messages_layout_ = nullptr;
    QPlainTextEdit* input_ = nullptr;
    QPushButton* send_button_ = nullptr;
    QPushButton* attach_button_ = nullptr;
    QTableWidget* files_table_ = nullptr;
};

}  // namespace st::ui