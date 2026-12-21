#include "clipboard_page.h"

#include <QAbstractItemView>
#include <QAction>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QItemSelectionModel>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QScreen>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

#include "fennec/host/clipboard/clipboard_controller.h"
#include "components/widget_components.h"

namespace fennec::ui {
namespace {

constexpr int kThumbWidth = 64;
constexpr int kThumbHeight = 46;

QString formatBytes(qint64 bytes) {
    if (bytes >= 1024 * 1024) {
        return QStringLiteral("%1 MB").arg(QString::number(bytes / (1024.0 * 1024.0), 'f', 1));
    }
    if (bytes >= 1024) {
        return QStringLiteral("%1 KB").arg(QString::number(bytes / 1024.0, 'f', 1));
    }
    return QStringLiteral("%1 B").arg(bytes);
}

QString formatTime(qint64 ms) {
    if (ms <= 0) return QStringLiteral("—");
    return QDateTime::fromMSecsSinceEpoch(ms).toString(QStringLiteral("HH:mm:ss"));
}

bool kindIsImage(fennec::host::ClipboardEntryKind kind) {
    return kind == fennec::host::ClipboardEntryKind::Image;
}

QPixmap placeholderThumb(bool image) {
    QPixmap pixmap(kThumbWidth, kThumbHeight);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    const QPixmap icon = tintedPixmap(image ? QStringLiteral("image")
                                           : QStringLiteral("text"),
                                     QColor(image ? QStringLiteral("#FF9F0A")
                                                  : QStringLiteral("#3482FF")),
                                     20);
    painter.drawPixmap((kThumbWidth - 20) / 2, (kThumbHeight - 20) / 2, icon);
    return pixmap;
}

QPixmap roundedThumb(const QByteArray& png) {
    QPixmap source;
    if (!source.loadFromData(png)) return {};
    const QSize target(kThumbWidth, kThumbHeight);
    const QPixmap scaled =
        source.scaled(target, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    QPixmap pixmap(target);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(QPointF(0, 0), QSizeF(target)), 9, 9);
    painter.setClipPath(clip);
    const QSize scaled_size = scaled.size();
    const QRect source_rect((scaled_size.width() - target.width()) / 2,
                            (scaled_size.height() - target.height()) / 2,
                            target.width(), target.height());
    painter.drawPixmap(QRect(QPoint(0, 0), target), scaled, source_rect);
    return pixmap;
}

class ElideLabel : public QLabel {
public:
    explicit ElideLabel(QWidget* parent = nullptr) : QLabel(parent) { setWordWrap(false); }

    void setFullText(const QString& text) {
        full_ = text;
        setToolTip(text);
        updateText();
    }

protected:
    void resizeEvent(QResizeEvent* event) override {
        QLabel::resizeEvent(event);
        updateText();
    }

private:
    void updateText() {
        if (full_.isEmpty()) {
            QLabel::clear();
            return;
        }
        const int available = width();
        QLabel::setText(available > 8
                            ? fontMetrics().elidedText(full_, Qt::ElideRight, available - 2)
                            : full_);
    }

    QString full_;
};

// Item text stays in the model for accessibility, but the default delegate must not
// paint it underneath the transparent row widgets.
class NoTextItemDelegate : public QStyledItemDelegate {
public:
    explicit NoTextItemDelegate(QObject* parent = nullptr) : QStyledItemDelegate(parent) {}

    void initStyleOption(QStyleOptionViewItem* option,
                         const QModelIndex& index) const override {
        QStyledItemDelegate::initStyleOption(option, index);
        option->text.clear();
    }
};

}  // namespace

ClipboardPage::ClipboardPage(fennec::host::ClipboardController* controller, LogCallback log,
                             QWidget* parent)
    : QWidget(parent), controller_(controller), log_(std::move(log)) {
    setObjectName(QStringLiteral("page-4"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 2, 4, 0);  // card shadows reserve the rest
    layout->setSpacing(14);

    auto* scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("clipboardScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* content = new QWidget(scroll);
    auto* columns = new QHBoxLayout(content);
    columns->setContentsMargins(0, 0, 0, 0);
    columns->setSpacing(0);
    auto* left = new QWidget(content);
    auto* left_layout = new QVBoxLayout(left);
    left_layout->setContentsMargins(kCardShadowSide, kCardShadowTop,
                                     kCardShadowSide, kCardShadowBottom);
    left_layout->setSpacing(18);
    auto* right = new QWidget(content);
    auto* right_layout = new QVBoxLayout(right);
    right_layout->setContentsMargins(kCardShadowSide, kCardShadowTop,
                                      kCardShadowSide, kCardShadowBottom);
    right_layout->setSpacing(18);
    columns->addWidget(left, 3);
    columns->addWidget(right, 2);
    scroll->setWidget(content);
    layout->addWidget(scroll, 1);

    // Current table / entry
    auto* status_card = makeCard(content);
    auto* status_layout = new QVBoxLayout(status_card);
    status_layout->setContentsMargins(0, 0, 0, 14);
    status_layout->setSpacing(0);
    auto* status_trailing = new QWidget(status_card);
    auto* status_trailing_layout = new QHBoxLayout(status_trailing);
    status_trailing_layout->setContentsMargins(0, 0, 0, 0);
    status_trailing_layout->setSpacing(6);
    pc_table_button_ = new QPushButton(QStringLiteral("PC 表"), status_trailing);
    pc_table_button_->setObjectName(QStringLiteral("clipboardTableTab"));
    pc_table_button_->setAccessibleName(QStringLiteral("显示 PC 剪贴板表"));
    android_table_button_ = new QPushButton(QStringLiteral("安卓表"), status_trailing);
    android_table_button_->setObjectName(QStringLiteral("clipboardTableTab"));
    android_table_button_->setAccessibleName(QStringLiteral("显示安卓剪贴板表"));
    for (auto* button : {pc_table_button_, android_table_button_}) {
        button->setCheckable(true);
        button->setCursor(Qt::PointingHandCursor);
    }
    status_trailing_layout->addWidget(pc_table_button_);
    status_trailing_layout->addWidget(android_table_button_);
    status_trailing_layout->addWidget(makeTag(QStringLiteral("实时"), "tagAccent"));
    status_layout->addWidget(
        makeCardSection(status_card, QStringLiteral("当前剪贴板"), status_trailing));
    status_label_ = new QLabel(QStringLiteral("剪贴板端口: 启动中"), status_card);
    status_label_->setObjectName(QStringLiteral("clipboardStatusLabel"));
    status_label_->setAccessibleName(QStringLiteral("剪贴板状态"));
    status_label_->setWordWrap(true);
    status_label_->setContentsMargins(18, 4, 18, 8);
    status_layout->addWidget(status_label_);
    current_label_ = new QLabel(QStringLiteral("当前剪贴板: 读取中…"), status_card);
    current_label_->setObjectName(QStringLiteral("clipboardCurrentLabel"));
    current_label_->setAccessibleName(QStringLiteral("当前剪贴板内容"));
    current_label_->setWordWrap(true);
    current_label_->setMinimumHeight(72);
    current_label_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    auto* clip_preview_wrap = new QWidget(status_card);
    auto* clip_wrap_layout = new QVBoxLayout(clip_preview_wrap);
    clip_wrap_layout->setContentsMargins(18, 0, 18, 0);
    auto* clip_preview = new QFrame(clip_preview_wrap);
    clip_preview->setObjectName(QStringLiteral("clipPreview"));
    auto* clip_preview_layout = new QVBoxLayout(clip_preview);
    clip_preview_layout->setContentsMargins(14, 12, 14, 12);
    clip_preview_layout->addWidget(current_label_);
    clip_wrap_layout->addWidget(clip_preview);
    status_layout->addWidget(clip_preview_wrap);
    meta_label_ = new QLabel(status_card);
    meta_label_->setObjectName(QStringLiteral("hintText"));
    meta_label_->setContentsMargins(18, 8, 18, 0);
    status_layout->addWidget(meta_label_);
    left_layout->addWidget(status_card);

    // Sync settings
    auto* switch_card = makeCard(content);
    auto* switch_layout = new QVBoxLayout(switch_card);
    switch_layout->setContentsMargins(0, 0, 0, 14);
    switch_layout->setSpacing(0);
    switch_layout->addWidget(makeCardSection(switch_card, QStringLiteral("同步设置")));
    text_check_ = new QCheckBox(switch_card);
    text_check_->setObjectName(QStringLiteral("clipboardTextCheck"));
    text_check_->setAccessibleName(QStringLiteral("文本采集"));
    switch_layout->addWidget(makeRow(
        switch_card, QStringLiteral("text"), QColor(QStringLiteral("#3482FF")),
        QStringLiteral("文本采集"), QStringLiteral("PC 复制文本 → PC 表 / 手机镜像"),
        text_check_));
    switch_layout->addWidget(makeDivider(switch_card));
    image_check_ = new QCheckBox(switch_card);
    image_check_->setObjectName(QStringLiteral("clipboardImageCheck"));
    image_check_->setAccessibleName(QStringLiteral("图片采集"));
    switch_layout->addWidget(makeRow(
        switch_card, QStringLiteral("image"), QColor(QStringLiteral("#FF9F0A")),
        QStringLiteral("图片采集"), QStringLiteral("PC 复制图片 → PNG → PC 表 / 手机镜像"),
        image_check_));
    switch_layout->addWidget(makeDivider(switch_card));
    push_check_ = new QCheckBox(switch_card);
    push_check_->setObjectName(QStringLiteral("clipboardPushCheck"));
    push_check_->setAccessibleName(QStringLiteral("连接时同步"));
    switch_layout->addWidget(makeRow(
        switch_card, QStringLiteral("download"), QColor(QStringLiteral("#35C759")),
        QStringLiteral("连接时同步两表"),
        QStringLiteral("握手后双方自动发送源表快照"), push_check_));
    switch_layout->addWidget(makeDivider(switch_card));
    max_combo_ = new QComboBox(switch_card);
    max_combo_->setObjectName(QStringLiteral("clipboardMaxCombo"));
    max_combo_->setAccessibleName(QStringLiteral("剪贴板图片上限"));
    for (const int kb : {512, 1024, 2048, 4096}) {
        max_combo_->addItem(QStringLiteral("%1 KB").arg(kb), kb);
    }
    max_combo_->setFixedWidth(140);
    switch_layout->addWidget(makeRow(
        switch_card, QStringLiteral("image"), QColor(QStringLiteral("#8A8D96")),
        QStringLiteral("图片上限"),
        QStringLiteral("超出上限的图片跳过（协议硬上限 4 MB）"), max_combo_));
    left_layout->addWidget(switch_card);
    left_layout->addStretch(1);

    // Table history + actions
    auto* entries_card = makeCard(content);
    auto* entries_layout = new QVBoxLayout(entries_card);
    entries_layout->setContentsMargins(0, 0, 0, 12);
    entries_layout->setSpacing(6);
    auto* entries_trailing = new QWidget(entries_card);
    auto* entries_actions = new QHBoxLayout(entries_trailing);
    entries_actions->setContentsMargins(0, 0, 0, 0);
    entries_actions->setSpacing(4);
    auto addAction = [&](const QString& text, const QString& name,
                         std::function<void()> action) {
        auto* button = new QPushButton(text, entries_trailing);
        button->setObjectName(name);
        button->setCursor(Qt::PointingHandCursor);
        entries_actions->addWidget(button);
        connect(button, &QPushButton::clicked, this,
                [action = std::move(action)]() { action(); });
        return button;
    };
    copy_button_ = addAction(QStringLiteral("复制到 PC"), QStringLiteral("clipboardCopyButton"),
                             [this]() { copySelected(); });
    copy_button_->setToolTip(QStringLiteral("把选中条目写入 PC 剪贴板（双击同效）"));
    send_button_ = addAction(QStringLiteral("发送到手机"),
                             QStringLiteral("clipboardSendButton"), [this]() {
        const auto id = selectedId();
        if (id != 0 && controller_->applyEntryToAndroid(
                           static_cast<fennec::host::ClipboardTableId>(table_), id)) {
            if (log_) log_(QStringLiteral("剪贴板"), QStringLiteral("已请求发送到手机"));
        }
    });
    send_button_->setToolTip(QStringLiteral("把选中条目发送到手机剪贴板"));
    pin_button_ = addAction(QStringLiteral("置顶/取消"), QStringLiteral("clipboardPinButton"),
                            [this]() {
        const auto id = selectedId();
        if (id != 0) {
            controller_->pinEntry(static_cast<fennec::host::ClipboardTableId>(table_), id);
        }
    });
    delete_button_ = addAction(QStringLiteral("删除"), QStringLiteral("clipboardDeleteButton"),
                               [this]() { deleteSelected(); });
    delete_button_->setToolTip(QStringLiteral("删除选中条目（Delete 键同效）"));
    clear_button_ = addAction(QStringLiteral("清空该表"), QStringLiteral("clipboardClearButton"),
                              [this]() {
        const bool remote = table_ != 0;
        const auto answer = QMessageBox::question(
            this, QStringLiteral("清空该表"),
            remote ? QStringLiteral("仅清空安卓表（由源设备执行），不影响 PC 表与系统剪贴板。继续？")
                   : QStringLiteral("仅清空 PC 表，不影响安卓表与系统剪贴板。继续？"));
        if (answer == QMessageBox::Yes) {
            controller_->clearTable(static_cast<fennec::host::ClipboardTableId>(table_));
        }
    });
    sync_button_ = addAction(QStringLiteral("重新同步"), QStringLiteral("clipboardSyncButton"),
                             [this]() {
        controller_->requestSync(static_cast<fennec::host::ClipboardTableId>(table_));
    });
    entries_layout->addWidget(
        makeCardSection(entries_card, QStringLiteral("表历史"), entries_trailing));

    auto* filter_row = new QWidget(entries_card);
    auto* filter_layout = new QHBoxLayout(filter_row);
    filter_layout->setContentsMargins(18, 2, 18, 6);
    filter_layout->setSpacing(8);
    search_edit_ = new QLineEdit(filter_row);
    search_edit_->setObjectName(QStringLiteral("clipboardSearchEdit"));
    search_edit_->setAccessibleName(QStringLiteral("搜索剪贴板历史"));
    search_edit_->setPlaceholderText(QStringLiteral("搜索预览内容…"));
    search_edit_->setClearButtonEnabled(true);
    search_edit_->addAction(QIcon(tintedPixmap(QStringLiteral("search"),
                                               QColor(QStringLiteral("#8A8D96")), 16)),
                            QLineEdit::LeadingPosition);
    kind_filter_ = new QComboBox(filter_row);
    kind_filter_->setObjectName(QStringLiteral("clipboardKindFilter"));
    kind_filter_->setAccessibleName(QStringLiteral("历史筛选"));
    kind_filter_->addItem(QStringLiteral("全部"), 0);
    kind_filter_->addItem(QStringLiteral("文本"), 1);
    kind_filter_->addItem(QStringLiteral("图片"), 2);
    kind_filter_->addItem(QStringLiteral("置顶"), 3);
    kind_filter_->setFixedWidth(92);
    filter_count_label_ = new QLabel(filter_row);
    filter_count_label_->setObjectName(QStringLiteral("clipboardFilterCount"));
    filter_layout->addWidget(search_edit_, 1);
    filter_layout->addWidget(kind_filter_, 0);
    filter_layout->addWidget(filter_count_label_, 0, Qt::AlignVCenter);
    entries_layout->addWidget(filter_row);

    entries_list_ = new QListWidget(entries_card);
    entries_list_->setObjectName(QStringLiteral("clipboardEntriesList"));
    entries_list_->setAccessibleName(QStringLiteral("双表历史"));
    entries_list_->setFrameShape(QFrame::NoFrame);
    entries_list_->setSelectionMode(QAbstractItemView::SingleSelection);
    entries_list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    entries_list_->setUniformItemSizes(true);
    entries_list_->setSpacing(0);
    entries_list_->setMinimumHeight(340);
    entries_list_->setItemDelegate(new NoTextItemDelegate(entries_list_));
    entries_list_->setContextMenuPolicy(Qt::CustomContextMenu);
    {
        auto* wrap = new QWidget(entries_card);
        auto* wrap_layout = new QVBoxLayout(wrap);
        wrap_layout->setContentsMargins(18, 0, 18, 6);
        wrap_layout->addWidget(entries_list_);
        entries_layout->addWidget(wrap);
    }
    right_layout->addWidget(entries_card, 3);

    connect(search_edit_, &QLineEdit::textChanged, this, [this]() {
        last_signature_.clear();
        refreshEntries();
        if (entries_list_ != nullptr) entries_list_->scrollToTop();
    });
    connect(kind_filter_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this]() {
        refreshEntries();
        if (entries_list_ != nullptr) entries_list_->scrollToTop();
    });
    connect(entries_list_, &QListWidget::itemSelectionChanged, this,
            [this]() { updateActionState(); });
    connect(entries_list_, &QListWidget::itemDoubleClicked, this,
            [this](QListWidgetItem*) { copySelected(); });
    connect(entries_list_, &QListWidget::customContextMenuRequested, this,
            [this](const QPoint& pos) { showMenuAt(pos); });
    auto* delete_shortcut = new QShortcut(QKeySequence::Delete, entries_list_);
    delete_shortcut->setContext(Qt::WidgetShortcut);
    connect(delete_shortcut, &QShortcut::activated, this, &ClipboardPage::deleteSelected);
    auto* copy_shortcut = new QShortcut(QKeySequence(Qt::Key_Return), entries_list_);
    copy_shortcut->setContext(Qt::WidgetShortcut);
    connect(copy_shortcut, &QShortcut::activated, this, &ClipboardPage::copySelected);

    thumbnail_timer_ = new QTimer(this);
    thumbnail_timer_->setInterval(16);
    connect(thumbnail_timer_, &QTimer::timeout, this, &ClipboardPage::processThumbnailQueue);

    // Operation records
    auto* records_card = makeCard(content);
    auto* records_layout = new QVBoxLayout(records_card);
    records_layout->setContentsMargins(0, 0, 0, 12);
    records_layout->setSpacing(0);
    records_layout->addWidget(makeCardSection(records_card, QStringLiteral("操作记录")));
    records_table_ = new QTableWidget(0, 5, records_card);
    records_table_->setObjectName(QStringLiteral("clipboardRecordsTable"));
    records_table_->setAccessibleName(QStringLiteral("剪贴板操作记录"));
    records_table_->setHorizontalHeaderLabels(
        {QStringLiteral("时间"), QStringLiteral("类型"), QStringLiteral("内容"),
         QStringLiteral("状态"), QStringLiteral("说明")});
    records_table_->horizontalHeader()->setSectionResizeMode(0,
                                                             QHeaderView::ResizeToContents);
    records_table_->horizontalHeader()->setSectionResizeMode(1,
                                                             QHeaderView::ResizeToContents);
    records_table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    records_table_->horizontalHeader()->setSectionResizeMode(3,
                                                             QHeaderView::ResizeToContents);
    records_table_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    records_table_->verticalHeader()->setVisible(false);
    records_table_->verticalHeader()->setDefaultSectionSize(30);
    records_table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    records_table_->setShowGrid(false);
    records_table_->setMinimumHeight(160);
    {
        auto* table_wrap = new QWidget(records_card);
        auto* table_wrap_layout = new QVBoxLayout(table_wrap);
        table_wrap_layout->setContentsMargins(18, 2, 18, 6);
        table_wrap_layout->addWidget(records_table_);
        records_layout->addWidget(table_wrap);
    }
    right_layout->addWidget(records_card, 2);

    if (controller_ != nullptr) {
        connect(controller_, &fennec::host::ClipboardController::recordsChanged, this,
                [this]() { refreshRecords(); });
        connect(controller_, &fennec::host::ClipboardController::tablesChanged, this,
                [this]() { refresh(); });
        connect(controller_, &fennec::host::ClipboardController::snapshotChanged, this,
                [this](const QString&, const QString&) { refresh(); });
        connect(text_check_, &QCheckBox::toggled, this, [this](bool checked) {
            controller_->setTextEnabled(checked);
        });
        connect(image_check_, &QCheckBox::toggled, this, [this](bool checked) {
            controller_->setImageEnabled(checked);
        });
        connect(push_check_, &QCheckBox::toggled, this, [this](bool checked) {
            controller_->setPushOnConnect(checked);
        });
        connect(max_combo_, qOverload<int>(&QComboBox::currentIndexChanged), this,
                [this](int index) {
                    controller_->setImageMaxKb(max_combo_->itemData(index).toInt());
                });
        connect(pc_table_button_, &QPushButton::clicked, this, [this]() {
            table_ = 0;
            refresh();
            if (entries_list_ != nullptr) entries_list_->scrollToTop();
        });
        connect(android_table_button_, &QPushButton::clicked, this, [this]() {
            table_ = 1;
            refresh();
            if (entries_list_ != nullptr) entries_list_->scrollToTop();
        });
    }
}

int ClipboardPage::selectedTable() const { return table_; }

quint64 ClipboardPage::selectedId() const {
    if (entries_list_ == nullptr || entries_list_->selectionModel() == nullptr) return 0;
    const auto selected = entries_list_->selectionModel()->selectedIndexes();
    if (selected.isEmpty()) return 0;
    const auto* item = entries_list_->item(selected.first().row());
    if (item == nullptr || !(item->flags() & Qt::ItemIsSelectable)) return 0;
    bool ok = false;
    const auto id = item->data(Qt::UserRole).toString().toULongLong(&ok);
    return ok ? id : 0;
}

QString ClipboardPage::entriesSignature() const {
    if (controller_ == nullptr) return {};
    const auto table = static_cast<fennec::host::ClipboardTableId>(table_);
    const auto& store = controller_->tableStore();
    const int filter = kind_filter_ != nullptr ? kind_filter_->currentData().toInt() : 0;
    const QString search = search_edit_ != nullptr ? search_edit_->text() : QString();
    QString signature = QStringLiteral("%1|%2|%3|%4|")
                            .arg(table_)
                            .arg(static_cast<qulonglong>(store.revision(table)))
                            .arg(filter)
                            .arg(search);
    if (const auto* current = store.current(table); current != nullptr) {
        signature += QStringLiteral("c%1;").arg(current->id);
    }
    for (const auto& entry : store.entries(table)) {
        signature += QStringLiteral("%1:%2:%3;")
                         .arg(entry.id)
                         .arg(entry.content.isEmpty() ? 0 : 1)
                         .arg(entry.pinned ? 1 : 0);
    }
    return signature;
}

void ClipboardPage::refresh() {
    if (controller_ == nullptr) return;
    if (text_check_ != nullptr) {
        const QSignalBlocker blocker(text_check_);
        text_check_->setChecked(controller_->textEnabled());
    }
    if (image_check_ != nullptr) {
        const QSignalBlocker blocker(image_check_);
        image_check_->setChecked(controller_->imageEnabled());
    }
    if (push_check_ != nullptr) {
        const QSignalBlocker blocker(push_check_);
        push_check_->setChecked(controller_->pushOnConnect());
    }
    if (max_combo_ != nullptr) {
        const QSignalBlocker blocker(max_combo_);
        const int index = max_combo_->findData(controller_->imageMaxKb());
        if (index >= 0) max_combo_->setCurrentIndex(index);
    }
    refreshHeader();
    refreshCurrentPreview();
    refreshEntries();
    refreshRecords();
}

void ClipboardPage::refreshHeader() {
    if (controller_ == nullptr) return;
    const auto table = static_cast<fennec::host::ClipboardTableId>(table_);
    const auto& store = controller_->tableStore();
    if (pc_table_button_ != nullptr) {
        const QSignalBlocker blocker(pc_table_button_);
        pc_table_button_->setChecked(table_ == 0);
        pc_table_button_->setText(
            QStringLiteral("PC 表 · %1").arg(store.entries(fennec::host::ClipboardTableId::Pc).size()));
    }
    if (android_table_button_ != nullptr) {
        const QSignalBlocker blocker(android_table_button_);
        android_table_button_->setChecked(table_ == 1);
        android_table_button_->setText(QStringLiteral("安卓表 · %1")
                                           .arg(store.entries(fennec::host::ClipboardTableId::Android)
                                                    .size()));
    }
    if (status_label_ != nullptr) {
        QString state;
        if (!controller_->portReady()) {
            state = QStringLiteral("剪贴板不可用");
        } else if (table == fennec::host::ClipboardTableId::Android && !controller_->tablesAttached()) {
            state = QStringLiteral("手机离线");
        } else if (table == fennec::host::ClipboardTableId::Android) {
            state = QStringLiteral("同步中");
        } else {
            state = QStringLiteral("就绪");
        }
        const QString text = QStringLiteral("%1 · %2 表 · %3 条")
                                 .arg(state,
                                      table_ == 0 ? QStringLiteral("PC") : QStringLiteral("安卓"))
                                 .arg(store.entries(table).size());
        status_label_->setText(text);
        status_label_->setAccessibleName(text);
        status_label_->setToolTip(
            QStringLiteral("端口: %1 · revision: %2 · 镜像: %3")
                .arg(controller_->portReady() ? QStringLiteral("就绪")
                                              : QStringLiteral("不可用"))
                .arg(static_cast<qulonglong>(store.revision(table)))
                .arg(table_ == 0 ? QStringLiteral("本地源表")
                                 : (controller_->tablesAttached() ? QStringLiteral("同步中")
                                                                  : QStringLiteral("离线"))));
    }
    updateActionState();
}

void ClipboardPage::refreshCurrentPreview() {
    if (current_label_ == nullptr || controller_ == nullptr) return;
    const auto table = static_cast<fennec::host::ClipboardTableId>(table_);
    const auto* entry = controller_->tableStore().current(table);
    if (entry == nullptr) {
        current_preview_key_.clear();
        current_label_->setPixmap(QPixmap());
        current_label_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        current_label_->setText(QStringLiteral("空（该表暂无历史）"));
        current_label_->setAccessibleName(current_label_->text());
        if (meta_label_ != nullptr) meta_label_->setText(QStringLiteral("等待剪贴板内容"));
        return;
    }

    QString meta = kindIsImage(entry->kind) ? QStringLiteral("图片") : QStringLiteral("文本");
    if (entry->pinned) meta += QStringLiteral(" · 置顶");
    if (kindIsImage(entry->kind) && entry->width > 0 && entry->height > 0) {
        meta += QStringLiteral(" · %1×%2").arg(entry->width).arg(entry->height);
    }
    meta += QStringLiteral(" · %1 · %2")
                .arg(formatBytes(entry->size_bytes),
                     formatTime(static_cast<qint64>(entry->created_at_ms)));
    if (meta_label_ != nullptr) meta_label_->setText(meta);

    if (kindIsImage(entry->kind)) {
        const QString key = QStringLiteral("%1:%2:%3:%4")
                                .arg(table_)
                                .arg(entry->id)
                                .arg(entry->created_at_ms)
                                .arg(entry->size_bytes);
        if (key != current_preview_key_) {
            const QByteArray png = controller_->thumbnailPng(table, entry->id, 720);
            QPixmap preview;
            if (!png.isEmpty() && preview.loadFromData(png)) {
                current_preview_key_ = key;
                current_label_->setWordWrap(false);
                current_label_->setPixmap(
                    preview.scaled(QSize(520, 220), Qt::KeepAspectRatio,
                                   Qt::SmoothTransformation));
                current_label_->setAlignment(Qt::AlignCenter);
            } else {
                current_preview_key_.clear();
                current_label_->setPixmap(QPixmap());
                current_label_->setWordWrap(true);
                current_label_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
                current_label_->setText(QStringLiteral("图片同步中…"));
            }
        }
        current_label_->setAccessibleName(meta);
        return;
    }

    current_preview_key_.clear();
    current_label_->setPixmap(QPixmap());
    current_label_->setWordWrap(true);
    current_label_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    QString text = entry->preview;
    if (text.isEmpty()) text = QString::fromUtf8(entry->content.left(360));
    if (text.isEmpty()) text = QStringLiteral("（空文本）");
    current_label_->setText(text);
    current_label_->setAccessibleName(text + QStringLiteral(" · ") + meta);
}

void ClipboardPage::refreshEntries() {
    if (entries_list_ == nullptr || controller_ == nullptr) return;
    const QString signature = entriesSignature();
    if (signature == last_signature_) {
        updateActionState();
        return;
    }
    last_signature_ = signature;

    const auto table = static_cast<fennec::host::ClipboardTableId>(table_);
    const auto& store = controller_->tableStore();
    const auto& entries = store.entries(table);
    const auto* current = store.current(table);
    const quint64 current_id = current != nullptr ? current->id : 0;
    const quint64 previous_selection = selectedId();
    const int old_scroll = entries_list_->verticalScrollBar()->value();
    const QString query = search_edit_ != nullptr ? search_edit_->text().trimmed() : QString();
    const int filter = kind_filter_ != nullptr ? kind_filter_->currentData().toInt() : 0;

    QVector<const fennec::host::ClipboardTableEntry*> visible;
    visible.reserve(entries.size());
    for (const auto& entry : entries) {
        if (filter == 1 && entry.kind != fennec::host::ClipboardEntryKind::Text) continue;
        if (filter == 2 && entry.kind != fennec::host::ClipboardEntryKind::Image) continue;
        if (filter == 3 && !entry.pinned) continue;
        if (!query.isEmpty() &&
            !entry.preview.contains(query, Qt::CaseInsensitive)) {
            continue;
        }
        visible.push_back(&entry);
    }
    if (filter_count_label_ != nullptr) {
        filter_count_label_->setText(
            (query.isEmpty() && filter == 0)
                ? QStringLiteral("%1 条").arg(entries.size())
                : QStringLiteral("%1 / %2 条").arg(visible.size()).arg(entries.size()));
    }

    {
        const QSignalBlocker blocker(entries_list_);
        entries_list_->clear();
        row_items_.clear();
        for (const auto* entry : visible) {
            const bool image = kindIsImage(entry->kind);
            const QString kind = image ? QStringLiteral("图片") : QStringLiteral("文本");
            QString tags_text;
            if (entry->pinned) tags_text += QStringLiteral("置顶");
            if (entry->id == current_id) {
                if (!tags_text.isEmpty()) tags_text += QStringLiteral(" · ");
                tags_text += QStringLiteral("最新");
            }
            const bool syncing = image && entry->content.isEmpty();
            if (syncing) {
                if (!tags_text.isEmpty()) tags_text += QStringLiteral(" · ");
                tags_text += QStringLiteral("同步中");
            }

            QString title = entry->preview;
            if (image) {
                title = entry->width > 0 && entry->height > 0
                            ? QStringLiteral("图片 %1×%2").arg(entry->width).arg(entry->height)
                            : QStringLiteral("图片");
            }
            if (title.isEmpty()) title = kind;
            QString meta = kind;
            if (image && entry->width > 0 && entry->height > 0) {
                meta += QStringLiteral(" · %1×%2").arg(entry->width).arg(entry->height);
            }
            meta += QStringLiteral(" · %1 · %2")
                        .arg(formatBytes(entry->size_bytes),
                             formatTime(static_cast<qint64>(entry->created_at_ms)));
            const QString accessible = tags_text.isEmpty()
                                           ? title + QStringLiteral(" · ") + meta
                                           : title + QStringLiteral(" · ") + tags_text +
                                                 QStringLiteral(" · ") + meta;

            auto* item = new QListWidgetItem(entries_list_);
            item->setData(Qt::UserRole, QString::number(entry->id));
            item->setData(Qt::UserRole + 1, entry->pinned);
            item->setData(Qt::UserRole + 2, image);
            item->setText(accessible);
            item->setToolTip(title + QStringLiteral("\n") + accessible);
            item->setSizeHint(QSize(0, 62));

            auto* row = new QFrame(entries_list_);
            row->setObjectName(QStringLiteral("clipboardHistoryRow"));
            row->setFrameShape(QFrame::NoFrame);
            auto* row_layout = new QHBoxLayout(row);
            row_layout->setContentsMargins(7, 7, 7, 7);
            row_layout->setSpacing(10);

            auto* thumb = new QLabel(row);
            thumb->setObjectName(QStringLiteral("clipboardHistoryThumb"));
            thumb->setFixedSize(kThumbWidth, kThumbHeight);
            thumb->setAlignment(Qt::AlignCenter);
            const QString thumb_key = QStringLiteral("%1:%2:%3:%4")
                                          .arg(table_)
                                          .arg(entry->id)
                                          .arg(entry->created_at_ms)
                                          .arg(entry->size_bytes);
            if (image && !entry->content.isEmpty()) {
                const auto cached = thumbnail_cache_.constFind(thumb_key);
                if (cached != thumbnail_cache_.constEnd()) {
                    thumb->setPixmap(cached.value());
                } else {
                    thumb->setPixmap(placeholderThumb(true));
                    queueThumbnail(entry->id);
                }
            } else {
                thumb->setPixmap(placeholderThumb(image));
            }
            row_layout->addWidget(thumb, 0, Qt::AlignVCenter);

            auto* text_col = new QWidget(row);
            text_col->setAttribute(Qt::WA_TransparentForMouseEvents);
            auto* text_layout = new QVBoxLayout(text_col);
            text_layout->setContentsMargins(0, 0, 0, 0);
            text_layout->setSpacing(2);
            auto* title_label = new ElideLabel(text_col);
            title_label->setObjectName(QStringLiteral("clipboardHistoryPreview"));
            title_label->setMinimumHeight(17);
            title_label->setFullText(title);
            text_layout->addWidget(title_label);
            auto* sub_row = new QWidget(text_col);
            sub_row->setAttribute(Qt::WA_TransparentForMouseEvents);
            auto* sub_layout = new QHBoxLayout(sub_row);
            sub_layout->setContentsMargins(0, 0, 0, 0);
            sub_layout->setSpacing(5);
            if (entry->pinned || entry->id == current_id || syncing) {
                if (entry->pinned) {
                    auto* tag = new QLabel(QStringLiteral("置顶"), sub_row);
                    tag->setObjectName(QStringLiteral("clipboardHistoryTagAccent"));
                    sub_layout->addWidget(tag, 0, Qt::AlignVCenter);
                }
                if (entry->id == current_id) {
                    auto* tag = new QLabel(QStringLiteral("最新"), sub_row);
                    tag->setObjectName(QStringLiteral("clipboardHistoryTag"));
                    sub_layout->addWidget(tag, 0, Qt::AlignVCenter);
                }
                if (syncing) {
                    auto* tag = new QLabel(QStringLiteral("同步中"), sub_row);
                    tag->setObjectName(QStringLiteral("clipboardHistoryTag"));
                    sub_layout->addWidget(tag, 0, Qt::AlignVCenter);
                }
            }
            auto* meta_label = new QLabel(meta, sub_row);
            meta_label->setObjectName(QStringLiteral("clipboardHistoryMeta"));
            sub_layout->addWidget(meta_label, 0, Qt::AlignVCenter);
            sub_layout->addStretch(1);
            text_layout->addWidget(sub_row);
            row_layout->addWidget(text_col, 1);

            auto* menu_button = new QPushButton(row);
            menu_button->setObjectName(QStringLiteral("clipboardRowMenuButton"));
            menu_button->setAccessibleName(QStringLiteral("条目操作"));
            menu_button->setCursor(Qt::PointingHandCursor);
            menu_button->setIcon(QIcon(tintedPixmap(QStringLiteral("more"),
                                                    QColor(QStringLiteral("#8A8D96")), 18)));
            menu_button->setIconSize(QSize(18, 18));
            menu_button->setFixedSize(24, 24);
            connect(menu_button, &QPushButton::clicked, this, [this, item, menu_button]() {
                showMenuFor(item,
                            menu_button->mapToGlobal(QPoint(0, menu_button->height())));
            });
            row_layout->addWidget(menu_button, 0, Qt::AlignVCenter);
            entries_list_->setItemWidget(item, row);
            row_items_.insert(entry->id, item);
        }

        if (visible.isEmpty()) {
            auto* empty = new QListWidgetItem(entries_list_);
            empty->setFlags(Qt::NoItemFlags);
            empty->setSizeHint(QSize(0, 62));
            const QString hint = entries.isEmpty()
                                     ? QStringLiteral("该表暂无内容")
                                     : QStringLiteral("没有匹配的条目");
            empty->setText(hint);
            auto* label = new QLabel(hint, entries_list_);
            label->setObjectName(QStringLiteral("clipboardEmptyHint"));
            label->setAlignment(Qt::AlignCenter);
            label->setAttribute(Qt::WA_TransparentForMouseEvents);
            entries_list_->setItemWidget(empty, label);
        }
        if (previous_selection != 0) {
            const auto restored = row_items_.constFind(previous_selection);
            if (restored != row_items_.constEnd()) {
                entries_list_->setCurrentItem(restored.value());
            }
        }
        entries_list_->verticalScrollBar()->setValue(old_scroll);
    }
    updateActionState();
    if (!thumbnail_queue_.isEmpty()) thumbnail_timer_->start();
}

void ClipboardPage::queueThumbnail(quint64 id) {
    if (thumbnail_timer_ == nullptr) return;
    for (const auto& queued : thumbnail_queue_) {
        if (queued.first == table_ && queued.second == static_cast<qint64>(id)) return;
    }
    thumbnail_queue_.append({table_, static_cast<qint64>(id)});
    if (!thumbnail_timer_->isActive()) thumbnail_timer_->start();
}

void ClipboardPage::processThumbnailQueue() {
    if (thumbnail_timer_ == nullptr) return;
    if (thumbnail_queue_.isEmpty()) {
        thumbnail_timer_->stop();
        return;
    }
    const auto task = thumbnail_queue_.takeFirst();
    const auto table = static_cast<fennec::host::ClipboardTableId>(task.first);
    const auto id = static_cast<std::uint64_t>(task.second);
    const auto* entry = controller_->tableStore().find(table, id);
    if (entry == nullptr || entry->kind != fennec::host::ClipboardEntryKind::Image ||
        entry->content.isEmpty()) {
        return;
    }
    const QByteArray png = controller_->thumbnailPng(table, id, 128);
    if (png.isEmpty()) return;
    const QPixmap pixmap = roundedThumb(png);
    if (pixmap.isNull()) return;
    const QString key = QStringLiteral("%1:%2:%3:%4")
                            .arg(task.first)
                            .arg(entry->id)
                            .arg(entry->created_at_ms)
                            .arg(entry->size_bytes);
    if (thumbnail_cache_.size() >= 200) thumbnail_cache_.clear();
    thumbnail_cache_.insert(key, pixmap);
    if (task.first != table_) return;
    const auto row = row_items_.constFind(entry->id);
    if (row == row_items_.constEnd()) return;
    QWidget* row_widget = entries_list_->itemWidget(row.value());
    if (row_widget == nullptr) return;
    if (auto* thumb = row_widget->findChild<QLabel*>(QStringLiteral("clipboardHistoryThumb"));
        thumb != nullptr) {
        thumb->setPixmap(pixmap);
    }
}

void ClipboardPage::updateActionState() {
    if (controller_ == nullptr) return;
    const auto id = selectedId();
    const auto table = static_cast<fennec::host::ClipboardTableId>(table_);
    const auto* entry = id != 0 ? controller_->tableStore().find(table, id) : nullptr;
    const bool remote_ready = table == fennec::host::ClipboardTableId::Pc ||
                              controller_->tablesAttached();
    if (copy_button_ != nullptr) {
        const bool ready = entry != nullptr && !entry->content.isEmpty();
        copy_button_->setEnabled(ready);
        copy_button_->setToolTip(ready
                                     ? QStringLiteral("把选中条目写入 PC 剪贴板（双击同效）")
                                     : QStringLiteral("请先选择一个已缓存正文的条目"));
    }
    if (send_button_ != nullptr) send_button_->setEnabled(entry != nullptr && remote_ready);
    if (pin_button_ != nullptr) pin_button_->setEnabled(entry != nullptr && remote_ready);
    if (delete_button_ != nullptr) delete_button_->setEnabled(entry != nullptr && remote_ready);
    if (clear_button_ != nullptr) {
        clear_button_->setEnabled(!controller_->tableStore().entries(table).isEmpty() &&
                                  remote_ready);
    }
    if (sync_button_ != nullptr) sync_button_->setEnabled(controller_ != nullptr);
}

void ClipboardPage::copySelected() {
    const auto id = selectedId();
    if (id == 0) return;
    if (controller_->copyEntryToPc(static_cast<fennec::host::ClipboardTableId>(table_), id)) {
        if (log_) log_(QStringLiteral("剪贴板"), QStringLiteral("已复制条目到 PC"));
    }
}

void ClipboardPage::deleteSelected() {
    const auto id = selectedId();
    if (id == 0) return;
    controller_->deleteEntry(static_cast<fennec::host::ClipboardTableId>(table_), id);
}

void ClipboardPage::showMenuAt(const QPoint& viewport_pos) {
    auto* item = entries_list_->itemAt(viewport_pos);
    if (item == nullptr || !(item->flags() & Qt::ItemIsSelectable)) return;
    showMenuFor(item, entries_list_->viewport()->mapToGlobal(viewport_pos));
}

void ClipboardPage::showMenuFor(QListWidgetItem* item, const QPoint& global_pos) {
    if (item == nullptr || controller_ == nullptr) return;
    bool ok = false;
    const auto id = item->data(Qt::UserRole).toString().toULongLong(&ok);
    if (!ok || id == 0) return;
    entries_list_->setCurrentItem(item);
    const auto table = static_cast<fennec::host::ClipboardTableId>(table_);
    const auto* entry = controller_->tableStore().find(table, id);
    if (entry == nullptr) return;
    const bool remote_ready = table == fennec::host::ClipboardTableId::Pc ||
                              controller_->tablesAttached();
    const bool has_content = !entry->content.isEmpty();

    QMenu menu(this);
    auto* copy = menu.addAction(QStringLiteral("复制到 PC"));
    copy->setObjectName(QStringLiteral("clipboardCopyAction"));
    copy->setEnabled(has_content);
    connect(copy, &QAction::triggered, this, &ClipboardPage::copySelected);
    auto* send = menu.addAction(QStringLiteral("发送到手机"));
    send->setObjectName(QStringLiteral("clipboardSendAction"));
    send->setEnabled(remote_ready);
    connect(send, &QAction::triggered, this, [this, table, id]() {
        if (controller_->applyEntryToAndroid(table, id)) {
            if (log_) log_(QStringLiteral("剪贴板"), QStringLiteral("已请求发送到手机"));
        }
    });
    auto* pin = menu.addAction(entry->pinned ? QStringLiteral("取消置顶")
                                             : QStringLiteral("置顶"));
    pin->setObjectName(QStringLiteral("clipboardPinAction"));
    pin->setEnabled(remote_ready);
    connect(pin, &QAction::triggered, this, [this, table, id]() {
        controller_->pinEntry(table, id);
    });
    auto* remove = menu.addAction(QStringLiteral("删除"));
    remove->setObjectName(QStringLiteral("clipboardDeleteAction"));
    remove->setEnabled(remote_ready);
    connect(remove, &QAction::triggered, this, &ClipboardPage::deleteSelected);
    if (kindIsImage(entry->kind) && has_content) {
        menu.addSeparator();
        auto* preview = menu.addAction(QStringLiteral("查看大图"));
        preview->setObjectName(QStringLiteral("clipboardPreviewAction"));
        connect(preview, &QAction::triggered, this, [this, id]() { openImagePreview(id); });
    }
    menu.exec(global_pos);
}

void ClipboardPage::openImagePreview(std::uint64_t id) {
    const auto table = static_cast<fennec::host::ClipboardTableId>(table_);
    const auto* entry = controller_->tableStore().find(table, id);
    if (entry == nullptr || entry->content.isEmpty()) return;
    const QByteArray png = controller_->thumbnailPng(table, id, 1200);
    QPixmap pixmap;
    if (png.isEmpty() || !pixmap.loadFromData(png)) return;

    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("clipboardImageDialog"));
    dialog.setWindowTitle(QStringLiteral("图片预览 · %1×%2")
                              .arg(entry->width)
                              .arg(entry->height));
    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(14, 14, 14, 12);
    layout->setSpacing(10);
    auto* image = new QLabel(&dialog);
    image->setObjectName(QStringLiteral("clipboardImageDialogPreview"));
    image->setAlignment(Qt::AlignCenter);
    const QSize screen = dialog.screen() != nullptr ? dialog.screen()->availableSize()
                                                    : QSize(1280, 800);
    image->setPixmap(pixmap.scaled(QSize(screen.width() * 4 / 5, screen.height() * 4 / 5),
                                   Qt::KeepAspectRatio, Qt::SmoothTransformation));
    layout->addWidget(image, 1);
    auto* buttons = new QHBoxLayout();
    buttons->addStretch(1);
    auto* copy = new QPushButton(QStringLiteral("复制到 PC"), &dialog);
    copy->setObjectName(QStringLiteral("clipboardPreviewCopyButton"));
    connect(copy, &QPushButton::clicked, &dialog, [this, table, id]() {
        if (controller_->copyEntryToPc(table, id)) {
            if (log_) log_(QStringLiteral("剪贴板"), QStringLiteral("已复制条目到 PC"));
        }
    });
    auto* close = new QPushButton(QStringLiteral("关闭"), &dialog);
    close->setObjectName(QStringLiteral("clipboardPreviewCloseButton"));
    connect(close, &QPushButton::clicked, &dialog, &QDialog::accept);
    buttons->addWidget(copy);
    buttons->addWidget(close);
    layout->addLayout(buttons);
    dialog.exec();
}

void ClipboardPage::refreshRecords() {
    if (records_table_ == nullptr) return;
    const QSignalBlocker blocker(records_table_);
    records_table_->setRowCount(0);
    const auto records = controller_->records();
    int row = 0;
    for (const auto& record : records) {
        records_table_->insertRow(row);
        records_table_->setItem(row, 0, new QTableWidgetItem(record.time));
        auto* kind_item = new QTableWidgetItem(record.kind);
        kind_item->setForeground(QColor(QStringLiteral("#3482FF")));
        records_table_->setItem(row, 1, kind_item);
        records_table_->setItem(row, 2, new QTableWidgetItem(record.size));
        auto* state_item = new QTableWidgetItem(record.state);
        if (record.state.contains(QStringLiteral("完成")) ||
            record.state.contains(QStringLiteral("成功"))) {
            state_item->setForeground(QColor(QStringLiteral("#35C759")));
        } else if (record.state.contains(QStringLiteral("已请求"))) {
            state_item->setForeground(QColor(QStringLiteral("#3482FF")));
        } else if (!record.state.isEmpty()) {
            state_item->setForeground(QColor(QStringLiteral("#FF3B30")));
        }
        records_table_->setItem(row, 3, state_item);
        records_table_->setItem(row, 4, new QTableWidgetItem(record.detail));
        ++row;
    }
}

void ClipboardPage::requestSnapshot() {
    if (controller_ != nullptr) controller_->requestSnapshot();
}

}  // namespace fennec::ui