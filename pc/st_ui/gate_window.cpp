#include "gate_window.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStyle>
#include <QTableWidget>
#include <QVBoxLayout>

#include <cstdio>
#include <algorithm>

#include "st/host/app_controller.h"
#include "st/platform/audio_endpoints.h"

namespace st::ui {
namespace {

constexpr int kTitleHeight = 40;
constexpr int kRailWidth = 200;
constexpr int kRailCollapsedWidth = 64;
constexpr int kResizeBorder = 8;
constexpr int kWinBtnWidth = 46;

const char kQss[] = R"(
#gateRoot, #titlebar { background:#F3F3F3; }
#appTitle { font-size:13px; color:#1A1A1A; font-weight:600; }
QListWidget#navList { background:#FBFBFB; border:none; border-right:1px solid #E8E8E8; outline:0; }
QListWidget#navList::item { height:40px; padding-left:18px; color:#444444;
                            font-size:13px; border-left:3px solid transparent; }
QListWidget#navList::item:selected { background:#EAF2FB; color:#0067C0;
                                     border-left:3px solid #0067C0; }
QListWidget#navList::item:hover { background:#EFEFEF; }
QFrame#card { background:#FFFFFF; border:1px solid #E5E5E5; border-radius:8px; }
QPushButton#accent { background:#0067C0; color:#FFFFFF; border:none; border-radius:4px;
                     padding:8px 18px; font-size:13px; }
QPushButton#accent:hover { background:#1974C6; }
QPushButton#accent:disabled { background:#B0CBDD; }
QPushButton#secondary { background:#FFFFFF; color:#1A1A1A; border:1px solid #D0D0D0;
                        border-radius:4px; padding:8px 18px; font-size:13px; }
QPushButton#secondary:disabled { color:#9A9A9A; }
QPushButton#winbtn, QPushButton#closebtn { background:transparent; border:none; color:#444444;
                                           font-size:12px; }
QPushButton#winbtn:hover { background:#E5E5E5; }
QPushButton#closebtn:hover { background:#C42B1C; color:#FFFFFF; }
#pageTitle { font-size:18px; font-weight:600; color:#1A1A1A; }
#muted { color:#8A8A8A; font-size:12px; }
QLabel#statusLabel { color:#0F7B0F; font-size:13px; font-weight:600; }
QTableWidget { background:#FFFFFF; border:1px solid #E5E5E5; gridline-color:#EEEEEE; }
QHeaderView::section { background:#FAFAFA; border:none; border-bottom:1px solid #E5E5E5;
                       padding:6px; color:#555555; }
)";

short signed_low(LPARAM v) { return static_cast<short>(LOWORD(v)); }
short signed_high(LPARAM v) { return static_cast<short>(HIWORD(v)); }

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

QWidget* makePage(const QString& title, int index, GateWindow* owner) {
    auto* page = new QWidget(owner);
    page->setObjectName(QStringLiteral("page-%1").arg(index));
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(24, 20, 24, 20);
    layout->setSpacing(12);

    auto* heading = new QLabel(title, page);
    heading->setObjectName("pageTitle");
    heading->setAccessibleName(title);
    layout->addWidget(heading);
    return page;
}

}  // namespace

GateWindow::GateWindow(st::host::AppController* controller, QWidget* parent)
    : QWidget(parent), controller_(controller) {
    setObjectName("gateRoot");
    setWindowTitle(controller_ != nullptr ? QStringLiteral("SimpleTouch Agent")
                                          : QStringLiteral("SimpleTouch Agent — Phase-0 Gate"));
    setWindowIcon(style()->standardIcon(QStyle::SP_ComputerIcon));
    resize(1100, 720);
    setMinimumSize(900, 600);
    setStyleSheet(QString::fromLatin1(kQss));
    buildUi();
    buildTray();
    if (controller_ != nullptr) {
        wireController();
        appendLog(QStringLiteral("Agent 启动"), QStringLiteral("OK"));
    } else {
        appendLog(QStringLiteral("Gate 启动"), QStringLiteral("OK"));
    }
}

bool GateWindow::trayAvailable() const {
    return QSystemTrayIcon::isSystemTrayAvailable();
}

bool GateWindow::nativeEvent(const QByteArray& eventType, void* message, qintptr* result) {
    if (eventType != "windows_generic_MSG") return QWidget::nativeEvent(eventType, message, result);
    auto* msg = static_cast<MSG*>(message);
    switch (msg->message) {
        case WM_NCCALCSIZE: {
            if (msg->wParam != TRUE) break;
            auto* rc = reinterpret_cast<RECT*>(msg->lParam);
            if (IsZoomed(msg->hwnd)) {
                const int fx = GetSystemMetrics(SM_CXFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
                const int fy = GetSystemMetrics(SM_CYFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
                rc->left += fx;
                rc->top += fy;
                rc->right -= fx;
                rc->bottom -= fy;
            }
            *result = 0;
            return true;
        }
        case WM_NCHITTEST: {
            RECT rc{};
            GetWindowRect(msg->hwnd, &rc);
            const int gx = signed_low(msg->lParam) - rc.left;
            const int gy = signed_high(msg->lParam) - rc.top;
            const int w = static_cast<int>(rc.right - rc.left);
            const int h = static_cast<int>(rc.bottom - rc.top);
            const qreal dpr = devicePixelRatioF() > 0.0 ? devicePixelRatioF() : 1.0;
            const int border = static_cast<int>(kResizeBorder * dpr);
            if (!IsZoomed(msg->hwnd)) {
                if (gx <= border && gy <= border) { *result = HTTOPLEFT; return true; }
                if (gx >= w - border && gy <= border) { *result = HTTOPRIGHT; return true; }
                if (gx <= border && gy >= h - border) { *result = HTBOTTOMLEFT; return true; }
                if (gx >= w - border && gy >= h - border) { *result = HTBOTTOMRIGHT; return true; }
                if (gx <= border) { *result = HTLEFT; return true; }
                if (gx >= w - border) { *result = HTRIGHT; return true; }
                if (gy <= border) { *result = HTTOP; return true; }
                if (gy >= h - border) { *result = HTBOTTOM; return true; }
            }
            const int title_h = static_cast<int>(kTitleHeight * dpr);
            const int buttons_w = static_cast<int>(kWinBtnWidth * 3 * dpr);
            if (gy >= 0 && gy < title_h) {
                if (gx > 140 && gx < w - buttons_w) {
                    *result = HTCAPTION;
                    return true;
                }
                *result = HTCLIENT;
                return true;
            }
            *result = HTCLIENT;
            return true;
        }
        default:
            break;
    }
    return QWidget::nativeEvent(eventType, message, result);
}

void GateWindow::buildUi() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* titlebar = new QWidget(this);
    titlebar->setObjectName("titlebar");
    titlebar->setFixedHeight(kTitleHeight);
    auto* title_layout = new QHBoxLayout(titlebar);
    title_layout->setContentsMargins(8, 0, 0, 0);
    title_layout->setSpacing(6);

    collapseButton_ = new QPushButton(QStringLiteral("≡ SimpleTouch"), titlebar);
    collapseButton_->setObjectName("winbtn");
    collapseButton_->setAccessibleName(QStringLiteral("折叠导航"));
    collapseButton_->setCursor(Qt::PointingHandCursor);
    collapseButton_->setFixedSize(120, kTitleHeight);
    connect(collapseButton_, &QPushButton::clicked, this, &GateWindow::toggleRail);
    title_layout->addWidget(collapseButton_);

    auto* app_title = new QLabel(QStringLiteral("SimpleTouch Agent"), titlebar);
    app_title->setObjectName("appTitle");
    app_title->setAccessibleName(QStringLiteral("SimpleTouch Agent"));
    title_layout->addWidget(app_title);
    title_layout->addStretch();

    const QString glyphs[3] = {QStringLiteral("─"), QStringLiteral("□"), QStringLiteral("✕")};
    const QString names[3] = {QStringLiteral("minButton"), QStringLiteral("maxButton"),
                              QStringLiteral("closeButton")};
    const QString accessible[3] = {QStringLiteral("最小化"), QStringLiteral("最大化"),
                                   QStringLiteral("关闭")};
    for (int i = 0; i < 3; ++i) {
        auto* button = new QPushButton(glyphs[i], titlebar);
        button->setObjectName(i == 2 ? QStringLiteral("closebtn") : QStringLiteral("winbtn"));
        button->setAccessibleName(accessible[i]);
        button->setProperty("automationId", names[i]);
        button->setFixedSize(kWinBtnWidth, kTitleHeight);
        if (i == 0) connect(button, &QPushButton::clicked, this, &QWidget::showMinimized);
        if (i == 1) {
            connect(button, &QPushButton::clicked, this, [this]() {
                setWindowState(windowState() ^ Qt::WindowMaximized);
            });
        }
        if (i == 2) connect(button, &QPushButton::clicked, qApp, &QCoreApplication::quit);
        title_layout->addWidget(button);
    }
    root->addWidget(titlebar);

    auto* body = new QHBoxLayout();
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);

    nav_ = new QListWidget(this);
    nav_->setObjectName(QStringLiteral("navList"));
    nav_->setAccessibleName(QStringLiteral("页面导航"));
    nav_->setFixedWidth(kRailWidth);
    nav_->setFrameShape(QFrame::NoFrame);
    nav_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    nav_->setSelectionMode(QAbstractItemView::SingleSelection);
    const QStringList labels = {QStringLiteral("连接"), QStringLiteral("设置"),
                                QStringLiteral("文件"), QStringLiteral("剪贴板"),
                                QStringLiteral("日志"), QStringLiteral("后续功能")};
    for (const auto& label : labels) {
        auto* item = new QListWidgetItem(label, nav_);
        item->setSizeHint(QSize(0, 40));
        item->setData(Qt::AccessibleTextRole, label);
    }
    nav_->setCurrentRow(0);
    body->addWidget(nav_);

    stack_ = new QStackedWidget(this);
    stack_->setObjectName(QStringLiteral("pageStack"));

    // 0: Connection
    {
        auto* page = makePage(QStringLiteral("连接"), 0, this);
        auto* layout = qobject_cast<QVBoxLayout*>(page->layout());
        auto* card = new QFrame(page);
        card->setObjectName("card");
        auto* cl = new QVBoxLayout(card);
        cl->setContentsMargins(16, 14, 16, 14);
        cl->setSpacing(10);

        statusLabel_ = new QLabel(QStringLiteral("未连接"), card);
        statusLabel_->setObjectName(QStringLiteral("statusLabel"));
        statusLabel_->setAccessibleName(QStringLiteral("连接状态: 未连接"));
        cl->addWidget(statusLabel_);

        auto* row = new QHBoxLayout();
        startButton_ = new QPushButton(QStringLiteral("启动连接"), card);
        startButton_->setObjectName(QStringLiteral("startButton"));
        startButton_->setAccessibleName(QStringLiteral("启动连接"));
        stopButton_ = new QPushButton(QStringLiteral("断开"), card);
        stopButton_->setObjectName(QStringLiteral("stopButton"));
        stopButton_->setAccessibleName(QStringLiteral("断开"));
        stopButton_->setEnabled(false);
        row->addWidget(startButton_);
        row->addWidget(stopButton_);
        row->addStretch();
        cl->addLayout(row);
        connect(startButton_, &QPushButton::clicked, this, &GateWindow::onStartClicked);
        connect(stopButton_, &QPushButton::clicked, this, &GateWindow::onStopClicked);

        if (controller_ != nullptr) {
            auto* device_row = new QHBoxLayout();
            auto* device_label = new QLabel(QStringLiteral("目标设备"), card);
            deviceEdit_ = new QLineEdit(controller_->settings().device_name, card);
            deviceEdit_->setObjectName(QStringLiteral("deviceEdit"));
            deviceEdit_->setAccessibleName(QStringLiteral("目标设备"));
            deviceEdit_->setPlaceholderText(QStringLiteral("已配对蓝牙设备名"));
            device_row->addWidget(device_label);
            device_row->addWidget(deviceEdit_, 1);
            cl->addLayout(device_row);

            auto* address_row = new QHBoxLayout();
            auto* address_label = new QLabel(QStringLiteral("蓝牙地址"), card);
            addressEdit_ = new QLineEdit(controller_->settings().address, card);
            addressEdit_->setObjectName(QStringLiteral("addressEdit"));
            addressEdit_->setAccessibleName(QStringLiteral("蓝牙地址"));
            addressEdit_->setPlaceholderText(QStringLiteral("留空=按名称发现（可填 AA:BB:…）"));
            address_row->addWidget(address_label);
            address_row->addWidget(addressEdit_, 1);
            cl->addLayout(address_row);

            auto* retry_row = new QHBoxLayout();
            auto* retry_label = new QLabel(QStringLiteral("断线重连"), card);
            reconnectSpin_ = new QSpinBox(card);
            reconnectSpin_->setObjectName(QStringLiteral("reconnectSpin"));
            reconnectSpin_->setAccessibleName(QStringLiteral("断线重连次数"));
            reconnectSpin_->setRange(0, 1000);
            reconnectSpin_->setValue(controller_->settings().reconnect_retries);
            reconnectSpin_->setSuffix(QStringLiteral(" 次"));
            retry_row->addWidget(retry_label);
            retry_row->addWidget(reconnectSpin_);
            retry_row->addStretch();
            cl->addLayout(retry_row);

            transportLabel_ = new QLabel(QStringLiteral("传输: 未连接"), card);
            transportLabel_->setObjectName(QStringLiteral("transportLabel"));
            transportLabel_->setAccessibleName(QStringLiteral("当前传输"));
            cl->addWidget(transportLabel_);

            lanStatusLabel_ = new QLabel(QStringLiteral("局域网: 未启动"), card);
            lanStatusLabel_->setObjectName(QStringLiteral("lanStatusLabel"));
            lanStatusLabel_->setAccessibleName(QStringLiteral("局域网状态"));
            lanStatusLabel_->setWordWrap(true);
            cl->addWidget(lanStatusLabel_);

            lanAddressLabel_ = new QLabel(QString(), card);
            lanAddressLabel_->setObjectName(QStringLiteral("lanAddressLabel"));
            lanAddressLabel_->setAccessibleName(QStringLiteral("局域网地址"));
            lanAddressLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
            lanAddressLabel_->setWordWrap(true);
            cl->addWidget(lanAddressLabel_);
        } else {
            auto* transport = new QComboBox(card);
            transport->setObjectName(QStringLiteral("transportCombo"));
            transport->setAccessibleName(QStringLiteral("连接方式"));
            transport->addItems({QStringLiteral("自动（优先局域网）"),
                                 QStringLiteral("仅蓝牙"), QStringLiteral("仅局域网")});
            cl->addWidget(transport);

            auto* lan = new QCheckBox(QStringLiteral("启用局域网直连"), card);
            lan->setObjectName(QStringLiteral("lanCheck"));
            lan->setAccessibleName(QStringLiteral("启用局域网直连"));
            lan->setChecked(true);
            cl->addWidget(lan);
        }

        logTable_ = new QTableWidget(0, 3, card);
        logTable_->setObjectName(QStringLiteral("logTable"));
        logTable_->setAccessibleName(QStringLiteral("运行日志"));
        logTable_->setHorizontalHeaderLabels({QStringLiteral("时间"), QStringLiteral("事件"),
                                              QStringLiteral("结果")});
        logTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
        logTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        logTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
        logTable_->verticalHeader()->setVisible(false);
        logTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        logTable_->setSelectionMode(QAbstractItemView::SingleSelection);
        logTable_->setMinimumHeight(180);
        cl->addWidget(logTable_);

        const QString build_text = controller_ != nullptr
                                       ? QStringLiteral("Qt Agent · M3 LAN")
                                       : QStringLiteral("Phase-0 Gate OK");
        auto* build = new QLabel(build_text, card);
        build->setObjectName(QStringLiteral("buildLabel"));
        build->setAccessibleName(build_text);
        cl->addWidget(build);
        if (controller_ != nullptr) {
            gamepadLabel_ = new QLabel(
                controller_->gamepadAvailable() ? QStringLiteral("手柄: ViGEm 就绪")
                                                : QStringLiteral("手柄: 不可用（未装 ViGEmBus）"),
                card);
            gamepadLabel_->setObjectName(QStringLiteral("gamepadLabel"));
            gamepadLabel_->setAccessibleName(gamepadLabel_->text());
            cl->addWidget(gamepadLabel_);
            clipboardLabel_ = new QLabel(QStringLiteral("剪贴板: 启动中"), card);
            clipboardLabel_->setObjectName(QStringLiteral("clipboardLabel"));
            clipboardLabel_->setAccessibleName(QStringLiteral("剪贴板: 启动中"));
            cl->addWidget(clipboardLabel_);
        }
        layout->addWidget(card);
        layout->addStretch();
        stack_->addWidget(page);
    }

    // 1: Settings
    {
        auto* page = makePage(QStringLiteral("设置"), 1, this);
        auto* scroll = new QScrollArea(page);
        scroll->setObjectName(QStringLiteral("settingsScroll"));
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        auto* content = new QWidget(scroll);
        auto* layout = new QVBoxLayout(content);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(12);
        scroll->setWidget(content);
        qobject_cast<QVBoxLayout*>(page->layout())->addWidget(scroll, 1);
        auto* card = new QFrame(content);
        card->setObjectName("card");
        auto* cl = new QVBoxLayout(card);
        sensitivity_ = new QSlider(Qt::Horizontal, card);
        sensitivity_->setObjectName(QStringLiteral("sensitivitySlider"));
        sensitivity_->setAccessibleName(QStringLiteral("指针灵敏度"));
        sensitivity_->setRange(10, 300);
        sensitivity_->setValue(controller_ != nullptr
                                   ? static_cast<int>(controller_->settings().move_scale * 100.0)
                                   : 100);
        cl->addWidget(new QLabel(QStringLiteral("指针灵敏度"), card));
        cl->addWidget(sensitivity_);
        if (controller_ != nullptr) {
            connect(sensitivity_, &QSlider::valueChanged, this, [this](int value) {
                controller_->setMoveScale(static_cast<double>(value) / 100.0);
            });
            auto* config = new QLabel(
                QStringLiteral("配置目录: %1").arg(QDir::toNativeSeparators(
                    controller_->configDir())),
                card);
            config->setObjectName(QStringLiteral("configDirLabel"));
            config->setAccessibleName(QStringLiteral("配置目录"));
            config->setWordWrap(true);
            cl->addWidget(config);
            auto* open_config = new QPushButton(QStringLiteral("打开配置文件夹"), card);
            open_config->setObjectName(QStringLiteral("settingsOpenConfigButton"));
            open_config->setAccessibleName(QStringLiteral("打开配置文件夹"));
            connect(open_config, &QPushButton::clicked, this,
                    [this]() { controller_->openConfigFolder(); });
            cl->addWidget(open_config);
            auto* caps = new QLabel(
                QStringLiteral("已加载热键预设: %1 · 手柄: %2")
                    .arg(controller_->hotkeyCount())
                    .arg(controller_->gamepadAvailable() ? QStringLiteral("可用")
                                                         : QStringLiteral("不可用")),
                card);
            caps->setObjectName(QStringLiteral("capabilityLabel"));
            caps->setAccessibleName(QStringLiteral("能力概览"));
            cl->addWidget(caps);
        } else {
            auto* sound = new QCheckBox(QStringLiteral("触发音效"), card);
            sound->setObjectName(QStringLiteral("soundCheck"));
            sound->setAccessibleName(QStringLiteral("触发音效"));
            sound->setChecked(true);
            cl->addWidget(sound);
            auto* bitrate = new QComboBox(card);
            bitrate->setObjectName(QStringLiteral("audioBitrateCombo"));
            bitrate->setAccessibleName(QStringLiteral("音频码率"));
            bitrate->addItems({QStringLiteral("96 kbps"), QStringLiteral("128 kbps"),
                               QStringLiteral("192 kbps"), QStringLiteral("256 kbps")});
            bitrate->setCurrentIndex(1);
            cl->addWidget(new QLabel(QStringLiteral("音频码率"), card));
            cl->addWidget(bitrate);
        }
        layout->addWidget(card);

        if (controller_ != nullptr) {
            auto* audio_card = new QFrame(page);
            audio_card->setObjectName("card");
            auto* audio_layout = new QVBoxLayout(audio_card);
            audio_layout->setContentsMargins(16, 14, 16, 14);
            audio_layout->setSpacing(8);
            auto* audio_title = new QLabel(QStringLiteral("音频（M5）"), audio_card);
            audio_title->setObjectName("pageTitle");
            audio_layout->addWidget(audio_title);
            auto* audio_status = new QLabel(
                QStringLiteral("AAC 编码器: %1 · 当前驱动输出: %2")
                    .arg(controller_->audioAvailable()
                             ? QStringLiteral("可用")
                             : QStringLiteral("不可用（AUDIO caps 关闭）"))
                    .arg(controller_->audioActiveVirtualName().isEmpty()
                             ? QStringLiteral("未接管")
                             : controller_->audioActiveVirtualName()),
                audio_card);
            audio_status->setObjectName(QStringLiteral("audioStatusLabel"));
            audio_status->setAccessibleName(QStringLiteral("音频状态"));
            audio_status->setWordWrap(true);
            audio_layout->addWidget(audio_status);

            auto* audio_mode = new QComboBox(audio_card);
            audio_mode->setObjectName(QStringLiteral("audioModeCombo"));
            audio_mode->setAccessibleName(QStringLiteral("音频输出模式"));
            audio_mode->addItem(QStringLiteral("镜像模式 · PC 与手机同时出声"));
            audio_mode->addItem(QStringLiteral("驱动模式 · 手机成为 PC 声卡"));
            audio_mode->setCurrentIndex(
                controller_->audioOutputMode() == QStringLiteral("driver") ? 1 : 0);
            audio_layout->addWidget(new QLabel(QStringLiteral("音频输出模式"), audio_card));
            audio_layout->addWidget(audio_mode);

            auto* audio_bitrate = new QComboBox(audio_card);
            audio_bitrate->setObjectName(QStringLiteral("audioBitrateCombo"));
            audio_bitrate->setAccessibleName(QStringLiteral("音频码率"));
            for (const int kbps : {96, 128, 192, 256}) {
                audio_bitrate->addItem(QStringLiteral("%1 kbps").arg(kbps), kbps);
            }
            {
                const QSignalBlocker blocker(audio_bitrate);
                int bitrate_index = audio_bitrate->findData(controller_->audioBitrateKbps());
                if (bitrate_index < 0) bitrate_index = 0;
                audio_bitrate->setCurrentIndex(bitrate_index);
            }
            audio_layout->addWidget(new QLabel(QStringLiteral("音频码率"), audio_card));
            audio_layout->addWidget(audio_bitrate);

            auto* virtual_combo = new QComboBox(audio_card);
            virtual_combo->setObjectName(QStringLiteral("audioVirtualCombo"));
            virtual_combo->setAccessibleName(QStringLiteral("虚拟声卡"));
            virtual_combo->addItem(QStringLiteral("自动选择（第一个虚拟声卡）"), QString());
            const auto render_endpoints = st::platform::listRenderEndpoints();
            const QString preferred = controller_->audioVirtualDevice();
            int selected_virtual = 0;
            for (const auto& endpoint : render_endpoints) {
                const QString label =
                    QStringLiteral("%1%2")
                        .arg(endpoint.suspected_virtual ? QStringLiteral("[虚拟] ")
                                                        : QString())
                        .arg(endpoint.displayName());
                virtual_combo->addItem(label, endpoint.id);
                const int index = virtual_combo->count() - 1;
                if (!preferred.isEmpty() &&
                    (endpoint.id.compare(preferred, Qt::CaseInsensitive) == 0 ||
                     endpoint.friendly_name.contains(preferred, Qt::CaseInsensitive) ||
                     endpoint.interface_name.contains(preferred, Qt::CaseInsensitive))) {
                    selected_virtual = index;
                }
            }
            {
                const QSignalBlocker blocker(virtual_combo);
                virtual_combo->setCurrentIndex(selected_virtual);
            }
            audio_layout->addWidget(
                new QLabel(QStringLiteral("驱动模式虚拟声卡（VB-CABLE / VAC）"), audio_card));
            audio_layout->addWidget(virtual_combo);
            auto* audio_hint = new QLabel(
                QStringLiteral("镜像模式直接采集默认输出；驱动模式切默认输出到虚拟声卡并采集，"
                               "停止音频/断线时自动还原。文件互传期间自动挂起。"),
                audio_card);
            audio_hint->setWordWrap(true);
            audio_layout->addWidget(audio_hint);
            connect(audio_bitrate, qOverload<int>(&QComboBox::currentIndexChanged), this,
                    [this, audio_bitrate](int index) {
                        controller_->setAudioBitrate(audio_bitrate->itemData(index).toInt());
                    });
            connect(audio_mode, qOverload<int>(&QComboBox::currentIndexChanged), this,
                    [this](int index) {
                        controller_->setAudioOutputMode(index == 1
                                                            ? QStringLiteral("driver")
                                                            : QStringLiteral("mirror"));
                    });
            connect(virtual_combo, qOverload<int>(&QComboBox::currentIndexChanged), this,
                    [this, virtual_combo](int index) {
                        controller_->setAudioVirtualDevice(
                            virtual_combo->itemData(index).toString());
                    });
            layout->addWidget(audio_card);
        }

        if (controller_ != nullptr) {
            auto* mic_card = new QFrame(page);
            mic_card->setObjectName("card");
            auto* mic_layout = new QVBoxLayout(mic_card);
            mic_layout->setContentsMargins(16, 14, 16, 14);
            mic_layout->setSpacing(8);
            auto* mic_title = new QLabel(QStringLiteral("麦克风输入（M5）"), mic_card);
            mic_title->setObjectName("pageTitle");
            mic_layout->addWidget(mic_title);
            auto* mic_status = new QLabel(
                QStringLiteral("AAC 解码器: %1 · 手机上行渲染: %2")
                    .arg(controller_->micAvailable() ? QStringLiteral("可用")
                                                      : QStringLiteral("不可用"))
                    .arg(controller_->micActiveRenderName().isEmpty()
                             ? QStringLiteral("未激活")
                             : controller_->micActiveRenderName()),
                mic_card);
            mic_status->setObjectName(QStringLiteral("micStatusLabel"));
            mic_status->setAccessibleName(QStringLiteral("麦克风状态"));
            mic_status->setWordWrap(true);
            mic_layout->addWidget(mic_status);

            auto* mic_auto = new QCheckBox(
                QStringLiteral("自动接管默认录音设备（应用直接收到手机麦克风）"), mic_card);
            mic_auto->setObjectName(QStringLiteral("micAutoCheck"));
            mic_auto->setAccessibleName(QStringLiteral("自动接管默认录音设备"));
            mic_auto->setChecked(controller_->micAutoTakeover());
            mic_layout->addWidget(mic_auto);

            auto* mic_render = new QComboBox(mic_card);
            mic_render->setObjectName(QStringLiteral("micRenderCombo"));
            mic_render->setAccessibleName(QStringLiteral("手机麦克风渲染端点"));
            mic_render->addItem(QStringLiteral("自动选择（第一个虚拟声卡）"), QString());
            const auto mic_render_endpoints = st::platform::listRenderEndpoints();
            for (const auto& endpoint : mic_render_endpoints) {
                const QString label =
                    QStringLiteral("%1%2")
                        .arg(endpoint.suspected_virtual ? QStringLiteral("[虚拟] ")
                                                        : QString())
                        .arg(endpoint.displayName());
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
            mic_layout->addWidget(
                new QLabel(QStringLiteral("渲染端点（写入 CABLE Input）"), mic_card));
            mic_layout->addWidget(mic_render);

            auto* mic_capture = new QComboBox(mic_card);
            mic_capture->setObjectName(QStringLiteral("micCaptureCombo"));
            mic_capture->setAccessibleName(QStringLiteral("配对录音端点"));
            mic_capture->addItem(QStringLiteral("自动按名称配对（CABLE Output）"), QString());
            for (const auto& endpoint : st::platform::listCaptureEndpoints()) {
                const QString label =
                    QStringLiteral("%1%2")
                        .arg(endpoint.suspected_virtual ? QStringLiteral("[虚拟] ")
                                                        : QString())
                        .arg(endpoint.displayName());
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
            mic_layout->addWidget(new QLabel(QStringLiteral("配对录音端点（CABLE Output）"),
                                             mic_card));
            mic_layout->addWidget(mic_capture);
            auto* mic_hint = new QLabel(
                QStringLiteral("手机「音频 → 开启麦克风」后，AAC 流经此服务解码并写入虚拟声卡；"
                               "会议软件选择 CABLE Output。与音频驱动模式同用一张声卡时会被拒绝。"),
                mic_card);
            mic_hint->setWordWrap(true);
            mic_layout->addWidget(mic_hint);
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
            layout->addWidget(mic_card);
        }

        if (controller_ != nullptr) {
            auto* lan_card = new QFrame(page);
            lan_card->setObjectName("card");
            auto* ll = new QVBoxLayout(lan_card);
            ll->setContentsMargins(16, 14, 16, 14);
            ll->setSpacing(8);
            auto* lan_title = new QLabel(QStringLiteral("局域网直连（M3）"), lan_card);
            lan_title->setObjectName("pageTitle");
            ll->addWidget(lan_title);

            auto* mode_row = new QHBoxLayout();
            mode_row->addWidget(new QLabel(QStringLiteral("连接方式"), lan_card));
            modeCombo_ = new QComboBox(lan_card);
            modeCombo_->setObjectName(QStringLiteral("modeCombo"));
            modeCombo_->setAccessibleName(QStringLiteral("连接方式"));
            modeCombo_->addItem(QStringLiteral("自动（优先局域网）"), QStringLiteral("auto"));
            modeCombo_->addItem(QStringLiteral("仅蓝牙"), QStringLiteral("bt"));
            modeCombo_->addItem(QStringLiteral("仅局域网"), QStringLiteral("lan"));
            const int mode_index = modeCombo_->findData(controller_->connectionMode());
            modeCombo_->setCurrentIndex(mode_index >= 0 ? mode_index : 0);
            mode_row->addWidget(modeCombo_, 1);
            ll->addLayout(mode_row);
            connect(modeCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this,
                    [this](int index) {
                        const QString mode = modeCombo_->itemData(index).toString();
                        controller_->setConnectionMode(mode);
                        appendLog(QStringLiteral("连接方式"),
                                  QStringLiteral("%1（下次启动生效）").arg(mode));
                        refreshLanUi();
                    });

            auto* checks = new QHBoxLayout();
            lanServerCheck_ = new QCheckBox(QStringLiteral("启用局域网服务"), lan_card);
            lanServerCheck_->setObjectName(QStringLiteral("lanServerCheck"));
            lanServerCheck_->setAccessibleName(QStringLiteral("启用局域网服务"));
            lanServerCheck_->setChecked(controller_->lanServerEnabled());
            lanDiscoveryCheck_ = new QCheckBox(QStringLiteral("允许被附近设备发现"), lan_card);
            lanDiscoveryCheck_->setObjectName(QStringLiteral("lanDiscoveryCheck"));
            lanDiscoveryCheck_->setAccessibleName(QStringLiteral("允许被附近设备发现"));
            lanDiscoveryCheck_->setChecked(controller_->lanDiscoveryEnabled());
            checks->addWidget(lanServerCheck_);
            checks->addWidget(lanDiscoveryCheck_);
            checks->addStretch();
            ll->addLayout(checks);
            connect(lanServerCheck_, &QCheckBox::toggled, this, [this](bool enabled) {
                controller_->setLanServerEnabled(enabled);
                refreshLanUi();
            });
            connect(lanDiscoveryCheck_, &QCheckBox::toggled, this, [this](bool enabled) {
                controller_->setLanDiscoveryEnabled(enabled);
                refreshLanUi();
            });

            auto* port_row = new QHBoxLayout();
            port_row->addWidget(new QLabel(QStringLiteral("TCP 端口"), lan_card));
            lanPortSpin_ = new QSpinBox(lan_card);
            lanPortSpin_->setObjectName(QStringLiteral("lanPortSpin"));
            lanPortSpin_->setAccessibleName(QStringLiteral("局域网 TCP 端口"));
            lanPortSpin_->setRange(1, 65535);
            lanPortSpin_->setValue(controller_->lanConfiguredPort());
            port_row->addWidget(lanPortSpin_);
            port_row->addStretch();
            ll->addLayout(port_row);
            connect(lanPortSpin_, qOverload<int>(&QSpinBox::valueChanged), this, [this](int port) {
                if (!controller_->setLanPort(port)) {
                    appendLog(QStringLiteral("局域网端口"), QStringLiteral("无效: %1").arg(port));
                }
                refreshLanUi();
            });

            auto* code_row = new QHBoxLayout();
            code_row->addWidget(new QLabel(QStringLiteral("配对码"), lan_card));
            pairCodeEdit_ = new QLineEdit(controller_->lanPairCode(), lan_card);
            pairCodeEdit_->setObjectName(QStringLiteral("pairCodeEdit"));
            pairCodeEdit_->setAccessibleName(QStringLiteral("局域网配对码"));
            pairCodeEdit_->setMaxLength(32);
            code_row->addWidget(pairCodeEdit_, 1);
            pairGenerateButton_ = new QPushButton(QStringLiteral("随机生成"), lan_card);
            pairGenerateButton_->setObjectName(QStringLiteral("secondary"));
            pairGenerateButton_->setAccessibleName(QStringLiteral("随机生成配对码"));
            code_row->addWidget(pairGenerateButton_);
            ll->addLayout(code_row);
            connect(pairCodeEdit_, &QLineEdit::editingFinished, this, [this]() {
                QString error;
                if (!controller_->setLanPairCode(pairCodeEdit_->text(), &error)) {
                    appendLog(QStringLiteral("配对码"), error);
                    pairCodeEdit_->setText(controller_->lanPairCode());
                } else {
                    appendLog(QStringLiteral("配对码"), QStringLiteral("已保存"));
                }
                refreshLanUi();
            });
            connect(pairGenerateButton_, &QPushButton::clicked, this, [this]() {
                const QString code = controller_->regenerateLanPairCode();
                pairCodeEdit_->setText(code);
                appendLog(QStringLiteral("配对码"), QStringLiteral("已随机生成"));
                refreshLanUi();
            });

            ll->addWidget(new QLabel(QStringLiteral("已配对设备（最多 8 个）"), lan_card));
            lanPairedList_ = new QListWidget(lan_card);
            lanPairedList_->setObjectName(QStringLiteral("lanPairedList"));
            lanPairedList_->setAccessibleName(QStringLiteral("已配对局域网设备"));
            lanPairedList_->setMaximumHeight(96);
            ll->addWidget(lanPairedList_);
            auto* paired_buttons = new QHBoxLayout();
            lanRemoveButton_ = new QPushButton(QStringLiteral("移除所选设备"), lan_card);
            lanRemoveButton_->setObjectName(QStringLiteral("secondary"));
            lanRemoveButton_->setAccessibleName(QStringLiteral("移除所选局域网设备"));
            lanRemoveButton_->setEnabled(false);
            paired_buttons->addWidget(lanRemoveButton_);
            paired_buttons->addStretch();
            ll->addLayout(paired_buttons);
            connect(lanPairedList_, &QListWidget::itemSelectionChanged, this, [this]() {
                lanRemoveButton_->setEnabled(lanPairedList_->currentItem() != nullptr);
            });
            connect(lanRemoveButton_, &QPushButton::clicked, this, [this]() {
                auto* item = lanPairedList_->currentItem();
                if (item == nullptr) return;
                const QString id = item->data(Qt::UserRole).toString();
                controller_->removeLanPairedDevice(id);
                appendLog(QStringLiteral("移除局域网设备"), item->text());
                refreshLanUi();
            });
            layout->addWidget(lan_card);
        }
        layout->addStretch();
        stack_->addWidget(page);
    }

    // 2: Files
    {
        auto* page = makePage(QStringLiteral("文件"), 2, this);
        auto* scroll = new QScrollArea(page);
        scroll->setObjectName(QStringLiteral("filesScroll"));
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        auto* content = new QWidget(scroll);
        auto* layout = new QVBoxLayout(content);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(12);
        scroll->setWidget(content);
        qobject_cast<QVBoxLayout*>(page->layout())->addWidget(scroll, 1);

        auto* action_row = new QHBoxLayout();
        sendFileButton_ = new QPushButton(QStringLiteral("发送文件到手机…"), page);
        sendFileButton_->setObjectName(QStringLiteral("fileSendButton"));
        sendFileButton_->setAccessibleName(QStringLiteral("发送文件到手机"));
        cancelFileButton_ = new QPushButton(QStringLiteral("取消传输"), page);
        cancelFileButton_->setObjectName(QStringLiteral("fileCancelButton"));
        cancelFileButton_->setAccessibleName(QStringLiteral("取消传输"));
        cancelFileButton_->setEnabled(false);
        action_row->addWidget(sendFileButton_);
        action_row->addWidget(cancelFileButton_);
        action_row->addStretch();
        layout->addLayout(action_row);

        fileProgressLabel_ = new QLabel(QStringLiteral("当前没有传输任务"), page);
        fileProgressLabel_->setObjectName(QStringLiteral("fileProgressLabel"));
        fileProgressLabel_->setAccessibleName(QStringLiteral("文件传输状态"));
        fileProgressLabel_->setWordWrap(true);
        layout->addWidget(fileProgressLabel_);
        fileProgress_ = new QProgressBar(page);
        fileProgress_->setObjectName(QStringLiteral("fileProgressBar"));
        fileProgress_->setAccessibleName(QStringLiteral("文件传输进度"));
        fileProgress_->setRange(0, 100);
        fileProgress_->setValue(0);
        layout->addWidget(fileProgress_);

        auto* shared_card = new QFrame(page);
        shared_card->setObjectName("card");
        auto* shared_layout = new QVBoxLayout(shared_card);
        shared_layout->setContentsMargins(16, 12, 16, 12);
        shared_layout->setSpacing(6);
        auto* shared_title = new QLabel(QStringLiteral("共享文件夹"), shared_card);
        shared_title->setObjectName("pageTitle");
        shared_layout->addWidget(shared_title);
        auto* shared_hint = new QLabel(
            QStringLiteral("这些目录只保存在 PC；手机端可浏览、在 PC 打开、下载到手机、"
                           "预览图片/文本。最多 8 个。"),
            shared_card);
        shared_hint->setWordWrap(true);
        shared_layout->addWidget(shared_hint);
        sharedFolderTable_ = new QTableWidget(0, 3, shared_card);
        sharedFolderTable_->setObjectName(QStringLiteral("sharedFolderTable"));
        sharedFolderTable_->setAccessibleName(QStringLiteral("共享文件夹列表"));
        sharedFolderTable_->setHorizontalHeaderLabels(
            {QStringLiteral("名称"), QStringLiteral("路径"), QStringLiteral("状态")});
        sharedFolderTable_->horizontalHeader()->setSectionResizeMode(1,
                                                                     QHeaderView::Stretch);
        sharedFolderTable_->verticalHeader()->setVisible(false);
        sharedFolderTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
        sharedFolderTable_->setSelectionMode(QAbstractItemView::SingleSelection);
        sharedFolderTable_->setMinimumHeight(90);
        sharedFolderTable_->setMaximumHeight(126);
        shared_layout->addWidget(sharedFolderTable_);
        auto* folder_buttons = new QHBoxLayout();
        auto* add_folder = new QPushButton(QStringLiteral("添加文件夹…"), shared_card);
        add_folder->setObjectName(QStringLiteral("sharedFolderAddButton"));
        add_folder->setAccessibleName(QStringLiteral("添加共享文件夹"));
        auto* rename_folder = new QPushButton(QStringLiteral("重命名…"), shared_card);
        rename_folder->setObjectName(QStringLiteral("sharedFolderRenameButton"));
        rename_folder->setAccessibleName(QStringLiteral("重命名共享文件夹"));
        auto* remove_folder = new QPushButton(QStringLiteral("移除"), shared_card);
        remove_folder->setObjectName(QStringLiteral("sharedFolderRemoveButton"));
        remove_folder->setAccessibleName(QStringLiteral("移除共享文件夹"));
        auto* open_folder = new QPushButton(QStringLiteral("在资源管理器中打开"), shared_card);
        open_folder->setObjectName(QStringLiteral("sharedFolderOpenButton"));
        open_folder->setAccessibleName(QStringLiteral("打开共享文件夹"));
        auto* refresh_folders = new QPushButton(QStringLiteral("刷新"), shared_card);
        refresh_folders->setObjectName(QStringLiteral("sharedFolderRefreshButton"));
        refresh_folders->setAccessibleName(QStringLiteral("刷新共享文件夹"));
        folder_buttons->addWidget(add_folder);
        folder_buttons->addWidget(rename_folder);
        folder_buttons->addWidget(remove_folder);
        folder_buttons->addWidget(open_folder);
        folder_buttons->addWidget(refresh_folders);
        folder_buttons->addStretch();
        shared_layout->addLayout(folder_buttons);
        folderExecCheck_ = new QCheckBox(
            QStringLiteral("允许手机端打开可执行/脚本文件（风险：等同在 PC 上双击运行）"),
            shared_card);
        folderExecCheck_->setObjectName(QStringLiteral("folderExecCheck"));
        folderExecCheck_->setAccessibleName(QStringLiteral("允许打开可执行文件"));
        shared_layout->addWidget(folderExecCheck_);
        layout->addWidget(shared_card);

        auto* save_card = new QFrame(page);
        save_card->setObjectName("card");
        auto* save_layout = new QHBoxLayout(save_card);
        save_layout->setContentsMargins(16, 10, 16, 10);
        auto* save_label = new QLabel(QStringLiteral("接收保存目录"), save_card);
        fileSaveDirLabel_ = new QLabel(save_card);
        fileSaveDirLabel_->setObjectName(QStringLiteral("fileSaveDirLabel"));
        fileSaveDirLabel_->setAccessibleName(QStringLiteral("接收保存目录"));
        fileSaveDirLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
        auto* change_dir = new QPushButton(QStringLiteral("更改目录…"), save_card);
        change_dir->setObjectName(QStringLiteral("fileSaveDirButton"));
        change_dir->setAccessibleName(QStringLiteral("更改接收保存目录"));
        save_layout->addWidget(save_label);
        save_layout->addWidget(fileSaveDirLabel_, 1);
        save_layout->addWidget(change_dir);
        layout->addWidget(save_card);

        auto* history_card = new QFrame(page);
        history_card->setObjectName("card");
        auto* history_layout = new QVBoxLayout(history_card);
        history_layout->setContentsMargins(16, 12, 16, 12);
        history_layout->setSpacing(6);
        auto* history_title = new QLabel(QStringLiteral("互传历史"), history_card);
        history_title->setObjectName("pageTitle");
        history_layout->addWidget(history_title);
        fileHistoryTable_ = new QTableWidget(0, 5, history_card);
        fileHistoryTable_->setObjectName(QStringLiteral("fileHistoryTable"));
        fileHistoryTable_->setAccessibleName(QStringLiteral("文件互传历史"));
        fileHistoryTable_->setHorizontalHeaderLabels({QStringLiteral("时间"),
                                                      QStringLiteral("方向"),
                                                      QStringLiteral("文件"),
                                                      QStringLiteral("大小"),
                                                      QStringLiteral("结果")});
        fileHistoryTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
        fileHistoryTable_->horizontalHeader()->setSectionResizeMode(4,
                                                                     QHeaderView::Stretch);
        fileHistoryTable_->verticalHeader()->setVisible(false);
        fileHistoryTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        fileHistoryTable_->setMinimumHeight(160);
        history_layout->addWidget(fileHistoryTable_);
        layout->addWidget(history_card, 1);

        if (controller_ != nullptr) {
            connect(sendFileButton_, &QPushButton::clicked, this, [this]() {
                const QString path = QFileDialog::getOpenFileName(
                    this, QStringLiteral("发送文件到手机"));
                if (path.isEmpty()) return;
                QString error;
                controller_->sendFileToPhone(path, &error);
                if (!error.isEmpty()) {
                    QMessageBox::warning(this, QStringLiteral("发送文件"), error);
                    return;
                }
                appendLog(QStringLiteral("文件发送"), QFileInfo(path).fileName());
            });
            connect(cancelFileButton_, &QPushButton::clicked, this, [this]() {
                controller_->cancelFileTransfer();
            });
            connect(add_folder, &QPushButton::clicked, this, [this]() {
                const QString path = QFileDialog::getExistingDirectory(
                    this, QStringLiteral("添加共享文件夹"));
                if (path.isEmpty()) return;
                QString error;
                if (!controller_->addSharedFolder(path, {}, &error)) {
                    QMessageBox::warning(this, QStringLiteral("共享文件夹"), error);
                }
            });
            connect(rename_folder, &QPushButton::clicked, this, [this]() {
                auto* row = sharedFolderTable_->currentRow() >= 0
                                ? sharedFolderTable_->item(sharedFolderTable_->currentRow(), 0)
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
                auto* row = sharedFolderTable_->currentRow() >= 0
                                ? sharedFolderTable_->item(sharedFolderTable_->currentRow(), 0)
                                : nullptr;
                if (row == nullptr) return;
                const auto answer = QMessageBox::question(
                    this, QStringLiteral("移除共享文件夹"),
                    QStringLiteral("移除「%1」？手机端将不再看到该目录。").arg(row->text()));
                if (answer != QMessageBox::Yes) return;
                controller_->removeSharedFolder(row->data(Qt::UserRole).toString());
            });
            connect(open_folder, &QPushButton::clicked, this, [this]() {
                auto* row = sharedFolderTable_->currentRow() >= 0
                                ? sharedFolderTable_->item(sharedFolderTable_->currentRow(), 0)
                                : nullptr;
                if (row != nullptr) {
                    controller_->openSharedFolder(row->data(Qt::UserRole).toString());
                }
            });
            connect(refresh_folders, &QPushButton::clicked, this,
                    [this]() { refreshFilesUi(); });
            connect(folderExecCheck_, &QCheckBox::toggled, this, [this](bool checked) {
                controller_->setFolderAllowOpenExecutable(checked);
            });
            connect(change_dir, &QPushButton::clicked, this, [this]() {
                const QString path = QFileDialog::getExistingDirectory(
                    this, QStringLiteral("接收文件保存目录"),
                    controller_->fileSaveDirectory());
                if (!path.isEmpty()) {
                    controller_->setFileSaveDirectory(path);
                    refreshFilesUi();
                }
            });
        }
        stack_->addWidget(page);
    }

    // 3: Clipboard
    {
        auto* page = makePage(QStringLiteral("剪贴板"), 3, this);
        auto* scroll = new QScrollArea(page);
        scroll->setObjectName(QStringLiteral("clipboardScroll"));
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        auto* content = new QWidget(scroll);
        auto* layout = new QVBoxLayout(content);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(12);
        scroll->setWidget(content);
        qobject_cast<QVBoxLayout*>(page->layout())->addWidget(scroll, 1);

        auto* status_card = new QFrame(page);
        status_card->setObjectName("card");
        auto* status_layout = new QVBoxLayout(status_card);
        status_layout->setContentsMargins(16, 12, 16, 12);
        status_layout->setSpacing(6);
        auto* status_title = new QLabel(QStringLiteral("状态"), status_card);
        status_title->setObjectName("pageTitle");
        status_layout->addWidget(status_title);
        clipStatusLabel_ = new QLabel(QStringLiteral("剪贴板端口: 启动中"), status_card);
        clipStatusLabel_->setObjectName(QStringLiteral("clipboardStatusLabel"));
        clipStatusLabel_->setAccessibleName(QStringLiteral("剪贴板状态"));
        clipStatusLabel_->setWordWrap(true);
        status_layout->addWidget(clipStatusLabel_);
        clipCurrentLabel_ = new QLabel(QStringLiteral("当前剪贴板: 读取中…"), status_card);
        clipCurrentLabel_->setObjectName(QStringLiteral("clipboardCurrentLabel"));
        clipCurrentLabel_->setAccessibleName(QStringLiteral("当前剪贴板内容"));
        clipCurrentLabel_->setWordWrap(true);
        status_layout->addWidget(clipCurrentLabel_);
        layout->addWidget(status_card);

        auto* switch_card = new QFrame(page);
        switch_card->setObjectName("card");
        auto* switch_layout = new QVBoxLayout(switch_card);
        switch_layout->setContentsMargins(16, 12, 16, 12);
        switch_layout->setSpacing(6);
        auto* switch_title = new QLabel(QStringLiteral("同步设置"), switch_card);
        switch_title->setObjectName("pageTitle");
        switch_layout->addWidget(switch_title);
        clipTextCheck_ = new QCheckBox(
            QStringLiteral("文本同步（PC 复制文本 → 手机剪贴板历史）"), switch_card);
        clipTextCheck_->setObjectName(QStringLiteral("clipboardTextCheck"));
        clipTextCheck_->setAccessibleName(QStringLiteral("文本同步"));
        clipImageCheck_ = new QCheckBox(
            QStringLiteral("图片同步（PC 复制图片 → PNG → 手机剪贴板历史）"), switch_card);
        clipImageCheck_->setObjectName(QStringLiteral("clipboardImageCheck"));
        clipImageCheck_->setAccessibleName(QStringLiteral("图片同步"));
        clipPushCheck_ = new QCheckBox(
            QStringLiteral("连接时补推当前剪贴板（一连上就能在手机端粘贴）"), switch_card);
        clipPushCheck_->setObjectName(QStringLiteral("clipboardPushCheck"));
        clipPushCheck_->setAccessibleName(QStringLiteral("连接时补推"));
        switch_layout->addWidget(clipTextCheck_);
        switch_layout->addWidget(clipImageCheck_);
        switch_layout->addWidget(clipPushCheck_);
        auto* max_row = new QHBoxLayout();
        max_row->addWidget(new QLabel(QStringLiteral("图片上限"), switch_card));
        clipMaxCombo_ = new QComboBox(switch_card);
        clipMaxCombo_->setObjectName(QStringLiteral("clipboardMaxCombo"));
        clipMaxCombo_->setAccessibleName(QStringLiteral("剪贴板图片上限"));
        for (const int kb : {512, 1024, 2048, 4096}) {
            clipMaxCombo_->addItem(QStringLiteral("%1 KB").arg(kb), kb);
        }
        max_row->addWidget(clipMaxCombo_);
        max_row->addWidget(new QLabel(QStringLiteral("超出上限的图片跳过（协议硬上限 4MB）"),
                                      switch_card));
        max_row->addStretch();
        switch_layout->addLayout(max_row);
        auto* push_button = new QPushButton(QStringLiteral("立即推送当前剪贴板"), switch_card);
        push_button->setObjectName(QStringLiteral("clipboardPushNowButton"));
        push_button->setAccessibleName(QStringLiteral("立即推送当前剪贴板"));
        switch_layout->addWidget(push_button);
        layout->addWidget(switch_card);

        auto* records_card = new QFrame(page);
        records_card->setObjectName("card");
        auto* records_layout = new QVBoxLayout(records_card);
        records_layout->setContentsMargins(16, 12, 16, 12);
        records_layout->setSpacing(6);
        auto* records_title =
            new QLabel(QStringLiteral("推送记录（最近 50 条，不落盘）"), records_card);
        records_title->setObjectName("pageTitle");
        records_layout->addWidget(records_title);
        clipRecordsTable_ = new QTableWidget(0, 5, records_card);
        clipRecordsTable_->setObjectName(QStringLiteral("clipboardRecordsTable"));
        clipRecordsTable_->setAccessibleName(QStringLiteral("剪贴板推送记录"));
        clipRecordsTable_->setHorizontalHeaderLabels({QStringLiteral("时间"),
                                                      QStringLiteral("类型"),
                                                      QStringLiteral("内容"),
                                                      QStringLiteral("状态"),
                                                      QStringLiteral("说明")});
        clipRecordsTable_->horizontalHeader()->setSectionResizeMode(4,
                                                                     QHeaderView::Stretch);
        clipRecordsTable_->verticalHeader()->setVisible(false);
        clipRecordsTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        clipRecordsTable_->setMinimumHeight(200);
        records_layout->addWidget(clipRecordsTable_);
        layout->addWidget(records_card, 1);

        if (controller_ != nullptr) {
            connect(clipTextCheck_, &QCheckBox::toggled, this, [this](bool checked) {
                controller_->setClipboardTextEnabled(checked);
            });
            connect(clipImageCheck_, &QCheckBox::toggled, this, [this](bool checked) {
                controller_->setClipboardImageEnabled(checked);
            });
            connect(clipPushCheck_, &QCheckBox::toggled, this, [this](bool checked) {
                controller_->setClipboardPushOnConnect(checked);
            });
            connect(clipMaxCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this,
                    [this](int index) {
                        controller_->setClipboardImageMaxKb(
                            clipMaxCombo_->itemData(index).toInt());
                    });
            connect(push_button, &QPushButton::clicked, this, [this]() {
                controller_->pushClipboardNow();
                appendLog(QStringLiteral("剪贴板"), QStringLiteral("立即推送"));
            });
        }
        stack_->addWidget(page);
    }

    // 4: Logs
    {
        auto* page = makePage(QStringLiteral("日志"), 4, this);
        auto* layout = qobject_cast<QVBoxLayout*>(page->layout());
        auto* log_actions = new QHBoxLayout();
        auto* clear_log = new QPushButton(QStringLiteral("清空"), page);
        clear_log->setObjectName(QStringLiteral("logClearButton"));
        clear_log->setAccessibleName(QStringLiteral("清空日志"));
        auto* open_config = new QPushButton(QStringLiteral("打开配置目录"), page);
        open_config->setObjectName(QStringLiteral("logOpenConfigButton"));
        open_config->setAccessibleName(QStringLiteral("打开配置目录"));
        auto* copy_diag = new QPushButton(QStringLiteral("复制诊断信息"), page);
        copy_diag->setObjectName(QStringLiteral("logCopyDiagButton"));
        copy_diag->setAccessibleName(QStringLiteral("复制诊断信息"));
        log_actions->addWidget(clear_log);
        log_actions->addWidget(open_config);
        log_actions->addWidget(copy_diag);
        log_actions->addStretch();
        layout->addLayout(log_actions);
        logText_ = new QPlainTextEdit(page);
        logText_->setObjectName(QStringLiteral("logText"));
        logText_->setAccessibleName(QStringLiteral("运行日志文本"));
        logText_->setReadOnly(true);
        if (controller_ != nullptr) {
            logText_->appendPlainText(QStringLiteral("[INFO] Qt Agent shell ready"));
            logText_->appendPlainText(
                QStringLiteral("[INFO] config %1").arg(controller_->configDir()));
            connect(clear_log, &QPushButton::clicked, logText_, &QPlainTextEdit::clear);
            connect(open_config, &QPushButton::clicked, this,
                    [this]() { controller_->openConfigFolder(); });
            connect(copy_diag, &QPushButton::clicked, this, [this]() {
                QApplication::clipboard()->setText(controller_->diagnosticSummary());
                appendLogLine(QStringLiteral("[INFO] diagnostic summary copied"));
            });
        } else {
            logText_->appendPlainText(QStringLiteral("23:00:00 [INFO] Gate window ready"));
            logText_->appendPlainText(
                QStringLiteral("23:00:01 [INFO] UIA-friendly controls registered"));
            connect(clear_log, &QPushButton::clicked, logText_, &QPlainTextEdit::clear);
            connect(open_config, &QPushButton::clicked, this, [this]() {
                appendLogLine(QStringLiteral("[INFO] config folder is unavailable in gate mode"));
            });
            connect(copy_diag, &QPushButton::clicked, this, [this]() {
                appendLogLine(QStringLiteral("[INFO] diagnostics unavailable in gate mode"));
            });
        }
        layout->addWidget(logText_);
        stack_->addWidget(page);
    }

    // 5: Roadmap
    {
        auto* page = makePage(QStringLiteral("后续功能"), 5, this);
        auto* layout = qobject_cast<QVBoxLayout*>(page->layout());
        auto* label = new QLabel(controller_ != nullptr
                                     ? QStringLiteral("M6 已完成：连接/设置/文件/剪贴板/日志全量接入；"
                                                      "后续候选：HID 降级模式、诊断包导出、深色主题（非目标）")
                                     : QStringLiteral("Phase-0 gate placeholder"),
                                 page);
        label->setObjectName(QStringLiteral("roadmapLabel"));
        label->setAccessibleName(QStringLiteral("后续功能占位"));
        layout->addWidget(label);
        layout->addStretch();
        stack_->addWidget(page);
    }

    body->addWidget(stack_, 1);
    root->addLayout(body, 1);

    auto show_page = [this](int row) {
        if (row < 0 || row >= stack_->count()) return;
        stack_->setCurrentIndex(row);
        if (controller_ == nullptr) return;
        if (row == 2) refreshFilesUi();
        if (row == 3) {
            controller_->requestClipboardSnapshot();
            refreshClipboardUi();
        }
    };
    connect(nav_, &QListWidget::currentRowChanged, this, show_page);
    // UIA SelectionItemPattern.Select changes the selection but not always the current row;
    // keep the stack in sync with selection as well.
    connect(nav_, &QListWidget::itemSelectionChanged, this, [this, show_page]() {
        const auto selected = nav_->selectedItems();
        if (!selected.isEmpty()) show_page(nav_->row(selected.first()));
    });

    std::printf("gate: stack count=%d\n", stack_->count());
    for (int i = 0; i < stack_->count(); ++i) {
        auto* page = stack_->widget(i);
        std::printf("gate: page %d name='%s' visible=%d\n", i,
                    page->objectName().toUtf8().constData(), page->isVisible() ? 1 : 0);
    }
    std::fflush(stdout);
}

void GateWindow::buildTray() {
    if (!QSystemTrayIcon::isSystemTrayAvailable()) return;
    tray_ = new QSystemTrayIcon(this);
    tray_->setIcon(style()->standardIcon(QStyle::SP_ComputerIcon));
    tray_->setToolTip(controller_ != nullptr ? QStringLiteral("SimpleTouch Agent")
                                             : QStringLiteral("SimpleTouch Agent (Qt Gate)"));
    auto* menu = new QMenu();
    auto* open = new QAction(QStringLiteral("打开主窗口"), menu);
    connect(open, &QAction::triggered, this, [this]() {
        showNormal();
        raise();
        activateWindow();
    });
    auto* quit = new QAction(QStringLiteral("退出"), menu);
    connect(quit, &QAction::triggered, qApp, &QCoreApplication::quit);
    menu->addAction(open);
    if (controller_ != nullptr) {
        menu->addSeparator();
        auto* start = new QAction(QStringLiteral("启动连接"), menu);
        connect(start, &QAction::triggered, this, &GateWindow::startConnection);
        auto* stop = new QAction(QStringLiteral("断开连接"), menu);
        connect(stop, &QAction::triggered, this, &GateWindow::stopConnection);
        menu->addAction(start);
        menu->addAction(stop);
    }
    menu->addSeparator();
    menu->addAction(quit);
    tray_->setContextMenu(menu);
    connect(tray_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
            showNormal();
            raise();
            activateWindow();
        }
    });
    tray_->show();
}

void GateWindow::startConnection() {
    if (controller_ != nullptr) {
        const int retries = reconnectSpin_ != nullptr ? reconnectSpin_->value() : 0;
        const QString device =
            deviceEdit_ != nullptr ? deviceEdit_->text() : controller_->settings().device_name;
        const QString address =
            addressEdit_ != nullptr ? addressEdit_->text() : controller_->settings().address;
        if (controller_->connectionMode() != QStringLiteral("lan") &&
            device.trimmed().isEmpty()) {
            appendLog(QStringLiteral("启动连接"), QStringLiteral("目标设备名为空"));
            return;
        }
        controller_->startLink(device, address, retries);
        linkRequested_ = true;
        refreshControllerState();
        refreshLanUi();
        return;
    }
    if (connected_) return;
    connected_ = true;
    statusLabel_->setText(QStringLiteral("已连接 · Gate Peer"));
    statusLabel_->setAccessibleName(QStringLiteral("连接状态: 已连接"));
    startButton_->setEnabled(false);
    stopButton_->setEnabled(true);
    appendLog(QStringLiteral("启动连接"), QStringLiteral("OK"));
    if (tray_ != nullptr && tray_->isVisible()) {
        tray_->showMessage(QStringLiteral("SimpleTouch Gate"), QStringLiteral("已连接（模拟）"),
                           QSystemTrayIcon::Information, 2000);
    }
}

void GateWindow::stopConnection() {
    if (controller_ != nullptr) {
        controller_->stopLink();
        linkRequested_ = false;
        refreshControllerState();
        refreshLanUi();
        return;
    }
    if (!connected_) return;
    connected_ = false;
    statusLabel_->setText(QStringLiteral("未连接"));
    statusLabel_->setAccessibleName(QStringLiteral("连接状态: 未连接"));
    startButton_->setEnabled(true);
    stopButton_->setEnabled(false);
    appendLog(QStringLiteral("断开"), QStringLiteral("OK"));
}

void GateWindow::onStartClicked() { startConnection(); }

void GateWindow::onStopClicked() { stopConnection(); }

void GateWindow::wireController() {
    connect(controller_, &st::host::AppController::stateChanged, this,
            [this](const QString& status) {
                statusLabel_->setText(status);
                statusLabel_->setAccessibleName(QStringLiteral("连接状态: ") + status);
                appendLog(QStringLiteral("状态"), status);
                refreshControllerState();
                refreshFilesUi();
                if (tray_ != nullptr && tray_->isVisible()) {
                    tray_->setToolTip(QStringLiteral("SimpleTouch Agent — ") + status);
                }
            });
    connect(controller_, &st::host::AppController::connected, this,
            [this](const QString& peer, std::uint16_t version, std::uint32_t caps) {
                const QString text =
                    QStringLiteral("已连接: %1 (ver=%2 caps=0x%3)")
                        .arg(peer)
                        .arg(version)
                        .arg(caps, 8, 16, QLatin1Char('0'));
                statusLabel_->setText(text);
                statusLabel_->setAccessibleName(QStringLiteral("连接状态: ") + text);
                appendLog(QStringLiteral("已连接"), peer);
                if (tray_ != nullptr && tray_->isVisible()) {
                    tray_->showMessage(QStringLiteral("SimpleTouch Agent"),
                                       QStringLiteral("已连接 %1").arg(peer),
                                       QSystemTrayIcon::Information, 2000);
                }
                refreshControllerState();
            });
    connect(controller_, &st::host::AppController::linkEnded, this,
            [this](const QString& reason) {
                appendLog(QStringLiteral("断开"), reason);
            });
    connect(controller_, &st::host::AppController::errorOccurred, this,
            [this](const QString& message) {
                appendLog(QStringLiteral("错误"), message);
            });
    connect(controller_, &st::host::AppController::gaveUp, this,
            [this](const QString& reason) {
                appendLog(QStringLiteral("重连"), QStringLiteral("已放弃: ") + reason);
                refreshControllerState();
            });
    connect(controller_, &st::host::AppController::logLine, this,
            [this](const QString& line) { appendLogLine(line); });
    connect(controller_, &st::host::AppController::clipboardReady, this,
            [this](bool ok, const QString& error) {
                const QString text = ok ? QStringLiteral("剪贴板: 就绪")
                                        : QStringLiteral("剪贴板: 不可用 (%1)").arg(error);
                clipboardLabel_->setText(text);
                clipboardLabel_->setAccessibleName(text);
                appendLog(QStringLiteral("剪贴板"), text);
            });
    connect(controller_, &st::host::AppController::lanStatusChanged, this,
            [this]() { refreshLanUi(); });
    connect(controller_, &st::host::AppController::lanDevicesChanged, this,
            [this]() { refreshLanUi(); });
    connect(controller_, &st::host::AppController::transportChanged, this,
            [this](const QString& transport) {
                if (transportLabel_ != nullptr) {
                    const QString text = transport.isEmpty()
                                             ? QStringLiteral("传输: 未连接")
                                             : QStringLiteral("传输: %1").arg(transport);
                    transportLabel_->setText(text);
                    transportLabel_->setAccessibleName(text);
                }
                appendLog(QStringLiteral("传输"), transport.isEmpty() ? QStringLiteral("无")
                                                                      : transport);
                refreshFilesUi();
            });
    connect(controller_, &st::host::AppController::fileProgressChanged, this,
            [this]() { refreshFilesUi(); });
    connect(controller_, &st::host::AppController::fileHistoryChanged, this,
            [this]() { refreshFilesUi(); });
    connect(controller_, &st::host::AppController::sharedFoldersChanged, this,
            [this]() { refreshFilesUi(); });
    connect(controller_, &st::host::AppController::clipboardRecordsChanged, this,
            [this]() { refreshClipboardUi(); });
    connect(controller_, &st::host::AppController::clipboardSnapshotChanged, this,
            [this](const QString&, const QString&) { refreshClipboardUi(); });
    refreshControllerState();
    refreshLanUi();
    refreshFilesUi();
    refreshClipboardUi();
}

void GateWindow::refreshControllerState() {
    if (controller_ == nullptr) return;
    const auto state = controller_->linkState();
    const bool busy = state == st::host::LinkState::Connecting ||
                      state == st::host::LinkState::Connected ||
                      state == st::host::LinkState::Reconnecting;
    if (startButton_ != nullptr) startButton_->setEnabled(!linkRequested_ && !busy);
    if (stopButton_ != nullptr) stopButton_->setEnabled(linkRequested_ || busy);
}

void GateWindow::refreshFilesUi() {
    if (controller_ == nullptr) return;
    if (fileSaveDirLabel_ != nullptr) {
        const QString path = QDir::toNativeSeparators(controller_->fileSaveDirectory());
        fileSaveDirLabel_->setText(path);
        fileSaveDirLabel_->setAccessibleName(QStringLiteral("接收保存目录: ") + path);
    }
    if (folderExecCheck_ != nullptr) {
        const QSignalBlocker blocker(folderExecCheck_);
        folderExecCheck_->setChecked(controller_->folderAllowOpenExecutable());
    }

    if (sharedFolderTable_ != nullptr) {
        const QSignalBlocker blocker(sharedFolderTable_);
        const int selected_row = sharedFolderTable_->currentRow();
        sharedFolderTable_->setRowCount(0);
        const auto folders = controller_->sharedFolders();
        int row = 0;
        for (const auto& folder : folders) {
            sharedFolderTable_->insertRow(row);
            auto* name = new QTableWidgetItem(folder.name);
            name->setData(Qt::UserRole, folder.id);
            sharedFolderTable_->setItem(row, 0, name);
            sharedFolderTable_->setItem(
                row, 1, new QTableWidgetItem(QDir::toNativeSeparators(folder.path)));
            const bool available = QFileInfo(folder.path).isDir();
            sharedFolderTable_->setItem(
                row, 2, new QTableWidgetItem(available ? QStringLiteral("可用")
                                                       : QStringLiteral("缺失")));
            ++row;
        }
        if (selected_row >= 0 && selected_row < sharedFolderTable_->rowCount()) {
            sharedFolderTable_->selectRow(selected_row);
        }
    }

    const int state = controller_->fileProgressState();
    const qint64 done = controller_->fileProgressDone();
    const qint64 total = controller_->fileProgressTotal();
    QString state_text = QStringLiteral("当前没有传输任务");
    if (state >= 0) {
        QString phase;
        switch (static_cast<st::domain::FileTransferState>(state)) {
            case st::domain::FileTransferState::WaitingAccept:
                phase = QStringLiteral("等待手机接收");
                break;
            case st::domain::FileTransferState::Active:
                phase = QStringLiteral("传输中");
                break;
            case st::domain::FileTransferState::Completed:
                phase = QStringLiteral("已完成");
                break;
            case st::domain::FileTransferState::Failed:
                phase = QStringLiteral("失败");
                break;
            case st::domain::FileTransferState::Cancelled:
                phase = QStringLiteral("已取消");
                break;
        }
        state_text = QStringLiteral("%1 · %2 · %3 / %4")
                         .arg(controller_->fileProgressDirection(),
                              controller_->fileProgressName(), phase,
                              format_size(total));
        if (!controller_->fileProgressError().isEmpty()) {
            state_text += QStringLiteral(" · ") + controller_->fileProgressError();
        }
    }
    if (fileProgressLabel_ != nullptr) {
        fileProgressLabel_->setText(state_text);
        fileProgressLabel_->setAccessibleName(QStringLiteral("文件传输状态: ") + state_text);
    }
    if (fileProgress_ != nullptr) {
        const int percent = total > 0
                                ? static_cast<int>(std::clamp<qint64>(
                                      done * 100 / total, 0, 100))
                                : 0;
        fileProgress_->setValue(percent);
    }
    const bool in_flight =
        state == static_cast<int>(st::domain::FileTransferState::WaitingAccept) ||
        state == static_cast<int>(st::domain::FileTransferState::Active);
    const bool connected = controller_->linkState() == st::host::LinkState::Connected ||
                           controller_->activeTransport() == QStringLiteral("lan");
    if (sendFileButton_ != nullptr) sendFileButton_->setEnabled(connected && !in_flight);
    if (cancelFileButton_ != nullptr) cancelFileButton_->setEnabled(in_flight);

    if (fileHistoryTable_ != nullptr) {
        const QSignalBlocker blocker(fileHistoryTable_);
        fileHistoryTable_->setRowCount(0);
        const auto history = controller_->fileHistory();
        int row = 0;
        for (const auto& entry : history) {
            fileHistoryTable_->insertRow(row);
            fileHistoryTable_->setItem(row, 0, new QTableWidgetItem(entry.time));
            fileHistoryTable_->setItem(row, 1, new QTableWidgetItem(entry.direction));
            fileHistoryTable_->setItem(row, 2, new QTableWidgetItem(entry.name));
            fileHistoryTable_->setItem(
                row, 3, new QTableWidgetItem(format_size(entry.bytes)));
            fileHistoryTable_->setItem(row, 4, new QTableWidgetItem(entry.result));
            ++row;
        }
    }
}

void GateWindow::refreshClipboardUi() {
    if (controller_ == nullptr) return;
    if (clipTextCheck_ != nullptr) {
        const QSignalBlocker blocker(clipTextCheck_);
        clipTextCheck_->setChecked(controller_->clipboardTextEnabled());
    }
    if (clipImageCheck_ != nullptr) {
        const QSignalBlocker blocker(clipImageCheck_);
        clipImageCheck_->setChecked(controller_->clipboardImageEnabled());
    }
    if (clipPushCheck_ != nullptr) {
        const QSignalBlocker blocker(clipPushCheck_);
        clipPushCheck_->setChecked(controller_->clipboardPushOnConnect());
    }
    if (clipMaxCombo_ != nullptr) {
        const QSignalBlocker blocker(clipMaxCombo_);
        const int index = clipMaxCombo_->findData(controller_->clipboardImageMaxKb());
        if (index >= 0) clipMaxCombo_->setCurrentIndex(index);
    }
    if (clipStatusLabel_ != nullptr) {
        const QString text =
            QStringLiteral("剪贴板端口: %1 · 文本: %2 · 图片: %3 · 连接补推: %4")
                .arg(controller_->clipboardPortReady() ? QStringLiteral("就绪")
                                                       : QStringLiteral("不可用"),
                     controller_->clipboardTextEnabled() ? QStringLiteral("开")
                                                         : QStringLiteral("关"),
                     controller_->clipboardImageEnabled() ? QStringLiteral("开")
                                                          : QStringLiteral("关"),
                     controller_->clipboardPushOnConnect() ? QStringLiteral("开")
                                                           : QStringLiteral("关"));
        clipStatusLabel_->setText(text);
        clipStatusLabel_->setAccessibleName(text);
    }
    if (clipCurrentLabel_ != nullptr) {
        QString text = QStringLiteral("当前剪贴板: 空（或尚未读取）");
        if (!controller_->clipboardTextPreview().isEmpty()) {
            text = QStringLiteral("当前剪贴板: 文本「%1」")
                       .arg(controller_->clipboardTextPreview());
        } else if (!controller_->clipboardImagePreview().isEmpty()) {
            text = QStringLiteral("当前剪贴板: %1")
                       .arg(controller_->clipboardImagePreview());
        }
        clipCurrentLabel_->setText(text);
        clipCurrentLabel_->setAccessibleName(text);
    }
    if (clipRecordsTable_ != nullptr) {
        const QSignalBlocker blocker(clipRecordsTable_);
        clipRecordsTable_->setRowCount(0);
        const auto records = controller_->clipboardRecords();
        int row = 0;
        for (const auto& record : records) {
            clipRecordsTable_->insertRow(row);
            clipRecordsTable_->setItem(row, 0, new QTableWidgetItem(record.time));
            clipRecordsTable_->setItem(row, 1, new QTableWidgetItem(record.kind));
            clipRecordsTable_->setItem(row, 2, new QTableWidgetItem(record.size));
            clipRecordsTable_->setItem(row, 3, new QTableWidgetItem(record.state));
            clipRecordsTable_->setItem(row, 4, new QTableWidgetItem(record.detail));
            ++row;
        }
    }
}

void GateWindow::refreshLanUi() {
    if (controller_ == nullptr) return;

    {
        const QSignalBlocker block(modeCombo_);
        if (modeCombo_ != nullptr) {
            const int index = modeCombo_->findData(controller_->connectionMode());
            if (index >= 0) modeCombo_->setCurrentIndex(index);
        }
    }
    if (lanServerCheck_ != nullptr && !lanServerCheck_->hasFocus()) {
        const QSignalBlocker block(lanServerCheck_);
        lanServerCheck_->setChecked(controller_->lanServerEnabled());
    }
    if (lanDiscoveryCheck_ != nullptr && !lanDiscoveryCheck_->hasFocus()) {
        const QSignalBlocker block(lanDiscoveryCheck_);
        lanDiscoveryCheck_->setChecked(controller_->lanDiscoveryEnabled());
    }
    if (lanPortSpin_ != nullptr && !lanPortSpin_->hasFocus()) {
        const QSignalBlocker block(lanPortSpin_);
        lanPortSpin_->setValue(controller_->lanConfiguredPort());
    }
    if (pairCodeEdit_ != nullptr && !pairCodeEdit_->hasFocus()) {
        pairCodeEdit_->setText(controller_->lanPairCode());
    }
    if (deviceEdit_ != nullptr) {
        const bool bt_enabled = controller_->connectionMode() != QStringLiteral("lan");
        deviceEdit_->setEnabled(bt_enabled);
        if (addressEdit_ != nullptr) addressEdit_->setEnabled(bt_enabled);
    }

    if (lanStatusLabel_ != nullptr) {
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
        lanStatusLabel_->setText(text);
        lanStatusLabel_->setAccessibleName(text);
    }

    if (lanAddressLabel_ != nullptr) {
        QString text;
        if (controller_->lanListening()) {
            QStringList endpoints;
            for (const auto& address : controller_->lanAddresses()) {
                endpoints << QStringLiteral("%1:%2").arg(address).arg(controller_->lanPort());
            }
            text = endpoints.isEmpty()
                       ? QStringLiteral("本机地址: 暂无局域网 IPv4")
                       : QStringLiteral("本机地址: %1").arg(endpoints.join(QStringLiteral("  ")));
            text += QStringLiteral(" · PC ID: %1").arg(controller_->lanPcId().left(8));
        }
        lanAddressLabel_->setText(text);
        lanAddressLabel_->setAccessibleName(QStringLiteral("局域网地址"));
    }

    if (transportLabel_ != nullptr) {
        const QString transport = controller_->activeTransport();
        const QString text = transport.isEmpty()
                                 ? QStringLiteral("传输: 未连接")
                                 : QStringLiteral("传输: %1").arg(transport);
        transportLabel_->setText(text);
        transportLabel_->setAccessibleName(text);
    }

    if (lanPairedList_ != nullptr) {
        QString selected;
        if (auto* current = lanPairedList_->currentItem()) {
            selected = current->data(Qt::UserRole).toString();
        }
        {
            const QSignalBlocker block(lanPairedList_);
            lanPairedList_->clear();
            for (const auto& device : controller_->lanPairedDevices()) {
                auto* item = new QListWidgetItem(
                    QStringLiteral("%1（%2）")
                        .arg(device.name.isEmpty() ? QStringLiteral("未知设备") : device.name,
                             device.device_id.left(8)),
                    lanPairedList_);
                item->setData(Qt::UserRole, device.device_id);
                if (!device.last_seen_at) {
                    item->setToolTip(QStringLiteral("尚未连接"));
                } else {
                    item->setToolTip(
                        QStringLiteral("最近连接: %1")
                            .arg(QDateTime::fromMSecsSinceEpoch(device.last_seen_at)
                                     .toString(QStringLiteral("yyyy-MM-dd HH:mm"))));
                }
                if (device.device_id == selected) lanPairedList_->setCurrentItem(item);
            }
        }
        if (lanRemoveButton_ != nullptr) {
            lanRemoveButton_->setEnabled(lanPairedList_->currentItem() != nullptr);
        }
    }
}

void GateWindow::appendLogLine(const QString& line) {
    if (logText_ == nullptr) return;
    logText_->appendPlainText(line);
}

void GateWindow::toggleRail() {
    railCollapsed_ = !railCollapsed_;
    nav_->setFixedWidth(railCollapsed_ ? kRailCollapsedWidth : kRailWidth);
    collapseButton_->setText(railCollapsed_ ? QStringLiteral("≡")
                                            : QStringLiteral("≡ SimpleTouch"));
}

void GateWindow::appendLog(const QString& event, const QString& result) {
    if (logTable_ == nullptr) return;
    const int row = 0;
    logTable_->insertRow(row);
    const QString time = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
    logTable_->setItem(row, 0, new QTableWidgetItem(time));
    logTable_->setItem(row, 1, new QTableWidgetItem(event));
    logTable_->setItem(row, 2, new QTableWidgetItem(result));
    if (logTable_->rowCount() > 100) logTable_->removeRow(100);
}

}  // namespace st::ui