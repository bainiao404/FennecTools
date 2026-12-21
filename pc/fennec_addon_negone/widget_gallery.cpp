#include "widget_gallery.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

#include <utility>

namespace fennec::negone {

WidgetGalleryDialog::WidgetGalleryDialog(QVector<WidgetDescriptor> descriptors,
                                         AddFn add, const QString& style_sheet,
                                         QWidget* parent, ManageFn manage)
    : QDialog(parent), add_(std::move(add)), manage_(std::move(manage)) {
    setObjectName(QStringLiteral("negoneGalleryDialog"));
    setWindowTitle(QStringLiteral("组件库"));
    setStyleSheet(style_sheet);
    setMinimumSize(520, 560);
    resize(560, 620);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 14, 14, 12);
    layout->setSpacing(10);

    auto* hint = new QLabel(
        QStringLiteral("选择组件添加到当前页。新增组件会占用空位；没有空位时会尝试其他页。"),
        this);
    hint->setObjectName(QStringLiteral("negoneGalleryHint"));
    hint->setWordWrap(true);
    layout->addWidget(hint);

    auto* scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("negoneGalleryScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* content = new QWidget(scroll);
    auto* rows = new QVBoxLayout(content);
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setSpacing(8);

    for (const auto& info : descriptors) {
        auto* row = new QFrame(content);
        row->setObjectName(QStringLiteral("negoneGalleryRow"));
        auto* row_layout = new QHBoxLayout(row);
        row_layout->setContentsMargins(12, 10, 12, 10);
        row_layout->setSpacing(10);

        auto* text = new QVBoxLayout();
        text->setSpacing(2);
        auto* title_row = new QHBoxLayout();
        title_row->setSpacing(6);
        auto* title = new QLabel(info.title, row);
        title->setObjectName(QStringLiteral("negoneGalleryTitle"));
        title_row->addWidget(title);
        auto* category = new QLabel(info.category, row);
        category->setObjectName(QStringLiteral("negoneGalleryCategory"));
        title_row->addWidget(category);
        title_row->addStretch(1);
        text->addLayout(title_row);
        auto* description = new QLabel(info.description, row);
        description->setObjectName(QStringLiteral("negoneGalleryDescription"));
        description->setWordWrap(true);
        text->addWidget(description);
        const QString size_text =
            QStringLiteral("默认 %1×%2").arg(info.default_size.width()).arg(
                info.default_size.height());
        auto* size = new QLabel(size_text, row);
        size->setObjectName(QStringLiteral("negoneGallerySize"));
        text->addWidget(size);
        row_layout->addLayout(text, 1);

        auto* add_button = new QPushButton(
            info.type == QStringLiteral("shortcut") ? QStringLiteral("选择…")
                                                     : QStringLiteral("添加"),
            row);
        add_button->setObjectName(QStringLiteral("negoneGalleryAdd"));
        add_button->setAccessibleName(QStringLiteral("添加%1").arg(info.title));
        add_button->setCursor(Qt::PointingHandCursor);
        connect(add_button, &QPushButton::clicked, this, [this, info]() {
            add_widget(info);
        });
        row_layout->addWidget(add_button);
        rows->addWidget(row);
    }
    rows->addStretch(1);
    scroll->setWidget(content);
    layout->addWidget(scroll, 1);

    auto* footer = new QHBoxLayout();
    footer->setContentsMargins(0, 0, 0, 0);
    if (manage_) {
        auto* manage_button = new QPushButton(QStringLiteral("管理自定义组件…"), this);
        manage_button->setObjectName(QStringLiteral("negoneGalleryManage"));
        manage_button->setAccessibleName(QStringLiteral("管理自定义组件"));
        manage_button->setCursor(Qt::PointingHandCursor);
        connect(manage_button, &QPushButton::clicked, this, [this]() {
            if (manage_) manage_();
        });
        footer->addWidget(manage_button);
    }
    footer->addStretch(1);
    auto* close = new QPushButton(QStringLiteral("关闭"), this);
    close->setObjectName(QStringLiteral("negoneDialogClose"));
    close->setAccessibleName(QStringLiteral("关闭"));
    close->setCursor(Qt::PointingHandCursor);
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    footer->addWidget(close);
    layout->addLayout(footer);
}

void WidgetGalleryDialog::add_widget(const WidgetDescriptor& info) {
    if (!add_) return;
    QJsonObject config;
    if (info.type == QStringLiteral("shortcut")) {
        const QString path = QFileDialog::getOpenFileName(
            this, QStringLiteral("选择应用、快捷方式或网址文件"), {},
            QStringLiteral("程序与快捷方式 (*.exe *.lnk *.url);;所有文件 (*.*)"));
        if (path.isEmpty()) return;
        config.insert(QStringLiteral("path"), path);
        config.insert(QStringLiteral("label"), QFileInfo(path).completeBaseName());
    }
    add_(info, config);
}

}  // namespace fennec::negone