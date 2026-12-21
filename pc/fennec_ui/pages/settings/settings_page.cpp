#include "settings_page.h"

#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QUrl>
#include <QVBoxLayout>

#include <utility>

#include "fennec/addon_host/addon_manager.h"
#include "fennec/host/settings/settings_controller.h"
#include "components/widget_components.h"

namespace fennec::ui {

SettingsPage::SettingsPage(fennec::host::SettingsController* controller,
                           fennec::addon_host::AddonManager* addons, LogCallback log,
                           LanChangedCallback lan_changed, QWidget* parent)
    : QWidget(parent),
      controller_(controller),
      addons_(addons),
      log_(std::move(log)),
      lan_changed_(std::move(lan_changed)) {
    setObjectName(QStringLiteral("page-1"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 2, 4, 0);  // card shadows reserve the rest
    layout->setSpacing(14);

    auto* scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("settingsScroll"));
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
    left_layout->setSpacing(8);
    auto* right = new QWidget(content);
    auto* right_layout = new QVBoxLayout(right);
    right_layout->setContentsMargins(kCardShadowSide, kCardShadowTop,
                                      kCardShadowSide, kCardShadowBottom);
    right_layout->setSpacing(8);
    columns->addWidget(left, 1);
    columns->addWidget(right, 1);
    scroll->setWidget(content);
    layout->addWidget(scroll, 1);

    // Input & pointer
    left_layout->addWidget(makeGroupHeader(content, QStringLiteral("输入与指针")));
    auto* pointer_card = makeCard(content);
    auto* pointer_layout = new QVBoxLayout(pointer_card);
    pointer_layout->setContentsMargins(0, 8, 0, 14);
    pointer_layout->setSpacing(0);
    auto* sensitivity_row = new QWidget(pointer_card);
    auto* sensitivity_layout = new QVBoxLayout(sensitivity_row);
    sensitivity_layout->setContentsMargins(18, 6, 18, 10);
    sensitivity_layout->setSpacing(8);
    auto* sensitivity_head = new QHBoxLayout();
    sensitivity_head->setSpacing(12);
    sensitivity_head->addWidget(iconLabel(QStringLiteral("gauge"),
                                          QColor(QStringLiteral("#3482FF"))));
    auto* sensitivity_text = new QVBoxLayout();
    sensitivity_text->setSpacing(2);
    auto* sensitivity_title = new QLabel(QStringLiteral("指针灵敏度"), sensitivity_row);
    sensitivity_title->setObjectName(QStringLiteral("rowTitle"));
    sensitivity_text->addWidget(sensitivity_title);
    auto* sensitivity_sub =
        new QLabel(QStringLiteral("Windows 指针加速开启时建议调低"), sensitivity_row);
    sensitivity_sub->setObjectName(QStringLiteral("rowSub"));
    sensitivity_text->addWidget(sensitivity_sub);
    sensitivity_head->addLayout(sensitivity_text, 1);
    const int initial_scale =
        controller_ != nullptr
            ? static_cast<int>(controller_->moveScale() * 100.0)
            : 100;
    auto* sensitivity_value = new QLabel(
        QStringLiteral("%1×").arg(static_cast<double>(initial_scale) / 100.0, 0, 'f', 1),
        sensitivity_row);
    sensitivity_value->setObjectName(QStringLiteral("valueText"));
    sensitivity_head->addWidget(sensitivity_value);
    sensitivity_layout->addLayout(sensitivity_head);
    auto* sensitivity = new QSlider(Qt::Horizontal, sensitivity_row);
    sensitivity->setObjectName(QStringLiteral("sensitivitySlider"));
    sensitivity->setAccessibleName(QStringLiteral("指针灵敏度"));
    sensitivity->setRange(10, 300);
    sensitivity->setValue(initial_scale);
    sensitivity_layout->addWidget(sensitivity);
    pointer_layout->addWidget(sensitivity_row);
    if (controller_ != nullptr) {
        connect(sensitivity, &QSlider::valueChanged, this,
                [this, sensitivity_value](int value) {
                    sensitivity_value->setText(
                        QStringLiteral("%1×").arg(static_cast<double>(value) / 100.0, 0,
                                                  'f', 1));
                    controller_->setMoveScale(static_cast<double>(value) / 100.0);
                });
    }
    pointer_layout->addWidget(makeDivider(pointer_card));
    pointer_layout->addWidget(
        makeRow(pointer_card, QStringLiteral("info"), QColor(QStringLiteral("#8A8D96")),
                QStringLiteral("手机端手势参数"),
                QStringLiteral("自然滚动 / 滚动阈值 / 音效震动在手机「设置」页调整"),
                makeTag(QStringLiteral("手机端"), "tagMuted")));
    left_layout->addWidget(pointer_card);
    left_layout->addSpacing(10);

    // Audio output
    left_layout->addWidget(makeGroupHeader(
        content, QStringLiteral("音频输出"),
        makeTag(controller_ != nullptr && controller_->audioAvailable()
                    ? QStringLiteral("AAC 可用")
                    : QStringLiteral("AAC 不可用"),
                controller_ != nullptr && controller_->audioAvailable() ? "tagOk"
                                                                        : "tagWarn")));
    auto* audio_card = makeCard(content);
    auto* audio_layout = new QVBoxLayout(audio_card);
    audio_layout->setContentsMargins(0, 8, 0, 14);
    audio_layout->setSpacing(0);
    auto* audio_status = new QLabel(
        controller_ != nullptr
            ? QStringLiteral("AAC 编码器: %1 · 当前驱动输出: %2")
                  .arg(controller_->audioAvailable() ? QStringLiteral("可用")
                                                     : QStringLiteral("不可用"))
                  .arg(controller_->audioActiveVirtualName().isEmpty()
                           ? QStringLiteral("未接管")
                           : controller_->audioActiveVirtualName())
            : QStringLiteral("Gate 模式"),
        audio_card);
    audio_status->setObjectName(QStringLiteral("audioStatusLabel"));
    audio_status->setAccessibleName(QStringLiteral("音频状态"));
    audio_status->setWordWrap(true);
    audio_status->setContentsMargins(18, 4, 18, 8);
    audio_layout->addWidget(audio_status);

    const QString audio_mode_value =
        controller_ != nullptr ? controller_->audioOutputMode() : QStringLiteral("mirror");
    auto* audio_mode = makeSegmented(
        audio_card,
        {{QStringLiteral("镜像"), QStringLiteral("mirror")},
         {QStringLiteral("驱动"), QStringLiteral("driver")}},
        audio_mode_value, QStringLiteral("audioModeCombo"), QStringLiteral("音频输出模式"),
        controller_ != nullptr
            ? std::function<void(const QString&)>([this](const QString& mode) {
                  controller_->setAudioOutputMode(mode);
              })
            : std::function<void(const QString&)>());
    audio_layout->addWidget(makeSegmentedRow(
        audio_card, QStringLiteral("audio"), QColor(QStringLiteral("#FF5C8A")),
        QStringLiteral("输出模式"),
        QStringLiteral("镜像：PC 与手机同时出声 · 驱动：手机成为 PC 声卡"), audio_mode));
    audio_layout->addWidget(makeDivider(audio_card));

    auto* audio_bitrate = new QComboBox(audio_card);
    audio_bitrate->setObjectName(QStringLiteral("audioBitrateCombo"));
    audio_bitrate->setAccessibleName(QStringLiteral("音频码率"));
    for (const int kbps : {96, 128, 192, 256}) {
        audio_bitrate->addItem(QStringLiteral("%1 kbps").arg(kbps), kbps);
    }
    {
        const QSignalBlocker blocker(audio_bitrate);
        int bitrate_index = controller_ != nullptr
                                ? audio_bitrate->findData(controller_->audioBitrateKbps())
                                : 1;
        if (bitrate_index < 0) bitrate_index = 0;
        audio_bitrate->setCurrentIndex(bitrate_index);
    }
    audio_layout->addWidget(
        makeFieldRow(audio_card, QStringLiteral("音频码率"), audio_bitrate));

    auto* virtual_combo = new QComboBox(audio_card);
    virtual_combo->setObjectName(QStringLiteral("audioVirtualCombo"));
    virtual_combo->setAccessibleName(QStringLiteral("虚拟声卡"));
    virtual_combo->addItem(QStringLiteral("自动选择（第一个虚拟声卡）"), QString());
    if (controller_ != nullptr) {
        const auto render_endpoints = controller_->audioRenderEndpoints();
        const QString preferred = controller_->audioVirtualDevice();
        int selected_virtual = 0;
        for (const auto& endpoint : render_endpoints) {
            const QString label =
                QStringLiteral("%1%2")
                    .arg(endpoint.suspected_virtual ? QStringLiteral("[虚拟] ")
                                                    : QString())
                    .arg(endpoint.display_name);
            virtual_combo->addItem(label, endpoint.id);
            const int index = virtual_combo->count() - 1;
            if (!preferred.isEmpty() &&
                (endpoint.id.compare(preferred, Qt::CaseInsensitive) == 0 ||
                 endpoint.friendly_name.contains(preferred, Qt::CaseInsensitive) ||
                 endpoint.interface_name.contains(preferred, Qt::CaseInsensitive))) {
                selected_virtual = index;
            }
        }
        const QSignalBlocker blocker(virtual_combo);
        virtual_combo->setCurrentIndex(selected_virtual);
    }
    audio_layout->addWidget(
        makeFieldRow(audio_card, QStringLiteral("虚拟声卡"), virtual_combo));
    auto* audio_hint = new QLabel(
        QStringLiteral("镜像模式直接采集默认输出；驱动模式切默认输出到虚拟声卡并采集，"
                       "停止音频/断线时自动还原。文件互传期间自动挂起。"),
        audio_card);
    audio_hint->setObjectName(QStringLiteral("hintText"));
    audio_hint->setWordWrap(true);
    audio_hint->setContentsMargins(18, 8, 18, 4);
    audio_layout->addWidget(audio_hint);
    if (controller_ != nullptr) {
        connect(audio_bitrate, qOverload<int>(&QComboBox::currentIndexChanged), this,
                [this, audio_bitrate](int index) {
                    controller_->setAudioBitrate(audio_bitrate->itemData(index).toInt());
                });
        connect(virtual_combo, qOverload<int>(&QComboBox::currentIndexChanged), this,
                [this, virtual_combo](int index) {
                    controller_->setAudioVirtualDevice(
                        virtual_combo->itemData(index).toString());
                });
    }
    left_layout->addWidget(audio_card);
    left_layout->addSpacing(10);

    // Microphone
    left_layout->addWidget(makeGroupHeader(content, QStringLiteral("麦克风输入"),
                                           makeTag(QStringLiteral("需 VB-CABLE"),
                                                   "tagWarn")));
    auto* mic_card = makeCard(content);
    auto* mic_layout = new QVBoxLayout(mic_card);
    mic_layout->setContentsMargins(0, 8, 0, 14);
    mic_layout->setSpacing(0);
    auto* mic_status = new QLabel(
        controller_ != nullptr
            ? QStringLiteral("AAC 解码器: %1 · 手机上行渲染: %2")
                  .arg(controller_->micAvailable() ? QStringLiteral("可用")
                                                   : QStringLiteral("不可用"))
                  .arg(controller_->micActiveRenderName().isEmpty()
                           ? QStringLiteral("未激活")
                           : controller_->micActiveRenderName())
            : QStringLiteral("Gate 模式"),
        mic_card);
    mic_status->setObjectName(QStringLiteral("micStatusLabel"));
    mic_status->setAccessibleName(QStringLiteral("麦克风状态"));
    mic_status->setWordWrap(true);
    mic_status->setContentsMargins(18, 4, 18, 8);
    mic_layout->addWidget(mic_status);

    auto* mic_auto = new QCheckBox(mic_card);
    mic_auto->setObjectName(QStringLiteral("micAutoCheck"));
    mic_auto->setAccessibleName(QStringLiteral("自动接管默认录音设备"));
    mic_auto->setChecked(controller_ != nullptr && controller_->micAutoTakeover());
    mic_layout->addWidget(makeRow(
        mic_card, QStringLiteral("mic"), QColor(QStringLiteral("#35C759")),
        QStringLiteral("自动接管默认录音设备"),
        QStringLiteral("会议软件直接收到手机麦克风"), mic_auto));

    auto* mic_render = new QComboBox(mic_card);
    mic_render->setObjectName(QStringLiteral("micRenderCombo"));
    mic_render->setAccessibleName(QStringLiteral("手机麦克风渲染端点"));
    mic_render->addItem(QStringLiteral("自动选择（第一个虚拟声卡）"), QString());
    auto* mic_capture = new QComboBox(mic_card);
    mic_capture->setObjectName(QStringLiteral("micCaptureCombo"));
    mic_capture->setAccessibleName(QStringLiteral("配对录音端点"));
    mic_capture->addItem(QStringLiteral("自动按名称配对（CABLE Output）"), QString());
    if (controller_ != nullptr) {
        for (const auto& endpoint : controller_->audioRenderEndpoints()) {
            const QString label =
                QStringLiteral("%1%2")
                    .arg(endpoint.suspected_virtual ? QStringLiteral("[虚拟] ")
                                                    : QString())
                    .arg(endpoint.display_name);
            mic_render->addItem(label, endpoint.id);
        }
        const QString mic_render_pref = controller_->micPreferredRender();
        if (!mic_render_pref.isEmpty()) {
            for (int i = 0; i < mic_render->count(); ++i) {
                if (mic_render->itemData(i).toString().compare(mic_render_pref,
                                                               Qt::CaseInsensitive) == 0) {
                    mic_render->setCurrentIndex(i);
                    break;
                }
            }
        }
        for (const auto& endpoint : controller_->audioCaptureEndpoints()) {
            const QString label =
                QStringLiteral("%1%2")
                    .arg(endpoint.suspected_virtual ? QStringLiteral("[虚拟] ")
                                                    : QString())
                    .arg(endpoint.display_name);
            mic_capture->addItem(label, endpoint.id);
        }
        const QString mic_capture_pref = controller_->micPreferredCapture();
        if (!mic_capture_pref.isEmpty()) {
            for (int i = 0; i < mic_capture->count(); ++i) {
                if (mic_capture->itemData(i).toString().compare(
                        mic_capture_pref, Qt::CaseInsensitive) == 0) {
                    mic_capture->setCurrentIndex(i);
                    break;
                }
            }
        }
        connect(mic_auto, &QCheckBox::toggled, this, [this](bool checked) {
            controller_->setMicAutoTakeover(checked);
        });
        connect(mic_render, qOverload<int>(&QComboBox::currentIndexChanged), this,
                [this, mic_render, mic_capture](int) {
                    controller_->setMicPreferredEndpoints(
                        mic_render->currentData().toString(),
                        mic_capture->currentData().toString());
                });
        connect(mic_capture, qOverload<int>(&QComboBox::currentIndexChanged), this,
                [this, mic_render, mic_capture](int) {
                    controller_->setMicPreferredEndpoints(
                        mic_render->currentData().toString(),
                        mic_capture->currentData().toString());
                });
    }
    mic_layout->addWidget(
        makeFieldRow(mic_card, QStringLiteral("渲染端点"), mic_render));
    mic_layout->addWidget(
        makeFieldRow(mic_card, QStringLiteral("录音端点"), mic_capture));
    auto* mic_hint = new QLabel(
        QStringLiteral("手机「音频 → 开启麦克风」后，AAC 流经此服务解码并写入虚拟声卡；"
                       "会议软件选择 CABLE Output。与音频驱动模式同用一张声卡时会被拒绝。"),
        mic_card);
    mic_hint->setObjectName(QStringLiteral("hintText"));
    mic_hint->setWordWrap(true);
    mic_hint->setContentsMargins(18, 8, 18, 4);
    mic_layout->addWidget(mic_hint);
    left_layout->addWidget(mic_card);
    left_layout->addStretch(1);

    // LAN
    right_layout->addWidget(makeGroupHeader(
        content, QStringLiteral("局域网直连"),
        makeTag(controller_ != nullptr && controller_->lanListening()
                    ? QStringLiteral("运行中")
                    : QStringLiteral("未启动"),
                controller_ != nullptr && controller_->lanListening() ? "tagOk"
                                                                      : "tagMuted")));
    auto* lan_card = makeCard(content);
    auto* lan_layout = new QVBoxLayout(lan_card);
    lan_layout->setContentsMargins(0, 8, 0, 14);
    lan_layout->setSpacing(0);
    mode_seg_ = makeSegmented(
        lan_card,
        {{QStringLiteral("自动"), QStringLiteral("auto")},
         {QStringLiteral("仅蓝牙"), QStringLiteral("bt")},
         {QStringLiteral("仅局域网"), QStringLiteral("lan")}},
        controller_ != nullptr ? controller_->connectionMode() : QStringLiteral("auto"),
        QStringLiteral("modeCombo"), QStringLiteral("连接方式"),
        controller_ != nullptr
            ? std::function<void(const QString&)>([this](const QString& mode) {
                  controller_->setConnectionMode(mode);
                  if (log_) {
                      log_(QStringLiteral("连接方式"),
                           QStringLiteral("%1（下次启动生效）").arg(mode));
                  }
                  notifyLanChanged();
              })
            : std::function<void(const QString&)>());
    lan_layout->addWidget(makeSegmentedRow(
        lan_card, QStringLiteral("router"), QColor(QStringLiteral("#3482FF")),
        QStringLiteral("连接方式"),
        QStringLiteral("自动模式下优先局域网，断开后回退蓝牙"), mode_seg_));
    lan_layout->addWidget(makeDivider(lan_card));

    lan_server_check_ = new QCheckBox(lan_card);
    lan_server_check_->setObjectName(QStringLiteral("lanServerCheck"));
    lan_server_check_->setAccessibleName(QStringLiteral("启用局域网服务"));
    lan_server_check_->setChecked(controller_ == nullptr || controller_->lanServerEnabled());
    lan_layout->addWidget(makeRow(
        lan_card, QStringLiteral("server"), QColor(QStringLiteral("#3482FF")),
        QStringLiteral("启用局域网服务"), QStringLiteral("TCP 47821 · 串行认证"),
        lan_server_check_));

    lan_discovery_check_ = new QCheckBox(lan_card);
    lan_discovery_check_->setObjectName(QStringLiteral("lanDiscoveryCheck"));
    lan_discovery_check_->setAccessibleName(QStringLiteral("允许被附近设备发现"));
    lan_discovery_check_->setChecked(controller_ == nullptr ||
                                     controller_->lanDiscoveryEnabled());
    lan_layout->addWidget(makeRow(
        lan_card, QStringLiteral("wifi"), QColor(QStringLiteral("#3482FF")),
        QStringLiteral("允许被附近设备发现"), QStringLiteral("UDP 47820 · 60 s 周期扫描"),
        lan_discovery_check_));
    if (controller_ != nullptr) {
        connect(lan_server_check_, &QCheckBox::toggled, this, [this](bool enabled) {
            controller_->setLanServerEnabled(enabled);
            notifyLanChanged();
        });
        connect(lan_discovery_check_, &QCheckBox::toggled, this, [this](bool enabled) {
            controller_->setLanDiscoveryEnabled(enabled);
            notifyLanChanged();
        });
    }

    lan_port_spin_ = new QSpinBox(lan_card);
    lan_port_spin_->setObjectName(QStringLiteral("lanPortSpin"));
    lan_port_spin_->setAccessibleName(QStringLiteral("局域网 TCP 端口"));
    lan_port_spin_->setRange(1, 65535);
    lan_port_spin_->setValue(controller_ != nullptr ? controller_->lanConfiguredPort()
                                                    : 47821);
    lan_port_spin_->setFixedWidth(150);
    {
        auto* port_row = new QWidget(lan_card);
        auto* port_layout = new QHBoxLayout(port_row);
        port_layout->setContentsMargins(18, 10, 18, 10);
        port_layout->setSpacing(12);
        auto* port_label = new QLabel(QStringLiteral("TCP 端口"), port_row);
        port_label->setObjectName(QStringLiteral("rowSub"));
        port_label->setAccessibleName(QStringLiteral("TCP 端口"));
        port_label->setFixedWidth(88);
        port_layout->addWidget(port_label);
        port_layout->addWidget(lan_port_spin_);
        port_layout->addStretch();
        lan_layout->addWidget(port_row);
    }
    if (controller_ != nullptr) {
        connect(lan_port_spin_, qOverload<int>(&QSpinBox::valueChanged), this,
                [this](int port) {
                    if (!controller_->setLanPort(port)) {
                        if (log_) {
                            log_(QStringLiteral("局域网端口"),
                                 QStringLiteral("无效: %1").arg(port));
                        }
                    }
                    notifyLanChanged();
                });
    }

    auto* code_row = new QWidget(lan_card);
    auto* code_layout = new QHBoxLayout(code_row);
    code_layout->setContentsMargins(18, 10, 18, 10);
    code_layout->setSpacing(10);
    auto* code_label = new QLabel(QStringLiteral("配对码"), code_row);
    code_label->setObjectName(QStringLiteral("rowSub"));
    code_label->setFixedWidth(88);
    pair_code_edit_ = new QLineEdit(
        controller_ != nullptr ? controller_->lanPairCode() : QString(), code_row);
    pair_code_edit_->setObjectName(QStringLiteral("pairCodeEdit"));
    pair_code_edit_->setAccessibleName(QStringLiteral("局域网配对码"));
    pair_code_edit_->setMaxLength(32);
    auto* pair_generate = new QPushButton(QStringLiteral("随机生成"), code_row);
    pair_generate->setObjectName(QStringLiteral("secondary"));
    pair_generate->setAccessibleName(QStringLiteral("随机生成配对码"));
    pair_generate->setCursor(Qt::PointingHandCursor);
    code_layout->addWidget(code_label);
    code_layout->addWidget(pair_code_edit_, 1);
    code_layout->addWidget(pair_generate);
    lan_layout->addWidget(code_row);
    if (controller_ != nullptr) {
        connect(pair_code_edit_, &QLineEdit::editingFinished, this, [this]() {
            QString error;
            if (!controller_->setLanPairCode(pair_code_edit_->text(), &error)) {
                if (log_) log_(QStringLiteral("配对码"), error);
                pair_code_edit_->setText(controller_->lanPairCode());
            } else if (log_) {
                log_(QStringLiteral("配对码"), QStringLiteral("已保存"));
            }
            notifyLanChanged();
        });
        connect(pair_generate, &QPushButton::clicked, this, [this]() {
            const QString code = controller_->regenerateLanPairCode();
            pair_code_edit_->setText(code);
            if (log_) log_(QStringLiteral("配对码"), QStringLiteral("已随机生成"));
            notifyLanChanged();
        });
    }

    lan_paired_list_ = new QListWidget(lan_card);
    lan_paired_list_->setObjectName(QStringLiteral("lanPairedList"));
    lan_paired_list_->setAccessibleName(QStringLiteral("已配对局域网设备"));
    lan_paired_list_->setMaximumHeight(92);
    lan_layout->addWidget(makeDivider(lan_card));
    auto* paired_title = new QLabel(QStringLiteral("已配对设备（最多 8 个）"), lan_card);
    paired_title->setObjectName(QStringLiteral("rowSub"));
    paired_title->setContentsMargins(18, 8, 18, 4);
    lan_layout->addWidget(paired_title);
    lan_paired_list_->setContentsMargins(10, 0, 10, 0);
    lan_layout->addWidget(lan_paired_list_);
    lan_remove_button_ = new QPushButton(QStringLiteral("移除所选设备"), lan_card);
    lan_remove_button_->setObjectName(QStringLiteral("secondary"));
    lan_remove_button_->setAccessibleName(QStringLiteral("移除所选局域网设备"));
    lan_remove_button_->setEnabled(false);
    lan_remove_button_->setCursor(Qt::PointingHandCursor);
    auto* paired_actions = new QHBoxLayout();
    paired_actions->setContentsMargins(18, 8, 18, 6);
    paired_actions->addWidget(lan_remove_button_);
    paired_actions->addStretch();
    lan_layout->addLayout(paired_actions);
    if (controller_ != nullptr) {
        connect(lan_paired_list_, &QListWidget::itemSelectionChanged, this, [this]() {
            lan_remove_button_->setEnabled(lan_paired_list_->currentItem() != nullptr);
        });
        connect(lan_remove_button_, &QPushButton::clicked, this, [this]() {
            auto* item = lan_paired_list_->currentItem();
            if (item == nullptr) return;
            const QString id = item->data(Qt::UserRole).toString();
            controller_->removeLanPairedDevice(id);
            if (log_) log_(QStringLiteral("移除局域网设备"), item->text());
            notifyLanChanged();
        });
    }
    right_layout->addWidget(lan_card);
    right_layout->addSpacing(10);

    // Window / background mode: UI preference only, kept next to the theme setting
    // in QSettings("FennecTools", "AgentUi"). Gate mode has no AppController.
    if (controller_ != nullptr) {
        right_layout->addWidget(makeGroupHeader(content, QStringLiteral("窗口与后台")));
        auto* window_card = makeCard(content);
        auto* window_layout = new QVBoxLayout(window_card);
        window_layout->setContentsMargins(18, 10, 18, 12);
        window_layout->setSpacing(6);
        auto* background_check = new QCheckBox(
            QStringLiteral("关闭窗口时进入后台（释放界面内存）"), window_card);
        background_check->setObjectName(QStringLiteral("backgroundOnCloseCheck"));
        background_check->setAccessibleName(
            QStringLiteral("关闭窗口时进入后台，释放界面内存"));
        QSettings ui_settings(QSettings::IniFormat, QSettings::UserScope,
                              QStringLiteral("FennecTools"), QStringLiteral("AgentUi"));
        {
            const QSignalBlocker block(background_check);
            background_check->setChecked(
                ui_settings.value(QStringLiteral("backgroundOnClose"), true).toBool());
        }
        connect(background_check, &QCheckBox::toggled, this, [](bool checked) {
            QSettings settings(QSettings::IniFormat, QSettings::UserScope,
                               QStringLiteral("FennecTools"), QStringLiteral("AgentUi"));
            settings.setValue(QStringLiteral("backgroundOnClose"), checked);
        });
        window_layout->addWidget(background_check);
        auto* background_hint = new QLabel(
            QStringLiteral("关闭后 X 将直接退出程序；进入后台时服务继续运行，"
                           "可从托盘重新打开主窗口。"),
            window_card);
        background_hint->setObjectName(QStringLiteral("rowSub"));
        background_hint->setWordWrap(true);
        window_layout->addWidget(background_hint);
        right_layout->addWidget(window_card);
        right_layout->addSpacing(10);
    }

    // Add-ons: host owns discovery/enable state; the add-on owns its own settings page.
    if (addons_ != nullptr && controller_ != nullptr) {
        right_layout->addWidget(makeGroupHeader(content, QStringLiteral("附加组件")));
        auto* addon_card = makeCard(content);
        auto* addon_layout = new QVBoxLayout(addon_card);
        addon_layout->setContentsMargins(18, 10, 18, 12);
        addon_layout->setSpacing(6);
        auto* addon_hint = new QLabel(
            QStringLiteral("组件以主程序权限运行，仅启用可信组件；默认关闭，"
                           "启用/停用无需重启。"),
            addon_card);
        addon_hint->setObjectName(QStringLiteral("rowSub"));
        addon_hint->setWordWrap(true);
        addon_layout->addWidget(addon_hint);
        addon_rows_layout_ = new QVBoxLayout();
        addon_rows_layout_->setContentsMargins(0, 4, 0, 0);
        addon_rows_layout_->setSpacing(4);
        addon_layout->addLayout(addon_rows_layout_);
        auto* open_addons = new QPushButton(QStringLiteral("打开组件目录"), addon_card);
        open_addons->setObjectName(QStringLiteral("addonOpenDirButton"));
        open_addons->setAccessibleName(QStringLiteral("打开组件目录"));
        open_addons->setCursor(Qt::PointingHandCursor);
        connect(open_addons, &QPushButton::clicked, this, [this]() {
            if (addons_ != nullptr) {
                QDesktopServices::openUrl(QUrl::fromLocalFile(addons_->addonsDir()));
            }
        });
        auto* addon_footer = new QHBoxLayout();
        addon_footer->setContentsMargins(0, 4, 0, 0);
        addon_footer->addStretch(1);
        addon_footer->addWidget(open_addons);
        addon_layout->addLayout(addon_footer);
        right_layout->addWidget(addon_card);
        right_layout->addSpacing(10);
        connect(addons_, &fennec::addon_host::AddonManager::changed, this,
                &SettingsPage::refreshAddons, Qt::QueuedConnection);
    }

    // Config file
    right_layout->addWidget(makeGroupHeader(content, QStringLiteral("配置文件")));
    auto* config_card = makeCard(content);
    auto* config_layout = new QVBoxLayout(config_card);
    config_layout->setContentsMargins(0, 8, 0, 12);
    config_layout->setSpacing(0);
    auto* config_dir_label = new QLabel(
        controller_ != nullptr ? QDir::toNativeSeparators(controller_->configDir())
                               : QStringLiteral("Gate 模式"),
        config_card);
    config_dir_label->setObjectName(QStringLiteral("configDirLabel"));
    config_dir_label->setAccessibleName(QStringLiteral("配置目录"));
    config_dir_label->setWordWrap(true);
    auto* open_config = new QPushButton(QStringLiteral("打开"), config_card);
    open_config->setObjectName(QStringLiteral("settingsOpenConfigButton"));
    open_config->setAccessibleName(QStringLiteral("打开配置文件夹"));
    open_config->setCursor(Qt::PointingHandCursor);
    connect(open_config, &QPushButton::clicked, this, [this]() {
        if (controller_ != nullptr) controller_->openConfigFolder();
    });
    auto* config_row = new QWidget(config_card);
    auto* config_row_layout = new QHBoxLayout(config_row);
    config_row_layout->setContentsMargins(18, 10, 18, 10);
    config_row_layout->setSpacing(12);
    config_row_layout->addWidget(iconLabel(QStringLiteral("folder-open"),
                                           QColor(QStringLiteral("#FF9F0A"))));
    auto* config_text = new QVBoxLayout();
    config_text->setSpacing(2);
    auto* config_title = new QLabel(QStringLiteral("配置目录"), config_row);
    config_title->setObjectName(QStringLiteral("rowTitle"));
    config_text->addWidget(config_title);
    config_text->addWidget(config_dir_label);
    config_row_layout->addLayout(config_text, 1);
    config_row_layout->addWidget(open_config);
    config_layout->addWidget(config_row);
    auto* caps = new QLabel(
        controller_ != nullptr
            ? QStringLiteral("%1 个预设 · 手柄 %2")
                  .arg(controller_->hotkeyCount())
                  .arg(controller_->gamepadAvailable() ? QStringLiteral("可用")
                                                       : QStringLiteral("不可用"))
            : QStringLiteral("Phase-0 Gate"),
        config_card);
    caps->setObjectName(QStringLiteral("capabilityLabel"));
    caps->setAccessibleName(QStringLiteral("能力概览"));
    config_layout->addWidget(makeDivider(config_card));
    config_layout->addWidget(
        makeRow(config_card, QStringLiteral("tune"), QColor(QStringLiteral("#8A8D96")),
                QStringLiteral("热键预设"), QStringLiteral("hotkeys.json 可热重载"), caps));
    right_layout->addWidget(config_card);
    right_layout->addSpacing(10);

    // About
    right_layout->addWidget(makeGroupHeader(content, QStringLiteral("关于")));
    auto* about_card = makeCard(content);
    auto* about_layout = new QVBoxLayout(about_card);
    about_layout->setContentsMargins(0, 8, 0, 12);
    about_layout->setSpacing(0);
    about_layout->addWidget(makeRow(
        about_card, QStringLiteral("info"), QColor(QStringLiteral("#8A8D96")),
        QStringLiteral("版本"), QStringLiteral("Windows 10 19044+ · Qt 6.8.3"),
        makeTag(QStringLiteral("0.44.0"), "tagMuted")));
    right_layout->addWidget(about_card);
    right_layout->addStretch(1);

    refreshAddons();
    refreshLan();
}

void SettingsPage::refreshAddons() {
    if (addon_rows_layout_ == nullptr) return;

    while (QLayoutItem* item = addon_rows_layout_->takeAt(0)) {
        if (QWidget* widget = item->widget()) widget->deleteLater();
        delete item;
    }
    if (addons_ == nullptr) return;

    QWidget* parent = addon_rows_layout_->parentWidget();
    const auto descriptors = addons_->descriptors();
    if (descriptors.isEmpty()) {
        auto* empty = new QLabel(
            QStringLiteral("未安装组件。可将组件放入 addons 目录后重启主程序。"), parent);
        empty->setObjectName(QStringLiteral("addonEmptyLabel"));
        empty->setWordWrap(true);
        empty->setContentsMargins(0, 4, 0, 4);
        addon_rows_layout_->addWidget(empty);
        return;
    }

    for (int i = 0; i < descriptors.size(); ++i) {
        const auto& addon = descriptors.at(i);
        auto* row = new QWidget(parent);
        row->setObjectName(QStringLiteral("addonRow_") + addon.id);
        auto* row_layout = new QHBoxLayout(row);
        row_layout->setContentsMargins(0, 6, 0, 6);
        row_layout->setSpacing(10);
        row_layout->addWidget(iconLabel(QStringLiteral("grid"),
                                        QColor(QStringLiteral("#3482FF")), 22),
                             0, Qt::AlignTop);

        auto* text_layout = new QVBoxLayout();
        text_layout->setSpacing(2);
        auto* title_row = new QHBoxLayout();
        title_row->setSpacing(8);
        auto* title = new QLabel(addon.name, row);
        title->setObjectName(QStringLiteral("rowTitle"));
        title_row->addWidget(title);
        title_row->addWidget(makeTag(addon.version, "tagMuted"));
        title_row->addStretch(1);
        text_layout->addLayout(title_row);

        QString status_text = addon.status_text();
        if (!addon.error.isEmpty()) status_text = QStringLiteral("错误：") + addon.error;
        auto* status = new QLabel(status_text, row);
        status->setObjectName(QStringLiteral("addonStatus_") + addon.id);
        status->setAccessibleName(status_text);
        status->setWordWrap(true);
        if (!addon.error.isEmpty()) {
            status->setStyleSheet(QStringLiteral("color:#FF3B30;"));
        } else if (addon.active) {
            status->setStyleSheet(QStringLiteral("color:#35C759;"));
        } else {
            status->setStyleSheet(QStringLiteral("color:#8A8D96;"));
        }
        text_layout->addWidget(status);
        if (!addon.description.isEmpty() && addon.error.isEmpty()) {
            auto* description = new QLabel(addon.description, row);
            description->setObjectName(QStringLiteral("rowSub"));
            description->setWordWrap(true);
            text_layout->addWidget(description);
        }
        row_layout->addLayout(text_layout, 1);

        auto* actions = new QVBoxLayout();
        actions->setSpacing(4);
        auto* enable = new QCheckBox(QStringLiteral("启用"), row);
        enable->setObjectName(QStringLiteral("addonEnabled_") + addon.id);
        enable->setAccessibleName(QStringLiteral("启用组件 ") + addon.name);
        {
            const QSignalBlocker blocker(enable);
            enable->setChecked(addon.enabled);
        }
        const bool installable = !addon.id.isEmpty() &&
                                 addon.api_version == fennec::addon::kApiVersion;
        enable->setEnabled(installable);
        connect(enable, &QCheckBox::toggled, this, [this, addon, enable](bool checked) {
            QString error;
            if (!addons_->setEnabled(addon.id, checked, &error)) {
                const QSignalBlocker blocker(enable);
                enable->setChecked(!checked);
                QMessageBox::warning(this, QStringLiteral("附加组件"),
                                     error.isEmpty() ? QStringLiteral("组件切换失败") : error);
            }
        });
        actions->addWidget(enable);

        auto* buttons = new QHBoxLayout();
        buttons->setSpacing(4);
        auto* config = new QPushButton(QStringLiteral("配置…"), row);
        config->setObjectName(QStringLiteral("addonConfig_") + addon.id);
        config->setAccessibleName(QStringLiteral("配置组件 ") + addon.name);
        config->setCursor(Qt::PointingHandCursor);
        config->setEnabled(installable);
        connect(config, &QPushButton::clicked, this, [this, addon]() {
            QString error;
            QWidget* page = addons_->createSettingsWidget(addon.id, nullptr, &error);
            if (page == nullptr) {
                QMessageBox::warning(this, QStringLiteral("附加组件"),
                                     error.isEmpty() ? QStringLiteral("无法打开配置")
                                                     : error);
                return;
            }
            QDialog dialog(this);
            dialog.setObjectName(QStringLiteral("addonSettingsDialog_") + addon.id);
            dialog.setWindowTitle(QStringLiteral("%1 设置").arg(addon.name));
            dialog.setStyleSheet(window() != nullptr ? window()->styleSheet() : QString());
            auto* layout = new QVBoxLayout(&dialog);
            layout->setContentsMargins(10, 10, 10, 10);
            auto* scroll = new QScrollArea(&dialog);
            scroll->setObjectName(QStringLiteral("addonSettingsScroll"));
            scroll->setWidgetResizable(true);
            scroll->setFrameShape(QFrame::NoFrame);
            scroll->setWidget(page);
            layout->addWidget(scroll, 1);
            auto* buttons_box = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
            if (auto* close = buttons_box->button(QDialogButtonBox::Close)) {
                close->setText(QStringLiteral("关闭"));
            }
            connect(buttons_box, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
            layout->addWidget(buttons_box);
            dialog.resize(780, 780);
            dialog.exec();
            refreshAddons();
        });
        buttons->addWidget(config);

        if (addon.has_surface) {
            auto* show = new QPushButton(QStringLiteral("显示"), row);
            show->setObjectName(QStringLiteral("addonShow_") + addon.id);
            show->setAccessibleName(QStringLiteral("显示组件 ") + addon.name);
            show->setCursor(Qt::PointingHandCursor);
            show->setEnabled(addon.active);
            connect(show, &QPushButton::clicked, this, [this, addon]() {
                QString error;
                if (!addons_->showSurface(addon.id, &error)) {
                    QMessageBox::warning(this, QStringLiteral("附加组件"),
                                         error.isEmpty() ? QStringLiteral("无法显示组件")
                                                         : error);
                }
            });
            buttons->addWidget(show);
        }
        actions->addLayout(buttons);
        row_layout->addLayout(actions, 0);
        addon_rows_layout_->addWidget(row);
        if (i + 1 < descriptors.size()) {
            addon_rows_layout_->addWidget(makeDivider(parent));
        }
    }
}

void SettingsPage::notifyLanChanged() {
    if (lan_changed_) {
        lan_changed_();
    } else {
        refreshLan();
    }
}

void SettingsPage::refreshLan() {
    if (controller_ == nullptr) return;
    setSegmentedCurrent(mode_seg_, controller_->connectionMode());
    if (lan_server_check_ != nullptr && !lan_server_check_->hasFocus()) {
        const QSignalBlocker block(lan_server_check_);
        lan_server_check_->setChecked(controller_->lanServerEnabled());
    }
    if (lan_discovery_check_ != nullptr && !lan_discovery_check_->hasFocus()) {
        const QSignalBlocker block(lan_discovery_check_);
        lan_discovery_check_->setChecked(controller_->lanDiscoveryEnabled());
    }
    if (lan_port_spin_ != nullptr && !lan_port_spin_->hasFocus()) {
        const QSignalBlocker block(lan_port_spin_);
        lan_port_spin_->setValue(controller_->lanConfiguredPort());
    }
    if (pair_code_edit_ != nullptr && !pair_code_edit_->hasFocus()) {
        pair_code_edit_->setText(controller_->lanPairCode());
    }
    if (lan_paired_list_ == nullptr) return;
    QString selected;
    if (auto* current = lan_paired_list_->currentItem()) {
        selected = current->data(Qt::UserRole).toString();
    }
    {
        const QSignalBlocker block(lan_paired_list_);
        lan_paired_list_->clear();
        for (const auto& device : controller_->lanPairedDevices()) {
            auto* item = new QListWidgetItem(
                QStringLiteral("%1（%2）")
                    .arg(device.name.isEmpty() ? QStringLiteral("未知设备") : device.name,
                         device.device_id.left(8)),
                lan_paired_list_);
            item->setData(Qt::UserRole, device.device_id);
            if (!device.last_seen_at) {
                item->setToolTip(QStringLiteral("尚未连接"));
            } else {
                item->setToolTip(
                    QStringLiteral("最近连接: %1")
                        .arg(QDateTime::fromMSecsSinceEpoch(device.last_seen_at)
                                 .toString(QStringLiteral("yyyy-MM-dd HH:mm"))));
            }
            if (device.device_id == selected) lan_paired_list_->setCurrentItem(item);
        }
    }
    if (lan_remove_button_ != nullptr) {
        lan_remove_button_->setEnabled(lan_paired_list_->currentItem() != nullptr);
    }
}

}  // namespace fennec::ui