#include "chat_page.h"

#include <QApplication>
#include <QButtonGroup>
#include <QClipboard>
#include <QDate>
#include <QDateTime>
#include <QDesktopServices>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QEnterEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPixmap>
#include <QProgressBar>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QStackedWidget>
#include <QTimer>
#include <QStringList>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

#include "fennec/host/chat/chat_controller.h"
#include "components/widget_components.h"

namespace fennec::ui {
namespace {

constexpr int kGroupGapMs = 5 * 60 * 1000;

QString format_size(qint64 bytes) {
    if (bytes >= 1024LL * 1024LL * 1024LL) {
        return QStringLiteral("%1 GB").arg(
            static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
    }
    if (bytes >= 1024LL * 1024LL) {
        return QStringLiteral("%1 MB").arg(
            static_cast<double>(bytes) / (1024.0 * 1024.0), 0, 'f', 2);
    }
    if (bytes >= 1024) {
        return QStringLiteral("%1 KB").arg(static_cast<double>(bytes) / 1024.0, 0, 'f', 1);
    }
    return QStringLiteral("%1 B").arg(bytes);
}

QString format_clock(qint64 ms) {
    return QDateTime::fromMSecsSinceEpoch(ms).toString(QStringLiteral("HH:mm"));
}

QString format_day_label(const QDate& date, const QDate& today) {
    if (date == today) return QStringLiteral("今天");
    if (date == today.addDays(-1)) return QStringLiteral("昨天");
    if (date.year() == today.year()) {
        return QStringLiteral("%1月%2日").arg(date.month()).arg(date.day());
    }
    return QStringLiteral("%1年%2月%3日")
        .arg(date.year())
        .arg(date.month())
        .arg(date.day());
}

QString format_conversation_time(qint64 ms, const QDate& today) {
    if (ms <= 0) return {};
    const auto date = QDateTime::fromMSecsSinceEpoch(ms).date();
    if (date == today) return format_clock(ms);
    if (date == today.addDays(-1)) return QStringLiteral("昨天");
    if (date.year() == today.year()) {
        return date.toString(QStringLiteral("MM-dd"));
    }
    return date.toString(QStringLiteral("yyyy-MM-dd"));
}

enum class FileCategory { Image, Doc, Other };

FileCategory category_of(const fennec::domain::AttachmentMeta& attachment) {
    const auto ext = QFileInfo(attachment.name).suffix().toLower();
    static const QStringList images = {QStringLiteral("png"), QStringLiteral("jpg"),
                                       QStringLiteral("jpeg"), QStringLiteral("webp"),
                                       QStringLiteral("gif"), QStringLiteral("bmp"),
                                       QStringLiteral("heic")};
    static const QStringList docs = {QStringLiteral("pdf"), QStringLiteral("doc"),
                                     QStringLiteral("docx"), QStringLiteral("txt"),
                                     QStringLiteral("md"), QStringLiteral("rtf"),
                                     QStringLiteral("csv"), QStringLiteral("xls"),
                                     QStringLiteral("xlsx"), QStringLiteral("ppt"),
                                     QStringLiteral("pptx")};
    if (attachment.mime.startsWith(QStringLiteral("image/")) || images.contains(ext)) {
        return FileCategory::Image;
    }
    if (attachment.mime.startsWith(QStringLiteral("text/")) || docs.contains(ext)) {
        return FileCategory::Doc;
    }
    return FileCategory::Other;
}

QString category_label(const fennec::domain::AttachmentMeta& attachment) {
    switch (category_of(attachment)) {
        case FileCategory::Image:
            return QStringLiteral("图片");
        case FileCategory::Doc:
            return QStringLiteral("文档");
        case FileCategory::Other:
            if (attachment.mime.startsWith(QStringLiteral("video/"))) return QStringLiteral("视频");
            if (attachment.mime.startsWith(QStringLiteral("audio/"))) return QStringLiteral("音频");
            return QStringLiteral("文件");
    }
    return {};
}

QString transfer_text(fennec::domain::TransferState state) {
    using fennec::domain::TransferState;
    switch (state) {
        case TransferState::Queued:
            return QStringLiteral("排队中");
        case TransferState::Sending:
            return QStringLiteral("发送中");
        case TransferState::WaitAccept:
            return QStringLiteral("等待对方接收");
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
    return {};
}

QString delivery_text(fennec::domain::DeliveryState state) {
    using fennec::domain::DeliveryState;
    switch (state) {
        case DeliveryState::Sent:
            return QStringLiteral("已发送");
        case DeliveryState::Delivered:
            return QStringLiteral("已送达");
        case DeliveryState::Failed:
            return QStringLiteral("发送失败");
    }
    return {};
}

bool is_image(const fennec::domain::AttachmentMeta& attachment) {
    return category_of(attachment) == FileCategory::Image;
}

struct TimelineEntry {
    enum class Type { Day, Unread, Message };
    Type type = Type::Message;
    QString label;
    fennec::domain::ChatMessage message;
    bool grouped = false;
};

QVector<TimelineEntry> build_timeline(QVector<fennec::domain::ChatMessage> newest_first,
                                      int unread_on_open) {
    std::reverse(newest_first.begin(), newest_first.end());
    QVector<TimelineEntry> entries;
    if (newest_first.isEmpty()) return entries;
    const QDate today = QDate::currentDate();
    const int total = newest_first.size();
    const int unread = std::clamp(unread_on_open, 0, total);
    const int boundary = total - unread;
    QDate previous_date;
    qint64 previous_sent = 0;
    bool previous_out = false;
    bool had_previous = false;
    bool group_broken = true;
    for (int i = 0; i < total; ++i) {
        const auto& message = newest_first.at(i);
        const auto date = QDateTime::fromMSecsSinceEpoch(message.sent_at_ms).date();
        if (date != previous_date) {
            TimelineEntry day;
            day.type = TimelineEntry::Type::Day;
            day.label = format_day_label(date, today);
            entries.append(day);
            previous_date = date;
            had_previous = false;
            group_broken = true;
        }
        if (unread > 0 && i == boundary) {
            TimelineEntry divider;
            divider.type = TimelineEntry::Type::Unread;
            entries.append(divider);
            group_broken = true;
        }
        const bool outgoing = message.direction == fennec::domain::MessageDirection::Out;
        const bool grouped = !group_broken && had_previous && previous_out == outgoing &&
                             message.sent_at_ms >= previous_sent &&
                             message.sent_at_ms - previous_sent <= kGroupGapMs;
        TimelineEntry entry;
        entry.type = TimelineEntry::Type::Message;
        entry.message = message;
        entry.grouped = grouped;
        entries.append(entry);
        previous_sent = message.sent_at_ms;
        previous_out = outgoing;
        had_previous = true;
        group_broken = false;
    }
    return entries;
}

void clearLayout(QLayout* layout) {
    if (layout == nullptr) return;
    while (QLayoutItem* item = layout->takeAt(0)) {
        if (QWidget* widget = item->widget()) widget->deleteLater();
        delete item;
    }
}

QFrame* makeLine(QWidget* parent) {
    auto* line = new QFrame(parent);
    line->setObjectName(QStringLiteral("chatUnreadLine"));
    line->setFixedHeight(1);
    line->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    return line;
}

/** Row that reveals an absolutely-positioned tool strip on hover. */
class HoverRow : public QWidget {
public:
    explicit HoverRow(QWidget* parent = nullptr) : QWidget(parent) {}

    void setTools(QWidget* tools, QWidget* anchor, bool outgoing) {
        tools_ = tools;
        anchor_ = anchor;
        outgoing_ = outgoing;
        if (tools_ != nullptr) {
            tools_->setParent(this);
            tools_->hide();
        }
    }

    void positionTools() {
        if (tools_ == nullptr || anchor_ == nullptr) return;
        tools_->adjustSize();
        const QPoint anchor_pos = anchor_->mapTo(this, QPoint(0, 0));
        const int x = outgoing_
                          ? std::max(0, anchor_pos.x() + anchor_->width() - tools_->width())
                          : anchor_pos.x();
        const int y = std::max(0, anchor_pos.y() - tools_->height() - 2);
        tools_->move(x, y);
        tools_->raise();
    }

protected:
    void enterEvent(QEnterEvent* event) override {
        QWidget::enterEvent(event);
        if (tools_ != nullptr) {
            positionTools();
            tools_->show();
        }
    }
    void leaveEvent(QEvent* event) override {
        if (tools_ != nullptr) tools_->hide();
        QWidget::leaveEvent(event);
    }
    void resizeEvent(QResizeEvent* event) override {
        QWidget::resizeEvent(event);
        positionTools();
    }

private:
    QWidget* tools_ = nullptr;
    QWidget* anchor_ = nullptr;
    bool outgoing_ = false;
};

/** Composer: Enter sends, Shift+Enter inserts a newline; drops become pending attachments. */
class ChatInput : public QPlainTextEdit {
public:
    explicit ChatInput(QWidget* parent = nullptr) : QPlainTextEdit(parent) {}

    std::function<void()> on_send;
    std::function<void(const QString&)> on_file_dropped;
    std::function<void(bool)> on_drag_state;

protected:
    void keyPressEvent(QKeyEvent* event) override {
        const bool enter = event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter;
        if (enter && !event->isAutoRepeat() &&
            (event->modifiers() & Qt::ShiftModifier) == 0) {
            if (on_send) on_send();
            return;
        }
        QPlainTextEdit::keyPressEvent(event);
    }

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

    void dragEnterEvent(QDragEnterEvent* event) override {
        if (event->mimeData()->hasUrls()) {
            event->acceptProposedAction();
            if (on_drag_state) on_drag_state(true);
            return;
        }
        QPlainTextEdit::dragEnterEvent(event);
    }
    void dragLeaveEvent(QDragLeaveEvent* event) override {
        if (on_drag_state) on_drag_state(false);
        QPlainTextEdit::dragLeaveEvent(event);
    }
    void dropEvent(QDropEvent* event) override {
        if (on_drag_state) on_drag_state(false);
        if (event->mimeData()->hasUrls()) {
            for (const QUrl& url : event->mimeData()->urls()) {
                if (url.isLocalFile() && QFileInfo::exists(url.toLocalFile())) {
                    if (on_file_dropped) on_file_dropped(url.toLocalFile());
                    event->acceptProposedAction();
                    return;
                }
            }
        }
        QPlainTextEdit::dropEvent(event);
    }
};

class FileDropButton : public QPushButton {
public:
    explicit FileDropButton(const QString& text, QWidget* parent = nullptr)
        : QPushButton(text, parent) {
        setAcceptDrops(true);
    }

    std::function<void(const QString&)> on_file_dropped;
    std::function<void(bool)> on_drag_state;

protected:
    void dragEnterEvent(QDragEnterEvent* event) override {
        if (event->mimeData()->hasUrls()) {
            event->acceptProposedAction();
            setDragActive(true);
            if (on_drag_state) on_drag_state(true);
            return;
        }
        QPushButton::dragEnterEvent(event);
    }
    void dragLeaveEvent(QDragLeaveEvent* event) override {
        setDragActive(false);
        if (on_drag_state) on_drag_state(false);
        QPushButton::dragLeaveEvent(event);
    }
    void dropEvent(QDropEvent* event) override {
        setDragActive(false);
        if (on_drag_state) on_drag_state(false);
        if (event->mimeData()->hasUrls()) {
            for (const QUrl& url : event->mimeData()->urls()) {
                if (url.isLocalFile() && QFileInfo::exists(url.toLocalFile())) {
                    if (on_file_dropped) on_file_dropped(url.toLocalFile());
                    event->acceptProposedAction();
                    return;
                }
            }
        }
        QPushButton::dropEvent(event);
    }

private:
    void setDragActive(bool active) {
        if (property("dragActive").toBool() == active) return;
        setProperty("dragActive", active);
        style()->unpolish(this);
        style()->polish(this);
    }
};

QPushButton* makeHeadButton(const QString& icon, const QString& tip, QWidget* parent) {
    auto* button = new QPushButton(parent);
    button->setObjectName(QStringLiteral("msgHeadButton"));
    button->setIcon(tintedIcon(icon, QColor(QStringLiteral("#8A8D96"))));
    button->setIconSize(QSize(17, 17));
    button->setFixedSize(30, 30);
    button->setToolTip(tip);
    button->setAccessibleName(tip);
    button->setCursor(Qt::PointingHandCursor);
    return button;
}

QPushButton* makeFilterChip(const QString& text, int id, QWidget* parent,
                            QButtonGroup* group) {
    auto* button = new QPushButton(text, parent);
    button->setObjectName(QStringLiteral("msgFilter"));
    button->setCheckable(true);
    button->setCursor(Qt::PointingHandCursor);
    button->setFlat(true);
    group->addButton(button, id);
    return button;
}

QWidget* makeCenteredLabel(const QString& text, const QString& object_name,
                           QWidget* parent) {
    auto* wrap = new QWidget(parent);
    auto* layout = new QHBoxLayout(wrap);
    layout->setContentsMargins(0, 14, 0, 10);
    layout->addStretch(1);
    auto* label = new QLabel(text, wrap);
    label->setObjectName(object_name);
    label->setAccessibleName(text);
    layout->addWidget(label);
    layout->addStretch(1);
    return wrap;
}

}  // namespace

ChatPage::ChatPage(fennec::host::ChatController* controller, LogCallback log,
                   NotifyCallback notify, OpenConnectionCallback open_connection,
                   CancelTransferCallback cancel_transfer, QWidget* parent)
    : QWidget(parent),
      chat_(controller),
      log_(std::move(log)),
      notify_(std::move(notify)),
      open_connection_(std::move(open_connection)),
      cancel_transfer_(std::move(cancel_transfer)) {
    setObjectName(QStringLiteral("page-2"));
    setAcceptDrops(true);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(kCardShadowSide, kCardShadowTop, kCardShadowSide,
                             kCardShadowBottom);
    root->setSpacing(0);

    auto* workspace = makeCard(this);
    auto* columns = new QHBoxLayout(workspace);
    columns->setContentsMargins(0, 0, 0, 0);
    columns->setSpacing(0);
    columns->addWidget(buildLeftPanel());
    columns->addWidget(buildChatPanel(), 1);
    root->addWidget(workspace, 1);

    if (chat_ != nullptr) {
        connect(chat_, &fennec::host::ChatController::conversationsChanged, this,
                [this]() { refreshConversations(); });
        connect(chat_, &fennec::host::ChatController::messagesChanged, this,
                [this](const QString& peer_key) {
                    if (peer_key != peer_key_) return;
                    refreshThreadInternal();
                    refreshFiles();
                    maybeMarkSeen();
                });
        connect(chat_, &fennec::host::ChatController::messageReceived, this,
                &ChatPage::onMessageReceived);
        connect(chat_, &fennec::host::ChatController::attachmentProgress, this,
                [this](const QString& peer_key, quint64 message_id, int percent) {
                    if (peer_key != peer_key_) return;
                    if (auto* bar = progress_bars_.value(message_id)) {
                        bar->setValue(percent);
                    }
                    if (auto* label = progress_labels_.value(message_id)) {
                        const QString state = label->property("stateText").toString();
                        label->setText(QStringLiteral("%1% · %2").arg(percent).arg(state));
                    }
                });
    }
    selectPeer(QString(), QString(), false);
    refresh();
}

/* ================================================================ shell */

void ChatPage::refresh() {
    refreshConversations();
    refreshFiles();
    refreshInfo();
}

QWidget* ChatPage::buildLeftPanel() {
    auto* panel = new QWidget(this);
    panel->setObjectName(QStringLiteral("msgLeft"));
    panel->setFixedWidth(288);
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(16, 18, 16, 12);
    layout->setSpacing(10);

    auto* head = new QHBoxLayout();
    head->setSpacing(8);
    auto* title = new QLabel(QStringLiteral("消息"), panel);
    title->setObjectName(QStringLiteral("msgTitle"));
    head->addWidget(title);
    unread_pill_ = new QLabel(panel);
    unread_pill_->setObjectName(QStringLiteral("msgUnreadPill"));
    unread_pill_->hide();
    head->addWidget(unread_pill_);
    head->addStretch(1);
    layout->addLayout(head);

    search_edit_ = new QLineEdit(panel);
    search_edit_->setObjectName(QStringLiteral("msgSearch"));
    search_edit_->setPlaceholderText(QStringLiteral("搜索会话"));
    search_edit_->setClearButtonEnabled(true);
    search_edit_->setAccessibleName(QStringLiteral("搜索会话"));
    connect(search_edit_, &QLineEdit::textChanged, this, [this](const QString& text) {
        search_ = text.trimmed();
        refreshConversations();
    });
    layout->addWidget(search_edit_);

    auto* filters = new QHBoxLayout();
    filters->setSpacing(6);
    filter_group_ = new QButtonGroup(this);
    filter_group_->setExclusive(true);
    const QStringList filter_names = {QStringLiteral("全部"), QStringLiteral("未读"),
                                      QStringLiteral("文件")};
    for (int i = 0; i < filter_names.size(); ++i) {
        auto* chip = makeFilterChip(filter_names.at(i), i, panel, filter_group_);
        if (i == 0) chip->setChecked(true);
        filters->addWidget(chip);
    }
    filters->addStretch(1);
    layout->addLayout(filters);
    connect(filter_group_, &QButtonGroup::idClicked, this, [this](int id) {
        filter_mode_ = id;
        refreshConversations();
    });

    conv_stack_ = new QStackedWidget(panel);
    conversations_ = new QListWidget(conv_stack_);
    conversations_->setObjectName(QStringLiteral("chatConversations"));
    conversations_->setAccessibleName(QStringLiteral("会话列表"));
    conversations_->setFrameShape(QFrame::NoFrame);
    conversations_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    conversations_->setSelectionMode(QAbstractItemView::SingleSelection);
    conversations_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    conv_stack_->addWidget(conversations_);

    conv_empty_ = new QWidget(conv_stack_);
    conv_empty_->setObjectName(QStringLiteral("msgConvEmpty"));
    auto* empty_layout = new QVBoxLayout(conv_empty_);
    empty_layout->setContentsMargins(18, 24, 18, 24);
    empty_layout->setSpacing(6);
    empty_layout->addStretch(1);
    auto* empty_icon = iconLabel(QStringLiteral("chat"), QColor(QStringLiteral("#8A8D96")), 28);
    empty_icon->setObjectName(QStringLiteral("msgEmptyIcon"));
    empty_layout->addWidget(empty_icon, 0, Qt::AlignHCenter);
    auto* empty_title = new QLabel(QStringLiteral("暂无会话"), conv_empty_);
    empty_title->setObjectName(QStringLiteral("msgEmptyTitle"));
    empty_title->setAlignment(Qt::AlignCenter);
    empty_layout->addWidget(empty_title);
    auto* empty_sub = new QLabel(QStringLiteral("连接手机后会自动建立会话"), conv_empty_);
    empty_sub->setObjectName(QStringLiteral("msgEmptySub"));
    empty_sub->setAlignment(Qt::AlignCenter);
    empty_sub->setWordWrap(true);
    empty_layout->addWidget(empty_sub);
    empty_layout->addStretch(1);
    conv_stack_->addWidget(conv_empty_);
    layout->addWidget(conv_stack_, 1);

    auto* note = new QLabel(QStringLiteral("消息与文件仅保存在本机"), panel);
    note->setObjectName(QStringLiteral("msgLeftNote"));
    note->setAlignment(Qt::AlignCenter);
    layout->addWidget(note);

    connect(conversations_, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0) return;
        auto* item = conversations_->item(row);
        if (item == nullptr) return;
        selectPeer(item->data(Qt::UserRole).toString(),
                   item->data(Qt::UserRole + 1).toString(), false);
    });
    connect(conversations_, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        if (item == nullptr) return;
        selectPeer(item->data(Qt::UserRole).toString(),
                   item->data(Qt::UserRole + 1).toString(), true);
    });
    return panel;
}

QWidget* ChatPage::buildChatPanel() {
    auto* panel = new QWidget(this);
    panel->setObjectName(QStringLiteral("msgCenter"));
    auto* outer = new QVBoxLayout(panel);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    chat_stack_ = new QStackedWidget(panel);
    chat_view_ = new QWidget(chat_stack_);
    chat_view_->setObjectName(QStringLiteral("msgChatView"));
    auto* view_layout = new QVBoxLayout(chat_view_);
    view_layout->setContentsMargins(0, 0, 0, 0);
    view_layout->setSpacing(0);

    auto* head = new QWidget(chat_view_);
    head->setObjectName(QStringLiteral("msgChatHead"));
    head->setFixedHeight(62);
    auto* head_layout = new QHBoxLayout(head);
    head_layout->setContentsMargins(18, 0, 14, 0);
    head_layout->setSpacing(10);

    auto* avatar = new QLabel(head);
    avatar->setObjectName(QStringLiteral("msgPeerAvatar"));
    avatar->setFixedSize(38, 38);
    avatar->setAlignment(Qt::AlignCenter);
    avatar->setPixmap(tintedPixmap(QStringLiteral("tablet"),
                                   QColor(QStringLiteral("#3482FF")), 20));
    peer_avatar_ = avatar;
    head_layout->addWidget(avatar);

    auto* text = new QVBoxLayout();
    text->setSpacing(2);
    peer_name_label_ = new QLabel(QStringLiteral("未选择会话"), head);
    peer_name_label_->setObjectName(QStringLiteral("chatPeerName"));
    peer_name_label_->setAccessibleName(QStringLiteral("当前会话: 未选择"));
    text->addWidget(peer_name_label_);
    peer_meta_label_ = new QLabel(QStringLiteral("连接手机后，从左侧选择会话"), head);
    peer_meta_label_->setObjectName(QStringLiteral("chatPeerMeta"));
    peer_meta_label_->setAccessibleName(QStringLiteral("会话状态"));
    text->addWidget(peer_meta_label_);
    head_layout->addLayout(text, 1);

    auto* search_button = makeHeadButton(QStringLiteral("search"),
                                         QStringLiteral("搜索会话内消息（P1）"), head);
    search_button->setObjectName(QStringLiteral("chatSearchButton"));
    search_button->setEnabled(false);
    head_layout->addWidget(search_button);
    files_toggle_ = makeHeadButton(QStringLiteral("folder"),
                                   QStringLiteral("文件与信息"), head);
    files_toggle_->setObjectName(QStringLiteral("chatFilesToggle"));
    head_layout->addWidget(files_toggle_);
    files_toggle_badge_ = new QLabel(head);
    files_toggle_badge_->setObjectName(QStringLiteral("msgHeadBadge"));
    files_toggle_badge_->setFixedHeight(16);
    files_toggle_badge_->setMinimumWidth(18);
    files_toggle_badge_->setAlignment(Qt::AlignCenter);
    files_toggle_badge_->hide();
    head_layout->addWidget(files_toggle_badge_, 0, Qt::AlignVCenter);
    auto* more_button = makeHeadButton(QStringLiteral("more"), QStringLiteral("更多"), head);
    more_button->setObjectName(QStringLiteral("chatMoreButton"));
    more_button->setEnabled(false);
    head_layout->addWidget(more_button);
    view_layout->addWidget(head);
    connect(files_toggle_, &QPushButton::clicked, this, [this]() {
        showFilesPage(true);
    });

    offline_banner_ = new QWidget(chat_view_);
    offline_banner_->setObjectName(QStringLiteral("chatOfflineBanner"));
    auto* offline_layout = new QHBoxLayout(offline_banner_);
    offline_layout->setContentsMargins(14, 7, 14, 7);
    offline_layout->setSpacing(7);
    auto* offline_icon = iconLabel(QStringLiteral("info"),
                                   QColor(QStringLiteral("#FF9F0A")), 15);
    offline_layout->addWidget(offline_icon);
    auto* offline_text = new QLabel(
        QStringLiteral("连接已断开 · 可查看历史与本地文件，重新连接后可发送"),
        offline_banner_);
    offline_text->setObjectName(QStringLiteral("chatOfflineText"));
    offline_text->setWordWrap(true);
    offline_layout->addWidget(offline_text, 1);
    auto* reconnect = new QPushButton(QStringLiteral("重新连接"), offline_banner_);
    reconnect->setObjectName(QStringLiteral("chatReconnect"));
    reconnect->setCursor(Qt::PointingHandCursor);
    connect(reconnect, &QPushButton::clicked, this, [this]() {
        if (open_connection_) open_connection_();
    });
    offline_layout->addWidget(reconnect);
    offline_banner_->hide();
    view_layout->addWidget(offline_banner_);

    auto* scroll_wrap = new QWidget(chat_view_);
    auto* grid = new QGridLayout(scroll_wrap);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(0);
    scroll_ = new QScrollArea(scroll_wrap);
    scroll_->setObjectName(QStringLiteral("chatMessagesScroll"));
    scroll_->setWidgetResizable(true);
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    messages_host_ = new QWidget(scroll_);
    messages_host_->setObjectName(QStringLiteral("chatMessagesHost"));
    messages_layout_ = new QVBoxLayout(messages_host_);
    messages_layout_->setContentsMargins(18, 10, 18, 16);
    messages_layout_->setSpacing(0);
    messages_layout_->addStretch(1);
    scroll_->setWidget(messages_host_);
    grid->addWidget(scroll_, 0, 0);
    scroll_pill_ = new QPushButton(scroll_wrap);
    scroll_pill_->setObjectName(QStringLiteral("chatScrollPill"));
    scroll_pill_->setIcon(tintedIcon(QStringLiteral("chevron-down"),
                                     QColor(QStringLiteral("#3482FF"))));
    scroll_pill_->setIconSize(QSize(16, 16));
    scroll_pill_->setToolTip(QStringLiteral("回到底部"));
    scroll_pill_->setAccessibleName(QStringLiteral("回到底部"));
    scroll_pill_->setCursor(Qt::PointingHandCursor);
    scroll_pill_->setFixedSize(32, 32);
    scroll_pill_->hide();
    auto* pill_wrap = new QWidget(scroll_wrap);
    auto* pill_layout = new QHBoxLayout(pill_wrap);
    pill_layout->setContentsMargins(0, 0, 16, 12);
    pill_layout->addWidget(scroll_pill_);
    grid->addWidget(pill_wrap, 0, 0, Qt::AlignRight | Qt::AlignBottom);
    connect(scroll_pill_, &QPushButton::clicked, this, [this]() {
        if (scroll_ == nullptr) return;
        auto* bar = scroll_->verticalScrollBar();
        bar->setValue(bar->maximum());
    });
    connect(scroll_->verticalScrollBar(), &QScrollBar::valueChanged, this,
            [this](int) { updateScrollPill(); });
    connect(scroll_->verticalScrollBar(), &QScrollBar::rangeChanged, this,
            [this](int, int) { updateScrollPill(); });
    view_layout->addWidget(scroll_wrap, 1);

    drop_overlay_ = new QWidget(scroll_->viewport());
    drop_overlay_->setObjectName(QStringLiteral("chatDropOverlay"));
    auto* drop_layout = new QVBoxLayout(drop_overlay_);
    drop_layout->setContentsMargins(30, 30, 30, 30);
    drop_layout->addStretch(1);
    auto* drop_icon = iconLabel(QStringLiteral("file-plus"),
                                QColor(QStringLiteral("#3482FF")), 26);
    drop_layout->addWidget(drop_icon, 0, Qt::AlignHCenter);
    auto* drop_title = new QLabel(QStringLiteral("松开即可发送到当前会话"), drop_overlay_);
    drop_title->setObjectName(QStringLiteral("chatDropTitle"));
    drop_title->setAlignment(Qt::AlignCenter);
    drop_layout->addWidget(drop_title);
    auto* drop_sub = new QLabel(QStringLiteral("支持多文件；文件会先加入待发送预览"), drop_overlay_);
    drop_sub->setObjectName(QStringLiteral("chatDropSub"));
    drop_sub->setAlignment(Qt::AlignCenter);
    drop_layout->addWidget(drop_sub);
    drop_layout->addStretch(1);
    drop_overlay_->hide();

    auto* composer = new QWidget(chat_view_);
    composer->setObjectName(QStringLiteral("msgComposer"));
    auto* composer_layout = new QVBoxLayout(composer);
    composer_layout->setContentsMargins(16, 8, 16, 12);
    composer_layout->setSpacing(8);

    attach_strip_ = new QWidget(composer);
    attach_strip_->setObjectName(QStringLiteral("chatAttachStrip"));
    auto* strip_layout = new QHBoxLayout(attach_strip_);
    strip_layout->setContentsMargins(9, 7, 9, 7);
    strip_layout->setSpacing(9);
    auto* strip_icon = iconLabel(QStringLiteral("doc"),
                                 QColor(QStringLiteral("#3482FF")), 18);
    strip_layout->addWidget(strip_icon);
    auto* strip_text = new QVBoxLayout();
    strip_text->setSpacing(1);
    attach_name_ = new QLabel(attach_strip_);
    attach_name_->setObjectName(QStringLiteral("chatAttachName"));
    strip_text->addWidget(attach_name_);
    attach_size_ = new QLabel(attach_strip_);
    attach_size_->setObjectName(QStringLiteral("chatAttachSize"));
    strip_text->addWidget(attach_size_);
    strip_layout->addLayout(strip_text, 1);
    auto* strip_remove = new QPushButton(attach_strip_);
    strip_remove->setObjectName(QStringLiteral("chatAttachRemove"));
    strip_remove->setIcon(tintedIcon(QStringLiteral("close"),
                                     QColor(QStringLiteral("#8A8D96"))));
    strip_remove->setIconSize(QSize(13, 13));
    strip_remove->setFixedSize(24, 24);
    strip_remove->setToolTip(QStringLiteral("移除附件"));
    strip_remove->setAccessibleName(QStringLiteral("移除附件"));
    strip_remove->setCursor(Qt::PointingHandCursor);
    connect(strip_remove, &QPushButton::clicked, this, [this]() { clearPendingAttachment(); });
    strip_layout->addWidget(strip_remove);
    attach_strip_->hide();
    composer_layout->addWidget(attach_strip_);

    auto* box = new QFrame(composer);
    box->setObjectName(QStringLiteral("chatComposerBox"));
    auto* box_layout = new QVBoxLayout(box);
    box_layout->setContentsMargins(10, 8, 10, 8);
    box_layout->setSpacing(4);

    auto* chat_input = new ChatInput(box);
    input_ = chat_input;
    input_->setObjectName(QStringLiteral("chatInput"));
    input_->setAccessibleName(QStringLiteral("消息输入框"));
    input_->setPlaceholderText(QStringLiteral("输入消息…（Enter 发送，Shift+Enter 换行）"));
    input_->setFrameShape(QFrame::NoFrame);
    input_->setMinimumHeight(44);
    input_->setMaximumHeight(92);
    chat_input->on_send = [this]() { sendInput(); };
    chat_input->on_file_dropped = [this](const QString& path) {
        setPendingAttachment(path);
    };
    chat_input->on_drag_state = [this](bool active) { showDropOverlay(active); };
    connect(input_, &QPlainTextEdit::textChanged, this,
            [this]() { updateComposerEnabled(); });
    box_layout->addWidget(input_);

    auto* tools = new QHBoxLayout();
    tools->setSpacing(4);
    auto* attach_button = new FileDropButton(QStringLiteral("附件"), box);
    attach_button_ = attach_button;
    attach_button_->setObjectName(QStringLiteral("chatAttach"));
    attach_button_->setAccessibleName(QStringLiteral("发送附件"));
    attach_button_->setToolTip(QStringLiteral("选择文件，或拖放到输入框"));
    attach_button_->setIcon(tintedIcon(QStringLiteral("file-plus"),
                                       QColor(QStringLiteral("#8A8D96"))));
    attach_button_->setIconSize(QSize(15, 15));
    attach_button_->setCursor(Qt::PointingHandCursor);
    attach_button->on_file_dropped = [this](const QString& path) {
        setPendingAttachment(path);
    };
    attach_button->on_drag_state = [this](bool active) { showDropOverlay(active); };
    connect(attach_button_, &QPushButton::clicked, this, &ChatPage::chooseAttachment);
    tools->addWidget(attach_button_);

    auto* clip_button = new QPushButton(QStringLiteral("剪贴板"), box);
    clip_button->setObjectName(QStringLiteral("chatClipboard"));
    clip_button->setToolTip(QStringLiteral("发送 PC 剪贴板（P4 可选）"));
    clip_button->setEnabled(false);
    tools->addWidget(clip_button);
    tools->addStretch(1);
    auto* hint = new QLabel(QStringLiteral("Enter 发送 · 拖入文件可直接添加"), box);
    hint->setObjectName(QStringLiteral("chatComposerHint"));
    tools->addWidget(hint);
    send_button_ = new QPushButton(QStringLiteral("发送"), box);
    send_button_->setObjectName(QStringLiteral("chatSend"));
    send_button_->setAccessibleName(QStringLiteral("发送消息"));
    send_button_->setCursor(Qt::PointingHandCursor);
    connect(send_button_, &QPushButton::clicked, this, &ChatPage::sendInput);
    tools->addWidget(send_button_);
    box_layout->addLayout(tools);
    composer_layout->addWidget(box);
    view_layout->addWidget(composer);
    chat_stack_->addWidget(chat_view_);

    chat_empty_ = new QWidget(chat_stack_);
    chat_empty_->setObjectName(QStringLiteral("msgChatEmpty"));
    auto* empty = new QVBoxLayout(chat_empty_);
    empty->setContentsMargins(30, 30, 30, 30);
    empty->addStretch(1);
    auto* empty_icon = new QLabel(chat_empty_);
    empty_icon->setObjectName(QStringLiteral("msgBigEmptyIcon"));
    empty_icon->setFixedSize(64, 64);
    empty_icon->setAlignment(Qt::AlignCenter);
    empty_icon->setPixmap(tintedPixmap(QStringLiteral("chat"),
                                       QColor(QStringLiteral("#3482FF")), 30));
    empty->addWidget(empty_icon, 0, Qt::AlignHCenter);
    auto* empty_title = new QLabel(QStringLiteral("还没有会话"), chat_empty_);
    empty_title->setObjectName(QStringLiteral("msgEmptyTitle"));
    empty_title->setAlignment(Qt::AlignCenter);
    empty->addWidget(empty_title);
    auto* empty_sub = new QLabel(
        QStringLiteral("连接手机后会自动建立会话，可互发文本、图片与任意文件。"),
        chat_empty_);
    empty_sub->setObjectName(QStringLiteral("msgEmptySub"));
    empty_sub->setAlignment(Qt::AlignCenter);
    empty_sub->setWordWrap(true);
    empty->addWidget(empty_sub);
    auto* connect_button = new QPushButton(QStringLiteral("去连接"), chat_empty_);
    connect_button->setObjectName(QStringLiteral("accent"));
    connect_button->setCursor(Qt::PointingHandCursor);
    connect(connect_button, &QPushButton::clicked, this, [this]() {
        if (open_connection_) open_connection_();
    });
    empty->addWidget(connect_button, 0, Qt::AlignHCenter);
    empty->addStretch(1);
    chat_stack_->addWidget(chat_empty_);
    files_page_ = buildFilesPage();
    chat_stack_->addWidget(files_page_);
    chat_stack_->setCurrentWidget(chat_empty_);
    outer->addWidget(chat_stack_, 1);
    return panel;
}

QWidget* ChatPage::buildFilesPage() {
    auto* panel = new QWidget(chat_stack_);
    panel->setObjectName(QStringLiteral("msgFilesPage"));
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* head = new QWidget(panel);
    head->setObjectName(QStringLiteral("msgFilesHead"));
    head->setFixedHeight(62);
    auto* head_layout = new QHBoxLayout(head);
    head_layout->setContentsMargins(12, 0, 16, 0);
    head_layout->setSpacing(4);
    auto* back = new QPushButton(head);
    back->setObjectName(QStringLiteral("chatFilesBack"));
    back->setIcon(tintedIcon(QStringLiteral("arrow-left"),
                             QColor(QStringLiteral("#5A5D66"))));
    back->setIconSize(QSize(17, 17));
    back->setFixedSize(30, 30);
    back->setToolTip(QStringLiteral("返回聊天"));
    back->setAccessibleName(QStringLiteral("返回聊天"));
    back->setCursor(Qt::PointingHandCursor);
    connect(back, &QPushButton::clicked, this, [this]() { showFilesPage(false); });
    head_layout->addWidget(back);
    head_layout->addSpacing(4);
    file_tab_ = new QPushButton(QStringLiteral("文件"), head);
    file_tab_->setObjectName(QStringLiteral("chatFilesTab"));
    file_tab_->setCheckable(true);
    file_tab_->setChecked(true);
    file_tab_->setCursor(Qt::PointingHandCursor);
    head_layout->addWidget(file_tab_);
    info_tab_ = new QPushButton(QStringLiteral("信息"), head);
    info_tab_->setObjectName(QStringLiteral("chatInfoTab"));
    info_tab_->setCheckable(true);
    info_tab_->setCursor(Qt::PointingHandCursor);
    head_layout->addWidget(info_tab_);
    head_layout->addStretch(1);
    layout->addWidget(head);

    detail_stack_ = new QStackedWidget(panel);
    auto* files_view = new QWidget(detail_stack_);
    auto* files_layout = new QVBoxLayout(files_view);
    files_layout->setContentsMargins(22, 12, 22, 12);
    files_layout->setSpacing(10);
    auto* filters = new QHBoxLayout();
    filters->setSpacing(5);
    auto* file_group = new QButtonGroup(files_view);
    file_group->setExclusive(true);
    const QStringList file_names = {QStringLiteral("全部"), QStringLiteral("图片"),
                                    QStringLiteral("文档"), QStringLiteral("其他")};
    for (int i = 0; i < file_names.size(); ++i) {
        auto* chip = new QPushButton(file_names.at(i), files_view);
        chip->setObjectName(QStringLiteral("msgFileChip"));
        chip->setCheckable(true);
        chip->setFlat(true);
        chip->setCursor(Qt::PointingHandCursor);
        file_group->addButton(chip, i);
        if (i == 0) chip->setChecked(true);
        filters->addWidget(chip);
    }
    filters->addStretch(1);
    files_layout->addLayout(filters);
    connect(file_group, &QButtonGroup::idClicked, this, [this](int id) {
        file_filter_ = id;
        refreshFiles();
    });
    files_list_ = new QListWidget(files_view);
    files_list_->setObjectName(QStringLiteral("chatFilesList"));
    files_list_->setAccessibleName(QStringLiteral("会话文件列表"));
    files_list_->setFrameShape(QFrame::NoFrame);
    files_list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    files_list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    connect(files_list_, &QListWidget::itemDoubleClicked, this,
            [](QListWidgetItem* item) {
                if (item == nullptr) return;
                const QString path = item->data(Qt::UserRole).toString();
                if (!path.isEmpty() && QFileInfo::exists(path)) {
                    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
                }
            });
    files_layout->addWidget(files_list_, 1);
    auto* dir = new QLabel(QStringLiteral("接收目录由设置页管理"), files_view);
    dir->setObjectName(QStringLiteral("msgDetailFoot"));
    files_layout->addWidget(dir);
    detail_stack_->addWidget(files_view);

    info_view_ = new QWidget(detail_stack_);
    auto* info_layout = new QVBoxLayout(info_view_);
    info_layout->setContentsMargins(14, 12, 14, 12);
    info_layout->setSpacing(0);
    auto add_info = [&](const QString& label, QLabel** value) {
        auto* row = new QWidget(info_view_);
        row->setObjectName(QStringLiteral("chatInfoRow"));
        auto* row_layout = new QHBoxLayout(row);
        row_layout->setContentsMargins(0, 9, 0, 9);
        auto* key = new QLabel(label, row);
        key->setObjectName(QStringLiteral("chatInfoKey"));
        row_layout->addWidget(key, 0, Qt::AlignTop);
        *value = new QLabel(QStringLiteral("—"), row);
        (*value)->setObjectName(QStringLiteral("chatInfoValue"));
        (*value)->setAlignment(Qt::AlignRight | Qt::AlignTop);
        (*value)->setWordWrap(true);
        row_layout->addWidget(*value, 1);
        info_layout->addWidget(row);
    };
    add_info(QStringLiteral("设备"), &info_device_);
    add_info(QStringLiteral("通道"), &info_transport_);
    add_info(QStringLiteral("协议"), &info_protocol_);
    add_info(QStringLiteral("消息"), &info_counts_);
    add_info(QStringLiteral("附件"), &info_unread_);
    add_info(QStringLiteral("接收目录"), &info_dir_);
    info_layout->addStretch(1);
    auto* info_note = new QLabel(QStringLiteral("通知不显示正文，消息与文件仅保存在本机"), info_view_);
    info_note->setObjectName(QStringLiteral("msgDetailNote"));
    info_note->setWordWrap(true);
    info_layout->addWidget(info_note);
    detail_stack_->addWidget(info_view_);
    layout->addWidget(detail_stack_, 1);

    connect(file_tab_, &QPushButton::clicked, this, [this]() {
        file_tab_->setChecked(true);
        info_tab_->setChecked(false);
        detail_stack_->setCurrentIndex(0);
    });
    connect(info_tab_, &QPushButton::clicked, this, [this]() {
        file_tab_->setChecked(false);
        info_tab_->setChecked(true);
        detail_stack_->setCurrentIndex(1);
    });
    return panel;
}

/* ================================================================ conversations */

void ChatPage::refreshConversations() {
    if (conversations_ == nullptr) return;
    const QString previous = peer_key_;
    QVector<fennec::domain::Conversation> all;
    if (chat_ != nullptr) all = chat_->conversations();
    int unread_total = 0;
    for (const auto& conversation : all) unread_total += conversation.unread_count;
    if (unread_pill_ != nullptr) {
        unread_pill_->setText(QStringLiteral("%1 条未读").arg(unread_total));
        unread_pill_->setVisible(unread_total > 0);
    }

    const QDate today = QDate::currentDate();
    QString restore_key;
    QString restore_name;
    {
        const QSignalBlocker blocker(conversations_);
        conversations_->clear();
        for (const auto& conversation : all) {
            if (filter_mode_ == 1 && conversation.unread_count <= 0) continue;
            if (filter_mode_ == 2) {
                const auto messages = chat_ != nullptr
                                          ? chat_->messages(conversation.peer_key, 0, 50)
                                          : QVector<fennec::domain::ChatMessage>{};
                const bool has_file = std::any_of(
                    messages.begin(), messages.end(), [](const fennec::domain::ChatMessage& message) {
                        return message.kind == fennec::domain::MessageKind::File;
                    });
                if (!has_file) continue;
            }
            if (!search_.isEmpty()) {
                const bool match = conversation.peer_name.contains(search_, Qt::CaseInsensitive);
                if (!match) continue;
            }
            auto* item = new QListWidgetItem(conversations_);
            item->setData(Qt::UserRole, conversation.peer_key);
            item->setData(Qt::UserRole + 1, conversation.peer_name);
            item->setSizeHint(QSize(0, 66));
            item->setToolTip(conversation.peer_name);

            auto* widget = new QWidget(conversations_);
            auto* row = new QHBoxLayout(widget);
            row->setContentsMargins(8, 7, 8, 7);
            row->setSpacing(10);
            auto* avatar = new QLabel(widget);
            avatar->setObjectName(QStringLiteral("convAvatar"));
            avatar->setFixedSize(40, 40);
            avatar->setAlignment(Qt::AlignCenter);
            avatar->setPixmap(tintedPixmap(QStringLiteral("tablet"),
                                           QColor(QStringLiteral("#3482FF")), 20));
            row->addWidget(avatar);

            auto* text_column = new QVBoxLayout();
            text_column->setSpacing(3);
            auto* name_row = new QHBoxLayout();
            name_row->setSpacing(6);
            auto* name = new QLabel(conversation.peer_name, widget);
            name->setObjectName(QStringLiteral("convName"));
            name->setMaximumWidth(150);
            name_row->addWidget(name, 1);
            const bool online = link_ready_ && conversation.peer_key == previous;
            if (online) {
                auto* tag = new QLabel(QStringLiteral("在线"), widget);
                tag->setObjectName(QStringLiteral("convOnlineTag"));
                name_row->addWidget(tag);
            }
            auto* time = new QLabel(
                format_conversation_time(conversation.last_message_at_ms, today), widget);
            time->setObjectName(QStringLiteral("convTime"));
            name_row->addWidget(time, 0, Qt::AlignRight);
            text_column->addLayout(name_row);

            auto* preview_row = new QHBoxLayout();
            preview_row->setSpacing(6);
            auto* preview = new QLabel(widget);
            preview->setObjectName(QStringLiteral("convPreview"));
            QString preview_text = QStringLiteral("尚无消息");
            const auto newest = chat_ != nullptr
                                    ? chat_->messages(conversation.peer_key, 0, 1)
                                    : QVector<fennec::domain::ChatMessage>{};
            if (!newest.isEmpty()) {
                const auto& message = newest.front();
                if (message.kind == fennec::domain::MessageKind::Text) {
                    preview_text = message.text.simplified();
                } else if (message.attachment.has_value()) {
                    const auto& attachment = *message.attachment;
                    preview_text = (is_image(attachment) ? QStringLiteral("[图片] ")
                                                         : QStringLiteral("[文件] ")) +
                                   attachment.name;
                }
            }
            preview->setText(preview_text.left(40));
            if (conversation.unread_count > 0) {
                preview->setProperty("unread", true);
            }
            preview_row->addWidget(preview, 1);
            if (conversation.unread_count > 0) {
                auto* badge = new QLabel(
                    conversation.unread_count > 99 ? QStringLiteral("99+")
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
            if (conversation.peer_key == previous) {
                restore_key = conversation.peer_key;
                restore_name = conversation.peer_name;
            }
        }
    }

    if (conversations_->count() == 0) {
        conv_stack_->setCurrentWidget(conv_empty_);
        selectPeer(QString(), QString(), false);
        emit conversationsChanged();
        return;
    }
    conv_stack_->setCurrentWidget(conversations_);
    int target = -1;
    for (int i = 0; i < conversations_->count(); ++i) {
        if (conversations_->item(i)->data(Qt::UserRole).toString() == restore_key) {
            target = i;
            break;
        }
    }
    if (target < 0) target = 0;
    const QSignalBlocker blocker(conversations_);
    conversations_->setCurrentRow(target);
    auto* item = conversations_->item(target);
    const QString key = item->data(Qt::UserRole).toString();
    const QString name = item->data(Qt::UserRole + 1).toString();
    selectPeer(key, name, false);
    emit conversationsChanged();
}

void ChatPage::selectPeer(const QString& peer_key, const QString& peer_name,
                          bool mark_seen) {
    const bool changed = peer_key_ != peer_key;
    if (changed) {
        unread_on_open_ = 0;
        if (!peer_key.isEmpty() && chat_ != nullptr) {
            const auto conversations = chat_->conversations();
            for (const auto& conversation : conversations) {
                if (conversation.peer_key == peer_key) {
                    unread_on_open_ = conversation.unread_count;
                    break;
                }
            }
        }
        clearPendingAttachment();
    }
    peer_key_ = peer_key;
    peer_name_ = peer_name;
    if (peer_key_.isEmpty()) {
        unread_on_open_ = 0;
        if (chat_stack_ != nullptr) chat_stack_->setCurrentWidget(chat_empty_);
        updateHeader();
        updateComposerEnabled();
        return;
    }
    if (chat_stack_ != nullptr) chat_stack_->setCurrentWidget(chat_view_);
    updateHeader();
    updateComposerEnabled();
    refreshThreadInternal();
    refreshFiles();
    refreshInfo();
    if (mark_seen && chat_ != nullptr) {
        chat_->markSeen(peer_key_);
    } else {
        maybeMarkSeen();
    }
}

void ChatPage::maybeMarkSeen() {
    if (marking_seen_ || chat_ == nullptr || peer_key_.isEmpty() || !isVisible()) return;
    // Only clear unread when the timeline is actually on screen; the files page
    // shares the pane and does not imply the user has read the new messages.
    if (chat_stack_ != nullptr && chat_stack_->currentWidget() != chat_view_) return;
    const auto conversations = chat_->conversations();
    for (const auto& conversation : conversations) {
        if (conversation.peer_key == peer_key_ && conversation.unread_count > 0) {
            marking_seen_ = true;
            chat_->markSeen(peer_key_);
            marking_seen_ = false;
            return;
        }
    }
}

void ChatPage::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    QTimer::singleShot(0, this, [this]() { maybeMarkSeen(); });
}

/* ================================================================ header / composer */

void ChatPage::updateHeader() {
    if (peer_name_label_ == nullptr) return;
    const QString title = peer_name_.isEmpty() ? QStringLiteral("未选择会话") : peer_name_;
    peer_name_label_->setText(title);
    peer_name_label_->setAccessibleName(QStringLiteral("当前会话: ") + title);
    if (peer_meta_label_ != nullptr) {
        QString meta;
        if (peer_key_.isEmpty()) {
            meta = QStringLiteral("连接手机后，从左侧选择会话");
        } else if (link_ready_) {
            meta = QStringLiteral("在线 · %1 · 附件自动接收")
                       .arg(transport_label_.isEmpty() ? QStringLiteral("已连接")
                                                       : transport_label_);
        } else {
            meta = QStringLiteral("离线 · 仅可查看历史");
        }
        peer_meta_label_->setText(meta);
        peer_meta_label_->setAccessibleName(QStringLiteral("会话状态: ") + meta);
    }
    if (files_toggle_badge_ != nullptr) {
        int files = 0;
        if (!peer_key_.isEmpty() && chat_ != nullptr) {
            const auto messages = chat_->messages(peer_key_, 0, 500);
            files = static_cast<int>(std::count_if(
                messages.begin(), messages.end(), [](const fennec::domain::ChatMessage& message) {
                    return message.kind == fennec::domain::MessageKind::File;
                }));
        }
        files_toggle_badge_->setText(files > 0 ? QString::number(files) : QString());
        files_toggle_badge_->setVisible(files > 0);
    }
    if (offline_banner_ != nullptr) {
        offline_banner_->setVisible(!link_ready_ && !peer_key_.isEmpty());
    }
}

void ChatPage::showFilesPage(bool show) {
    if (chat_stack_ == nullptr || files_page_ == nullptr) return;
    if (show && peer_key_.isEmpty()) return;
    chat_stack_->setCurrentWidget(
        show ? files_page_ : (peer_key_.isEmpty() ? chat_empty_ : chat_view_));
    if (show) {
        refreshFiles();
        refreshInfo();
    } else {
        maybeMarkSeen();
    }
}

void ChatPage::updateComposerEnabled() {
    const bool enabled = link_ready_ && !peer_key_.isEmpty();
    if (input_ != nullptr) {
        input_->setEnabled(enabled);
        input_->setPlaceholderText(
            enabled ? QStringLiteral("输入消息…（Enter 发送，Shift+Enter 换行）")
                    : QStringLiteral("连接手机后可发送消息"));
    }
    if (attach_button_ != nullptr) attach_button_->setEnabled(enabled);
    if (send_button_ != nullptr) {
        const bool has_text = input_ != nullptr && !input_->toPlainText().trimmed().isEmpty();
        const bool has_attachment = !pending_path_.isEmpty();
        send_button_->setEnabled(enabled && (has_text || has_attachment));
    }
    if (offline_banner_ != nullptr) {
        offline_banner_->setVisible(!link_ready_ && !peer_key_.isEmpty());
    }
}

void ChatPage::setLinkReady(bool ready) {
    if (link_ready_ == ready) return;
    link_ready_ = ready;
    updateHeader();
    updateComposerEnabled();
}

void ChatPage::setTransportLabel(const QString& label) {
    if (transport_label_ == label) return;
    transport_label_ = label;
    updateHeader();
}

void ChatPage::focusConversation(const QString& peer_key) {
    if (conversations_ == nullptr) return;
    for (int i = 0; i < conversations_->count(); ++i) {
        auto* item = conversations_->item(i);
        if (item->data(Qt::UserRole).toString() == peer_key) {
            conversations_->setCurrentRow(i);
            selectPeer(peer_key, item->data(Qt::UserRole + 1).toString(), true);
            return;
        }
    }
    refreshConversations();
    for (int i = 0; i < conversations_->count(); ++i) {
        auto* item = conversations_->item(i);
        if (item->data(Qt::UserRole).toString() == peer_key) {
            conversations_->setCurrentRow(i);
            selectPeer(peer_key, item->data(Qt::UserRole + 1).toString(), true);
            return;
        }
    }
}

/* ================================================================ thread */

void ChatPage::refreshThread() {
    refreshThreadInternal();
}

void ChatPage::refreshThreadInternal() {
    if (messages_layout_ == nullptr) return;
    progress_bars_.clear();
    progress_labels_.clear();
    clearLayout(messages_layout_);
    if (peer_key_.isEmpty()) {
        messages_layout_->addStretch(1);
        return;
    }
    const auto messages = chat_ != nullptr
                              ? chat_->messages(peer_key_, 0, 200)
                              : QVector<fennec::domain::ChatMessage>{};
    if (messages.isEmpty()) {
        auto* empty = new QLabel(QStringLiteral("还没有消息，发第一条吧。"), messages_host_);
        empty->setObjectName(QStringLiteral("chatEmpty"));
        empty->setAlignment(Qt::AlignCenter);
        empty->setWordWrap(true);
        messages_layout_->addStretch(1);
        messages_layout_->addWidget(empty);
        messages_layout_->addStretch(1);
    } else {
        const auto timeline = build_timeline(messages, unread_on_open_);
        for (const auto& entry : timeline) {
            if (entry.type == TimelineEntry::Type::Day) {
                auto* wrap = makeCenteredLabel(entry.label, QStringLiteral("chatDayDivider"),
                                               messages_host_);
                messages_layout_->addWidget(wrap);
            } else if (entry.type == TimelineEntry::Type::Unread) {
                auto* wrap = new QWidget(messages_host_);
                auto* line_layout = new QHBoxLayout(wrap);
                line_layout->setContentsMargins(0, 8, 0, 10);
                line_layout->setSpacing(10);
                line_layout->addWidget(makeLine(wrap), 1);
                auto* label = new QLabel(QStringLiteral("以下是新消息"), wrap);
                label->setObjectName(QStringLiteral("chatUnreadText"));
                line_layout->addWidget(label);
                line_layout->addWidget(makeLine(wrap), 1);
                messages_layout_->addWidget(wrap);
            } else {
                if (!entry.grouped) messages_layout_->addSpacing(8);
                addMessageRow(entry.message, entry.grouped);
            }
        }
        messages_layout_->addStretch(1);
    }
    updateHeader();
    QTimer::singleShot(0, this, [this]() {
        if (scroll_ == nullptr) return;
        auto* bar = scroll_->verticalScrollBar();
        bar->setValue(bar->maximum());
        updateScrollPill();
    });
}

void ChatPage::addMessageRow(const fennec::domain::ChatMessage& message, bool grouped) {
    Q_UNUSED(grouped);
    const bool outgoing = message.direction == fennec::domain::MessageDirection::Out;
    auto* row = new HoverRow(messages_host_);
    auto* row_layout = new QHBoxLayout(row);
    row_layout->setContentsMargins(0, 0, 0, 0);
    row_layout->setSpacing(0);

    auto* column = new QWidget(row);
    auto* column_layout = new QVBoxLayout(column);
    column_layout->setContentsMargins(0, 0, 0, 0);
    column_layout->setSpacing(3);
    if (message.kind == fennec::domain::MessageKind::File && message.attachment.has_value()) {
        addFileBubble(column, message, outgoing);
    } else {
        addTextBubble(column, message, outgoing);
    }
    addMeta(column, message, outgoing);
    if (outgoing) {
        row_layout->addStretch(1);
        row_layout->addWidget(column);
    } else {
        row_layout->addWidget(column);
        row_layout->addStretch(1);
    }
    messages_layout_->addWidget(row);
    addHoverTools(row, column, message);
}

void ChatPage::addTextBubble(QWidget* column, const fennec::domain::ChatMessage& message,
                             bool outgoing) {
    auto* bubble = new QFrame(column);
    bubble->setObjectName(outgoing ? QStringLiteral("chatBubbleOut")
                                   : QStringLiteral("chatBubbleIn"));
    bubble->setFrameShape(QFrame::NoFrame);
    bubble->setMaximumWidth(540);
    auto* bubble_layout = new QVBoxLayout(bubble);
    bubble_layout->setContentsMargins(13, 9, 13, 9);
    bubble_layout->setSpacing(0);
    auto* text = new QLabel(message.text, bubble);
    text->setObjectName(outgoing ? QStringLiteral("bubbleTextOut")
                                 : QStringLiteral("bubbleTextIn"));
    text->setWordWrap(true);
    text->setTextFormat(Qt::PlainText);
    text->setTextInteractionFlags(Qt::TextSelectableByMouse);
    text->setMaximumWidth(500);
    bubble_layout->addWidget(text);
    column->layout()->addWidget(bubble);
}

void ChatPage::addFileBubble(QWidget* column, const fennec::domain::ChatMessage& message,
                             bool outgoing) {
    const auto& attachment = *message.attachment;
    auto* bubble = new QFrame(column);
    bubble->setObjectName(QStringLiteral("chatBubbleFile"));
    bubble->setFrameShape(QFrame::NoFrame);
    bubble->setMaximumWidth(330);
    bubble->setMinimumWidth(280);
    auto* bubble_layout = new QVBoxLayout(bubble);
    bubble_layout->setContentsMargins(12, 9, 12, 9);
    bubble_layout->setSpacing(6);

    if (is_image(attachment) && !attachment.thumbnail_path.isEmpty()) {
        QPixmap preview(attachment.thumbnail_path);
        if (!preview.isNull()) {
            auto* image = new QLabel(bubble);
            image->setObjectName(QStringLiteral("chatFileImage"));
            image->setPixmap(preview.scaled(304, 190, Qt::KeepAspectRatio,
                                            Qt::SmoothTransformation));
            image->setAlignment(Qt::AlignLeft);
            bubble_layout->addWidget(image);
        }
    }

    auto* body = new QHBoxLayout();
    body->setSpacing(9);
    const bool has_thumbnail =
        is_image(attachment) && !attachment.thumbnail_path.isEmpty();
    if (!has_thumbnail) {
        const QString icon = category_of(attachment) == FileCategory::Image
                                 ? QStringLiteral("image")
                                 : (attachment.mime.startsWith(QStringLiteral("video/"))
                                        ? QStringLiteral("play")
                                        : (category_of(attachment) == FileCategory::Doc
                                               ? QStringLiteral("doc")
                                               : QStringLiteral("folder")));
        auto* icon_box = iconLabel(icon,
                                   category_of(attachment) == FileCategory::Doc
                                       ? QColor(QStringLiteral("#35C759"))
                                       : QColor(QStringLiteral("#3482FF")),
                                   20);
        icon_box->setObjectName(QStringLiteral("chatFileIcon"));
        icon_box->setFixedSize(38, 38);
        body->addWidget(icon_box);
    }
    auto* text = new QVBoxLayout();
    text->setSpacing(2);
    auto* name = new QLabel(attachment.name, bubble);
    name->setObjectName(QStringLiteral("bubbleFileName"));
    name->setWordWrap(true);
    name->setTextFormat(Qt::PlainText);
    text->addWidget(name);
    if (!attachment.caption.isEmpty()) {
        auto* caption = new QLabel(attachment.caption, bubble);
        caption->setObjectName(QStringLiteral("chatFileCaption"));
        caption->setWordWrap(true);
        caption->setTextFormat(Qt::PlainText);
        text->addWidget(caption);
    }
    auto* sub = new QLabel(
        QStringLiteral("%1 · %2").arg(format_size(attachment.size),
                                      category_label(attachment)),
        bubble);
    sub->setObjectName(QStringLiteral("chatFileSub"));
    text->addWidget(sub);
    body->addLayout(text, 1);
    bubble_layout->addLayout(body);

    const auto transfer = message.transfer;
    const bool active = transfer == fennec::domain::TransferState::Sending ||
                        transfer == fennec::domain::TransferState::Receiving ||
                        transfer == fennec::domain::TransferState::Queued ||
                        transfer == fennec::domain::TransferState::WaitAccept;
    if (active) {
        if (transfer == fennec::domain::TransferState::Sending ||
            transfer == fennec::domain::TransferState::Receiving) {
            auto* progress = new QProgressBar(bubble);
            progress->setObjectName(QStringLiteral("chatProgress"));
            progress->setTextVisible(false);
            progress->setRange(0, 100);
            progress->setValue(0);
            progress->setFixedHeight(3);
            progress_bars_.insert(message.id, progress);
            bubble_layout->addWidget(progress);
        }
        auto* state_row = new QHBoxLayout();
        state_row->setSpacing(6);
        auto* state = new QLabel(transfer_text(transfer), bubble);
        state->setObjectName(QStringLiteral("chatFileState"));
        state->setProperty("stateText", transfer_text(transfer));
        if (transfer == fennec::domain::TransferState::Sending ||
            transfer == fennec::domain::TransferState::Receiving) {
            progress_labels_.insert(message.id, state);
        }
        state_row->addWidget(state, 1);
        if (transfer != fennec::domain::TransferState::Queued &&
            transfer != fennec::domain::TransferState::WaitAccept) {
            auto* cancel = new QPushButton(QStringLiteral("取消"), bubble);
            cancel->setObjectName(QStringLiteral("chatActionLink"));
            cancel->setCursor(Qt::PointingHandCursor);
            connect(cancel, &QPushButton::clicked, this, [this]() {
                if (cancel_transfer_) cancel_transfer_();
            });
            state_row->addWidget(cancel);
        }
        bubble_layout->addLayout(state_row);
    } else if (transfer == fennec::domain::TransferState::Failed ||
               transfer == fennec::domain::TransferState::Cancelled) {
        auto* state_row = new QHBoxLayout();
        state_row->setSpacing(6);
        auto* state = new QLabel(
            transfer == fennec::domain::TransferState::Failed ? QStringLiteral("发送失败")
                                                          : QStringLiteral("已取消"),
            bubble);
        state->setObjectName(QStringLiteral("chatFileFailed"));
        state_row->addWidget(state, 1);
        auto* retry = new QPushButton(QStringLiteral("重新发送"), bubble);
        retry->setObjectName(QStringLiteral("chatActionDanger"));
        retry->setCursor(Qt::PointingHandCursor);
        const QString path = attachment.local_path;
        const QString caption = attachment.caption;
        connect(retry, &QPushButton::clicked, this, [this, path, caption]() {
            if (chat_ == nullptr || peer_key_.isEmpty()) return;
            QString error;
            if (!chat_->sendAttachment(peer_key_, path, caption, &error)) {
                QMessageBox::warning(this, QStringLiteral("发送附件"), error);
                return;
            }
            if (log_) log_(QStringLiteral("附件重新发送"), QFileInfo(path).fileName());
        });
        state_row->addWidget(retry);
        bubble_layout->addLayout(state_row);
    } else if (!attachment.local_path.isEmpty() &&
               QFileInfo::exists(attachment.local_path)) {
        auto* open = new QPushButton(QStringLiteral("打开文件"), bubble);
        open->setObjectName(QStringLiteral("chatOpenFile"));
        open->setCursor(Qt::PointingHandCursor);
        const QString path = attachment.local_path;
        connect(open, &QPushButton::clicked, this, [path]() {
            QDesktopServices::openUrl(QUrl::fromLocalFile(path));
        });
        bubble_layout->addWidget(open, 0, Qt::AlignRight);
    }
    if (auto* column_layout = qobject_cast<QVBoxLayout*>(column->layout())) {
        column_layout->addWidget(bubble, 0,
                                 outgoing ? Qt::AlignRight : Qt::AlignLeft);
    } else {
        column->layout()->addWidget(bubble);
    }
}

void ChatPage::addMeta(QWidget* column, const fennec::domain::ChatMessage& message,
                       bool outgoing) {
    auto* meta_row = new QWidget(column);
    auto* layout = new QHBoxLayout(meta_row);
    layout->setContentsMargins(3, 0, 3, 0);
    layout->setSpacing(5);
    if (outgoing) layout->addStretch(1);

    auto* label = new QLabel(meta_row);
    label->setObjectName(outgoing ? QStringLiteral("chatMetaOut")
                                 : QStringLiteral("chatMetaIn"));
    if (message.kind == fennec::domain::MessageKind::Text) {
        QString meta = format_clock(message.sent_at_ms);
        if (outgoing) {
            if (message.delivery == fennec::domain::DeliveryState::Delivered) {
                meta += QStringLiteral(" <span style='color:#3482FF'>✓✓</span>");
            } else if (message.delivery == fennec::domain::DeliveryState::Sent) {
                meta += QStringLiteral(" <span style='color:#3482FF'>✓</span>");
            }
        }
        label->setTextFormat(Qt::RichText);
        label->setText(meta);
    } else {
        label->setText(format_clock(message.sent_at_ms));
    }
    layout->addWidget(label, 0, outgoing ? Qt::AlignRight : Qt::AlignLeft);

    if (outgoing && message.kind == fennec::domain::MessageKind::Text &&
        message.delivery == fennec::domain::DeliveryState::Failed) {
        auto* retry = new QPushButton(QStringLiteral("发送失败 · 重试"), meta_row);
        retry->setObjectName(QStringLiteral("chatRetryText"));
        retry->setCursor(Qt::PointingHandCursor);
        const QString text = message.text;
        connect(retry, &QPushButton::clicked, this, [this, text]() {
            if (chat_ == nullptr || peer_key_.isEmpty()) return;
            QString error;
            if (!chat_->sendText(peer_key_, text, &error)) {
                QMessageBox::warning(this, QStringLiteral("发送消息"), error);
            }
        });
        layout->addWidget(retry, 0, Qt::AlignRight);
    }
    if (!outgoing) layout->addStretch(1);
    column->layout()->addWidget(meta_row);
}

void ChatPage::addHoverTools(QWidget* row, QWidget* anchor,
                             const fennec::domain::ChatMessage& message) {
    auto* hover = dynamic_cast<HoverRow*>(row);
    if (hover == nullptr) return;
    auto* tools = new QWidget(row);
    tools->setObjectName(QStringLiteral("chatToolbar"));
    auto* layout = new QHBoxLayout(tools);
    layout->setContentsMargins(2, 2, 2, 2);
    layout->setSpacing(1);

    auto add_tool = [&](const QString& icon, const QString& tip, std::function<void()> action) {
        auto* button = new QPushButton(tools);
        button->setObjectName(QStringLiteral("chatToolButton"));
        button->setIcon(tintedIcon(icon, QColor(QStringLiteral("#8A8D96"))));
        button->setIconSize(QSize(14, 14));
        button->setFixedSize(24, 24);
        button->setToolTip(tip);
        button->setAccessibleName(tip);
        button->setCursor(Qt::PointingHandCursor);
        connect(button, &QPushButton::clicked, this, [action = std::move(action)]() {
            if (action) action();
        });
        layout->addWidget(button);
    };
    if (message.kind == fennec::domain::MessageKind::Text) {
        const QString text = message.text;
        add_tool(QStringLiteral("copy"), QStringLiteral("复制"),
                 [text]() { QApplication::clipboard()->setText(text); });
        if (message.delivery == fennec::domain::DeliveryState::Failed) {
            const QString copy = message.text;
            add_tool(QStringLiteral("refresh"), QStringLiteral("重试"), [this, copy]() {
                if (chat_ == nullptr || peer_key_.isEmpty()) return;
                QString error;
                if (!chat_->sendText(peer_key_, copy, &error)) {
                    QMessageBox::warning(this, QStringLiteral("发送消息"), error);
                }
            });
        }
    } else if (message.attachment.has_value()) {
        const QString path = message.attachment->local_path;
        if (!path.isEmpty() && QFileInfo::exists(path)) {
            add_tool(QStringLiteral("external"), QStringLiteral("打开"), [path]() {
                QDesktopServices::openUrl(QUrl::fromLocalFile(path));
            });
            add_tool(QStringLiteral("download"), QStringLiteral("另存为"), [this, path]() {
                const QString target = QFileDialog::getSaveFileName(
                    this, QStringLiteral("另存为"), QFileInfo(path).fileName());
                if (!target.isEmpty()) QFile::copy(path, target);
            });
        }
        if (message.transfer == fennec::domain::TransferState::Failed ||
            message.transfer == fennec::domain::TransferState::Cancelled) {
            const QString caption = message.attachment->caption;
            add_tool(QStringLiteral("refresh"), QStringLiteral("重新发送"),
                     [this, path, caption]() {
                         if (chat_ == nullptr || peer_key_.isEmpty() || path.isEmpty()) return;
                         QString error;
                         if (!chat_->sendAttachment(peer_key_, path, caption, &error)) {
                             QMessageBox::warning(this, QStringLiteral("发送附件"), error);
                         }
                     });
        }
    }
    hover->setTools(tools, anchor,
                    message.direction == fennec::domain::MessageDirection::Out);
}

void ChatPage::updateScrollPill() {
    if (scroll_ == nullptr || scroll_pill_ == nullptr) return;
    auto* bar = scroll_->verticalScrollBar();
    const bool show = bar->maximum() > 0 && bar->value() < bar->maximum() - 12;
    scroll_pill_->setVisible(show);
    if (show) scroll_pill_->raise();
}

void ChatPage::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls() && !peer_key_.isEmpty()) {
        event->acceptProposedAction();
        showDropOverlay(true);
        return;
    }
    QWidget::dragEnterEvent(event);
}

void ChatPage::dragLeaveEvent(QDragLeaveEvent* event) {
    showDropOverlay(false);
    QWidget::dragLeaveEvent(event);
}

void ChatPage::dropEvent(QDropEvent* event) {
    showDropOverlay(false);
    if (event->mimeData()->hasUrls()) {
        for (const QUrl& url : event->mimeData()->urls()) {
            if (url.isLocalFile() && QFileInfo::exists(url.toLocalFile())) {
                // A drop anywhere on the page targets the composer, so leave the
                // files page before staging the attachment.
                showFilesPage(false);
                setPendingAttachment(url.toLocalFile());
                event->acceptProposedAction();
                return;
            }
        }
    }
    QWidget::dropEvent(event);
}

void ChatPage::showDropOverlay(bool show) {
    if (drop_overlay_ == nullptr || scroll_ == nullptr) return;
    if (show) {
        drop_overlay_->setGeometry(scroll_->viewport()->rect());
        drop_overlay_->raise();
        drop_overlay_->show();
    } else {
        drop_overlay_->hide();
    }
}

/* ================================================================ composer */

void ChatPage::chooseAttachment() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("发送附件到手机"));
    if (!path.isEmpty()) setPendingAttachment(path);
}

void ChatPage::setPendingAttachment(const QString& path) {
    if (path.isEmpty() || !QFileInfo::exists(path)) return;
    pending_path_ = path;
    const QFileInfo info(path);
    if (attach_name_ != nullptr) attach_name_->setText(info.fileName());
    if (attach_size_ != nullptr) {
        attach_size_->setText(QStringLiteral("%1 · 待发送").arg(format_size(info.size())));
    }
    if (attach_strip_ != nullptr) attach_strip_->show();
    updateComposerEnabled();
}

void ChatPage::clearPendingAttachment() {
    pending_path_.clear();
    if (attach_strip_ != nullptr) attach_strip_->hide();
    updateComposerEnabled();
}

void ChatPage::sendInput() {
    if (chat_ == nullptr || peer_key_.isEmpty() || !link_ready_) return;
    const QString text = input_ != nullptr ? input_->toPlainText().trimmed() : QString();
    const QString path = pending_path_;
    if (text.isEmpty() && path.isEmpty()) return;
    if (!text.isEmpty()) {
        QString error;
        if (!chat_->sendText(peer_key_, text, &error)) {
            QMessageBox::warning(this, QStringLiteral("发送消息"), error);
            return;
        }
        input_->clear();
        if (log_) log_(QStringLiteral("消息发送"), text.left(40));
    }
    if (!path.isEmpty()) {
        QString error;
        if (!chat_->sendAttachment(peer_key_, path, {}, &error)) {
            QMessageBox::warning(this, QStringLiteral("发送附件"), error);
            return;
        }
        if (log_) log_(QStringLiteral("附件发送"), QFileInfo(path).fileName());
        clearPendingAttachment();
    }
    updateComposerEnabled();
}

void ChatPage::sendPending() {
    sendInput();
}

/* ================================================================ files / info */

void ChatPage::refreshFiles() {
    if (files_list_ == nullptr) return;
    files_list_->clear();
    if (peer_key_.isEmpty() || chat_ == nullptr) return;
    const auto messages = chat_->messages(peer_key_, 0, 500);
    QVector<fennec::domain::ChatMessage> files;
    int total_files = 0;
    for (const auto& message : messages) {
        if (message.kind == fennec::domain::MessageKind::File) ++total_files;
    }
    if (file_tab_ != nullptr) {
        file_tab_->setText(total_files > 0 ? QStringLiteral("文件 %1").arg(total_files)
                                           : QStringLiteral("文件"));
    }
    for (const auto& message : messages) {
        if (message.kind != fennec::domain::MessageKind::File || !message.attachment.has_value()) {
            continue;
        }
        const auto category = category_of(*message.attachment);
        if (file_filter_ == 1 && category != FileCategory::Image) continue;
        if (file_filter_ == 2 && category != FileCategory::Doc) continue;
        if (file_filter_ == 3 && category != FileCategory::Other) continue;
        files.append(message);
    }
    if (files.isEmpty()) {
        auto* item = new QListWidgetItem(files_list_);
        item->setText(QStringLiteral("还没有文件"));
        item->setFlags(Qt::NoItemFlags);
        return;
    }
    for (const auto& message : files) {
        const auto& attachment = *message.attachment;
        auto* item = new QListWidgetItem(files_list_);
        item->setData(Qt::UserRole, attachment.local_path);
        item->setSizeHint(QSize(0, 60));
        auto* row = new HoverRow(files_list_);
        auto* layout = new QHBoxLayout(row);
        layout->setContentsMargins(6, 6, 6, 6);
        layout->setSpacing(8);
        auto* thumb = new QLabel(row);
        thumb->setObjectName(QStringLiteral("chatFileThumb"));
        thumb->setFixedSize(36, 36);
        thumb->setAlignment(Qt::AlignCenter);
        if (is_image(attachment) && !attachment.thumbnail_path.isEmpty()) {
            QPixmap pix(attachment.thumbnail_path);
            if (!pix.isNull()) {
                thumb->setPixmap(pix.scaled(36, 36, Qt::KeepAspectRatioByExpanding,
                                            Qt::SmoothTransformation));
            }
        } else {
            thumb->setPixmap(tintedPixmap(
                category_of(attachment) == FileCategory::Doc
                    ? QStringLiteral("doc")
                    : (attachment.mime.startsWith(QStringLiteral("video/"))
                           ? QStringLiteral("play")
                           : QStringLiteral("folder")),
                QColor(QStringLiteral("#3482FF")), 18));
        }
        layout->addWidget(thumb);
        auto* text = new QVBoxLayout();
        text->setSpacing(1);
        auto* name = new QLabel(attachment.name, row);
        name->setObjectName(QStringLiteral("chatFileName"));
        name->setMaximumWidth(170);
        text->addWidget(name);
        QString state;
        if (message.transfer == fennec::domain::TransferState::Completed) {
            state = message.direction == fennec::domain::MessageDirection::Out
                        ? QStringLiteral("已送达")
                        : QStringLiteral("已接收");
        } else {
            state = transfer_text(message.transfer);
        }
        auto* sub = new QLabel(
            QStringLiteral("%1 · %2 · %3")
                .arg(format_size(attachment.size))
                .arg(QDateTime::fromMSecsSinceEpoch(message.sent_at_ms)
                         .toString(QStringLiteral("MM-dd HH:mm")))
                .arg(state),
            row);
        sub->setObjectName(QStringLiteral("chatFileSub2"));
        text->addWidget(sub);
        layout->addLayout(text, 1);
        auto* state_label = new QLabel(
            message.transfer == fennec::domain::TransferState::Failed
                ? QStringLiteral("!")
                : (message.transfer == fennec::domain::TransferState::Completed
                       ? QStringLiteral("✓")
                       : QStringLiteral("…")),
            row);
        state_label->setObjectName(
            message.transfer == fennec::domain::TransferState::Failed
                ? QStringLiteral("chatFileFailMark")
                : QStringLiteral("chatFileOkMark"));
        layout->addWidget(state_label);
        files_list_->setItemWidget(item, row);

        auto* tools = new QWidget(row);
        tools->setObjectName(QStringLiteral("chatToolbar"));
        auto* tool_layout = new QHBoxLayout(tools);
        tool_layout->setContentsMargins(2, 2, 2, 2);
        tool_layout->setSpacing(1);
        auto add_tool = [&](const QString& icon, const QString& tip,
                            std::function<void()> action) {
            auto* button = new QPushButton(tools);
            button->setObjectName(QStringLiteral("chatToolButton"));
            button->setIcon(tintedIcon(icon, QColor(QStringLiteral("#8A8D96"))));
            button->setIconSize(QSize(13, 13));
            button->setFixedSize(22, 22);
            button->setToolTip(tip);
            button->setAccessibleName(tip);
            button->setCursor(Qt::PointingHandCursor);
            connect(button, &QPushButton::clicked, this, [action]() { action(); });
            tool_layout->addWidget(button);
        };
        const QString path = attachment.local_path;
        if (!path.isEmpty() && QFileInfo::exists(path)) {
            add_tool(QStringLiteral("external"), QStringLiteral("打开"), [path]() {
                QDesktopServices::openUrl(QUrl::fromLocalFile(path));
            });
            add_tool(QStringLiteral("download"), QStringLiteral("另存为"), [this, path]() {
                const QString target = QFileDialog::getSaveFileName(
                    this, QStringLiteral("另存为"), QFileInfo(path).fileName());
                if (!target.isEmpty()) QFile::copy(path, target);
            });
        }
        auto* hover = dynamic_cast<HoverRow*>(row);
        if (hover != nullptr) hover->setTools(tools, row, true);
    }
}

void ChatPage::refreshInfo() {
    if (info_device_ == nullptr) return;
    if (peer_key_.isEmpty() || chat_ == nullptr) {
        info_device_->setText(QStringLiteral("—"));
        info_transport_->setText(QStringLiteral("—"));
        info_protocol_->setText(QStringLiteral("—"));
        info_counts_->setText(QStringLiteral("—"));
        info_unread_->setText(QStringLiteral("—"));
        info_dir_->setText(QStringLiteral("—"));
        return;
    }
    int files = 0;
    const auto messages = chat_->messages(peer_key_, 0, 500);
    for (const auto& message : messages) {
        if (message.kind == fennec::domain::MessageKind::File) ++files;
    }
    int unread = 0;
    const auto conversations = chat_->conversations();
    for (const auto& conversation : conversations) {
        if (conversation.peer_key == peer_key_) unread = conversation.unread_count;
    }
    info_device_->setText(peer_name_);
    info_transport_->setText(link_ready_
                                 ? (transport_label_.isEmpty() ? QStringLiteral("已连接")
                                                               : transport_label_)
                                 : QStringLiteral("离线"));
    if (info_protocol_ != nullptr) info_protocol_->setText(QStringLiteral("FennecTools v2.2"));
    info_counts_->setText(QStringLiteral("消息 %1 条 · 文件 %2 个")
                              .arg(messages.size())
                              .arg(files));
    info_unread_->setText(QStringLiteral("未读 %1 · 自动接收").arg(unread));
    info_dir_->setText(QStringLiteral("设置页管理"));
}

/* ================================================================ notifications */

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
        notify_(QStringLiteral("FennecTools · ") + peer_name, body);
    }
    QApplication::alert(this);
}

}  // namespace fennec::ui