#include "declarative_ui_renderer.h"

#include <QColor>
#include <QDir>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>

namespace fennec::negone {
namespace {

constexpr int kMaxDepth = 12;
constexpr int kMaxNodes = 256;

struct BuildState {
    int nodes = 0;
    QString error;
};

QString text_color(const QString& role, bool dark) {
    if (role == QStringLiteral("title")) return dark ? QStringLiteral("#F5F5F7")
                                                     : QStringLiteral("#1C1C1E");
    if (role == QStringLiteral("caption")) return dark ? QStringLiteral("#98989D")
                                                       : QStringLiteral("#6C6C70");
    if (role == QStringLiteral("error")) return dark ? QStringLiteral("#FF6961")
                                                     : QStringLiteral("#D70015");
    if (role == QStringLiteral("accent")) return QStringLiteral("__ACCENT__");
    return dark ? QStringLiteral("#D1D1D6") : QStringLiteral("#3A3A3C");
}

QString role_style(const QString& role, bool dark, const QString& accent) {
    if (role == QStringLiteral("chip")) {
        const QString fg = dark ? QStringLiteral("#D1D1D6") : QStringLiteral("#3A3A3C");
        const QString bg = dark ? QStringLiteral("rgba(255,255,255,0.10)")
                                : QStringLiteral("rgba(0,0,0,0.06)");
        return QStringLiteral(
                   "QLabel { font-size:10px; color:%1; background:%2; border-radius:7px;"
                   " padding:2px 6px; }")
            .arg(fg, bg);
    }
    const QString color =
        role == QStringLiteral("accent") ? accent : text_color(role, dark);
    if (role == QStringLiteral("title")) {
        return QStringLiteral("QLabel { font-size:15px; font-weight:600; color:%1; }")
            .arg(color);
    }
    if (role == QStringLiteral("caption")) {
        return QStringLiteral("QLabel { font-size:10px; color:%1; }").arg(color);
    }
    if (role == QStringLiteral("error")) {
        return QStringLiteral("QLabel { font-size:11px; color:%1; }").arg(color);
    }
    if (role == QStringLiteral("accent")) {
        return QStringLiteral("QLabel { font-size:12px; font-weight:600; color:%1; }")
            .arg(color);
    }
    return QStringLiteral("QLabel { font-size:12px; color:%1; }").arg(color);
}

QString value_text(const QJsonValue& value) {
    if (value.isString()) return value.toString();
    if (value.isDouble()) {
        const double number = value.toDouble();
        if (number == static_cast<int>(number)) return QString::number(static_cast<int>(number));
        return QString::number(number, 'f', 2);
    }
    if (value.isBool()) return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    return {};
}

bool consume_node(BuildState* state, int depth) {
    if (depth > kMaxDepth) {
        state->error = QStringLiteral("UI 树超过最大深度 12");
        return false;
    }
    if (++state->nodes > kMaxNodes) {
        state->error = QStringLiteral("UI 树超过最大节点数 256");
        return false;
    }
    return true;
}

void add_spacer(QLayout* layout) {
    if (auto* box = qobject_cast<QBoxLayout*>(layout)) {
        box->addStretch(1);
    }
}

QWidget* build_node(const QJsonObject& node, const DeclarativeUiContext& context,
                    BuildState* state, int depth);

void populate_box(QLayout* layout, const QJsonArray& children,
                  const DeclarativeUiContext& context, BuildState* state, int depth) {
    for (const auto& child : children) {
        if (!child.isObject()) continue;
        const auto object = child.toObject();
        if (object.value(QStringLiteral("type")).toString() == QStringLiteral("spacer")) {
            add_spacer(layout);
            continue;
        }
        QWidget* widget = build_node(object, context, state, depth);
        if (widget == nullptr) {
            if (!state->error.isEmpty()) return;
            continue;
        }
        layout->addWidget(widget);
    }
}

QWidget* build_grid(const QJsonObject& node, const DeclarativeUiContext& context,
                    BuildState* state, int depth) {
    auto* container = new QWidget();
    auto* grid = new QGridLayout(container);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(node.value(QStringLiteral("gap")).toInt(6));
    grid->setVerticalSpacing(node.value(QStringLiteral("gap")).toInt(6));
    int columns = node.value(QStringLiteral("columns")).toInt(2);
    columns = std::clamp(columns, 1, 12);
    int index = 0;
    for (const auto& child : node.value(QStringLiteral("children")).toArray()) {
        if (!child.isObject()) continue;
        const auto object = child.toObject();
        if (object.value(QStringLiteral("type")).toString() == QStringLiteral("spacer")) {
            ++index;
            continue;
        }
        QWidget* widget = build_node(object, context, state, depth);
        if (widget == nullptr) {
            if (!state->error.isEmpty()) return container;
            continue;
        }
        grid->addWidget(widget, index / columns, index % columns);
        ++index;
    }
    return container;
}

QWidget* build_text(const QJsonObject& node, const DeclarativeUiContext& context) {
    const QString text = value_text(node.value(QStringLiteral("text")));
    if (text.isEmpty()) return nullptr;
    const QString role = node.value(QStringLiteral("role")).toString(QStringLiteral("body"));
    auto* label = new QLabel(text);
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    label->setTextInteractionFlags(Qt::NoTextInteraction);
    label->setStyleSheet(role_style(role, context.dark, context.accent_color));
    label->setObjectName(QStringLiteral("negoneDeclLabel"));
    const QString align = node.value(QStringLiteral("align")).toString();
    if (align == QStringLiteral("center")) {
        label->setAlignment(Qt::AlignCenter);
    } else if (align == QStringLiteral("right")) {
        label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    }
    return label;
}

QWidget* build_button(const QJsonObject& node, const DeclarativeUiContext& context) {
    const QString text = value_text(node.value(QStringLiteral("text")));
    if (text.isEmpty()) return nullptr;
    auto* button = new QPushButton(text);
    button->setObjectName(QStringLiteral("negoneDeclButton"));
    button->setCursor(Qt::PointingHandCursor);
    button->setFlat(true);
    button->setFocusPolicy(Qt::NoFocus);
    button->setMinimumHeight(24);
    const QString action = node.value(QStringLiteral("action")).toString();
    const bool primary = node.value(QStringLiteral("role")).toString() ==
                         QStringLiteral("primary");
    const QColor accent(context.accent_color);
    const QString foreground = accent.isValid() && accent.lightness() > 170
                                   ? QStringLiteral("#141414")
                                   : QStringLiteral("#FFFFFF");
    if (primary) {
        button->setStyleSheet(
            QStringLiteral("QPushButton { border:none; border-radius:6px; padding:3px 10px;"
                           " background:%1; color:%2; font-size:11px; font-weight:600; }"
                           "QPushButton:pressed { background:rgba(128,128,128,0.35); }")
                .arg(context.accent_color, foreground));
    } else {
        const QString border = context.dark ? QStringLiteral("rgba(255,255,255,0.20)")
                                            : QStringLiteral("rgba(0,0,0,0.12)");
        const QString text_color = context.dark ? QStringLiteral("#F5F5F7")
                                                : QStringLiteral("#1C1C1E");
        button->setStyleSheet(
            QStringLiteral("QPushButton { border:1px solid %1; border-radius:6px;"
                           " padding:3px 10px; background:transparent; color:%2;"
                           " font-size:11px; }"
                           "QPushButton:pressed { background:rgba(128,128,128,0.18); }")
                .arg(border, text_color));
    }
    const QJsonObject args = node.value(QStringLiteral("args")).toObject();
    const bool allowed = action.isEmpty() || context.allowed_actions.contains(action);
    button->setEnabled(allowed);
    if (!allowed) {
        button->setToolTip(QStringLiteral("组件未声明该操作"));
    } else if (!action.isEmpty()) {
        QObject::connect(button, &QPushButton::clicked, button,
                         [callback = context.on_action, action, args]() {
                             if (callback) callback(action, args);
                         });
    }
    button->setAccessibleName(text);
    return button;
}

QWidget* build_progress(const QJsonObject& node, const DeclarativeUiContext& context) {
    auto* bar = new QProgressBar();
    bar->setObjectName(QStringLiteral("negoneDeclProgress"));
    bar->setRange(0, 100);
    double value = node.value(QStringLiteral("value")).toDouble(0.0);
    if (value > 0.0 && value <= 1.0) value *= 100.0;
    bar->setValue(std::clamp(static_cast<int>(value), 0, 100));
    bar->setTextVisible(node.value(QStringLiteral("showText")).toBool(false));
    bar->setMaximumHeight(bar->isTextVisible() ? 16 : 6);
    const QString track = context.dark ? QStringLiteral("rgba(255,255,255,0.10)")
                                       : QStringLiteral("rgba(0,0,0,0.08)");
    bar->setStyleSheet(
        QStringLiteral("QProgressBar { border:none; border-radius:3px; background:%1;"
                       " color:%2; font-size:9px; }"
                       "QProgressBar::chunk { border-radius:3px; background:%3; }")
            .arg(track, context.dark ? QStringLiteral("#D1D1D6") : QStringLiteral("#3A3A3C"),
                 context.accent_color));
    return bar;
}

QWidget* build_divider(const DeclarativeUiContext& context) {
    auto* line = new QFrame();
    line->setObjectName(QStringLiteral("negoneDeclDivider"));
    line->setFrameShape(QFrame::HLine);
    line->setFixedHeight(1);
    line->setStyleSheet(QStringLiteral("QFrame { border:none; background:%1; }")
                            .arg(context.dark ? QStringLiteral("rgba(255,255,255,0.10)")
                                              : QStringLiteral("rgba(0,0,0,0.08)")));
    return line;
}

QWidget* build_image(const QJsonObject& node, const DeclarativeUiContext& context) {
    QString source = node.value(QStringLiteral("src")).toString();
    if (source.isEmpty()) return nullptr;
    if (source.startsWith(QStringLiteral("asset:"))) {
        source = source.mid(QString::fromLatin1("asset:").size());
    }
    const QDir root(context.package_dir);
    const QString root_path = root.canonicalPath();
    const QString canonical = QFileInfo(root.filePath(source)).canonicalFilePath();
    QString root_prefix = root_path;
    if (!root_prefix.endsWith(QLatin1Char('/'))) root_prefix += QLatin1Char('/');
    if (root_path.isEmpty() || canonical.isEmpty() ||
        !canonical.startsWith(root_prefix, Qt::CaseInsensitive)) {
        return nullptr;
    }
    static const QStringList extensions = {
        QStringLiteral(".png"), QStringLiteral(".jpg"), QStringLiteral(".jpeg"),
        QStringLiteral(".webp"), QStringLiteral(".gif"), QStringLiteral(".bmp"),
        QStringLiteral(".svg"), QStringLiteral(".ico")};
    bool allowed_extension = false;
    for (const auto& extension : extensions) {
        if (canonical.endsWith(extension, Qt::CaseInsensitive)) {
            allowed_extension = true;
            break;
        }
    }
    if (!allowed_extension) return nullptr;
    QImageReader reader(canonical);
    reader.setAutoTransform(true);
    const QSize source_size = reader.size();
    if (source_size.isValid() &&
        (source_size.width() > 8192 || source_size.height() > 8192)) {
        return nullptr;
    }
    const QImage image = reader.read();
    if (image.isNull() || image.width() > 8192 || image.height() > 8192) return nullptr;
    QPixmap pixmap = QPixmap::fromImage(image);
    int width = node.value(QStringLiteral("width")).toInt(0);
    int height = node.value(QStringLiteral("height")).toInt(0);
    width = std::clamp(width, 0, 1024);
    height = std::clamp(height, 0, 1024);
    if (width > 0 || height > 0) {
        pixmap = pixmap.scaled(width > 0 ? width : 4096, height > 0 ? height : 4096,
                               Qt::KeepAspectRatio, Qt::SmoothTransformation);
    } else if (pixmap.width() > 320) {
        pixmap = pixmap.scaledToWidth(320, Qt::SmoothTransformation);
    }
    auto* label = new QLabel();
    label->setObjectName(QStringLiteral("negoneDeclImage"));
    label->setAlignment(Qt::AlignCenter);
    label->setPixmap(pixmap);
    return label;
}

QWidget* build_node(const QJsonObject& node, const DeclarativeUiContext& context,
                    BuildState* state, int depth) {
    if (!consume_node(state, depth)) return nullptr;
    const QString type = node.value(QStringLiteral("type")).toString();
    if (type.isEmpty()) return nullptr;
    if (type == QStringLiteral("column") || type == QStringLiteral("row")) {
        auto* container = new QWidget();
        QBoxLayout* layout = nullptr;
        if (type == QStringLiteral("column")) {
            layout = new QVBoxLayout(container);
        } else {
            layout = new QHBoxLayout(container);
        }
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(std::clamp(node.value(QStringLiteral("gap")).toInt(4), 0, 32));
        populate_box(layout, node.value(QStringLiteral("children")).toArray(), context,
                     state, depth + 1);
        return container;
    }
    if (type == QStringLiteral("grid")) {
        return build_grid(node, context, state, depth + 1);
    }
    if (type == QStringLiteral("text")) return build_text(node, context);
    if (type == QStringLiteral("button")) return build_button(node, context);
    if (type == QStringLiteral("progress")) return build_progress(node, context);
    if (type == QStringLiteral("badge")) {
        QJsonObject text_node = node;
        text_node.insert(QStringLiteral("role"), QStringLiteral("chip"));
        return build_text(text_node, context);
    }
    if (type == QStringLiteral("divider")) return build_divider(context);
    if (type == QStringLiteral("image")) return build_image(node, context);
    // Unknown elements are ignored, but their children still render as a column.
    if (node.value(QStringLiteral("children")).isArray()) {
        QJsonObject fallback = node;
        fallback.insert(QStringLiteral("type"), QStringLiteral("column"));
        return build_node(fallback, context, state, depth + 1);
    }
    return nullptr;
}

}  // namespace

QWidget* build_declarative_ui(const QJsonObject& tree,
                              const DeclarativeUiContext& context, QWidget* parent,
                              QString* error) {
    if (error != nullptr) error->clear();
    BuildState state;
    QWidget* widget = build_node(tree, context, &state, 0);
    if (widget == nullptr || !state.error.isEmpty()) {
        if (error != nullptr) *error = state.error;
        delete widget;
        return nullptr;
    }
    if (parent != nullptr) widget->setParent(parent);
    return widget;
}

}  // namespace fennec::negone