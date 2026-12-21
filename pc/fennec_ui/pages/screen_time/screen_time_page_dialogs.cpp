#include "screen_time_page.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDate>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFormLayout>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QScrollArea>
#include <QSet>
#include <QShowEvent>
#include <QSpinBox>
#include <QStyle>
#include <QTime>
#include <QTimer>
#include <QToolTip>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

#include "fennec/host/screen_time/screen_time_controller.h"
#include "components/widget_components.h"

#include "screen_time_common.h"

namespace fennec::ui {

// 统计页设置、限额、休息提醒与应用详情对话框。

void ScreenTimePage::openSettings() {
    if (controller_ == nullptr) return;
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("screenTimeSettingsDialog"));
    dialog.setWindowTitle(QStringLiteral("屏幕时间设置"));
    dialog.setMinimumWidth(480);
    apply_dialog_theme(&dialog, this);
    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(22, 20, 22, 18);
    layout->setSpacing(14);

    auto* title = new QLabel(QStringLiteral("统计设置"), &dialog);
    title->setObjectName(QStringLiteral("sectionTitle"));
    layout->addWidget(title);

    auto* enabled = new QCheckBox(QStringLiteral("启用屏幕时间统计"), &dialog);
    enabled->setObjectName(QStringLiteral("screenTimeEnabled"));
    enabled->setChecked(controller_->enabled());
    enabled->setAccessibleName(QStringLiteral("启用屏幕时间统计"));
    connect(enabled, &QCheckBox::toggled, this, [this](bool checked) {
        if (controller_ != nullptr) controller_->setEnabled(checked);
        refresh();
    });
    layout->addWidget(enabled);

    auto* input_stats = new QCheckBox(
        QStringLiteral("统计键盘/鼠标输入（仅次数与移动像素）"), &dialog);
    input_stats->setObjectName(QStringLiteral("screenTimeInputStats"));
    input_stats->setAccessibleName(QStringLiteral("统计键盘鼠标输入"));
    input_stats->setChecked(controller_->inputStatsEnabled());
    connect(input_stats, &QCheckBox::toggled, this, [this](bool checked) {
        if (controller_ != nullptr) controller_->setInputStatsEnabled(checked);
        refresh();
    });
    layout->addWidget(input_stats);

    auto* heatmap = new QCheckBox(
        QStringLiteral("记录热点图明细（逐键次数 + 128×72 屏幕网格）"), &dialog);
    heatmap->setObjectName(QStringLiteral("screenTimeInputHeatmap"));
    heatmap->setAccessibleName(QStringLiteral("记录热点图明细"));
    heatmap->setChecked(controller_->inputHeatmapEnabled());
    connect(heatmap, &QCheckBox::toggled, this, [this](bool checked) {
        if (controller_ != nullptr) controller_->setInputHeatmapEnabled(checked);
        refresh();
    });
    layout->addWidget(heatmap);

    auto* form = new QFormLayout();
    form->setSpacing(10);

    auto* idle = new QComboBox(&dialog);
    idle->setObjectName(QStringLiteral("screenTimeIdle"));
    idle->addItem(QStringLiteral("1 分钟"), 60);
    idle->addItem(QStringLiteral("5 分钟"), 300);
    idle->addItem(QStringLiteral("10 分钟"), 600);
    idle->addItem(QStringLiteral("30 分钟"), 1800);
    idle->addItem(QStringLiteral("关闭空闲判定（仅亮屏）"), 0);
    int idle_index = idle->findData(controller_->idleSeconds());
    idle->setCurrentIndex(idle_index >= 0 ? idle_index : 1);
    idle->setAccessibleName(QStringLiteral("空闲判定"));
    connect(idle, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this, idle](int index) {
                if (controller_ != nullptr) {
                    controller_->setIdleSeconds(idle->itemData(index).toInt());
                }
            });
    form->addRow(QStringLiteral("空闲判定"), idle);

    auto* goal = new QSpinBox(&dialog);
    goal->setObjectName(QStringLiteral("screenTimeGoalMinutes"));
    goal->setRange(0, 1440);
    goal->setSpecialValueText(QStringLiteral("不设目标"));
    goal->setSuffix(QStringLiteral(" 分钟"));
    goal->setValue(controller_->dailyGoalMinutes());
    goal->setAccessibleName(QStringLiteral("每日目标"));
    connect(goal, qOverload<int>(&QSpinBox::valueChanged), this, [this](int value) {
        if (controller_ != nullptr) controller_->setDailyGoalMinutes(value);
    });
    form->addRow(QStringLiteral("每日目标"), goal);

    auto* retention = new QComboBox(&dialog);
    retention->setObjectName(QStringLiteral("screenTimeRetention"));
    retention->addItem(QStringLiteral("30 天"), 30);
    retention->addItem(QStringLiteral("90 天"), 90);
    retention->addItem(QStringLiteral("180 天"), 180);
    retention->addItem(QStringLiteral("365 天"), 365);
    const int retention_index = retention->findData(controller_->retentionDays());
    retention->setCurrentIndex(retention_index >= 0 ? retention_index : 1);
    retention->setAccessibleName(QStringLiteral("明细保留"));
    connect(retention, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this, retention](int index) {
                if (controller_ != nullptr) {
                    controller_->setRetentionDays(
                        retention->itemData(index).toInt());
                }
            });
    form->addRow(QStringLiteral("明细保留"), retention);
    layout->addLayout(form);

    auto* privacy = new QLabel(
        QStringLiteral("只记录应用路径、使用时长和次数；输入统计只记按键/点击/滚轮次数与"
                       "鼠标移动像素；开启热点图后额外保存每个按键的聚合次数和"
                       "128×72 屏幕网格的光标/点击计数，不记录按键内容、输入顺序、"
                       "原始坐标、窗口标题或截图。数据保存在本机配置目录，不上传。"),
        &dialog);
    privacy->setObjectName(QStringLiteral("privacyNote"));
    privacy->setWordWrap(true);
    layout->addWidget(privacy);

    auto* buttons = new QHBoxLayout();
    buttons->setSpacing(8);
    auto* clear = new QPushButton(QStringLiteral("清除使用记录"), &dialog);
    clear->setObjectName(QStringLiteral("dangerGhost"));
    clear->setCursor(Qt::PointingHandCursor);
    connect(clear, &QPushButton::clicked, this, [this, &dialog]() {
        const auto answer = QMessageBox::question(
            &dialog, QStringLiteral("清除使用记录"),
            QStringLiteral("删除本机所有屏幕时间明细和总览？应用限额设置会保留。"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes || controller_ == nullptr) return;
        controller_->clearUsage();
        refresh();
    });
    buttons->addWidget(clear);
    auto* open_dir = new QPushButton(QStringLiteral("打开数据目录"), &dialog);
    open_dir->setObjectName(QStringLiteral("linkTint"));
    connect(open_dir, &QPushButton::clicked, this, [this]() {
        if (controller_ != nullptr) controller_->openConfigFolder();
    });
    buttons->addWidget(open_dir);
    buttons->addStretch(1);
    auto* close = new QPushButton(QStringLiteral("关闭"), &dialog);
    close->setObjectName(QStringLiteral("accent"));
    connect(close, &QPushButton::clicked, &dialog, &QDialog::accept);
    buttons->addWidget(close);
    layout->addLayout(buttons);

    dialog.exec();
    refresh();
}

void ScreenTimePage::openBreakReminderDialog(const QString& edit_key) {
    if (controller_ == nullptr) return;

    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("screenTimeBreakDialog"));
    dialog.setWindowTitle(QStringLiteral("连续使用提醒"));
    dialog.setMinimumSize(500, 540);
    apply_dialog_theme(&dialog, this);
    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(20, 18, 20, 16);
    layout->setSpacing(10);

    auto* title = new QLabel(QStringLiteral("选择应用与阈值"), &dialog);
    title->setObjectName(QStringLiteral("sectionTitle"));
    layout->addWidget(title);

    auto* list = new QListWidget(&dialog);
    list->setObjectName(QStringLiteral("screenTimeBreakList"));
    list->setAccessibleName(QStringLiteral("连续提醒应用列表"));
    list->setIconSize(QSize(28, 28));
    list->setMinimumHeight(220);

    QHash<QString, fennec::domain::ScreenTimeAppUsage> entries;
    const QDate today = QDate::currentDate();
    for (const auto& app : controller_->appUsage(today.addDays(-30), today)) {
        if (is_special_app(app.app_key)) continue;
        entries.insert(app.app_key, app);
    }
    for (const auto& app : controller_->today().apps) {
        if (is_special_app(app.app_key)) continue;
        entries.insert(app.app_key, app);
    }
    for (const auto& reminder : controller_->breakReminders()) {
        if (entries.contains(reminder.app_key)) continue;
        fennec::domain::ScreenTimeAppUsage app;
        app.app_key = reminder.app_key;
        app.display_name = reminder.display_name;
        entries.insert(app.app_key, app);
    }
    QVector<fennec::domain::ScreenTimeAppUsage> sorted = entries.values().toVector();
    std::sort(sorted.begin(), sorted.end(),
              [](const auto& a, const auto& b) {
                  if (a.active_ms != b.active_ms) return a.active_ms > b.active_ms;
                  return a.display_name < b.display_name;
              });
    const QString normalized_edit =
        fennec::domain::normalize_screen_time_app_key(edit_key);
    for (const auto& app : sorted) {
        auto* item = new QListWidgetItem(
            iconFor(app.app_key, app.exe_path, app.display_name),
            app.display_name.isEmpty() ? app.app_key : app.display_name, list);
        item->setData(Qt::UserRole, app.app_key);
        item->setData(Qt::UserRole + 1, app.display_name);
        item->setData(Qt::UserRole + 2, app.exe_path);
        item->setSizeHint(QSize(0, 40));
        if (!normalized_edit.isEmpty() && app.app_key == normalized_edit) {
            list->setCurrentItem(item);
            item->setSelected(true);
        }
    }
    if (list->currentItem() == nullptr && list->count() > 0) list->setCurrentRow(0);
    layout->addWidget(list, 1);

    QString picked_key;
    QString picked_name;
    auto* picked = new QLabel(&dialog);
    picked->setObjectName(QStringLiteral("rowSub"));
    picked->setWordWrap(true);
    auto* browse_row = new QHBoxLayout();
    auto* browse = new QPushButton(QStringLiteral("浏览 exe..."), &dialog);
    browse->setObjectName(QStringLiteral("screenTimeBreakBrowse"));
    browse->setAccessibleName(QStringLiteral("浏览连续提醒应用"));
    browse->setCursor(Qt::PointingHandCursor);
    browse_row->addWidget(browse);
    browse_row->addWidget(picked, 1);
    layout->addLayout(browse_row);

    auto* form = new QFormLayout();
    auto* minutes = new QSpinBox(&dialog);
    minutes->setObjectName(QStringLiteral("screenTimeBreakMinutes"));
    minutes->setAccessibleName(QStringLiteral("连续使用阈值分钟"));
    minutes->setRange(1, 480);
    minutes->setValue(45);
    minutes->setSuffix(QStringLiteral(" 分钟"));
    form->addRow(QStringLiteral("连续使用阈值"), minutes);
    layout->addLayout(form);

    auto* note = new QLabel(
        QStringLiteral("达到阈值时托盘提醒一次；切换应用、空闲/锁屏/灭屏后重新计时。"
                       "不配置任何应用时该功能默认关闭。"),
        &dialog);
    note->setObjectName(QStringLiteral("hintText"));
    note->setWordWrap(true);
    layout->addWidget(note);

    const auto rule_minutes = [this](const QString& key) -> int {
        for (const auto& reminder : controller_->breakReminders()) {
            if (reminder.app_key == key) return reminder.minutes;
        }
        return 0;
    };
    const auto update_from_selection = [&]() {
        QString key = picked_key;
        if (key.isEmpty() && !list->selectedItems().isEmpty()) {
            picked_key.clear();
            picked->clear();
            key = list->selectedItems().first()->data(Qt::UserRole).toString();
        }
        if (key.isEmpty()) return;
        const int configured = rule_minutes(key);
        minutes->setValue(configured > 0 ? configured : 45);
    };
    connect(list, &QListWidget::itemSelectionChanged, this, update_from_selection);
    connect(browse, &QPushButton::clicked, this, [&, list]() {
        const QString path = QFileDialog::getOpenFileName(
            this, QStringLiteral("选择应用"), QString(),
            QStringLiteral("可执行文件 (*.exe)"));
        if (path.isEmpty()) return;
        list->clearSelection();
        picked_key = fennec::domain::normalize_screen_time_app_key(path);
        picked_name = QFileInfo(path).completeBaseName();
        picked->setText(QStringLiteral("已选择：%1").arg(picked_name));
        const int configured = rule_minutes(picked_key);
        minutes->setValue(configured > 0 ? configured : 45);
    });
    update_from_selection();

    auto* buttons = new QHBoxLayout();
    buttons->setSpacing(8);
    auto* remove = new QPushButton(QStringLiteral("删除提醒"), &dialog);
    remove->setObjectName(QStringLiteral("screenTimeBreakDelete"));
    remove->setAccessibleName(QStringLiteral("删除连续提醒"));
    remove->setCursor(Qt::PointingHandCursor);
    remove->setVisible(!controller_->breakReminders().isEmpty());
    buttons->addWidget(remove);
    auto* cancel = new QPushButton(QStringLiteral("取消"), &dialog);
    cancel->setObjectName(QStringLiteral("screenTimeBreakCancel"));
    cancel->setCursor(Qt::PointingHandCursor);
    connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    buttons->addWidget(cancel);
    buttons->addStretch(1);
    auto* save = new QPushButton(QStringLiteral("保存"), &dialog);
    save->setObjectName(QStringLiteral("screenTimeBreakSave"));
    save->setAccessibleName(QStringLiteral("保存连续提醒"));
    save->setCursor(Qt::PointingHandCursor);
    buttons->addWidget(save);
    layout->addLayout(buttons);

    connect(remove, &QPushButton::clicked, this, [&, list]() {
        QString key = picked_key;
        if (key.isEmpty() && !list->selectedItems().isEmpty()) {
            key = list->selectedItems().first()->data(Qt::UserRole).toString();
        }
        if (key.isEmpty() || !controller_->removeBreakReminder(key)) {
            QMessageBox::information(&dialog, QStringLiteral("连续使用提醒"),
                                     QStringLiteral("所选应用尚未配置连续提醒。"));
            return;
        }
        dialog.accept();
    });
    connect(save, &QPushButton::clicked, this, [&, list]() {
        QString key = picked_key;
        QString name = picked_name;
        if (key.isEmpty() && !list->selectedItems().isEmpty()) {
            QListWidgetItem* item = list->selectedItems().first();
            key = item->data(Qt::UserRole).toString();
            name = item->data(Qt::UserRole + 1).toString();
        }
        if (key.isEmpty()) {
            QMessageBox::warning(&dialog, QStringLiteral("连续使用提醒"),
                                 QStringLiteral("请先选择一个应用。"));
            return;
        }
        QString error;
        if (!controller_->setBreakReminder(key, name, minutes->value(),
                                                     &error)) {
            QMessageBox::warning(&dialog, QStringLiteral("连续使用提醒"), error);
            return;
        }
        dialog.accept();
    });

    dialog.exec();
    refresh();
}

void ScreenTimePage::openAddLimit() {
    if (controller_ == nullptr) return;
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("screenTimeLimitDialog"));
    dialog.setWindowTitle(QStringLiteral("添加应用限额"));
    dialog.setMinimumSize(500, 520);
    apply_dialog_theme(&dialog, this);
    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(20, 18, 20, 16);
    layout->setSpacing(10);

    auto* title = new QLabel(QStringLiteral("选择应用"), &dialog);
    title->setObjectName(QStringLiteral("sectionTitle"));
    layout->addWidget(title);

    auto* list = new QListWidget(&dialog);
    list->setObjectName(QStringLiteral("screenTimeLimitList"));
    list->setIconSize(QSize(28, 28));
    list->setMinimumHeight(230);
    QHash<QString, fennec::domain::ScreenTimeAppUsage> entries;
    const QDate today = QDate::currentDate();
    for (const auto& app : controller_->appUsage(today.addDays(-30), today)) {
        if (is_special_app(app.app_key)) continue;
        entries.insert(app.app_key, app);
    }
    for (const auto& app : controller_->today().apps) {
        if (is_special_app(app.app_key)) continue;
        entries.insert(app.app_key, app);
    }
    QVector<fennec::domain::ScreenTimeAppUsage> sorted = entries.values().toVector();
    std::sort(sorted.begin(), sorted.end(),
              [](const auto& a, const auto& b) {
                  if (a.active_ms != b.active_ms) return a.active_ms > b.active_ms;
                  return a.display_name < b.display_name;
              });
    for (const auto& app : sorted) {
        auto* item = new QListWidgetItem(
            iconFor(app.app_key, app.exe_path, app.display_name),
            app.display_name.isEmpty() ? app.app_key : app.display_name, list);
        item->setData(Qt::UserRole, app.app_key);
        item->setData(Qt::UserRole + 1, app.display_name);
        item->setData(Qt::UserRole + 2, app.exe_path);
        item->setSizeHint(QSize(0, 40));
    }
    if (list->count() > 0) list->setCurrentRow(0);
    layout->addWidget(list, 1);

    QString picked_key;
    QString picked_name;
    auto* picked = new QLabel(&dialog);
    picked->setObjectName(QStringLiteral("rowSub"));
    picked->setWordWrap(true);

    auto* browse_row = new QHBoxLayout();
    auto* browse = new QPushButton(QStringLiteral("浏览 exe..."), &dialog);
    browse->setObjectName(QStringLiteral("screenTimeLimitBrowse"));
    connect(browse, &QPushButton::clicked, this, [&, list, picked]() {
        const QString path = QFileDialog::getOpenFileName(
            this, QStringLiteral("选择应用"), QString(),
            QStringLiteral("可执行文件 (*.exe)"));
        if (path.isEmpty()) return;
        list->clearSelection();
        picked_key = fennec::domain::normalize_screen_time_app_key(path);
        picked_name = QFileInfo(path).completeBaseName();
        picked->setText(QStringLiteral("已选择：%1").arg(picked_name));
    });
    browse_row->addWidget(browse);
    browse_row->addWidget(picked, 1);
    layout->addLayout(browse_row);

    auto* form = new QFormLayout();
    auto* minutes = new QSpinBox(&dialog);
    minutes->setObjectName(QStringLiteral("screenTimeLimitMinutes"));
    minutes->setRange(1, 1440);
    minutes->setValue(60);
    minutes->setSuffix(QStringLiteral(" 分钟/天"));
    minutes->setAccessibleName(QStringLiteral("每日限额分钟"));
    form->addRow(QStringLiteral("每日限额"), minutes);
    auto* enabled = new QCheckBox(QStringLiteral("启用"), &dialog);
    enabled->setObjectName(QStringLiteral("screenTimeLimitEnabled"));
    enabled->setChecked(true);
    form->addRow(QString(), enabled);
    layout->addLayout(form);

    auto update_from_selection = [&, minutes, enabled]() {
        const auto selected = list->selectedItems();
        if (selected.isEmpty()) return;
        QListWidgetItem* current = selected.first();
        picked_key.clear();
        picked->clear();
        const QString key = current->data(Qt::UserRole).toString();
        for (const auto& limit : controller_->limits()) {
            if (limit.app_key != key) continue;
            minutes->setValue(limit.daily_minutes);
            enabled->setChecked(limit.enabled);
            return;
        }
        minutes->setValue(60);
        enabled->setChecked(true);
    };
    connect(list, &QListWidget::itemSelectionChanged, this, update_from_selection);
    update_from_selection();

    auto save_limit = [&]() {
        QString key = picked_key;
        QString name = picked_name;
        QListWidgetItem* selected = list->currentItem();
        if (!list->selectedItems().isEmpty()) selected = list->selectedItems().first();
        if (key.isEmpty() && selected != nullptr) {
            key = selected->data(Qt::UserRole).toString();
            name = selected->data(Qt::UserRole + 1).toString();
        }
        if (key.isEmpty()) {
            QMessageBox::warning(&dialog, QStringLiteral("添加限额"),
                                 QStringLiteral("请先选择一个应用。"));
            return;
        }
        QString error;
        if (!controller_->setLimit(key, name, minutes->value(),
                                             enabled->isChecked(), &error)) {
            QMessageBox::warning(&dialog, QStringLiteral("添加限额"), error);
            return;
        }
        dialog.accept();
    };

    auto* buttons = new QHBoxLayout();
    buttons->setSpacing(8);
    buttons->addStretch(1);
    auto* cancel = new QPushButton(QStringLiteral("取消"), &dialog);
    cancel->setObjectName(QStringLiteral("screenTimeLimitCancel"));
    cancel->setCursor(Qt::PointingHandCursor);
    connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    buttons->addWidget(cancel);
    auto* save = new QPushButton(QStringLiteral("保存"), &dialog);
    save->setObjectName(QStringLiteral("accent"));
    save->setAccessibleName(QStringLiteral("保存限额"));
    save->setCursor(Qt::PointingHandCursor);
    connect(save, &QPushButton::clicked, &dialog, save_limit);
    buttons->addWidget(save);
    layout->addLayout(buttons);

    dialog.exec();
    refresh();
}

void ScreenTimePage::openAppDetail(const QString& app_key) {
    if (controller_ == nullptr) return;
    const auto today = controller_->today();
    fennec::domain::ScreenTimeAppUsage usage;
    usage.app_key = app_key;
    usage.display_name = app_key;
    for (const auto& app : today.apps) {
        if (app.app_key == app_key) {
            usage = app;
            break;
        }
    }
    const QDate date = QDate::currentDate();
    qint64 week_ms = usage.active_ms;
    for (const auto& app : controller_->appUsage(date.addDays(-6), date)) {
        if (app.app_key == app_key) {
            week_ms = app.active_ms;
            break;
        }
    }

    fennec::domain::ScreenTimeLimit limit;
    bool has_limit = false;
    for (const auto& configured : controller_->limits()) {
        if (configured.app_key == app_key) {
            limit = configured;
            has_limit = true;
            break;
        }
    }

    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("screenTimeAppDialog"));
    dialog.setWindowTitle(QStringLiteral("应用详情"));
    dialog.setMinimumWidth(520);
    apply_dialog_theme(&dialog, this);
    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(20, 18, 20, 16);
    layout->setSpacing(12);

    auto* header = new QHBoxLayout();
    header->setSpacing(12);
    auto* icon = new QLabel(&dialog);
    icon->setFixedSize(46, 46);
    icon->setPixmap(iconFor(app_key, usage.exe_path, usage.display_name).pixmap(46, 46));
    header->addWidget(icon);
    auto* names = new QVBoxLayout();
    names->setSpacing(2);
    auto* name = new QLabel(usage.display_name.isEmpty() ? app_key : usage.display_name,
                            &dialog);
    name->setObjectName(QStringLiteral("sectionTitle"));
    names->addWidget(name);
    auto* path = new QLabel(usage.exe_path.isEmpty() ? app_key : usage.exe_path, &dialog);
    path->setObjectName(QStringLiteral("rowSub"));
    path->setWordWrap(true);
    names->addWidget(path);
    header->addLayout(names, 1);
    layout->addLayout(header);

    auto* stats = new QLabel(QStringLiteral("今日 %1 · 本周 %2 · 使用 %3 次")
                                 .arg(format_duration(usage.active_ms),
                                      format_duration(week_ms))
                                 .arg(usage.launches),
                             &dialog);
    stats->setObjectName(QStringLiteral("rowSub"));
    layout->addWidget(stats);
    layout->addWidget(make_divider(&dialog));

    const bool special = is_special_app(app_key);
    auto* limit_enabled = new QCheckBox(QStringLiteral("启用每日限额"), &dialog);
    limit_enabled->setObjectName(QStringLiteral("screenTimeAppLimitEnabled"));
    limit_enabled->setChecked(has_limit ? limit.enabled : false);
    limit_enabled->setEnabled(!special);
    auto* minutes = new QSpinBox(&dialog);
    minutes->setObjectName(QStringLiteral("screenTimeAppLimitMinutes"));
    minutes->setRange(1, 1440);
    minutes->setValue(has_limit ? limit.daily_minutes : 60);
    minutes->setSuffix(QStringLiteral(" 分钟/天"));
    minutes->setEnabled(!special && limit_enabled->isChecked());
    connect(limit_enabled, &QCheckBox::toggled, minutes, &QWidget::setEnabled);
    auto* form = new QFormLayout();
    form->addRow(QString(), limit_enabled);
    form->addRow(QStringLiteral("每日额度"), minutes);
    layout->addLayout(form);

    auto* note = new QLabel(
        special ? QStringLiteral("桌面/系统/受保护应用不支持限额。")
                : QStringLiteral("80% 和 100% 各提醒一次；不会自动最小化或关闭应用。"),
        &dialog);
    note->setObjectName(QStringLiteral("rowSub"));
    note->setWordWrap(true);
    layout->addWidget(note);

    auto* buttons = new QHBoxLayout();
    buttons->setSpacing(8);
    auto* save = new QPushButton(QStringLiteral("保存"), &dialog);
    save->setObjectName(QStringLiteral("accent"));
    save->setEnabled(!special);
    connect(save, &QPushButton::clicked, this, [&]() {
        QString error;
        if (!controller_->setLimit(app_key, usage.display_name,
                                             minutes->value(),
                                             limit_enabled->isChecked(), &error)) {
            QMessageBox::warning(&dialog, QStringLiteral("保存限额"), error);
            return;
        }
        dialog.accept();
    });
    buttons->addWidget(save);
    if (has_limit) {
        auto* remove = new QPushButton(QStringLiteral("删除限额"), &dialog);
        remove->setObjectName(QStringLiteral("dangerGhost"));
        connect(remove, &QPushButton::clicked, this, [&]() {
            controller_->removeLimit(app_key);
            dialog.accept();
        });
        buttons->addWidget(remove);
    }
    auto* open_location = new QPushButton(QStringLiteral("打开文件位置"), &dialog);
    open_location->setObjectName(QStringLiteral("linkTint"));
    open_location->setEnabled(!usage.exe_path.isEmpty());
    connect(open_location, &QPushButton::clicked, this, [&]() {
        const QFileInfo info(usage.exe_path);
        if (info.exists()) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(info.absolutePath()));
        }
    });
    buttons->addWidget(open_location);
    buttons->addStretch(1);
    auto* close = new QPushButton(QStringLiteral("关闭"), &dialog);
    close->setObjectName(QStringLiteral("ghost"));
    connect(close, &QPushButton::clicked, &dialog, &QDialog::accept);
    buttons->addWidget(close);
    layout->addLayout(buttons);

    dialog.exec();
    refresh();
}


}  // namespace fennec::ui
