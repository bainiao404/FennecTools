#include "clipboard_page.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QColor>
#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

#include <utility>

#include "st/host/clipboard_controller.h"
#include "widget_components.h"

namespace st::ui {

ClipboardPage::ClipboardPage(st::host::ClipboardController* controller, LogCallback log,
                             QWidget* parent)
    : QWidget(parent), controller_(controller), log_(std::move(log)) {
    setObjectName(QStringLiteral("page-4"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(28, 20, 28, 24);
    layout->setSpacing(14);

    auto* scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("clipboardScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* content = new QWidget(scroll);
    auto* columns = new QHBoxLayout(content);
    columns->setContentsMargins(0, 0, 0, 0);
    columns->setSpacing(18);
    auto* left = new QWidget(content);
    auto* left_layout = new QVBoxLayout(left);
    left_layout->setContentsMargins(0, 0, 0, 0);
    left_layout->setSpacing(18);
    auto* right = new QWidget(content);
    auto* right_layout = new QVBoxLayout(right);
    right_layout->setContentsMargins(0, 0, 0, 0);
    right_layout->setSpacing(18);
    columns->addWidget(left, 3);
    columns->addWidget(right, 2);
    scroll->setWidget(content);
    layout->addWidget(scroll, 1);

    auto* push_button = new QPushButton(QStringLiteral("立即推送"), this);
    push_button->setObjectName(QStringLiteral("clipboardPushNowButton"));
    push_button->setAccessibleName(QStringLiteral("立即推送当前剪贴板"));
    push_button->setCursor(Qt::PointingHandCursor);
    push_button->setIcon(tintedIcon(QStringLiteral("bolt"), QColor(Qt::white)));
    push_button->setIconSize(QSize(15, 15));

    // Current clipboard
    auto* status_card = makeCard(content);
    auto* status_layout = new QVBoxLayout(status_card);
    status_layout->setContentsMargins(0, 0, 0, 14);
    status_layout->setSpacing(0);
    auto* status_trailing = new QWidget(status_card);
    auto* status_trailing_layout = new QHBoxLayout(status_trailing);
    status_trailing_layout->setContentsMargins(0, 0, 0, 0);
    status_trailing_layout->setSpacing(8);
    status_trailing_layout->addWidget(makeTag(QStringLiteral("实时"), "tagAccent"));
    status_trailing_layout->addWidget(push_button);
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
    text_check_->setAccessibleName(QStringLiteral("文本同步"));
    switch_layout->addWidget(makeRow(
        switch_card, QStringLiteral("text"), QColor(QStringLiteral("#3482FF")),
        QStringLiteral("文本同步"), QStringLiteral("PC 复制文本 → 手机剪贴板历史"),
        text_check_));
    switch_layout->addWidget(makeDivider(switch_card));
    image_check_ = new QCheckBox(switch_card);
    image_check_->setObjectName(QStringLiteral("clipboardImageCheck"));
    image_check_->setAccessibleName(QStringLiteral("图片同步"));
    switch_layout->addWidget(makeRow(
        switch_card, QStringLiteral("image"), QColor(QStringLiteral("#FF9F0A")),
        QStringLiteral("图片同步"), QStringLiteral("PC 复制图片 → PNG → 手机历史"),
        image_check_));
    switch_layout->addWidget(makeDivider(switch_card));
    push_check_ = new QCheckBox(switch_card);
    push_check_->setObjectName(QStringLiteral("clipboardPushCheck"));
    push_check_->setAccessibleName(QStringLiteral("连接时补推"));
    switch_layout->addWidget(makeRow(
        switch_card, QStringLiteral("download"), QColor(QStringLiteral("#35C759")),
        QStringLiteral("连接时补推当前剪贴板"),
        QStringLiteral("一连上就能在手机端粘贴"), push_check_));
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

    // Push records
    auto* records_card = makeCard(content);
    auto* records_layout = new QVBoxLayout(records_card);
    records_layout->setContentsMargins(0, 0, 0, 12);
    records_layout->setSpacing(0);
    records_layout->addWidget(
        makeCardSection(records_card, QStringLiteral("推送记录")));
    records_table_ = new QTableWidget(0, 5, records_card);
    records_table_->setObjectName(QStringLiteral("clipboardRecordsTable"));
    records_table_->setAccessibleName(QStringLiteral("剪贴板推送记录"));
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
    records_table_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    records_table_->verticalHeader()->setVisible(false);
    records_table_->verticalHeader()->setDefaultSectionSize(34);
    records_table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    records_table_->setMinimumHeight(360);
    records_table_->setShowGrid(false);
    {
        auto* table_wrap = new QWidget(records_card);
        auto* table_wrap_layout = new QVBoxLayout(table_wrap);
        table_wrap_layout->setContentsMargins(18, 2, 18, 6);
        table_wrap_layout->addWidget(records_table_);
        records_layout->addWidget(table_wrap);
    }
    right_layout->addWidget(records_card, 1);

    if (controller_ != nullptr) {
        connect(controller_, &st::host::ClipboardController::recordsChanged, this,
                [this]() { refresh(); });
        connect(controller_, &st::host::ClipboardController::snapshotChanged, this,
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
                    controller_->setImageMaxKb(
                        max_combo_->itemData(index).toInt());
                });
        connect(push_button, &QPushButton::clicked, this, [this]() {
            controller_->pushNow();
            if (log_) log_(QStringLiteral("剪贴板"), QStringLiteral("立即推送"));
        });
    }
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
    if (status_label_ != nullptr) {
        const QString text =
            QStringLiteral("剪贴板端口: %1 · 文本: %2 · 图片: %3 · 连接补推: %4")
                .arg(controller_->portReady() ? QStringLiteral("就绪")
                                                       : QStringLiteral("不可用"),
                     controller_->textEnabled() ? QStringLiteral("开")
                                                         : QStringLiteral("关"),
                     controller_->imageEnabled() ? QStringLiteral("开")
                                                          : QStringLiteral("关"),
                     controller_->pushOnConnect() ? QStringLiteral("开")
                                                           : QStringLiteral("关"));
        status_label_->setText(text);
        status_label_->setAccessibleName(text);
    }
    if (current_label_ != nullptr) {
        QString text = QStringLiteral("空（或尚未读取）");
        QString meta = QStringLiteral("等待剪贴板内容");
        if (!controller_->textPreview().isEmpty()) {
            text = controller_->textPreview();
            const int chars = QApplication::clipboard()->text().size();
            meta = QStringLiteral("文本 · %1 字符").arg(chars > 0 ? chars : text.size());
        } else if (!controller_->imagePreview().isEmpty()) {
            text = controller_->imagePreview();
            meta = QStringLiteral("图片 · PNG");
        }
        current_label_->setText(text);
        current_label_->setAccessibleName(text);
        if (meta_label_ != nullptr) {
            meta_label_->setText(meta);
            meta_label_->setAccessibleName(QStringLiteral("剪贴板摘要: ") + meta);
        }
    }
    if (records_table_ != nullptr) {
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
            } else if (!record.state.isEmpty()) {
                state_item->setForeground(QColor(QStringLiteral("#FF3B30")));
            }
            records_table_->setItem(row, 3, state_item);
            records_table_->setItem(row, 4, new QTableWidgetItem(record.detail));
            ++row;
        }
    }
}

void ClipboardPage::requestSnapshot() {
    if (controller_ != nullptr) controller_->requestSnapshot();
}

}  // namespace st::ui