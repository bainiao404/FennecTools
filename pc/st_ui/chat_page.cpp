#include "chat_page.h"

#include <QApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QMimeData>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStyle>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

#include "st/host/app_controller.h"
#include "st/host/chat/chat_controller.h"
#include "widget_components.h"

namespace st::ui {
namespace {

class FileDropButton : public QPushButton {
public:
    explicit FileDropButton(const QString& text, QWidget* parent = nullptr)
        : QPushButton(text, parent) {
        setAcceptDrops(true);
    }

    std::function<void(const QString&)> on_file_dropped;

protected:
    void dragEnterEvent(QDragEnterEvent* event) override {
        if (localFile(event->mimeData()) != nullptr) {
            event->acceptProposedAction();
            setDragActive(true);
            return;
        }
        QPushButton::dragEnterEvent(event);
    }

    void dragLeaveEvent(QDragLeaveEvent* event) override {
        setDragActive(false);
        QPushButton::dragLeaveEvent(event);
    }

    void dropEvent(QDropEvent* event) override {
        setDragActive(false);
        const QString* path = localFile(event->mimeData());
        if (path != nullptr && on_file_dropped) {
            on_file_dropped(*path);
            event->acceptProposedAction();
            return;
        }
        QPushButton::dropEvent(event);
    }

private:
    static const QString* localFile(const QMimeData* data) {
        static QString path;
        if (data == nullptr || !data->hasUrls()) return nullptr;
        for (const QUrl& url : data->urls()) {
            if (url.isLocalFile() && QFileInfo::exists(url.toLocalFile())) {
                path = url.toLocalFile();
                return &path;
            }
        }
        return nullptr;
    }

    void setDragActive(bool active) {
        if (property("dragActive").toBool() == active) return;
        setProperty("dragActive", active);
        style()->unpolish(this);
        style()->polish(this);
    }
};

class ChatInput : public QPlainTextEdit {
public:
    explicit ChatInput(QWidget* parent = nullptr) : QPlainTextEdit(parent) {}

    std::function<void(const QString&)> on_file_dropped;

protected:
    void insertFromMimeData(const QMimeData* source) override {
        if (source != nullptr && source->hasUrls()) {
            for (const QUrl& url : source->urls()) {
                if (url.isLocalFile() && QFileInfo::exists(url.toLocalFile())) {
                    if (on_file_dropped) on_file_dropped(url.toLocalFile());
                    return;
                }
            }
        }
        QPlainTextEdit::insertFromMimeData(source);
    }
};

QString format_size(qint64 bytes) {
    if (bytes >= 1024LL * 1024LL * 1024LL) {
        return QStringLiteral("%1 GB").arg(
            static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
    }
    if (bytes >= 1024LL * 1024LL) {
        return QStringLiteral("%1 MB").arg(static_cast<double>(bytes) / (1024.0 * 1024.0),
                                           0, 'f', 2);
    }
    if (bytes >= 1024) {
        return QStringLiteral("%1 KB").arg(static_cast<double>(bytes) / 1024.0, 0, 'f', 1);
    }
    return QStringLiteral("%1 B").arg(bytes);
}

void clearLayout(QLayout* layout) {
    if (layout == nullptr) return;
    while (QLayoutItem* item = layout->takeAt(0)) {
        if (QWidget* widget = item->widget()) widget->deleteLater();
        delete item;
    }
}

QString transferText(st::domain::TransferState state) {
    using st::domain::TransferState;
    switch (state) {
        case TransferState::Queued:
            return QStringLiteral("排队中");
        case TransferState::Sending:
            return QStringLiteral("发送中");
        case TransferState::WaitAccept:
            return QStringLiteral("等待接收");
        case TransferState::Receiving:
            return QStringLiteral("接收中");
        case TransferState::Completed:
            return QStringLiteral("已完成");
        case TransferState::Failed:
            return QStringLiteral("失败");
        case TransferState::Cancelled:
            return QStringLiteral("已取消");
        case TransferState::None:
            break;
    }
    return QString();
}

QString deliveryText(st::domain::DeliveryState state) {
    using st::domain::DeliveryState;
    switch (state) {
        case DeliveryState::Sent:
            return QStringLiteral("已发送");
        case DeliveryState::Delivered:
            return QStringLiteral("已送达");
        case DeliveryState::Failed:
            return QStringLiteral("发送失败");
    }
    return QString();
}

}  // namespace

ChatPage::ChatPage(st::host::AppController* controller, LogCallback log,
                   NotifyCallback notify, QWidget* parent)
    : QWidget(parent),
      controller_(controller),
      log_(std::move(log)),
      notify_(std::move(notify)) {
    setObjectName(QStringLiteral("page-2"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(28, 20, 28, 24);
    layout->setSpacing(14);
    auto* columns = new QHBoxLayout();
    columns->setContentsMargins(0, 0, 0, 0);
    columns->setSpacing(14);

    auto* list_card = makeCard(this);
    auto* list_layout = new QVBoxLayout(list_card);
    list_layout->setContentsMargins(0, 0, 0, 0);
    list_layout->setSpacing(0);

    conversations_ = new QListWidget(list_card);
    conversations_->setObjectName(QStringLiteral("chatConversations"));
    conversations_->setAccessibleName(QStringLiteral("会话列表"));
    conversations_->setFrameShape(QFrame::NoFrame);
    conversations_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    conversations_->setMinimumWidth(280);
    conversations_->setMaximumWidth(340);
    list_layout->addWidget(conversations_, 1);
    columns->addWidget(list_card);
    connect(conversations_, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0) return;
        auto* item = conversations_->item(row);
        if (item == nullptr) return;
        selectPeer(item->data(Qt::UserRole).toString(),
                   item->data(Qt::UserRole + 1).toString(), true);
    });

    auto* right = makeCard(this);
    auto* right_layout = new QVBoxLayout(right);
    right_layout->setContentsMargins(18, 14, 18, 14);
    right_layout->setSpacing(8);

    auto* peer_row = new QHBoxLayout();
    peer_row->setSpacing(8);
    auto* peer_text = new QVBoxLayout();
    peer_text->setSpacing(2);
    peer_name_ = new QLabel(QStringLiteral("未选择会话"), right);
    peer_name_->setObjectName(QStringLiteral("chatPeerName"));
    peer_name_->setAccessibleName(QStringLiteral("当前会话: 未选择"));
    peer_text->addWidget(peer_name_);
    peer_meta_ = new QLabel(QStringLiteral("连接手机后，从左侧选择会话或等待新消息"), right);
    peer_meta_->setObjectName(QStringLiteral("chatPeerMeta"));
    peer_meta_->setAccessibleName(QStringLiteral("会话状态"));
    peer_text->addWidget(peer_meta_);
    peer_row->addLayout(peer_text, 1);
    right_layout->addLayout(peer_row);

    tabs_ = new QTabWidget(right);
    tabs_->setObjectName(QStringLiteral("chatTabs"));
    tabs_->setAccessibleName(QStringLiteral("会话内容"));
    tabs_->setDocumentMode(true);

    auto* chat_tab = new QWidget(tabs_);
    auto* chat_layout = new QVBoxLayout(chat_tab);
    chat_layout->setContentsMargins(0, 4, 0, 0);
    chat_layout->setSpacing(8);

    scroll_ = new QScrollArea(chat_tab);
    scroll_->setObjectName(QStringLiteral("chatMessagesScroll"));
    scroll_->setWidgetResizable(true);
    scroll_->setFrameShape(QFrame::NoFrame);
    messages_host_ = new QWidget(scroll_);
    messages_host_->setObjectName(QStringLiteral("chatMessagesHost"));
    messages_layout_ = new QVBoxLayout(messages_host_);
    messages_layout_->setContentsMargins(4, 4, 4, 8);
    messages_layout_->setSpacing(6);
    messages_layout_->addStretch(1);
    scroll_->setWidget(messages_host_);
    chat_layout->addWidget(scroll_, 1);

    auto* composer = new QHBoxLayout();
    composer->setSpacing(8);
    auto* chat_input = new ChatInput(chat_tab);
    input_ = chat_input;
    input_->setObjectName(QStringLiteral("chatInput"));
    input_->setAccessibleName(QStringLiteral("消息输入框"));
    input_->setPlaceholderText(QStringLiteral("输入消息，或把文件拖到这里发送…"));
    input_->setFixedHeight(64);
    chat_input->on_file_dropped = [this](const QString& path) { sendAttachmentFile(path); };
    composer->addWidget(input_, 1);
    auto* attach_button = new FileDropButton(QStringLiteral("附件"), chat_tab);
    attach_button_ = attach_button;
    attach_button->on_file_dropped = [this](const QString& path) {
        sendAttachmentFile(path);
    };
    attach_button_->setObjectName(QStringLiteral("chatAttach"));
    attach_button_->setAccessibleName(QStringLiteral("发送附件"));
    attach_button_->setToolTip(QStringLiteral("点击选择文件，或把文件拖放到输入框"));
    attach_button_->setCursor(Qt::PointingHandCursor);
    connect(attach_button_, &QPushButton::clicked, this, [this]() {
        const QString path = QFileDialog::getOpenFileName(this,
                                                          QStringLiteral("发送附件到手机"));
        if (!path.isEmpty()) sendAttachmentFile(path);
    });
    composer->addWidget(attach_button_);
    send_button_ = new QPushButton(QStringLiteral("发送"), chat_tab);
    send_button_->setObjectName(QStringLiteral("chatSend"));
    send_button_->setAccessibleName(QStringLiteral("发送消息"));
    send_button_->setCursor(Qt::PointingHandCursor);
    connect(send_button_, &QPushButton::clicked, this, &ChatPage::sendInput);
    composer->addWidget(send_button_);
    chat_layout->addLayout(composer);
    tabs_->addTab(chat_tab, QStringLiteral("聊天"));

    files_table_ = new QTableWidget(0, 5, tabs_);
    files_table_->setObjectName(QStringLiteral("chatFilesTable"));
    files_table_->setAccessibleName(QStringLiteral("会话文件列表"));
    files_table_->setHorizontalHeaderLabels(
        {QStringLiteral("时间"), QStringLiteral("文件"), QStringLiteral("大小"),
         QStringLiteral("状态"), QStringLiteral("方向")});
    files_table_->horizontalHeader()->setSectionResizeMode(0,
                                                           QHeaderView::ResizeToContents);
    files_table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    files_table_->horizontalHeader()->setSectionResizeMode(2,
                                                           QHeaderView::ResizeToContents);
    files_table_->horizontalHeader()->setSectionResizeMode(3,
                                                           QHeaderView::ResizeToContents);
    files_table_->horizontalHeader()->setSectionResizeMode(4,
                                                           QHeaderView::ResizeToContents);
    files_table_->verticalHeader()->setVisible(false);
    files_table_->verticalHeader()->setDefaultSectionSize(34);
    files_table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    files_table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    files_table_->setShowGrid(false);
    files_table_->setContentsMargins(4, 4, 4, 4);
    connect(files_table_, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
        auto* item = files_table_->item(row, 1);
        if (item == nullptr) return;
        const QString path = item->data(Qt::UserRole).toString();
        if (path.isEmpty() || !QFileInfo::exists(path)) return;
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    });
    tabs_->addTab(files_table_, QStringLiteral("文件"));
    right_layout->addWidget(tabs_, 1);
    columns->addWidget(right, 1);
    layout->addLayout(columns, 1);

    if (controller_ != nullptr) {
        if (auto* chat = controller_->chatController()) {
            connect(chat, &st::host::ChatController::conversationsChanged, this,
                    [this]() { refresh(); });
            connect(chat, &st::host::ChatController::messagesChanged, this,
                    [this](const QString& peer_key) {
                        if (peer_key == peer_key_) refreshThread();
                    });
            connect(chat, &st::host::ChatController::messageReceived, this,
                    &ChatPage::onMessageReceived);
        }
    }
    selectPeer(QString(), QString(), false);
    refresh();
}

void ChatPage::refresh() {
    if (conversations_ == nullptr) return;
    auto* chat = controller_ != nullptr ? controller_->chatController() : nullptr;
    const QString previous = peer_key_;
    const QSignalBlocker blocker(conversations_);
    {
        conversations_->clear();
        if (chat == nullptr) {
            selectPeer(QString(), QString(), false);
            return;
        }
        const auto conversations = chat->conversations();
        for (const auto& conversation : conversations) {
            auto* item = new QListWidgetItem(conversations_);
            item->setData(Qt::UserRole, conversation.peer_key);
            item->setData(Qt::UserRole + 1, conversation.peer_name);
            item->setSizeHint(QSize(0, 68));
            item->setToolTip(conversation.peer_name);

            auto* widget = new QWidget(conversations_);
            auto* row = new QHBoxLayout(widget);
            row->setContentsMargins(8, 7, 8, 7);
            row->setSpacing(10);
            auto* avatar = new QLabel(
                conversation.peer_name.isEmpty() ? QStringLiteral("?")
                                                 : conversation.peer_name.left(1),
                widget);
            avatar->setObjectName(QStringLiteral("convAvatar"));
            avatar->setFixedSize(40, 40);
            avatar->setAlignment(Qt::AlignCenter);
            row->addWidget(avatar);

            auto* text_column = new QVBoxLayout();
            text_column->setSpacing(2);
            auto* name_row = new QHBoxLayout();
            name_row->setSpacing(6);
            auto* name = new QLabel(conversation.peer_name, widget);
            name->setObjectName(QStringLiteral("convName"));
            name->setText(conversation.peer_name.left(16));
            name->setMaximumWidth(124);
            name_row->addWidget(name, 1);
            auto* time = new QLabel(widget);
            time->setObjectName(QStringLiteral("convTime"));
            if (conversation.last_message_at_ms > 0) {
                time->setText(QDateTime::fromMSecsSinceEpoch(conversation.last_message_at_ms)
                                  .toString(QStringLiteral("MM-dd HH:mm")));
            }
            name_row->addWidget(time, 0, Qt::AlignRight);
            text_column->addLayout(name_row);

            auto* preview_row = new QHBoxLayout();
            preview_row->setSpacing(6);
            auto* preview = new QLabel(widget);
            preview->setObjectName(QStringLiteral("convPreview"));
            QString preview_text = QStringLiteral("尚无消息");
            const auto newest = chat->messages(conversation.peer_key, 0, 1);
            if (!newest.isEmpty()) {
                const auto& message = newest.front();
                if (message.kind == st::domain::MessageKind::Text) {
                    preview_text = message.text.simplified();
                } else if (message.attachment.has_value()) {
                    preview_text = QStringLiteral("附件：") + message.attachment->name;
                }
            }
            preview->setText(preview_text.left(42));
            preview_row->addWidget(preview, 1);
            if (conversation.unread_count > 0) {
                auto* badge = new QLabel(
                    conversation.unread_count > 99
                        ? QStringLiteral("99+")
                        : QString::number(conversation.unread_count),
                    widget);
                badge->setObjectName(QStringLiteral("convBadge"));
                badge->setAlignment(Qt::AlignCenter);
                badge->setMinimumWidth(18);
                badge->setFixedHeight(16);
                preview_row->addWidget(badge, 0, Qt::AlignRight);
            }
            text_column->addLayout(preview_row);
            row->addLayout(text_column, 1);
            conversations_->setItemWidget(item, widget);
        }
    }

    int target = -1;
    for (int i = 0; i < conversations_->count(); ++i) {
        if (conversations_->item(i)->data(Qt::UserRole).toString() == previous) {
            target = i;
            break;
        }
    }
    if (target < 0 && conversations_->count() > 0) target = 0;
    if (target >= 0) {
        conversations_->setCurrentRow(target);
        auto* item = conversations_->item(target);
        selectPeer(item->data(Qt::UserRole).toString(),
                   item->data(Qt::UserRole + 1).toString(), false);
    } else {
        selectPeer(QString(), QString(), false);
    }
}

void ChatPage::selectPeer(const QString& peer_key, const QString& peer_name,
                          bool mark_seen) {
    peer_key_ = peer_key;
    if (peer_name_ != nullptr) {
        const QString title = peer_name.isEmpty() ? QStringLiteral("未选择会话") : peer_name;
        peer_name_->setText(title);
        peer_name_->setAccessibleName(QStringLiteral("当前会话: ") + title);
    }
    if (peer_meta_ != nullptr) {
        peer_meta_->setText(peer_key.isEmpty()
                                ? QStringLiteral("连接手机后，从左侧选择会话或等待新消息")
                                : QStringLiteral("会话已保存 · 附件自动接收 · 协议 v2.0"));
    }
    updateComposerEnabled();
    refreshThread();
    if (mark_seen && !peer_key.isEmpty()) {
        auto* chat = controller_ != nullptr ? controller_->chatController() : nullptr;
        if (chat != nullptr) {
            QTimer::singleShot(0, this, [this, chat, peer_key]() {
                chat->markSeen(peer_key);
            });
        }
    }
}

void ChatPage::updateComposerEnabled() {
    const bool enabled = link_ready_ && !peer_key_.isEmpty();
    if (input_ != nullptr) input_->setEnabled(enabled);
    if (send_button_ != nullptr) send_button_->setEnabled(enabled);
    if (attach_button_ != nullptr) attach_button_->setEnabled(enabled);
}

void ChatPage::setLinkReady(bool ready) {
    if (link_ready_ == ready) return;
    link_ready_ = ready;
    updateComposerEnabled();
}

void ChatPage::refreshThread() {
    if (messages_layout_ == nullptr) return;
    clearLayout(messages_layout_);
    auto* chat = controller_ != nullptr ? controller_->chatController() : nullptr;
    if (files_table_ != nullptr) files_table_->setRowCount(0);
    if (chat == nullptr || peer_key_.isEmpty()) {
        auto* empty = new QLabel(QStringLiteral("连接手机后，这里会显示会话与消息。"),
                                 messages_host_);
        empty->setObjectName(QStringLiteral("chatEmpty"));
        empty->setAlignment(Qt::AlignCenter);
        empty->setWordWrap(true);
        messages_layout_->addStretch(1);
        messages_layout_->addWidget(empty);
        messages_layout_->addStretch(1);
        return;
    }

    const auto messages = chat->messages(peer_key_, 0, 200);
    qInfo() << "[chat-ui] thread" << peer_key_ << "messages=" << messages.size();
    if (messages.isEmpty()) {
        auto* empty = new QLabel(QStringLiteral("还没有消息，发第一条吧。"), messages_host_);
        empty->setObjectName(QStringLiteral("chatEmpty"));
        empty->setAlignment(Qt::AlignCenter);
        messages_layout_->addStretch(1);
        messages_layout_->addWidget(empty);
        messages_layout_->addStretch(1);
    } else {
        for (int i = messages.size() - 1; i >= 0; --i) {
            appendMessage(messages[i]);
        }
        messages_layout_->addStretch(1);
        QTimer::singleShot(0, this, [this]() {
            if (scroll_ == nullptr) return;
            auto* bar = scroll_->verticalScrollBar();
            bar->setValue(bar->maximum());
        });
    }

    if (files_table_ != nullptr) {
        const auto files = chat->messages(peer_key_, 0, 500);
        int row = 0;
        for (const auto& message : files) {
            if (message.kind != st::domain::MessageKind::File ||
                !message.attachment.has_value()) {
                continue;
            }
            const auto& attachment = *message.attachment;
            files_table_->insertRow(row);
            files_table_->setItem(
                row, 0,
                new QTableWidgetItem(QDateTime::fromMSecsSinceEpoch(message.sent_at_ms)
                                         .toString(QStringLiteral("MM-dd HH:mm"))));
            auto* name = new QTableWidgetItem(attachment.name);
            name->setData(Qt::UserRole, attachment.local_path);
            files_table_->setItem(row, 1, name);
            files_table_->setItem(row, 2,
                                  new QTableWidgetItem(format_size(attachment.size)));
            const QString state =
                message.transfer == st::domain::TransferState::Completed
                    ? (message.direction == st::domain::MessageDirection::Out
                           ? QStringLiteral("已送达")
                           : QStringLiteral("已接收"))
                    : transferText(message.transfer);
            files_table_->setItem(row, 3, new QTableWidgetItem(state));
            files_table_->setItem(
                row, 4,
                new QTableWidgetItem(message.direction == st::domain::MessageDirection::Out
                                         ? QStringLiteral("发送")
                                         : QStringLiteral("接收")));
            ++row;
        }
    }
}

void ChatPage::appendMessage(const st::domain::ChatMessage& message) {
    if (messages_layout_ == nullptr) return;
    const bool outgoing = message.direction == st::domain::MessageDirection::Out;
    const bool file = message.kind == st::domain::MessageKind::File;

    auto* row_widget = new QWidget(messages_host_);
    auto* row = new QHBoxLayout(row_widget);
    row->setContentsMargins(0, 3, 0, 3);
    row->setSpacing(0);

    auto* column_widget = new QWidget(row_widget);
    auto* column = new QVBoxLayout(column_widget);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(3);

    auto* bubble = new QFrame(column_widget);
    bubble->setObjectName(file ? QStringLiteral("chatBubbleFile")
                               : (outgoing ? QStringLiteral("chatBubbleOut")
                                           : QStringLiteral("chatBubbleIn")));
    bubble->setFrameShape(QFrame::NoFrame);
    bubble->setMaximumWidth(560);
    auto* bubble_layout = new QVBoxLayout(bubble);
    bubble_layout->setContentsMargins(13, 9, 13, 9);
    bubble_layout->setSpacing(6);

    if (file && message.attachment.has_value()) {
        const auto& attachment = *message.attachment;
        if (!attachment.thumbnail_path.isEmpty()) {
            QPixmap preview(attachment.thumbnail_path);
            if (!preview.isNull()) {
                auto* image = new QLabel(bubble);
                image->setPixmap(
                    preview.scaled(320, 220, Qt::KeepAspectRatio, Qt::SmoothTransformation));
                image->setAlignment(Qt::AlignLeft);
                bubble_layout->addWidget(image);
            }
        }
        QString body = attachment.name + QStringLiteral("\n") + format_size(attachment.size);
        if (message.transfer != st::domain::TransferState::Completed &&
            message.transfer != st::domain::TransferState::None) {
            body += QStringLiteral(" · ") + transferText(message.transfer);
        }
        bubble->setMinimumWidth(300);
        auto* text = new QLabel(body, bubble);
        text->setObjectName(QStringLiteral("bubbleTextFile"));
        text->setWordWrap(true);
        text->setTextFormat(Qt::PlainText);
        text->setTextInteractionFlags(Qt::TextSelectableByMouse);
        bubble_layout->addWidget(text);
        if (!attachment.local_path.isEmpty() && QFileInfo::exists(attachment.local_path)) {
            auto* open = new QPushButton(QStringLiteral("打开文件"), bubble);
            open->setObjectName(QStringLiteral("chatOpenFile"));
            open->setCursor(Qt::PointingHandCursor);
            const QString path = attachment.local_path;
            connect(open, &QPushButton::clicked, this, [path]() {
                QDesktopServices::openUrl(QUrl::fromLocalFile(path));
            });
            bubble_layout->addWidget(open, 0, Qt::AlignLeft);
        }
    } else {
        auto* text = new QLabel(message.text, bubble);
        text->setObjectName(outgoing ? QStringLiteral("bubbleTextOut")
                                     : QStringLiteral("bubbleTextIn"));
        text->setWordWrap(true);
        text->setTextFormat(Qt::PlainText);
        text->setTextInteractionFlags(Qt::TextSelectableByMouse);
        const int ideal = text->fontMetrics().horizontalAdvance(message.text) + 34;
        text->setMinimumWidth(std::clamp(ideal, 100, 460));
        bubble_layout->addWidget(text);
    }
    column->addWidget(bubble, 0, outgoing ? Qt::AlignRight : Qt::AlignLeft);

    QString meta = QDateTime::fromMSecsSinceEpoch(message.sent_at_ms)
                       .toString(QStringLiteral("HH:mm"));
    if (file) {
        if (message.transfer == st::domain::TransferState::Completed) {
            meta += outgoing ? QStringLiteral(" · 已送达") : QStringLiteral(" · 已接收");
        } else if (message.transfer != st::domain::TransferState::None) {
            meta += QStringLiteral(" · ") + transferText(message.transfer);
        }
    } else {
        meta += QStringLiteral(" · ") +
                (outgoing ? deliveryText(message.delivery) : QStringLiteral("已接收"));
    }
    auto* meta_label = new QLabel(meta, column_widget);
    meta_label->setObjectName(outgoing ? QStringLiteral("chatMetaOut")
                                       : QStringLiteral("chatMetaIn"));
    meta_label->setAlignment(outgoing ? Qt::AlignRight : Qt::AlignLeft);
    column->addWidget(meta_label);

    if (outgoing) {
        row->addStretch(1);
        row->addWidget(column_widget);
    } else {
        row->addWidget(column_widget);
        row->addStretch(1);
    }
    messages_layout_->addWidget(row_widget);
}

void ChatPage::sendInput() {
    if (input_ == nullptr || peer_key_.isEmpty() || controller_ == nullptr) return;
    auto* chat = controller_->chatController();
    if (chat == nullptr) return;
    const QString text = input_->toPlainText().trimmed();
    if (text.isEmpty()) return;
    QString error;
    if (!chat->sendText(peer_key_, text, &error)) {
        QMessageBox::warning(this, QStringLiteral("发送消息"), error);
        return;
    }
    input_->clear();
    if (log_) log_(QStringLiteral("消息发送"), text.left(40));
}

void ChatPage::sendAttachmentFile(const QString& path) {
    if (peer_key_.isEmpty() || controller_ == nullptr) {
        QMessageBox::information(this, QStringLiteral("发送附件"),
                                 QStringLiteral("请先在左侧选择会话。"));
        return;
    }
    auto* chat = controller_->chatController();
    if (chat == nullptr) return;
    const QFileInfo info(path);
    if (!info.isFile()) return;
    QString error;
    if (!chat->sendAttachment(peer_key_, path, {}, &error)) {
        QMessageBox::warning(this, QStringLiteral("发送附件"), error);
        return;
    }
    if (log_) log_(QStringLiteral("附件发送"), info.fileName());
}

void ChatPage::onMessageReceived(const QString& peer_key, const QString& peer_name,
                                 const QString& preview) {
    const bool viewing = isVisible() && isActiveWindow() && peer_key_ == peer_key;
    if (log_) {
        log_(QStringLiteral("新消息"),
             QStringLiteral("%1: %2").arg(peer_name, preview.left(60)));
    }
    if (viewing) return;
    if (notify_) {
        const QString body = preview.startsWith(QStringLiteral("收到附件"))
                                 ? QStringLiteral("收到一个附件")
                                 : QStringLiteral("收到一条新消息");
        notify_(QStringLiteral("SimpleTouch · ") + peer_name, body);
    }
    QApplication::alert(this);
}

}  // namespace st::ui