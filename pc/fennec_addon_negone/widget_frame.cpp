#include "widget_frame.h"

#include "widget_registry.h"
#include "widget_config_dialog.h"

#include <QApplication>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <QDrag>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayout>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPixmap>
#include <QPointer>
#include <QSizePolicy>
#include <QTimer>
#include <QWheelEvent>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>
#include <QStyle>
#include <algorithm>
#include <utility>


namespace fennec::negone {
namespace {

constexpr const char* kWidgetMime = "application/x-negone-widget-id";
constexpr const char* kWidgetGrabMime = "application/x-negone-widget-grab";

class DragWheelHook {
public:
    std::function<void(int)> on_wheel;

    bool install() {
        active_ = this;
        hook_ = SetWindowsHookExW(WH_MOUSE_LL, hook_proc, nullptr, 0);
        if (hook_ == nullptr) active_ = nullptr;
        return hook_ != nullptr;
    }

    void remove() {
        if (hook_ != nullptr) {
            UnhookWindowsHookEx(hook_);
            hook_ = nullptr;
        }
        if (active_ == this) active_ = nullptr;
    }

private:
    static LRESULT CALLBACK hook_proc(int code, WPARAM wparam, LPARAM lparam) {
        if (code >= 0 && active_ != nullptr &&
            (wparam == WM_MOUSEWHEEL || wparam == WM_MOUSEHWHEEL)) {
            auto* data = reinterpret_cast<MSLLHOOKSTRUCT*>(lparam);
            const short delta = static_cast<short>(HIWORD(data->mouseData));
            if (active_->on_wheel) active_->on_wheel(delta > 0 ? -1 : 1);
            return 1;
        }
        return CallNextHookEx(nullptr, code, wparam, lparam);
    }

    static DragWheelHook* active_;
    HHOOK hook_ = nullptr;
};

DragWheelHook* DragWheelHook::active_ = nullptr;

}  // namespace

WidgetFrame::WidgetFrame(QString id, WidgetDescriptor descriptor, QJsonObject config,
                         const WidgetEnvironment& environment, ResizeFn on_resize,
                         RemoveFn on_remove, ConfigFn on_config, QWidget* parent)
    : QFrame(parent),
      id_(std::move(id)),
      descriptor_(std::move(descriptor)),
      config_(std::move(config)),
      environment_(environment),
      on_resize_(std::move(on_resize)),
      on_remove_(std::move(on_remove)),
      on_config_(std::move(on_config)) {
    setObjectName(QStringLiteral("negoneWidgetFrame"));
    setFrameShape(QFrame::NoFrame);
    setProperty("edit", QStringLiteral("false"));
    setProperty("kind", descriptor_.type);
    compact_ = descriptor_.compact;
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    build_ui(environment);
}

WidgetFrame::~WidgetFrame() = default;

void WidgetFrame::build_ui(const WidgetEnvironment& environment) {
    Q_UNUSED(environment);
    layout_ = new QVBoxLayout(this);
    const bool show_header = !compact_ && descriptor_.show_header;
    layout_->setContentsMargins(compact_ ? 2 : 10, compact_ ? 2 : 5,
                                compact_ ? 2 : 8, compact_ ? 2 : 8);
    layout_->setSpacing(compact_ ? 0 : 2);
    layout_->setSizeConstraint(QLayout::SetNoConstraint);
    setMinimumSize(0, 0);

    header_bar_ = new QWidget(this);
    header_bar_->setObjectName(QStringLiteral("negoneWidgetHeader"));
    auto* header = new QHBoxLayout(header_bar_);
    header->setContentsMargins(0, 0, 0, 0);
    header->setSpacing(2);
    title_ = new QLabel(descriptor_.title, header_bar_);
    title_->setObjectName(QStringLiteral("negoneWidgetTitle"));
    title_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    title_->setVisible(show_header);
    header->addWidget(title_, 1);
    if (descriptor_.configurable()) {
        auto* configure = new QPushButton(header_bar_);
        configure->setObjectName(QStringLiteral("negoneWidgetConfigButton"));
        configure->setText(QStringLiteral("⚙"));
        configure->setToolTip(QStringLiteral("配置组件"));
        configure->setAccessibleName(QStringLiteral("配置 %1").arg(descriptor_.title));
        configure->setFlat(true);
        configure->setCursor(Qt::PointingHandCursor);
        configure->setFixedSize(20, 20);
        connect(configure, &QPushButton::clicked, this,
                [this]() { open_config_dialog(); });
        header->addWidget(configure, 0);
    }
    layout_->addWidget(header_bar_);
    rebuild_content();

    header_bar_->setVisible(show_header);
    if (title_ != nullptr) title_->installEventFilter(this);

    long_press_timer_ = new QTimer(this);
    long_press_timer_->setSingleShot(true);
    connect(long_press_timer_, &QTimer::timeout, this, [this]() {
        if (!long_press_activated_) {
            long_press_activated_ = true;
            start_drag();
        }
    });
}

void WidgetFrame::rebuild_content() {
    auto update_config = [this](const QJsonObject& config) {
        config_ = config;
        if (on_config_) on_config_(config);
    };
    QWidget* replacement = nullptr;
    if (environment_.widgets != nullptr) {
        WidgetEnvironment content_env = environment_;
        content_env.widget_id = id_;
        replacement = environment_.widgets->create(descriptor_.type, config_,
                                                   content_env, update_config, this);
    } else {
        replacement = new QWidget(this);
        auto* fallback_layout = new QVBoxLayout(replacement);
        fallback_layout->setContentsMargins(0, 0, 0, 0);
        auto* hint = new QLabel(QStringLiteral("组件暂不可用"), replacement);
        hint->setObjectName(QStringLiteral("negoneEmptyHint"));
        fallback_layout->addWidget(hint);
        fallback_layout->addStretch(1);
    }
    if (content_ != nullptr) {
        layout_->removeWidget(content_);
        content_->removeEventFilter(this);
        delete content_;
    }
    content_ = replacement;
    if (content_ == nullptr) return;
    content_->installEventFilter(this);
    if (layout_ != nullptr) layout_->insertWidget(1, content_, 1);
}

void WidgetFrame::open_config_dialog() {
    QJsonObject updated = config_;
    if (!WidgetConfigDialog::edit(descriptor_, &updated, this)) return;
    config_ = updated;
    if (on_config_) on_config_(config_);
    rebuild_content();
}

void WidgetFrame::start_drag() {
    auto* mime = new QMimeData();
    mime->setData(QString::fromLatin1(kWidgetMime), id_.toUtf8());
    mime->setData(QString::fromLatin1(kWidgetGrabMime),
                  QStringLiteral("%1,%2")
                      .arg(press_local_pos_.x())
                      .arg(press_local_pos_.y())
                      .toUtf8());
    auto* drag = new QDrag(this);
    drag->setMimeData(mime);
    const QPixmap pixmap = grab();
    if (!pixmap.isNull()) {
        const QPoint hotspot(
            std::clamp(press_local_pos_.x(), 0, pixmap.width() - 1),
            std::clamp(press_local_pos_.y(), 0, pixmap.height() - 1));
        drag->setPixmap(pixmap);
        drag->setHotSpot(hotspot);
    }
    DragWheelHook wheel_hook;
    wheel_hook.on_wheel = [this](int delta) {
        QWidget* root = window();
        if (root == nullptr || !root->isVisible() ||
            !root->geometry().contains(QCursor::pos())) {
            return;
        }
        QMetaObject::invokeMethod(root, "change_page_by", Qt::DirectConnection,
                                  Q_ARG(int, delta));
    };
    const bool hook_installed = wheel_hook.install();
    set_delete_zone(true);
    // Keep only the drag ghost visible; the original card is hidden until the
    // drop is rejected/cancelled. A successful drop rebuilds the grid and
    // creates the new card at the anchored destination.
    QPointer<WidgetFrame> self(this);
    hide();
    const Qt::DropAction action = drag->exec(Qt::MoveAction);
    if (hook_installed) wheel_hook.remove();

    QWidget* under = QApplication::widgetAt(QCursor::pos());
    bool on_delete = false;
    for (QWidget* w = under; w != nullptr; w = w->parentWidget()) {
        if (w->property("negoneDeleteZone").toBool()) {
            on_delete = true;
            break;
        }
    }
    set_delete_zone(false);
    if (on_delete && on_remove_) {
        on_remove_(id_, false);
    } else if (action == Qt::IgnoreAction && self) {
        self->show();
    }
    long_press_activated_ = false;
}

void WidgetFrame::set_delete_zone(bool visible) {
    set_negone_delete_zone(window(), visible);
}

void set_negone_delete_zone(QWidget* root, bool visible) {
    if (root == nullptr) return;
    for (QWidget* candidate : root->findChildren<QWidget*>()) {
        if (!candidate->objectName().contains(QStringLiteral("FooterBar"))) {
            continue;
        }
        if (auto* label =
                candidate->findChild<QLabel*>(QStringLiteral("delete-hint"))) {
            label->setProperty("negoneDeleteZone", visible);
            label->setVisible(visible);
            label->style()->unpolish(label);
            label->style()->polish(label);
            label->update();
        }
        return;
    }
}

bool negone_delete_zone_at(const QPoint& global_pos) {
    QWidget* under = QApplication::widgetAt(global_pos);
    for (QWidget* widget = under; widget != nullptr;
         widget = widget->parentWidget()) {
        if (widget->property("negoneDeleteZone").toBool()) return true;
    }
    return false;
}

void WidgetFrame::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton && !long_press_timer_->isActive()) {
        press_pos_ = event->globalPosition().toPoint();
        press_local_pos_ = event->position().toPoint();
        long_press_activated_ = false;
        long_press_timer_->start(500);
        event->accept();
        return;
    }
    QFrame::mousePressEvent(event);
}

void WidgetFrame::mouseMoveEvent(QMouseEvent* event) {
    if (long_press_timer_->isActive() &&
        (event->globalPosition().toPoint() - press_pos_).manhattanLength() > 8) {
        long_press_timer_->stop();
    }
    QFrame::mouseMoveEvent(event);
}

void WidgetFrame::mouseReleaseEvent(QMouseEvent* event) {
    long_press_timer_->stop();
    long_press_activated_ = false;
    QFrame::mouseReleaseEvent(event);
}

bool WidgetFrame::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::Wheel && long_press_activated_) {
        auto* wheel = static_cast<QWheelEvent*>(event);
        const int delta = wheel->angleDelta().y();
        const int horizontal = wheel->angleDelta().x();
        if (delta != 0 || horizontal != 0) {
            const int step = (delta > 0 || horizontal > 0) ? -1 : 1;
            if (QWidget* root = window()) {
                QMetaObject::invokeMethod(root, "change_page_by",
                                          Q_ARG(int, step));
            }
            event->accept();
            return true;
        }
    }
    if (watched == content_ || watched == title_) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* e = static_cast<QMouseEvent*>(event);
            if (e->button() == Qt::LeftButton) {
                press_pos_ = e->globalPosition().toPoint();
                press_local_pos_ =
                    watched == content_
                        ? content_->mapTo(this, e->position().toPoint())
                        : title_->mapTo(this, e->position().toPoint());
                long_press_activated_ = false;
                long_press_timer_->start(500);
            }
        } else if (event->type() == QEvent::MouseMove) {
            auto* e = static_cast<QMouseEvent*>(event);
            if (long_press_timer_->isActive() &&
                (e->globalPosition().toPoint() - press_pos_).manhattanLength() > 8) {
                long_press_timer_->stop();
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            long_press_timer_->stop();
            long_press_activated_ = false;
        }
    }
    return QFrame::eventFilter(watched, event);
}

}  // namespace fennec::negone
