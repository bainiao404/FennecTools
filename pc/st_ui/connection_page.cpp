#include "connection_page.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QColor>
#include <QComboBox>
#include <QDateTime>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStyle>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QVBoxLayout>

#include <utility>

#include "st/host/connection_controller.h"
#include "widget_components.h"

namespace st::ui {

ConnectionPage::ConnectionPage(st::host::ConnectionController* controller, LogCallback log,
                               NotifyCallback notify, NavigateCallback navigate,
                               LanChangedCallback lan_changed, QWidget* parent)
    : QWidget(parent),
      controller_(controller),
      log_(std::move(log)),
      notify_(std::move(notify)),
      navigate_(std::move(navigate)),
      lan_changed_(std::move(lan_changed)) {
    setObjectName(QStringLiteral("page-0"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(28, 0, 28, 24);
    layout->setSpacing(14);

    // Page header (same structure as makePage()).
    auto* header = new QWidget(this);
    auto* header_layout = new QHBoxLayout(header);
    header_layout->setContentsMargins(2, 20, 2, 8);
    header_layout->setSpacing(16);
    auto* header_text = new QVBoxLayout();
    header_text->setSpacing(5);
    auto* heading = new QLabel(QStringLiteral("连接"), header);
    heading->setObjectName("pageTitle");
    heading->setAccessibleName(QStringLiteral("连接"));
    header_text->addWidget(heading);
    auto* sub = new QLabel(
        QStringLiteral("蓝牙 RFCOMM 与局域网 TCP 双通道；自动模式优先局域网，断线自动回退。"),
        header);
    sub->setObjectName("pageSubtitle");
    sub->setWordWrap(true);
    header_text->addWidget(sub);
    header_layout->addLayout(header_text, 1);
    auto* actions = new QWidget(header);
    actions->setObjectName(QStringLiteral("pageHeaderActions"));
    auto* action_layout = new QHBoxLayout(actions);
    action_layout->setContentsMargins(0, 0, 0, 2);
    action_layout->setSpacing(8);
    header_layout->addWidget(actions, 0, Qt::AlignBottom);
    layout->addWidget(header);

    auto* scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("connectionScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* content = new QWidget(scroll);
    auto* column_layout = new QHBoxLayout(content);
    column_layout->setContentsMargins(0, 0, 0, 0);
    column_layout->setSpacing(18);

    auto* left = new QWidget(content);
    auto* left_layout = new QVBoxLayout(left);
    left_layout->setContentsMargins(0, 0, 0, 0);
    left_layout->setSpacing(18);
    auto* right = new QWidget(content);
    auto* right_layout = new QVBoxLayout(right);
    right_layout->setContentsMargins(0, 0, 0, 0);
    right_layout->setSpacing(18);

    // Status hero
    auto* hero = makeCard(this);
    hero->setObjectName(QStringLiteral("heroCard"));
    auto* hero_layout = new QVBoxLayout(hero);
    hero_layout->setContentsMargins(18, 18, 18, 18);
    hero_layout->setSpacing(14);

    auto* hero_top = new QHBoxLayout();
    hero_top->setSpacing(14);
    auto* hero_icon =
        iconLabel(QStringLiteral("tablet"), QColor(QStringLiteral("#3482FF")), 48);
    hero_top->addWidget(hero_icon, 0, Qt::AlignVCenter);
    auto* hero_text = new QVBoxLayout();
    hero_text->setSpacing(2);
    device_label_ = new QLabel(QStringLiteral("等待连接"), hero);
    device_label_->setObjectName(QStringLiteral("deviceLabel"));
    device_label_->setAccessibleName(QStringLiteral("设备: 等待连接"));
    device_label_->setWordWrap(true);
    device_label_->setMinimumWidth(0);
    hero_text->addWidget(device_label_);
    device_meta_ = new QLabel(
        controller_ != nullptr ? QStringLiteral("选择已配对设备后启动连接")
                               : QStringLiteral("Phase-0 Gate 模式"),
        hero);
    device_meta_->setObjectName(QStringLiteral("deviceMeta"));
    device_meta_->setWordWrap(true);
    hero_text->addWidget(device_meta_);
    hero_top->addLayout(hero_text, 1);
    connect_button_ = new QPushButton(QStringLiteral("启动连接"), hero);
    connect_button_->setObjectName(QStringLiteral("connectButton"));
    connect_button_->setAccessibleName(QStringLiteral("启动连接"));
    connect_button_->setCursor(Qt::PointingHandCursor);
    connect_button_->setMinimumWidth(104);
    hero_top->addWidget(connect_button_, 0, Qt::AlignVCenter | Qt::AlignRight);
    hero_layout->addLayout(hero_top);

    auto* hero_footer = new QHBoxLayout();
    hero_footer->setSpacing(8);
    retry_label_ = new QLabel(QString(), hero);
    retry_label_->setObjectName(QStringLiteral("retryText"));
    retry_label_->setVisible(false);
    retry_label_->setAccessibleName(QStringLiteral("重试倒计时"));
    retry_label_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    hero_footer->addStretch();
    hero_footer->addWidget(retry_label_);
    hero_layout->addLayout(hero_footer);
    retry_timer_ = new QTimer(this);
    retry_timer_->setInterval(1000);
    connect(retry_timer_, &QTimer::timeout, this, &ConnectionPage::updateRetryCountdown);
    connect(connect_button_, &QPushButton::clicked, this, &ConnectionPage::onConnectClicked);
    left_layout->addWidget(hero);

    // Target device
    auto* target = makeCard(this);
    auto* target_layout = new QVBoxLayout(target);
    target_layout->setContentsMargins(0, 0, 0, 10);
    target_layout->setSpacing(0);
    target_layout->addWidget(
        makeCardSection(target, QStringLiteral("目标设备"),
                        makeTag(QStringLiteral("已配对"), "tagAccent")));
    if (controller_ != nullptr) {
        auto* form = new QWidget(target);
        auto* grid = new QGridLayout(form);
        grid->setContentsMargins(18, 0, 18, 4);
        grid->setHorizontalSpacing(16);
        grid->setVerticalSpacing(14);
        auto make_field = [form](const QString& label, QWidget* field,
                                 const QString& optional = QString()) -> QWidget* {
            auto* box = new QWidget(form);
            auto* v = new QVBoxLayout(box);
            v->setContentsMargins(0, 0, 0, 0);
            v->setSpacing(6);
            auto* head = new QHBoxLayout();
            head->setSpacing(4);
            auto* caption = new QLabel(label, box);
            caption->setObjectName(QStringLiteral("rowSub"));
            head->addWidget(caption);
            if (!optional.isEmpty()) {
                auto* opt = new QLabel(optional, box);
                opt->setObjectName(QStringLiteral("muted"));
                head->addWidget(opt);
            }
            head->addStretch();
            v->addLayout(head);
            v->addWidget(field);
            return box;
        };

        device_edit_ = new QLineEdit(controller_->target().device_name, form);
        device_edit_->setObjectName(QStringLiteral("deviceEdit"));
        device_edit_->setAccessibleName(QStringLiteral("目标设备"));
        device_edit_->setPlaceholderText(QStringLiteral("已配对蓝牙设备名"));
        address_edit_ = new QLineEdit(controller_->target().address, form);
        address_edit_->setObjectName(QStringLiteral("addressEdit"));
        address_edit_->setAccessibleName(QStringLiteral("蓝牙地址"));
        address_edit_->setPlaceholderText(
            QStringLiteral("留空 = 按名称发现（可填 AA:BB:…）"));
        target_mode_seg_ = makeSegmented(
            form,
            {{QStringLiteral("自动"), QStringLiteral("auto")},
             {QStringLiteral("仅蓝牙"), QStringLiteral("bt")},
             {QStringLiteral("仅局域网"), QStringLiteral("lan")}},
            controller_->connectionMode(), QStringLiteral("targetModeSeg"),
            QStringLiteral("连接方式"),
            [this](const QString& mode) {
                controller_->setConnectionMode(mode);
                if (log_) {
                    log_(QStringLiteral("连接方式"),
                         QStringLiteral("%1（下次启动生效）").arg(mode));
                }
                if (lan_changed_) {
                    lan_changed_();
                } else {
                    refreshLan();
                }
            });
        reconnect_spin_ = new QSpinBox(form);
        reconnect_spin_->setObjectName(QStringLiteral("reconnectSpin"));
        reconnect_spin_->setAccessibleName(QStringLiteral("断线重连次数"));
        reconnect_spin_->setRange(0, 1000);
        reconnect_spin_->setValue(controller_->target().reconnect_retries);
        reconnect_spin_->setSuffix(QStringLiteral(" 次"));
        grid->addWidget(make_field(QStringLiteral("设备名称"), device_edit_), 0, 0);
        grid->addWidget(
            make_field(QStringLiteral("蓝牙地址"), address_edit_, QStringLiteral("可选")),
            0, 1);
        grid->addWidget(make_field(QStringLiteral("连接方式"), target_mode_seg_), 1, 0);
        grid->addWidget(make_field(QStringLiteral("断线重连"), reconnect_spin_), 1, 1);
        target_layout->addWidget(form);

        auto* foot = new QWidget(target);
        auto* foot_layout = new QHBoxLayout(foot);
        foot_layout->setContentsMargins(18, 10, 18, 4);
        foot_layout->setSpacing(12);
        auto* hint = new QLabel(
            QStringLiteral("参数保存于 %LOCALAPPDATA%\\SimpleTouch\\Agent"), foot);
        hint->setObjectName(QStringLiteral("hintText"));
        foot_layout->addWidget(hint, 1);
        auto* save = new QPushButton(QStringLiteral("保存参数"), foot);
        save->setObjectName(QStringLiteral("secondary"));
        save->setAccessibleName(QStringLiteral("保存连接参数"));
        save->setCursor(Qt::PointingHandCursor);
        foot_layout->addWidget(save);
        connect(save, &QPushButton::clicked, this, [this]() {
            controller_->saveConnectionTarget(
                device_edit_->text(), address_edit_->text(), reconnect_spin_->value());
            if (log_) log_(QStringLiteral("保存参数"), QStringLiteral("OK"));
        });
        target_layout->addWidget(foot);
    } else {
        auto* form = new QWidget(target);
        auto* form_layout = new QVBoxLayout(form);
        form_layout->setContentsMargins(18, 0, 18, 6);
        form_layout->setSpacing(8);
        auto* transport = new QComboBox(form);
        transport->setObjectName(QStringLiteral("transportCombo"));
        transport->setAccessibleName(QStringLiteral("连接方式"));
        transport->addItems({QStringLiteral("自动（优先局域网）"), QStringLiteral("仅蓝牙"),
                             QStringLiteral("仅局域网")});
        form_layout->addWidget(transport);
        auto* lan = new QCheckBox(QStringLiteral("启用局域网直连"), form);
        lan->setObjectName(QStringLiteral("lanCheck"));
        lan->setAccessibleName(QStringLiteral("启用局域网直连"));
        lan->setChecked(true);
        form_layout->addWidget(lan);
        target_layout->addWidget(form);
    }
    left_layout->addWidget(target);

    // Recent activity
    auto* activity = makeCard(this);
    auto* activity_layout = new QVBoxLayout(activity);
    activity_layout->setContentsMargins(0, 0, 0, 12);
    activity_layout->setSpacing(0);
    auto* view_all = new QPushButton(QStringLiteral("查看全部"), activity);
    view_all->setObjectName(QStringLiteral("linkTint"));
    view_all->setAccessibleName(QStringLiteral("查看全部日志"));
    view_all->setCursor(Qt::PointingHandCursor);
    connect(view_all, &QPushButton::clicked, this, [this]() {
        if (navigate_) navigate_(7);
    });
    activity_layout->addWidget(
        makeCardSection(activity, QStringLiteral("最近活动"), view_all));
    log_table_ = new QTableWidget(0, 3, activity);
    log_table_->setObjectName(QStringLiteral("logTable"));
    log_table_->setAccessibleName(QStringLiteral("运行日志"));
    log_table_->setHorizontalHeaderLabels(
        {QStringLiteral("时间"), QStringLiteral("事件"), QStringLiteral("结果")});
    log_table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    log_table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    log_table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    log_table_->horizontalHeader()->setVisible(false);
    log_table_->verticalHeader()->setVisible(false);
    log_table_->verticalHeader()->setDefaultSectionSize(28);
    log_table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    log_table_->setSelectionMode(QAbstractItemView::SingleSelection);
    log_table_->setMinimumHeight(200);
    log_table_->setShowGrid(false);
    {
        auto* log_wrap = new QWidget(activity);
        auto* log_wrap_layout = new QVBoxLayout(log_wrap);
        log_wrap_layout->setContentsMargins(18, 2, 18, 6);
        log_wrap_layout->addWidget(log_table_);
        activity_layout->addWidget(log_wrap);
    }
    left_layout->addWidget(activity);
    left_layout->addStretch(1);

    // LAN status
    auto* lan_card = makeCard(this);
    auto* lan_layout = new QVBoxLayout(lan_card);
    lan_layout->setContentsMargins(0, 0, 0, 14);
    lan_layout->setSpacing(0);
    lan_status_label_ = new QLabel(QStringLiteral("未启动"), lan_card);
    lan_status_label_->setObjectName(QStringLiteral("lanStatusLabel"));
    lan_status_label_->setAccessibleName(QStringLiteral("局域网状态: 未启动"));
    lan_status_label_->setWordWrap(true);
    lan_layout->addWidget(makeCardSection(lan_card, QStringLiteral("局域网直连"),
                                          makeTag(QStringLiteral("LAN"), "tagAccent")));
    auto* lan_body = new QWidget(lan_card);
    auto* lan_body_layout = new QVBoxLayout(lan_body);
    lan_body_layout->setContentsMargins(18, 2, 18, 0);
    lan_body_layout->setSpacing(9);
    lan_body_layout->addWidget(lan_status_label_);
    auto* lan_addr_row = new QHBoxLayout();
    lan_addr_row->setSpacing(10);
    lan_addr_row->addWidget(
        iconLabel(QStringLiteral("router"), QColor(QStringLiteral("#3482FF")), 20));
    auto* lan_addr_box = new QVBoxLayout();
    lan_addr_box->setSpacing(2);
    auto* lan_title = new QLabel(QStringLiteral("PC · TCP Server"), lan_body);
    lan_title->setObjectName(QStringLiteral("rowTitle"));
    lan_addr_box->addWidget(lan_title);
    lan_address_label_ = new QLabel(QString(), lan_body);
    lan_address_label_->setObjectName(QStringLiteral("lanAddressLabel"));
    lan_address_label_->setAccessibleName(QStringLiteral("局域网地址"));
    lan_address_label_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    lan_address_label_->setWordWrap(true);
    lan_addr_box->addWidget(lan_address_label_);
    lan_addr_row->addLayout(lan_addr_box, 1);
    lan_body_layout->addLayout(lan_addr_row);
    transport_label_ = new QLabel(QStringLiteral("传输: 未连接"), lan_body);
    transport_label_->setObjectName(QStringLiteral("transportLabel"));
    transport_label_->setAccessibleName(QStringLiteral("当前传输"));
    lan_body_layout->addWidget(transport_label_);

    auto* stats = new QFrame(lan_body);
    stats->setObjectName(QStringLiteral("lanStats"));
    auto* stats_layout = new QHBoxLayout(stats);
    stats_layout->setContentsMargins(12, 10, 12, 10);
    stats_layout->setSpacing(12);
    auto add_stat = [stats, stats_layout](const QString& caption, QLabel** value_out,
                                          const QString& value) {
        auto* box = new QVBoxLayout();
        box->setSpacing(3);
        auto* cap = new QLabel(caption, stats);
        cap->setObjectName(QStringLiteral("hintText"));
        box->addWidget(cap);
        auto* val = new QLabel(value, stats);
        val->setObjectName(QStringLiteral("valueText"));
        val->setTextInteractionFlags(Qt::TextSelectableByMouse);
        box->addWidget(val);
        *value_out = val;
        stats_layout->addLayout(box, 1);
    };
    add_stat(QStringLiteral("配对码"), &lan_pair_stat_label_,
             controller_ != nullptr ? controller_->lanPairCode() : QStringLiteral("—"));
    auto* discovery = new QLabel(QStringLiteral("UDP 47820"), stats);
    discovery->setObjectName(QStringLiteral("valueText"));
    auto* discovery_box = new QVBoxLayout();
    discovery_box->setSpacing(3);
    auto* discovery_cap = new QLabel(QStringLiteral("发现端口"), stats);
    discovery_cap->setObjectName(QStringLiteral("hintText"));
    discovery_box->addWidget(discovery_cap);
    discovery_box->addWidget(discovery);
    stats_layout->addLayout(discovery_box, 1);
    add_stat(QStringLiteral("已配对"), &lan_paired_stat_label_, QStringLiteral("—"));
    lan_body_layout->addWidget(stats);

    auto* lan_actions = new QHBoxLayout();
    lan_actions->setSpacing(8);
    auto* copy_code = new QPushButton(QStringLiteral("复制配对码"), lan_body);
    copy_code->setObjectName(QStringLiteral("secondary"));
    copy_code->setAccessibleName(QStringLiteral("复制配对码"));
    copy_code->setCursor(Qt::PointingHandCursor);
    auto* manage = new QPushButton(QStringLiteral("管理设备"), lan_body);
    manage->setObjectName(QStringLiteral("ghost"));
    manage->setAccessibleName(QStringLiteral("管理局域网设备"));
    manage->setCursor(Qt::PointingHandCursor);
    lan_actions->addWidget(copy_code);
    lan_actions->addWidget(manage);
    lan_actions->addStretch();
    lan_body_layout->addLayout(lan_actions);
    if (controller_ != nullptr) {
        connect(copy_code, &QPushButton::clicked, this, [this]() {
            QApplication::clipboard()->setText(controller_->lanPairCode());
            if (log_) log_(QStringLiteral("配对码"), QStringLiteral("已复制"));
        });
    }
    connect(manage, &QPushButton::clicked, this, [this]() {
        if (navigate_) navigate_(1);
    });

    auto* lan_hint = new QLabel(
        QStringLiteral("UDP 47820 发现 · 配对码与设备簿在「设置」页管理"), lan_body);
    lan_hint->setObjectName(QStringLiteral("hintText"));
    lan_hint->setWordWrap(true);
    lan_body_layout->addWidget(lan_hint);
    lan_layout->addWidget(lan_body);
    right_layout->addWidget(lan_card);

    // Capability overview
    auto* caps = makeCard(this);
    auto* caps_layout = new QVBoxLayout(caps);
    caps_layout->setContentsMargins(0, 0, 0, 8);
    caps_layout->setSpacing(0);
    caps_layout->addWidget(makeCardSection(caps, QStringLiteral("能力概览")));
    auto* bt_status = new QLabel(QStringLiteral("可用"), caps);
    bt_status->setObjectName(QStringLiteral("tagOk"));
    caps_layout->addWidget(makeRow(caps, QStringLiteral("bt"),
                                   QColor(QStringLiteral("#3482FF")),
                                   QStringLiteral("蓝牙 RFCOMM"),
                                   QStringLiteral("SPP 串行端口"), bt_status));
    cap_lan_label_ = new QLabel(QStringLiteral("未启动"), caps);
    cap_lan_label_->setObjectName(QStringLiteral("rowSub"));
    caps_layout->addWidget(makeDivider(caps));
    caps_layout->addWidget(makeRow(caps, QStringLiteral("wifi"),
                                   QColor(QStringLiteral("#A66BFF")),
                                   QStringLiteral("局域网 TCP"),
                                   QStringLiteral("TCP 47821 · UDP 发现"), cap_lan_label_));
    if (controller_ == nullptr) {
        auto* build_label = new QLabel(QStringLiteral("Phase-0 Gate OK"), caps);
        build_label->setObjectName(QStringLiteral("buildLabel"));
        build_label->setAccessibleName(QStringLiteral("Phase-0 Gate OK"));
        caps_layout->addWidget(makeDivider(caps));
        caps_layout->addWidget(makeRow(caps, QStringLiteral("activity"),
                                       QColor(QStringLiteral("#8A8D96")),
                                       QStringLiteral("构建"),
                                       QStringLiteral("Qt Gate 模式"), build_label));
    }
    if (controller_ != nullptr) {
        gamepad_label_ = new QLabel(
            controller_->gamepadAvailable() ? QStringLiteral("可用")
                                            : QStringLiteral("不可用"),
            caps);
        gamepad_label_->setObjectName(QStringLiteral("rowSub"));
        gamepad_label_->setAccessibleName(QStringLiteral("手柄: ") + gamepad_label_->text());
        caps_layout->addWidget(makeDivider(caps));
        caps_layout->addWidget(makeRow(caps, QStringLiteral("gamepad"),
                                       QColor(QStringLiteral("#FF9F0A")),
                                       QStringLiteral("ViGEm 虚拟手柄"),
                                       QStringLiteral("16 键 + 左摇杆轴"), gamepad_label_));
        cap_audio_label_ = new QLabel(QStringLiteral("检测中"), caps);
        cap_audio_label_->setObjectName(QStringLiteral("rowSub"));
        caps_layout->addWidget(makeDivider(caps));
        caps_layout->addWidget(makeRow(caps, QStringLiteral("audio"),
                                       QColor(QStringLiteral("#FF5C8A")),
                                       QStringLiteral("AAC 音频 / 麦克风"),
                                       QStringLiteral("MF AAC-LC"), cap_audio_label_));
    }
    right_layout->addWidget(caps);

    // First-pairing tip
    auto* tip = new QFrame(this);
    tip->setObjectName(QStringLiteral("tipCard"));
    auto* tip_shadow = new QGraphicsDropShadowEffect(tip);
    tip_shadow->setBlurRadius(18);
    tip_shadow->setOffset(0, 5);
    tip_shadow->setColor(QColor(52, 130, 255, 22));
    tip->setGraphicsEffect(tip_shadow);
    auto* tip_layout = new QHBoxLayout(tip);
    tip_layout->setContentsMargins(16, 14, 16, 14);
    tip_layout->setSpacing(12);
    tip_layout->addWidget(
        iconLabel(QStringLiteral("info"), QColor(QStringLiteral("#3482FF")), 18),
        0, Qt::AlignTop);
    auto* tip_text = new QVBoxLayout();
    tip_text->setSpacing(3);
    auto* tip_title = new QLabel(QStringLiteral("首次配对要点"), tip);
    tip_title->setObjectName(QStringLiteral("rowTitle"));
    tip_text->addWidget(tip_title);
    auto* tip_body = new QLabel(
        QStringLiteral("自定义 RFCOMM 服务需在手机端监听时配对；由手机发起配对，"
                       "SDP 记录才会进入 Windows 缓存。"),
        tip);
    tip_body->setObjectName(QStringLiteral("rowSub"));
    tip_body->setWordWrap(true);
    tip_text->addWidget(tip_body);
    tip_layout->addLayout(tip_text, 1);
    right_layout->addWidget(tip);
    right_layout->addStretch(1);

    column_layout->addWidget(left, 3);
    column_layout->addWidget(right, 2);
    scroll->setWidget(content);
    layout->addWidget(scroll, 1);

    if (controller_ != nullptr) {
        connect(controller_, &st::host::ConnectionController::connected, this,
                [this](const QString& peer, std::uint16_t, std::uint32_t caps) {
                    onConnected(peer, caps);
                });
        connect(controller_, &st::host::ConnectionController::retryScheduled, this,
                [this](int attempt, int delayMs, int maxRetries) {
                    onRetryScheduled(attempt, delayMs, maxRetries);
                });
        connect(controller_, &st::host::ConnectionController::retryCleared, this,
                [this]() { onRetryCleared(); });
        connect(controller_, &st::host::ConnectionController::gaveUp, this,
                [this](const QString& reason) { onGaveUp(reason); });
    }
    refreshLan();
    refreshState();
}

void ConnectionPage::start() {
    if (controller_ != nullptr) {
        const int retries = reconnect_spin_ != nullptr ? reconnect_spin_->value() : 0;
        const QString device = device_edit_ != nullptr
                                   ? device_edit_->text()
                                   : controller_->target().device_name;
        const QString address = address_edit_ != nullptr
                                    ? address_edit_->text()
                                    : controller_->target().address;
        if (controller_->connectionMode() != QStringLiteral("lan") &&
            device.trimmed().isEmpty()) {
            if (log_) {
                log_(QStringLiteral("启动连接"), QStringLiteral("目标设备名为空"));
            }
            return;
        }
        controller_->startLink(device, address, retries);
        link_requested_ = true;
        refreshState();
        if (lan_changed_) {
            lan_changed_();
        } else {
            refreshLan();
        }
        return;
    }
    if (gate_connected_) return;
    gate_connected_ = true;
    updateConnectButton(true);
    if (device_label_ != nullptr) {
        device_label_->setText(QStringLiteral("Gate Peer"));
        device_label_->setAccessibleName(QStringLiteral("设备: Gate Peer"));
    }
    if (log_) log_(QStringLiteral("启动连接"), QStringLiteral("OK"));
    if (notify_) {
        notify_(QStringLiteral("SimpleTouch Gate"), QStringLiteral("已连接（模拟）"));
    }
}

void ConnectionPage::stop() {
    if (controller_ != nullptr) {
        controller_->stopLink();
        link_requested_ = false;
        refreshState();
        if (lan_changed_) {
            lan_changed_();
        } else {
            refreshLan();
        }
        return;
    }
    if (!gate_connected_) return;
    gate_connected_ = false;
    updateConnectButton(false);
    if (device_label_ != nullptr) {
        device_label_->setText(QStringLiteral("等待连接"));
        device_label_->setAccessibleName(QStringLiteral("设备: 等待连接"));
    }
    onRetryCleared();
    if (log_) log_(QStringLiteral("断开"), QStringLiteral("OK"));
}

void ConnectionPage::onConnectClicked() {
    const bool busy =
        controller_ != nullptr &&
        (link_requested_ || controller_->linkState() == st::host::LinkState::Connecting ||
         controller_->linkState() == st::host::LinkState::Connected ||
         controller_->linkState() == st::host::LinkState::Reconnecting);
    const bool should_stop = controller_ != nullptr ? busy : gate_connected_;
    if (should_stop) {
        stop();
    } else {
        start();
    }
}

void ConnectionPage::updateConnectButton(bool show_stop) {
    if (connect_button_ == nullptr) return;
    connect_button_->setText(show_stop ? QStringLiteral("断开连接")
                                       : QStringLiteral("启动连接"));
    connect_button_->setAccessibleName(show_stop ? QStringLiteral("断开连接")
                                                 : QStringLiteral("启动连接"));
    connect_button_->setProperty("mode",
                                 show_stop ? QStringLiteral("disconnect")
                                           : QStringLiteral("connect"));
    connect_button_->setEnabled(true);
    connect_button_->style()->unpolish(connect_button_);
    connect_button_->style()->polish(connect_button_);
}

void ConnectionPage::refreshState() {
    if (controller_ != nullptr) {
        const auto state = controller_->linkState();
        const bool busy = state == st::host::LinkState::Connecting ||
                          state == st::host::LinkState::Connected ||
                          state == st::host::LinkState::Reconnecting;
        updateConnectButton(link_requested_ || busy);
        if (state != st::host::LinkState::Reconnecting) onRetryCleared();

        const bool connected = state == st::host::LinkState::Connected;
        if (device_label_ != nullptr) {
            if (connected) {
                if (!connected_peer_.isEmpty()) {
                    device_label_->setText(connected_peer_);
                    device_label_->setAccessibleName(QStringLiteral("设备: ") +
                                                     connected_peer_);
                }
            } else {
                connected_peer_.clear();
                const QString waiting =
                    state == st::host::LinkState::Connecting
                        ? QStringLiteral("连接中…")
                        : (state == st::host::LinkState::Reconnecting
                               ? QStringLiteral("重连中…")
                               : QStringLiteral("等待连接"));
                device_label_->setText(waiting);
                device_label_->setAccessibleName(QStringLiteral("设备: ") + waiting);
            }
        }
        if (device_meta_ != nullptr && !connected) {
            device_meta_->setText(QStringLiteral("选择已配对设备后启动连接"));
        }
        return;
    }
    updateConnectButton(gate_connected_);
    if (device_label_ != nullptr) {
        const QString text = gate_connected_ ? QStringLiteral("Gate Peer")
                                             : QStringLiteral("等待连接");
        device_label_->setText(text);
        device_label_->setAccessibleName(QStringLiteral("设备: ") + text);
    }
}

void ConnectionPage::refreshLan() {
    if (controller_ == nullptr) return;
    setSegmentedCurrent(target_mode_seg_, controller_->connectionMode());
    if (device_edit_ != nullptr) {
        const bool bt_enabled = controller_->connectionMode() != QStringLiteral("lan");
        device_edit_->setEnabled(bt_enabled);
        if (address_edit_ != nullptr) address_edit_->setEnabled(bt_enabled);
    }

    if (lan_status_label_ != nullptr) {
        QString text;
        if (controller_->connectionMode() == QStringLiteral("bt") ||
            !controller_->lanServerEnabled()) {
            text = QStringLiteral("局域网: 已关闭");
        } else if (controller_->lanListening()) {
            text = QStringLiteral("局域网: 监听中 0.0.0.0:%1 · 发现: %2")
                       .arg(controller_->lanPort())
                       .arg(controller_->lanDiscoveryRunning() ? QStringLiteral("开")
                                                               : QStringLiteral("关"));
            if (!controller_->lanActiveDeviceName().isEmpty()) {
                text += QStringLiteral(" · 已连接: %1")
                            .arg(controller_->lanActiveDeviceName());
            }
        } else if (!controller_->lanLastError().isEmpty()) {
            text = QStringLiteral("局域网: 启动失败（%1）").arg(controller_->lanLastError());
        } else {
            text = QStringLiteral("局域网: 未启动");
        }
        lan_status_label_->setText(text);
        lan_status_label_->setAccessibleName(text);
    }

    if (lan_address_label_ != nullptr) {
        QString text;
        if (controller_->lanListening()) {
            QStringList endpoints;
            for (const auto& address : controller_->lanAddresses()) {
                endpoints << QStringLiteral("%1:%2").arg(address).arg(controller_->lanPort());
            }
            text = endpoints.isEmpty()
                       ? QStringLiteral("本机地址: 暂无局域网 IPv4")
                       : QStringLiteral("本机地址: %1").arg(
                             endpoints.join(QStringLiteral("  ")));
            text += QStringLiteral(" · PC ID: %1").arg(controller_->lanPcId().left(8));
        }
        lan_address_label_->setText(text);
        lan_address_label_->setAccessibleName(QStringLiteral("局域网地址"));
    }

    if (transport_label_ != nullptr) {
        const QString transport = controller_->activeTransport();
        const QString text = transport.isEmpty()
                                 ? QStringLiteral("传输: 未连接")
                                 : QStringLiteral("传输: %1").arg(transport);
        transport_label_->setText(text);
        transport_label_->setAccessibleName(text);
    }
    if (lan_pair_stat_label_ != nullptr) {
        const QString code = controller_->lanPairCode();
        lan_pair_stat_label_->setText(code.isEmpty() ? QStringLiteral("—") : code);
        lan_pair_stat_label_->setAccessibleName(QStringLiteral("配对码: ") + code);
    }
    if (lan_paired_stat_label_ != nullptr) {
        const QString count =
            QStringLiteral("%1 台设备").arg(controller_->lanPairedDevices().size());
        lan_paired_stat_label_->setText(count);
        lan_paired_stat_label_->setAccessibleName(count);
    }
    if (cap_lan_label_ != nullptr) {
        const bool running = controller_->lanListening();
        cap_lan_label_->setText(running ? QStringLiteral("运行中")
                                        : QStringLiteral("未启动"));
        cap_lan_label_->setStyleSheet(running ? QStringLiteral("color:#35C759;")
                                              : QStringLiteral("color:#8A8D96;"));
    }
    if (cap_audio_label_ != nullptr) {
        const bool audio = controller_->audioAvailable();
        const bool mic = controller_->micAvailable();
        cap_audio_label_->setText(audio && mic ? QStringLiteral("可用")
                                               : (audio ? QStringLiteral("音频可用")
                                                        : QStringLiteral("不可用")));
        cap_audio_label_->setStyleSheet(audio ? QStringLiteral("color:#35C759;")
                                              : QStringLiteral("color:#FF9F0A;"));
    }
}

void ConnectionPage::onConnected(const QString& peer, std::uint32_t caps) {
    connected_peer_ = peer;
    if (device_meta_ != nullptr) {
        device_meta_->setText(QStringLiteral("协议 v2.0 · caps=0x%1 · Android")
                                  .arg(caps, 8, 16, QLatin1Char('0')));
    }
    if (log_) log_(QStringLiteral("已连接"), peer);
    if (notify_) {
        notify_(QStringLiteral("SimpleTouch Agent"), QStringLiteral("已连接 %1").arg(peer));
    }
    refreshState();
}

void ConnectionPage::onRetryScheduled(int attempt, int delay_ms, int max_retries) {
    retry_attempt_ = attempt;
    retry_max_ = max_retries;
    retry_deadline_ms_ = QDateTime::currentMSecsSinceEpoch() + delay_ms;
    if (retry_label_ != nullptr) {
        retry_label_->setAccessibleName(
            QStringLiteral("第 %1 次重试，%2 秒后").arg(attempt).arg(delay_ms / 1000));
    }
    updateRetryCountdown();
    if (retry_timer_ != nullptr) retry_timer_->start();
}

void ConnectionPage::onRetryCleared() {
    if (retry_timer_ != nullptr) retry_timer_->stop();
    retry_deadline_ms_ = 0;
    retry_attempt_ = 0;
    retry_max_ = 0;
    if (retry_label_ != nullptr) {
        retry_label_->clear();
        retry_label_->setVisible(false);
        retry_label_->setAccessibleName(QStringLiteral("重试倒计时"));
    }
}

void ConnectionPage::updateRetryCountdown() {
    if (retry_label_ == nullptr) return;
    if (retry_deadline_ms_ <= 0) {
        retry_label_->clear();
        retry_label_->setVisible(false);
        if (retry_timer_ != nullptr) retry_timer_->stop();
        return;
    }
    const qint64 left = retry_deadline_ms_ - QDateTime::currentMSecsSinceEpoch();
    if (left <= 0) {
        retry_label_->setText(
            QStringLiteral("正在重试…%1")
                .arg(retry_max_ > 0 ? QStringLiteral("（%1/%2）")
                                          .arg(retry_attempt_)
                                          .arg(retry_max_)
                                    : QString()));
        retry_label_->setVisible(true);
        return;
    }
    const int seconds = static_cast<int>((left + 999) / 1000);
    retry_label_->setText(
        QStringLiteral("第 %1%2 次重试 · %3s 后")
            .arg(retry_attempt_)
            .arg(retry_max_ > 0 ? QStringLiteral("/%1").arg(retry_max_) : QString())
            .arg(seconds));
    retry_label_->setVisible(true);
}

void ConnectionPage::onGaveUp(const QString& reason) {
    if (log_) log_(QStringLiteral("重连"), QStringLiteral("已放弃: ") + reason);
    link_requested_ = false;
    onRetryCleared();
    refreshState();
}

void ConnectionPage::setDarkTheme(bool dark) { dark_ = dark; }

void ConnectionPage::appendActivity(const QString& event, const QString& result) {
    if (log_table_ == nullptr) return;
    const int row = 0;
    log_table_->insertRow(row);
    const QString time = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
    auto* time_item = new QTableWidgetItem(time);
    time_item->setForeground(QColor(dark_ ? QStringLiteral("#9A9DA6")
                                          : QStringLiteral("#8A8D96")));
    log_table_->setItem(row, 0, time_item);
    auto* event_item = new QTableWidgetItem(event);
    event_item->setForeground(QColor(dark_ ? QStringLiteral("#A8ACB6")
                                           : QStringLiteral("#5A5D66")));
    log_table_->setItem(row, 1, event_item);
    auto* result_item = new QTableWidgetItem(result);
    if (result.contains(QStringLiteral("失败")) ||
        result.contains(QStringLiteral("错误"))) {
        result_item->setForeground(QColor(QStringLiteral("#FF3B30")));
    } else if (!result.isEmpty()) {
        result_item->setForeground(QColor(QStringLiteral("#35C759")));
    }
    log_table_->setItem(row, 2, result_item);
    if (log_table_->rowCount() > 100) log_table_->removeRow(100);
}

}  // namespace st::ui