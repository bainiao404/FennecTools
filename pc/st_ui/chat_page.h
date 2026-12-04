// The "messages" page (stack index 2): 0.46.0 three-pane workspace
// (conversation rail / timeline / files-info panel) with filters, unread divider,
// delivery ticks, attachment progress and a preview-before-send composer.
#pragma once

#include <QHash>
#include <QString>
#include <QWidget>

#include <functional>

class QButtonGroup;
class QDragEnterEvent;
class QDragLeaveEvent;
class QDropEvent;
class QLabel;
class QLineEdit;
class QListWidget;
class QShowEvent;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QScrollArea;
class QStackedWidget;
class QVBoxLayout;

namespace st::domain {
struct ChatMessage;
}

namespace st::host {
class ChatController;
}

namespace st::ui {

class ChatPage : public QWidget {
    Q_OBJECT

public:
    using LogCallback =
        std::function<void(const QString& event, const QString& result)>;
    using NotifyCallback =
        std::function<void(const QString& title, const QString& body)>;
    using OpenConnectionCallback = std::function<void()>;
    using CancelTransferCallback = std::function<void()>;

    explicit ChatPage(st::host::ChatController* controller, LogCallback log,
                      NotifyCallback notify, OpenConnectionCallback open_connection,
                      CancelTransferCallback cancel_transfer, QWidget* parent = nullptr);

    void refresh();
    void refreshThread();
    // Link state drives the composer/banner; called from GateWindow::refreshControllerState.
    void setLinkReady(bool ready);
    void setTransportLabel(const QString& label);
    // Tray notification click: open the page and select this peer.
    void focusConversation(const QString& peer_key);

signals:
    void conversationsChanged();

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    void buildUi();
    QWidget* buildLeftPanel();
    QWidget* buildChatPanel();
    QWidget* buildDetailPanel();
    void refreshConversations();
    void refreshThreadInternal();
    void refreshFiles();
    void refreshInfo();
    void updateHeader();
    void updateComposerEnabled();
    void updateDetailVisibility();
    void updateScrollPill();
    void selectPeer(const QString& peer_key, const QString& peer_name, bool mark_seen);
    void sendInput();
    void sendPending();
    void setPendingAttachment(const QString& path);
    void clearPendingAttachment();
    void chooseAttachment();
    void onMessageReceived(const QString& peer_key, const QString& peer_name,
                           const QString& preview);
    void appendTimeline();
    void addMessageRow(const st::domain::ChatMessage& message, bool grouped);
    void addFileBubble(QWidget* column, const st::domain::ChatMessage& message,
                       bool outgoing);
    void addTextBubble(QWidget* column, const st::domain::ChatMessage& message,
                       bool outgoing);
    void addMeta(QWidget* column, const st::domain::ChatMessage& message, bool outgoing);
    void addHoverTools(QWidget* row, QWidget* anchor,
                       const st::domain::ChatMessage& message);
    void showDropOverlay(bool show);
    void maybeMarkSeen();

    st::host::ChatController* chat_ = nullptr;
    LogCallback log_;
    NotifyCallback notify_;
    OpenConnectionCallback open_connection_;
    CancelTransferCallback cancel_transfer_;
    QString peer_key_;
    QString peer_name_;
    QString transport_label_;
    bool link_ready_ = false;
    bool details_open_ = true;
    bool marking_seen_ = false;
    int unread_on_open_ = 0;
    int filter_mode_ = 0;  // 0 all / 1 unread / 2 files
    QString search_;
    int file_filter_ = 0;  // 0 all / 1 image / 2 doc / 3 other
    QString pending_path_;

    QListWidget* conversations_ = nullptr;
    QStackedWidget* conv_stack_ = nullptr;
    QWidget* conv_empty_ = nullptr;
    QLabel* unread_pill_ = nullptr;
    QLineEdit* search_edit_ = nullptr;
    QButtonGroup* filter_group_ = nullptr;

    QStackedWidget* chat_stack_ = nullptr;
    QWidget* chat_view_ = nullptr;
    QWidget* chat_empty_ = nullptr;
    QLabel* peer_name_label_ = nullptr;
    QLabel* peer_meta_label_ = nullptr;
    QLabel* peer_avatar_ = nullptr;
    QPushButton* files_toggle_ = nullptr;
    QLabel* files_toggle_badge_ = nullptr;
    QWidget* offline_banner_ = nullptr;
    QScrollArea* scroll_ = nullptr;
    QWidget* messages_host_ = nullptr;
    QVBoxLayout* messages_layout_ = nullptr;
    QPushButton* scroll_pill_ = nullptr;
    QWidget* drop_overlay_ = nullptr;

    QPlainTextEdit* input_ = nullptr;
    QPushButton* send_button_ = nullptr;
    QPushButton* attach_button_ = nullptr;
    QWidget* attach_strip_ = nullptr;
    QLabel* attach_name_ = nullptr;
    QLabel* attach_size_ = nullptr;

    QWidget* detail_panel_ = nullptr;
    QStackedWidget* detail_stack_ = nullptr;
    QPushButton* file_tab_ = nullptr;
    QPushButton* info_tab_ = nullptr;
    QListWidget* files_list_ = nullptr;
    QWidget* info_view_ = nullptr;
    QLabel* info_device_ = nullptr;
    QLabel* info_transport_ = nullptr;
    QLabel* info_protocol_ = nullptr;
    QLabel* info_counts_ = nullptr;
    QLabel* info_unread_ = nullptr;
    QLabel* info_dir_ = nullptr;
    QHash<quint64, QProgressBar*> progress_bars_;
    QHash<quint64, QLabel*> progress_labels_;
};

}  // namespace st::ui