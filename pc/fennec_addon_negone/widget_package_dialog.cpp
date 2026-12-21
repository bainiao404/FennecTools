#include "widget_package_dialog.h"

#include <QAbstractButton>
#include <QAbstractButton>
#include <QCheckBox>
#include <QDesktopServices>
#include <QDir>
#include <QFont>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace fennec::negone {
namespace {

QString permission_text(const QString& permission) {
    if (permission.startsWith(QStringLiteral("host.query."))) {
        return QStringLiteral("读取宿主数据：") + permission.mid(11);
    }
    if (permission.startsWith(QStringLiteral("host.subscribe."))) {
        return QStringLiteral("订阅宿主事件：") + permission.mid(15);
    }
    if (permission.startsWith(QStringLiteral("host.invoke."))) {
        return QStringLiteral("调用宿主操作：") + permission.mid(12);
    }
    if (permission.startsWith(QStringLiteral("net.https."))) {
        return QStringLiteral("访问 HTTPS：") + permission.mid(10);
    }
    if (permission == QStringLiteral("files.read")) {
        return QStringLiteral("读取组件目录及用户授权目录中的文本文件");
    }
    if (permission == QStringLiteral("files.write")) {
        return QStringLiteral("写入组件数据目录及用户授权目录中的文本文件");
    }
    return permission;
}

QString package_style(const QString& style_sheet) {
    QString base = style_sheet;
    if (base.isEmpty()) {
        base = QStringLiteral(
            "QDialog { background:#F3F4F7; } QLabel { color:#17181C; }"
            "QPushButton { background:#FFFFFF; color:#17181C; border:1px solid #D9DCE4;"
            " border-radius:6px; padding:5px 10px; }"
            "QCheckBox { color:#5A5D66; }"
            "QListWidget { background:#FFFFFF; color:#17181C; border:1px solid #D9DCE4;"
            " border-radius:6px; }");
    }
    base += QStringLiteral(
        "QScrollArea { background:transparent; border:none; }"
        "QScrollArea > QWidget > QWidget { background:transparent; }"
        "QFrame#negonePackageCard { border:1px solid palette(mid); border-radius:9px; }"
        "QLabel#negonePackageId { color:palette(mid); font-size:10px; }"
        "QLabel#negonePackageError { color:#FF6961; }"
        "QPushButton#negonePackageDanger { color:#FF6961; }");
    return base;
}

}  // namespace

WidgetPermissionDialog::WidgetPermissionDialog(const WidgetPackageInfo& info,
                                               QWidget* parent)
    : QDialog(parent), roots_(info.roots) {
    setObjectName(QStringLiteral("negoneWidgetPermissionDialog"));
    const QString title = QStringLiteral("组件权限 · %1").arg(info.name);
    setWindowTitle(title);
    setAccessibleName(title);
    setMinimumWidth(560);
    if (parent != nullptr) setStyleSheet(parent->styleSheet());

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 16, 18, 14);
    layout->setSpacing(10);
    auto* heading = new QLabel(
        QStringLiteral("%1 %2（%3）").arg(info.name, info.version, info.id), this);
    heading->setWordWrap(true);
    layout->addWidget(heading);
    auto* intro = new QLabel(
        QStringLiteral("该组件声明了以下权限。只有确认后才会启用；"
                       "组件脚本运行在受控环境，只能访问这里列出的能力。"),
        this);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    if (info.permissions.isEmpty()) {
        auto* none = new QLabel(QStringLiteral("此组件未声明额外宿主或网络权限。"), this);
        none->setWordWrap(true);
        layout->addWidget(none);
    } else {
        auto* scroll = new QScrollArea(this);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        auto* host = new QWidget(scroll);
        auto* list = new QVBoxLayout(host);
        list->setContentsMargins(0, 0, 0, 0);
        list->setSpacing(4);
        for (const auto& permission : info.permissions) {
            auto* label = new QLabel(QStringLiteral("• %1（%2）")
                                         .arg(permission_text(permission), permission),
                                     host);
            label->setWordWrap(true);
            list->addWidget(label);
        }
        list->addStretch(1);
        scroll->setWidget(host);
        layout->addWidget(scroll, 1);
    }

    const bool wants_files =
        info.permissions.contains(QStringLiteral("files.read")) ||
        info.permissions.contains(QStringLiteral("files.write"));
    if (wants_files) {
        auto* root_label = new QLabel(QStringLiteral("额外授权目录（可选）"), this);
        layout->addWidget(root_label);
        root_list_ = new QListWidget(this);
        root_list_->setObjectName(QStringLiteral("negonePackageRoots"));
        root_list_->setAccessibleName(QStringLiteral("授权目录列表"));
        root_list_->setMaximumHeight(96);
        for (const auto& root : roots_) root_list_->addItem(root);
        layout->addWidget(root_list_);
        auto* root_buttons = new QHBoxLayout();
        auto* add = new QPushButton(QStringLiteral("添加目录…"), this);
        add->setAccessibleName(QStringLiteral("添加授权目录"));
        auto* remove = new QPushButton(QStringLiteral("移除选中"), this);
        remove->setAccessibleName(QStringLiteral("移除授权目录"));
        root_buttons->addWidget(add);
        root_buttons->addWidget(remove);
        root_buttons->addStretch(1);
        layout->addLayout(root_buttons);
        connect(add, &QPushButton::clicked, this, [this]() {
            const QString path = QFileDialog::getExistingDirectory(
                this, QStringLiteral("选择允许组件访问的目录"));
            if (path.isEmpty()) return;
            for (int i = 0; i < root_list_->count(); ++i) {
                if (root_list_->item(i)->text() == path) return;
            }
            root_list_->addItem(path);
        });
        connect(remove, &QPushButton::clicked, this, [this]() {
            delete root_list_->takeItem(root_list_->currentRow());
        });
    }

    if (info.kind == QStringLiteral("native")) {
        auto* warning = new QLabel(
            QStringLiteral("原生组件以主程序权限运行，没有沙箱；加载后无法安全卸载，"
                           "更新或删除后需重启应用。"),
            this);
        warning->setWordWrap(true);
        warning->setObjectName(QStringLiteral("negonePackageError"));
        layout->addWidget(warning);
        native_trust_ = new QCheckBox(
            QStringLiteral("我信任此原生组件（以主程序权限运行）"), this);
        native_trust_->setObjectName(QStringLiteral("negoneNativeTrust"));
        native_trust_->setAccessibleName(QStringLiteral("我信任此原生组件"));
        layout->addWidget(native_trust_);
    }

    auto* buttons = new QDialogButtonBox(this);
    auto* allow = buttons->addButton(QStringLiteral("允许并启用"),
                                     QDialogButtonBox::AcceptRole);
    allow->setObjectName(QStringLiteral("negonePermissionAllow"));
    allow->setAccessibleName(QStringLiteral("允许并启用"));
    auto* cancel = buttons->addButton(QStringLiteral("取消"),
                                      QDialogButtonBox::RejectRole);
    cancel->setAccessibleName(QStringLiteral("取消"));
    if (native_trust_ != nullptr) {
        allow->setEnabled(false);
        connect(native_trust_, &QCheckBox::toggled, allow,
                [allow](bool checked) { allow->setEnabled(checked); });
    }
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

bool WidgetPermissionDialog::native_trusted() const {
    return native_trust_ != nullptr && native_trust_->isChecked();
}

QStringList WidgetPermissionDialog::roots() const {
    QStringList result;
    if (root_list_ == nullptr) return roots_;
    for (int i = 0; i < root_list_->count(); ++i) {
        result.push_back(root_list_->item(i)->text());
    }
    return result;
}

WidgetPackageDialog::WidgetPackageDialog(WidgetPackageManager* manager,
                                         QWidget* parent,
                                         const QString& style_sheet)
    : QDialog(parent), manager_(manager) {
    setObjectName(QStringLiteral("negonePackageDialog"));
    setWindowTitle(QStringLiteral("组件包管理"));
    setAccessibleName(QStringLiteral("组件包管理"));
    setStyleSheet(package_style(style_sheet));
    setMinimumSize(680, 540);
    resize(760, 620);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 14, 16, 12);
    layout->setSpacing(10);
    auto* intro = new QLabel(
        QStringLiteral("组件包安装在本机配置目录。导入后需确认权限才会启用；"
                       "删除后布局中的对应磁贴会显示为“组件暂不可用”。"),
        this);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    packages_host_ = new QWidget(scroll);
    packages_host_->setObjectName(QStringLiteral("negonePackageHost"));
    packages_layout_ = new QVBoxLayout(packages_host_);
    packages_layout_->setContentsMargins(0, 0, 0, 0);
    packages_layout_->setSpacing(8);
    scroll->setWidget(packages_host_);
    layout->addWidget(scroll, 1);

    auto* footer = new QHBoxLayout();
    footer->setContentsMargins(0, 0, 0, 0);
    auto* import_folder = new QPushButton(QStringLiteral("导入文件夹…"), this);
    import_folder->setObjectName(QStringLiteral("negoneImportFolder"));
    import_folder->setAccessibleName(QStringLiteral("导入文件夹"));
    auto* import_zip = new QPushButton(QStringLiteral("导入 ZIP…"), this);
    import_zip->setObjectName(QStringLiteral("negoneImportZip"));
    import_zip->setAccessibleName(QStringLiteral("导入 ZIP"));
    auto* reload = new QPushButton(QStringLiteral("重新加载"), this);
    reload->setAccessibleName(QStringLiteral("重新加载组件包"));
    auto* open_dir = new QPushButton(QStringLiteral("打开组件目录"), this);
    open_dir->setAccessibleName(QStringLiteral("打开组件目录"));
    auto* close = new QPushButton(QStringLiteral("关闭"), this);
    close->setObjectName(QStringLiteral("negoneDialogClose"));
    close->setAccessibleName(QStringLiteral("关闭"));
    footer->addWidget(import_folder);
    footer->addWidget(import_zip);
    footer->addWidget(reload);
    footer->addWidget(open_dir);
    footer->addStretch(1);
    footer->addWidget(close);
    layout->addLayout(footer);

    connect(import_folder, &QPushButton::clicked, this, [this]() { this->import_folder(); });
    connect(import_zip, &QPushButton::clicked, this, [this]() { this->import_zip(); });
    connect(reload, &QPushButton::clicked, this, [this]() {
        if (manager_ != nullptr) manager_->reload();
        refresh();
    });
    connect(open_dir, &QPushButton::clicked, this, [this]() { open_package_dir(); });
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    refresh();
}

void WidgetPackageDialog::refresh() {
    if (packages_layout_ == nullptr || manager_ == nullptr) return;
    while (QLayoutItem* item = packages_layout_->takeAt(0)) {
        if (QWidget* widget = item->widget()) widget->deleteLater();
        delete item;
    }
    const auto packages = manager_->packages();
    if (packages.isEmpty()) {
        auto* empty = new QLabel(
            QStringLiteral("尚未安装自定义组件包。可导入包含 widget.json 的文件夹或 ZIP。"),
            packages_host_);
        empty->setWordWrap(true);
        packages_layout_->addWidget(empty);
        packages_layout_->addStretch(1);
        return;
    }
    for (const auto& info : packages) {
        auto* card = new QFrame(packages_host_);
        card->setObjectName(QStringLiteral("negonePackageCard"));
        auto* card_layout = new QVBoxLayout(card);
        card_layout->setContentsMargins(12, 10, 12, 10);
        card_layout->setSpacing(5);

        auto* header = new QHBoxLayout();
        auto* name = new QLabel(info.name.isEmpty() ? info.id : info.name, card);
        QFont font = name->font();
        font.setBold(true);
        name->setFont(font);
        header->addWidget(name);
        if (!info.version.isEmpty()) {
            header->addWidget(new QLabel(QStringLiteral("v%1").arg(info.version), card));
        }
        header->addWidget(new QLabel(info.kind, card));
        header->addStretch(1);
        QString status;
        if (!info.installed) {
            status = QStringLiteral("无效");
        } else if (info.enabled) {
            status = QStringLiteral("已启用");
        } else if (info.needs_approval) {
            status = QStringLiteral("待授权");
        } else {
            status = QStringLiteral("已停用");
        }
        auto* status_label = new QLabel(status, card);
        status_label->setObjectName(info.enabled ? QStringLiteral("negonePackageEnabled")
                                                 : QStringLiteral("negonePackageStatus"));
        header->addWidget(status_label);
        card_layout->addLayout(header);

        auto* id = new QLabel(QStringLiteral("%1 · %2 个组件")
                                  .arg(info.id)
                                  .arg(info.types.size()),
                              card);
        id->setObjectName(QStringLiteral("negonePackageId"));
        card_layout->addWidget(id);
        const QString permissions =
            info.permissions.isEmpty()
                ? QStringLiteral("未声明额外权限")
                : QStringLiteral("权限：") + info.permissions.join(QStringLiteral("、"));
        auto* permission_label = new QLabel(permissions, card);
        permission_label->setWordWrap(true);
        card_layout->addWidget(permission_label);
        if (!info.error.isEmpty()) {
            auto* error = new QLabel(info.error, card);
            error->setObjectName(QStringLiteral("negonePackageError"));
            error->setWordWrap(true);
            card_layout->addWidget(error);
        }

        auto* actions = new QHBoxLayout();
        if (info.installed) {
            if (info.needs_approval) {
                auto* approve = new QPushButton(QStringLiteral("授权并启用"), card);
                approve->setAccessibleName(QStringLiteral("授权并启用 ") + info.name);
                connect(approve, &QPushButton::clicked, this,
                        [this, id = info.id]() { this->approve(id); });
                actions->addWidget(approve);
            } else {
                auto* enabled = new QCheckBox(QStringLiteral("启用"), card);
                enabled->setAccessibleName(QStringLiteral("启用 ") + info.name);
                enabled->setChecked(info.enabled);
                connect(enabled, &QCheckBox::clicked, this,
                        [this, id = info.id](bool checked) {
                            toggle_enabled(id, checked);
                        });
                actions->addWidget(enabled);
                auto* permissions_button =
                    new QPushButton(QStringLiteral("权限…"), card);
                permissions_button->setAccessibleName(
                    QStringLiteral("权限 ") + info.name);
                connect(permissions_button, &QPushButton::clicked, this,
                        [this, id = info.id]() { this->approve(id); });
                actions->addWidget(permissions_button);
            }
        }
        if (!info.directory.isEmpty()) {
            auto* remove = new QPushButton(QStringLiteral("删除…"), card);
            remove->setObjectName(QStringLiteral("negonePackageDanger"));
            remove->setAccessibleName(QStringLiteral("删除 ") + info.name);
            connect(remove, &QPushButton::clicked, this,
                    [this, id = info.id]() { remove_package(id); });
            actions->addWidget(remove);
        }
        actions->addStretch(1);
        card_layout->addLayout(actions);
        packages_layout_->addWidget(card);
    }
    packages_layout_->addStretch(1);
}

void WidgetPackageDialog::import_folder() {
    if (manager_ == nullptr) return;
    const QString path = QFileDialog::getExistingDirectory(
        this, QStringLiteral("选择组件包文件夹（包含 widget.json）"));
    if (path.isEmpty()) return;
    QString id;
    QString error;
    if (!manager_->import_folder(path, &id, &error)) {
        QMessageBox::warning(this, QStringLiteral("导入失败"), error);
        return;
    }
    refresh();
    approve(id);
}

void WidgetPackageDialog::import_zip() {
    if (manager_ == nullptr) return;
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择组件包 ZIP"), {},
        QStringLiteral("组件包 (*.zip);;所有文件 (*.*)"));
    if (path.isEmpty()) return;
    QString id;
    QString error;
    if (!manager_->import_zip(path, &id, &error)) {
        QMessageBox::warning(this, QStringLiteral("导入失败"), error);
        return;
    }
    refresh();
    approve(id);
}

void WidgetPackageDialog::approve(const QString& id) {
    if (manager_ == nullptr) return;
    const auto* info = manager_->find(id);
    if (info == nullptr) {
        QMessageBox::warning(this, QStringLiteral("组件包不存在"), id);
        return;
    }
    WidgetPermissionDialog dialog(*info, this);
    if (dialog.exec() != QDialog::Accepted) return;
    QString error;
    if (!manager_->grant_and_enable(id, dialog.roots(), dialog.native_trusted(),
                                    &error)) {
        QMessageBox::warning(this, QStringLiteral("启用失败"), error);
    }
    refresh();
}

void WidgetPackageDialog::toggle_enabled(const QString& id, bool enabled) {
    if (manager_ == nullptr) return;
    QString error;
    if (!manager_->set_enabled(id, enabled, &error)) {
        QMessageBox::warning(this, QStringLiteral("操作失败"), error);
    }
    refresh();
}

void WidgetPackageDialog::remove_package(const QString& id) {
    if (manager_ == nullptr) return;
    const auto* info = manager_->find(id);
    const QString name = info != nullptr ? info->name : id;
    QMessageBox box(this);
    box.setWindowTitle(QStringLiteral("删除组件包"));
    box.setText(QStringLiteral("确定删除「%1」？\n布局中使用该组件的磁贴会变为“组件暂不可用”。")
                    .arg(name));
    QAbstractButton* confirm = box.addButton(QStringLiteral("删除"),
                                             QMessageBox::DestructiveRole);
    if (confirm != nullptr) confirm->setAccessibleName(QStringLiteral("删除"));
    QAbstractButton* cancel = box.addButton(QStringLiteral("取消"),
                                            QMessageBox::RejectRole);
    if (cancel != nullptr) cancel->setAccessibleName(QStringLiteral("取消"));
    box.exec();
    if (box.clickedButton() != confirm) return;
    QString error;
    if (!manager_->remove_package(id, false, &error)) {
        QMessageBox::warning(this, QStringLiteral("删除失败"), error);
    }
    refresh();
}

void WidgetPackageDialog::open_package_dir() {
    if (manager_ == nullptr) return;
    QDir().mkpath(manager_->widgets_dir());
    QDesktopServices::openUrl(QUrl::fromLocalFile(manager_->widgets_dir()));
}

}  // namespace fennec::negone