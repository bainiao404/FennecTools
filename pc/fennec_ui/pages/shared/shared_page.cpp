#include "shared_page.h"

#include <QCheckBox>
#include <QColor>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

#include "fennec/host/files/shared_files_controller.h"
#include "components/widget_components.h"

namespace fennec::ui {

SharedPage::SharedPage(fennec::host::SharedFilesController* controller, QWidget* parent)
    : QWidget(parent), controller_(controller) {
    setObjectName(QStringLiteral("page-3"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 2, 4, 0);  // card shadows reserve the rest
    layout->setSpacing(14);

    auto* scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("filesScroll"));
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

    // Shared folders
    auto* shared_card = makeCard(content);
    auto* shared_layout = new QVBoxLayout(shared_card);
    shared_layout->setContentsMargins(0, 0, 0, 4);
    shared_layout->setSpacing(0);
    auto* add_folder = new QPushButton(QStringLiteral("＋ 添加"), shared_card);
    add_folder->setObjectName(QStringLiteral("sharedFolderAddButton"));
    add_folder->setAccessibleName(QStringLiteral("添加共享文件夹"));
    add_folder->setCursor(Qt::PointingHandCursor);
    shared_layout->addWidget(
        makeCardSection(shared_card, QStringLiteral("共享文件夹"), add_folder));
    auto* shared_hint = new QLabel(
        QStringLiteral("只保存在 PC；手机端可浏览、在 PC 打开、下载与预览，最多 8 个。"),
        shared_card);
    shared_hint->setObjectName(QStringLiteral("hintText"));
    shared_hint->setWordWrap(true);
    shared_hint->setContentsMargins(18, 0, 18, 8);
    shared_layout->addWidget(shared_hint);
    folder_table_ = new QTableWidget(0, 3, shared_card);
    folder_table_->setObjectName(QStringLiteral("sharedFolderTable"));
    folder_table_->setAccessibleName(QStringLiteral("共享文件夹列表"));
    folder_table_->setHorizontalHeaderLabels(
        {QStringLiteral("名称"), QStringLiteral("路径"), QStringLiteral("状态")});
    folder_table_->horizontalHeader()->setSectionResizeMode(0,
                                                            QHeaderView::ResizeToContents);
    folder_table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    folder_table_->horizontalHeader()->setSectionResizeMode(2,
                                                            QHeaderView::ResizeToContents);
    folder_table_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    folder_table_->verticalHeader()->setVisible(false);
    folder_table_->verticalHeader()->setDefaultSectionSize(56);
    folder_table_->setIconSize(QSize(20, 20));
    folder_table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    folder_table_->setSelectionMode(QAbstractItemView::SingleSelection);
    folder_table_->setMinimumHeight(160);
    folder_table_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    folder_table_->setShowGrid(false);
    {
        auto* table_wrap = new QWidget(shared_card);
        auto* table_wrap_layout = new QVBoxLayout(table_wrap);
        table_wrap_layout->setContentsMargins(18, 2, 18, 6);
        table_wrap_layout->addWidget(folder_table_, 1);
        shared_layout->addWidget(table_wrap, 1);
    }
    auto* folder_buttons = new QHBoxLayout();
    folder_buttons->setContentsMargins(18, 8, 18, 10);
    folder_buttons->setSpacing(4);
    auto* rename_folder = new QPushButton(QStringLiteral("重命名"), shared_card);
    rename_folder->setObjectName(QStringLiteral("sharedFolderRenameButton"));
    rename_folder->setAccessibleName(QStringLiteral("重命名共享文件夹"));
    auto* remove_folder = new QPushButton(QStringLiteral("移除"), shared_card);
    remove_folder->setObjectName(QStringLiteral("sharedFolderRemoveButton"));
    remove_folder->setAccessibleName(QStringLiteral("移除共享文件夹"));
    auto* open_folder = new QPushButton(QStringLiteral("打开"), shared_card);
    open_folder->setObjectName(QStringLiteral("sharedFolderOpenButton"));
    open_folder->setAccessibleName(QStringLiteral("打开共享文件夹"));
    auto* refresh_folders = new QPushButton(QStringLiteral("刷新"), shared_card);
    refresh_folders->setObjectName(QStringLiteral("sharedFolderRefreshButton"));
    refresh_folders->setAccessibleName(QStringLiteral("刷新共享文件夹"));
    for (auto* button : {rename_folder, remove_folder, open_folder, refresh_folders}) {
        button->setCursor(Qt::PointingHandCursor);
    }
    folder_buttons->addWidget(rename_folder);
    folder_buttons->addWidget(remove_folder);
    folder_buttons->addWidget(open_folder);
    folder_buttons->addStretch();
    folder_buttons->addWidget(refresh_folders);
    shared_layout->addLayout(folder_buttons);

    // Security switches
    auto* security_card = makeCard(content);
    auto* security_layout = new QVBoxLayout(security_card);
    security_layout->setContentsMargins(0, 4, 0, 4);
    security_layout->setSpacing(0);
    allow_open_exec_ = new QCheckBox(security_card);
    allow_open_exec_->setObjectName(QStringLiteral("folderExecCheck"));
    allow_open_exec_->setAccessibleName(QStringLiteral("允许打开可执行文件"));
    security_layout->addWidget(makeRow(
        security_card, QStringLiteral("shield"), QColor(QStringLiteral("#FF9F0A")),
        QStringLiteral("允许手机打开可执行/脚本文件"),
        QStringLiteral("风险等同在 PC 上双击运行，默认关闭"), allow_open_exec_));
    allow_sync_write_ = new QCheckBox(security_card);
    allow_sync_write_->setObjectName(QStringLiteral("folderSyncWritableCheck"));
    allow_sync_write_->setAccessibleName(QStringLiteral("允许手机写入共享文件夹"));
    security_layout->addWidget(makeRow(
        security_card, QStringLiteral("refresh"), QColor(QStringLiteral("#3482FF")),
        QStringLiteral("允许手机写入共享文件夹（双向同步）"),
        QStringLiteral("仅对当前选中目录生效；手机可创建/修改/删除文件，默认关闭"),
        allow_sync_write_));
    allow_sync_exec_ = new QCheckBox(security_card);
    allow_sync_exec_->setObjectName(QStringLiteral("folderSyncExecCheck"));
    allow_sync_exec_->setAccessibleName(QStringLiteral("允许同步可执行文件"));
    security_layout->addWidget(makeRow(
        security_card, QStringLiteral("shield"), QColor(QStringLiteral("#FF9F0A")),
        QStringLiteral("允许同步上传可执行/脚本文件"),
        QStringLiteral("风险等同写入并运行文件，默认关闭"), allow_sync_exec_));
    left_layout->addWidget(shared_card, 1);
    left_layout->addWidget(security_card);

    // Received-file save directory
    auto* save_card = makeCard(content);
    auto* save_layout = new QHBoxLayout(save_card);
    save_layout->setContentsMargins(18, 13, 18, 13);
    save_layout->setSpacing(12);
    save_layout->addWidget(iconLabel(QStringLiteral("download"),
                                     QColor(QStringLiteral("#3482FF"))));
    auto* save_text = new QVBoxLayout();
    save_text->setSpacing(2);
    auto* save_title = new QLabel(QStringLiteral("接收保存目录"), save_card);
    save_title->setObjectName(QStringLiteral("rowTitle"));
    save_text->addWidget(save_title);
    save_dir_label_ = new QLabel(save_card);
    save_dir_label_->setObjectName(QStringLiteral("fileSaveDirLabel"));
    save_dir_label_->setAccessibleName(QStringLiteral("接收保存目录"));
    save_dir_label_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    save_text->addWidget(save_dir_label_);
    save_layout->addLayout(save_text, 1);
    auto* change_dir = new QPushButton(QStringLiteral("更改…"), save_card);
    change_dir->setObjectName(QStringLiteral("fileSaveDirButton"));
    change_dir->setAccessibleName(QStringLiteral("更改接收保存目录"));
    change_dir->setCursor(Qt::PointingHandCursor);
    save_layout->addWidget(change_dir);
    right_layout->addWidget(save_card);
    right_layout->addStretch(1);

    if (controller_ != nullptr) {
        connect(controller_, &fennec::host::SharedFilesController::changed, this,
                [this]() { refresh(); });
        connect(add_folder, &QPushButton::clicked, this, [this]() {
            const QString path =
                QFileDialog::getExistingDirectory(this, QStringLiteral("添加共享文件夹"));
            if (path.isEmpty()) return;
            QString error;
            if (!controller_->addSharedFolder(path, {}, &error)) {
                QMessageBox::warning(this, QStringLiteral("共享文件夹"), error);
            }
        });
        connect(rename_folder, &QPushButton::clicked, this, [this]() {
            auto* row = folder_table_->currentRow() >= 0
                            ? folder_table_->item(folder_table_->currentRow(), 0)
                            : nullptr;
            if (row == nullptr) return;
            bool ok = false;
            const QString current = row->text();
            const QString name = QInputDialog::getText(
                this, QStringLiteral("重命名共享文件夹"), QStringLiteral("显示名称"),
                QLineEdit::Normal, current, &ok);
            if (!ok) return;
            controller_->renameSharedFolder(row->data(Qt::UserRole).toString(), name);
        });
        connect(remove_folder, &QPushButton::clicked, this, [this]() {
            auto* row = folder_table_->currentRow() >= 0
                            ? folder_table_->item(folder_table_->currentRow(), 0)
                            : nullptr;
            if (row == nullptr) return;
            const auto answer = QMessageBox::question(
                this, QStringLiteral("移除共享文件夹"),
                QStringLiteral("移除「%1」？手机端将不再看到该目录。").arg(row->text()));
            if (answer != QMessageBox::Yes) return;
            controller_->removeSharedFolder(row->data(Qt::UserRole).toString());
        });
        connect(open_folder, &QPushButton::clicked, this, [this]() {
            auto* row = folder_table_->currentRow() >= 0
                            ? folder_table_->item(folder_table_->currentRow(), 0)
                            : nullptr;
            if (row != nullptr) {
                controller_->openSharedFolder(row->data(Qt::UserRole).toString());
            }
        });
        connect(refresh_folders, &QPushButton::clicked, this,
                [this]() { refresh(); });
        connect(allow_open_exec_, &QCheckBox::toggled, this, [this](bool checked) {
            controller_->setFolderAllowOpenExecutable(checked);
        });
        connect(allow_sync_exec_, &QCheckBox::toggled, this, [this](bool checked) {
            controller_->setFolderAllowSyncExecutable(checked);
        });
        connect(allow_sync_write_, &QCheckBox::toggled, this, [this](bool checked) {
            auto* row = folder_table_->currentRow() >= 0
                            ? folder_table_->item(folder_table_->currentRow(), 0)
                            : nullptr;
            if (row == nullptr) return;
            if (checked) {
                const auto answer = QMessageBox::question(
                    this, QStringLiteral("允许手机写入"),
                    QStringLiteral("手机将可创建、修改、删除该目录中的文件；仅对已配对设备生效。"));
                if (answer != QMessageBox::Yes) {
                    const QSignalBlocker blocker(allow_sync_write_);
                    allow_sync_write_->setChecked(false);
                    return;
                }
            }
            if (!controller_->setSharedFolderSyncWritable(
                    row->data(Qt::UserRole).toString(), checked)) {
                const QSignalBlocker blocker(allow_sync_write_);
                allow_sync_write_->setChecked(false);
            }
        });
        connect(folder_table_, &QTableWidget::itemSelectionChanged, this,
                [this]() { refresh(); });
        connect(change_dir, &QPushButton::clicked, this, [this]() {
            const QString path = QFileDialog::getExistingDirectory(
                this, QStringLiteral("接收文件保存目录"),
                controller_->fileSaveDirectory());
            if (!path.isEmpty()) {
                controller_->setFileSaveDirectory(path);
                refresh();
            }
        });
    }
}

void SharedPage::refresh() {
    if (controller_ == nullptr) return;
    if (save_dir_label_ != nullptr) {
        const QString path = QDir::toNativeSeparators(controller_->fileSaveDirectory());
        save_dir_label_->setText(path);
        save_dir_label_->setAccessibleName(QStringLiteral("接收保存目录: ") + path);
    }
    if (allow_open_exec_ != nullptr) {
        const QSignalBlocker blocker(allow_open_exec_);
        allow_open_exec_->setChecked(controller_->folderAllowOpenExecutable());
    }
    if (allow_sync_exec_ != nullptr) {
        const QSignalBlocker blocker(allow_sync_exec_);
        allow_sync_exec_->setChecked(controller_->folderAllowSyncExecutable());
    }
    if (folder_table_ == nullptr) return;
    const QSignalBlocker blocker(folder_table_);
    const int selected_row = folder_table_->currentRow();
    folder_table_->setRowCount(0);
    const auto folders = controller_->sharedFolders();
    int row = 0;
    for (const auto& folder : folders) {
        folder_table_->insertRow(row);
        auto* name = new QTableWidgetItem(
            tintedIcon(QStringLiteral("folder"), QColor(QStringLiteral("#FF9F0A"))),
            folder.name);
        name->setData(Qt::UserRole, folder.id);
        folder_table_->setItem(row, 0, name);
        folder_table_->setItem(
            row, 1, new QTableWidgetItem(QDir::toNativeSeparators(folder.path)));
        const bool available = QFileInfo(folder.path).isDir();
        const bool writable = available && folder.sync_writable;
        auto* status = new QTableWidgetItem(writable ? QStringLiteral("双向")
                                                     : QStringLiteral("可用"));
        status->setForeground(writable ? QColor(QStringLiteral("#3482FF"))
                                       : QColor(QStringLiteral("#35C759")));
        if (!available) {
            status->setText(QStringLiteral("缺失"));
            status->setForeground(QColor(QStringLiteral("#FF3B30")));
        }
        folder_table_->setItem(row, 2, status);
        if (row == folder_table_->currentRow()) {
            if (allow_sync_write_ != nullptr) {
                const QSignalBlocker sync_blocker(allow_sync_write_);
                allow_sync_write_->setChecked(folder.sync_writable);
            }
        }
        ++row;
    }
    if (selected_row >= 0 && selected_row < folder_table_->rowCount()) {
        folder_table_->selectRow(selected_row);
    }
    if (allow_sync_write_ != nullptr) {
        const int current = folder_table_->currentRow();
        const bool writable =
            current >= 0 && current < folders.size() && folders[current].sync_writable;
        const QSignalBlocker sync_blocker(allow_sync_write_);
        allow_sync_write_->setChecked(writable);
        allow_sync_write_->setEnabled(current >= 0);
    }
}

}  // namespace fennec::ui