#include "input_heatmap_widgets.h"

#include <QEvent>
#include <QFontMetrics>
#include <QImage>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>
#include <QToolTip>
#include <QtGlobal>

#include <algorithm>
#include <cmath>

#include "fennec/domain/screen_time/screen_time_model.h"

namespace fennec::ui {
namespace {

using fennec::domain::kScreenTimeHeatCells;
using fennec::domain::kScreenTimeHeatCols;
using fennec::domain::kScreenTimeHeatRows;

struct KeyDef {
    int code = 0;
    double x = 0;
    double y = 0;
    double w = 1;
    double h = 1;
    QString label;
};

QVector<KeyDef> make_key_defs() {
    QVector<KeyDef> out;
    const auto add = [&out](int code, double x, double y, double w, double h,
                            const QString& label) {
        out.push_back(KeyDef{code, x, y, w, h, label});
    };
    const auto key = [&add](int code, double x, double y, const QString& label) {
        add(code, x, y, 1.0, 1.0, label);
    };

    // Function row (Esc, F1-F12, nav top row).
    key(0x1B, 0.0, 0.0, QStringLiteral("Esc"));
    key(0x70, 2.0, 0.0, QStringLiteral("F1"));
    key(0x71, 3.0, 0.0, QStringLiteral("F2"));
    key(0x72, 4.0, 0.0, QStringLiteral("F3"));
    key(0x73, 5.0, 0.0, QStringLiteral("F4"));
    key(0x74, 6.5, 0.0, QStringLiteral("F5"));
    key(0x75, 7.5, 0.0, QStringLiteral("F6"));
    key(0x76, 8.5, 0.0, QStringLiteral("F7"));
    key(0x77, 9.5, 0.0, QStringLiteral("F8"));
    key(0x78, 11.0, 0.0, QStringLiteral("F9"));
    key(0x79, 12.0, 0.0, QStringLiteral("F10"));
    key(0x7A, 13.0, 0.0, QStringLiteral("F11"));
    key(0x7B, 14.0, 0.0, QStringLiteral("F12"));
    key(0x2C, 15.5, 0.0, QStringLiteral("Prt"));
    key(0x91, 16.5, 0.0, QStringLiteral("Scr"));
    key(0x13, 17.5, 0.0, QStringLiteral("Pau"));

    // Number row.
    key(0xC0, 0.0, 1.0, QStringLiteral("`"));
    static const int digits[10] = {0x31, 0x32, 0x33, 0x34, 0x35,
                                   0x36, 0x37, 0x38, 0x39, 0x30};
    for (int i = 0; i < 10; ++i) {
        const QString label = i < 9 ? QString::number(i + 1) : QStringLiteral("0");
        key(digits[i], 1.0 + static_cast<double>(i), 1.0, label);
    }
    key(0xBD, 11.0, 1.0, QStringLiteral("-"));
    key(0xBB, 12.0, 1.0, QStringLiteral("="));
    add(0x08, 13.0, 1.0, 2.0, 1.0, QStringLiteral("Back"));

    // QWERTY row.
    add(0x09, 0.0, 2.0, 1.5, 1.0, QStringLiteral("Tab"));
    static const char* const letters_qwerty[10] = {"Q", "W", "E", "R", "T",
                                                   "Y", "U", "I", "O", "P"};
    static const int qwerty_vk[10] = {0x51, 0x57, 0x45, 0x52, 0x54,
                                      0x59, 0x55, 0x49, 0x4F, 0x50};
    for (int i = 0; i < 10; ++i) {
        key(qwerty_vk[i], 1.5 + static_cast<double>(i), 2.0,
            QString::fromLatin1(letters_qwerty[i]));
    }
    key(0xDB, 11.5, 2.0, QStringLiteral("["));
    key(0xDD, 12.5, 2.0, QStringLiteral("]"));
    add(0xDC, 13.5, 2.0, 1.5, 1.0, QStringLiteral("\\"));

    // Home row.
    add(0x14, 0.0, 3.0, 1.75, 1.0, QStringLiteral("Caps"));
    static const char* const letters_home[9] = {"A", "S", "D", "F", "G",
                                                "H", "J", "K", "L"};
    static const int home_vk[9] = {0x41, 0x53, 0x44, 0x46, 0x47,
                                   0x48, 0x4A, 0x4B, 0x4C};
    for (int i = 0; i < 9; ++i) {
        key(home_vk[i], 1.75 + static_cast<double>(i), 3.0,
            QString::fromLatin1(letters_home[i]));
    }
    key(0xBA, 10.75, 3.0, QStringLiteral(";"));
    key(0xDE, 11.75, 3.0, QStringLiteral("'"));
    add(0x0D, 12.75, 3.0, 2.25, 1.0, QStringLiteral("Enter"));

    // Shift row.
    add(0xA0, 0.0, 4.0, 2.25, 1.0, QStringLiteral("Shift"));
    static const char* const letters_shift[7] = {"Z", "X", "C", "V", "B", "N", "M"};
    static const int shift_vk[7] = {0x5A, 0x58, 0x43, 0x56, 0x42, 0x4E, 0x4D};
    for (int i = 0; i < 7; ++i) {
        key(shift_vk[i], 2.25 + static_cast<double>(i), 4.0,
            QString::fromLatin1(letters_shift[i]));
    }
    key(0xBC, 9.25, 4.0, QStringLiteral(","));
    key(0xBE, 10.25, 4.0, QStringLiteral("."));
    key(0xBF, 11.25, 4.0, QStringLiteral("/"));
    add(0xA1, 12.25, 4.0, 2.75, 1.0, QStringLiteral("Shift"));

    // Bottom row.
    add(0xA2, 0.0, 5.0, 1.25, 1.0, QStringLiteral("Ctrl"));
    add(0x5B, 1.25, 5.0, 1.25, 1.0, QStringLiteral("Win"));
    add(0xA4, 2.5, 5.0, 1.25, 1.0, QStringLiteral("Alt"));
    add(0x20, 3.75, 5.0, 6.25, 1.0, QStringLiteral("Space"));
    add(0xA5, 10.0, 5.0, 1.25, 1.0, QStringLiteral("Alt"));
    add(0x5C, 11.25, 5.0, 1.25, 1.0, QStringLiteral("Win"));
    add(0x5D, 12.5, 5.0, 1.25, 1.0, QStringLiteral("Menu"));
    add(0xA3, 13.75, 5.0, 1.25, 1.0, QStringLiteral("Ctrl"));

    // Navigation cluster.
    key(0x2D, 15.5, 1.0, QStringLiteral("Ins"));
    key(0x24, 16.5, 1.0, QStringLiteral("Hom"));
    key(0x21, 17.5, 1.0, QStringLiteral("PgU"));
    key(0x2E, 15.5, 2.0, QStringLiteral("Del"));
    key(0x23, 16.5, 2.0, QStringLiteral("End"));
    key(0x22, 17.5, 2.0, QStringLiteral("PgD"));
    key(0x26, 16.5, 4.0, QStringLiteral("↑"));
    key(0x25, 15.5, 5.0, QStringLiteral("←"));
    key(0x28, 16.5, 5.0, QStringLiteral("↓"));
    key(0x27, 17.5, 5.0, QStringLiteral("→"));

    // Numpad (top row aligns with the number row; tall + and Enter).
    key(0x90, 19.0, 1.0, QStringLiteral("Num"));
    key(0x6F, 20.0, 1.0, QStringLiteral("/"));
    key(0x6A, 21.0, 1.0, QStringLiteral("*"));
    key(0x6D, 22.0, 1.0, QStringLiteral("-"));
    key(0x67, 19.0, 2.0, QStringLiteral("7"));
    key(0x68, 20.0, 2.0, QStringLiteral("8"));
    key(0x69, 21.0, 2.0, QStringLiteral("9"));
    add(0x6B, 22.0, 2.0, 1.0, 2.0, QStringLiteral("+"));
    key(0x64, 19.0, 3.0, QStringLiteral("4"));
    key(0x65, 20.0, 3.0, QStringLiteral("5"));
    key(0x66, 21.0, 3.0, QStringLiteral("6"));
    key(0x61, 19.0, 4.0, QStringLiteral("1"));
    key(0x62, 20.0, 4.0, QStringLiteral("2"));
    key(0x63, 21.0, 4.0, QStringLiteral("3"));
    add(0x10D, 22.0, 4.0, 1.0, 2.0, QStringLiteral("Ent"));
    add(0x60, 19.0, 5.0, 2.0, 1.0, QStringLiteral("0"));
    key(0x6E, 21.0, 5.0, QStringLiteral("."));

    return out;
}

const QVector<KeyDef>& key_defs() {
    static const QVector<KeyDef> defs = make_key_defs();
    return defs;
}

QColor blend(const QColor& a, const QColor& b, double t) {
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t,
                            a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t);
}

QColor heat_color(double t) {
    static const QColor low(QStringLiteral("#3482FF"));
    static const QColor mid(QStringLiteral("#FF9F0A"));
    static const QColor high(QStringLiteral("#FF3B30"));
    t = std::clamp(t, 0.0, 1.0);
    if (t <= 0.5) return blend(low, mid, t * 2.0);
    return blend(mid, high, (t - 0.5) * 2.0);
}

qint64 max_value(const QHash<int, qint64>& values) {
    qint64 max_count = 0;
    for (const qint64 value : values) max_count = std::max(max_count, value);
    return max_count;
}

qint64 sum_values(const QHash<int, qint64>& values) {
    qint64 total = 0;
    for (const qint64 value : values) total += value;
    return total;
}

double intensity(qint64 count, qint64 max_count) {
    if (count <= 0 || max_count <= 0) return 0.0;
    // Square-root scaling keeps rare keys/regions visible without letting the
    // most-used key saturate the whole color ramp.
    const double ratio = static_cast<double>(count) / static_cast<double>(max_count);
    return std::clamp(std::sqrt(ratio), 0.0, 1.0);
}

QImage heat_image(const QHash<int, qint64>& cells, const QColor& color,
                  qint64 max_count) {
    QImage image(kScreenTimeHeatCols, kScreenTimeHeatRows,
                 QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    for (auto it = cells.cbegin(); it != cells.cend(); ++it) {
        const int cell = it.key();
        if (cell < 0 || cell >= kScreenTimeHeatCells || it.value() <= 0) continue;
        const double t = intensity(it.value(), max_count);
        QColor pixel = color;
        pixel.setAlphaF(0.10 + 0.72 * t);
        image.setPixelColor(cell % kScreenTimeHeatCols, cell / kScreenTimeHeatCols,
                            pixel);
    }
    return image;
}

}  // namespace

KeyboardHeatmapWidget::KeyboardHeatmapWidget(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setMinimumSize(320, 220);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
}

void KeyboardHeatmapWidget::set_data(const QHash<int, qint64>& counts, bool dark) {
    counts_ = counts;
    dark_ = dark;
    hovered_code_ = -1;
    update();
}

void KeyboardHeatmapWidget::set_theme(bool dark) {
    if (dark_ == dark) return;
    dark_ = dark;
    update();
}

QSize KeyboardHeatmapWidget::sizeHint() const { return QSize(760, 270); }

void KeyboardHeatmapWidget::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    hits_.clear();

    const QColor base = dark_ ? QColor(QStringLiteral("#23252B"))
                              : QColor(QStringLiteral("#FFFFFF"));
    const QColor border = dark_ ? QColor(QStringLiteral("#3A3D46"))
                                : QColor(QStringLiteral("#E3E5EA"));
    const QColor label_color = dark_ ? QColor(QStringLiteral("#C9CED8"))
                                     : QColor(QStringLiteral("#3B404B"));
    const QColor muted = dark_ ? QColor(QStringLiteral("#858C99"))
                               : QColor(QStringLiteral("#98A0AC"));

    constexpr double kPadX = 10.0;
    constexpr double kPadTop = 8.0;
    constexpr double kFooter = 26.0;
    constexpr double kGap = 2.0;
    constexpr double kUnitsW = 23.0;
    constexpr double kUnitsH = 6.0;
    const double avail_w = width() - 2.0 * kPadX - (kUnitsW - 1.0) * kGap;
    const double avail_h =
        height() - kPadTop - kFooter - 8.0 - (kUnitsH - 1.0) * kGap;
    const double unit = std::min(avail_w / kUnitsW, avail_h / kUnitsH);
    if (unit < 4.0) return;

    const qint64 max_count = max_value(counts_);
    qint64 total = 0;
    for (const qint64 value : counts_) total += value;
    qint64 mapped_total = 0;
    for (const auto& def : key_defs()) mapped_total += counts_.value(def.code, 0);

    QFont font = painter.font();
    font.setPixelSize(std::max(6, static_cast<int>(std::min(11.0, unit * 0.34))));
    painter.setFont(font);
    const QFontMetrics metrics(font);
    const double radius = std::min(4.0, unit * 0.18);

    for (const auto& def : key_defs()) {
        const QRectF rect(kPadX + def.x * (unit + kGap),
                          kPadTop + def.y * (unit + kGap),
                          def.w * unit + (def.w - 1.0) * kGap,
                          def.h * unit + (def.h - 1.0) * kGap);
        if (rect.width() <= 1.0 || rect.height() <= 1.0) continue;
        hits_.push_back(Hit{rect, def.code, def.label});

        painter.setPen(QPen(border, 1.0));
        painter.setBrush(base);
        painter.drawRoundedRect(rect, radius, radius);

        const qint64 count = counts_.value(def.code, 0);
        const double t = intensity(count, max_count);
        QColor text_color = label_color;
        if (t > 0.0) {
            QColor fill = heat_color(t);
            fill.setAlphaF(0.14 + 0.70 * t);
            painter.setPen(Qt::NoPen);
            painter.setBrush(fill);
            painter.drawRoundedRect(rect.adjusted(1, 1, -1, -1), radius, radius);
            if (t > 0.55) text_color = QColor(QStringLiteral("#FFFFFF"));
        }
        painter.setPen(text_color);
        const int text_width = std::max(1, static_cast<int>(rect.width() - 4.0));
        const QString label = metrics.elidedText(def.label, Qt::ElideRight, text_width);
        painter.drawText(rect, Qt::AlignCenter, label);
    }

    // Footer: heat scale on the left, peak/other-key totals on the right.
    const double footer_y = height() - kFooter + 7.0;
    const QRectF gradient_rect(kPadX, footer_y + 3.0, 70.0, 7.0);
    QLinearGradient gradient(gradient_rect.topLeft(), gradient_rect.topRight());
    gradient.setColorAt(0.0, heat_color(0.15));
    gradient.setColorAt(0.5, heat_color(0.6));
    gradient.setColorAt(1.0, heat_color(1.0));
    painter.setPen(Qt::NoPen);
    painter.setBrush(gradient);
    painter.drawRoundedRect(gradient_rect, 3.5, 3.5);

    QFont footer_font = painter.font();
    footer_font.setPixelSize(10);
    painter.setFont(footer_font);
    painter.setPen(muted);
    painter.drawText(QRectF(kPadX + 76.0, footer_y, 16.0, 16.0),
                     Qt::AlignVCenter | Qt::AlignLeft, QStringLiteral("少"));
    painter.drawText(QRectF(kPadX + 94.0, footer_y, 16.0, 16.0),
                     Qt::AlignVCenter | Qt::AlignLeft, QStringLiteral("多"));

    const QString summary =
        total <= 0
            ? QStringLiteral("暂无按键数据")
            : QStringLiteral("峰值 %1 次 · 其他键 %2 次")
                  .arg(QLocale().toString(max_count),
                       QLocale().toString(std::max<qint64>(0, total - mapped_total)));
    painter.drawText(QRectF(kPadX + 120.0, footer_y, width() - kPadX * 2.0 - 120.0, 16.0),
                     Qt::AlignVCenter | Qt::AlignRight, summary);
}

void KeyboardHeatmapWidget::mouseMoveEvent(QMouseEvent* event) {
    for (const auto& hit : hits_) {
        if (!hit.rect.contains(event->position())) continue;
        if (hit.code == hovered_code_) return;
        hovered_code_ = hit.code;
        QToolTip::showText(
            event->globalPosition().toPoint(),
            QStringLiteral("%1 · %2 次")
                .arg(hit.label, QLocale().toString(counts_.value(hit.code, 0))),
            this);
        return;
    }
    if (hovered_code_ != -1) {
        hovered_code_ = -1;
        QToolTip::hideText();
    }
}

void KeyboardHeatmapWidget::leaveEvent(QEvent* event) {
    Q_UNUSED(event);
    hovered_code_ = -1;
    QToolTip::hideText();
}

PointerHeatmapWidget::PointerHeatmapWidget(QWidget* parent) : QWidget(parent) {
    setMinimumSize(320, 230);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
}

void PointerHeatmapWidget::set_data(const QHash<int, qint64>& moves,
                                    const QHash<int, qint64>& clicks, double aspect,
                                    bool dark) {
    moves_ = moves;
    clicks_ = clicks;
    if (aspect > 0.0 && std::isfinite(aspect)) aspect_ = aspect;
    dark_ = dark;
    update();
}

void PointerHeatmapWidget::set_layer(HeatLayer layer) {
    if (layer_ == layer) return;
    layer_ = layer;
    update();
}

void PointerHeatmapWidget::set_theme(bool dark) {
    if (dark_ == dark) return;
    dark_ = dark;
    update();
}

QSize PointerHeatmapWidget::sizeHint() const { return QSize(760, 300); }

void PointerHeatmapWidget::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    // The pointer map always uses a dark "monitor" surface so the blue/orange heat
    // stays legible in both themes; the card around it follows the theme.
    const QColor base = dark_ ? QColor(QStringLiteral("#0C0E12"))
                              : QColor(QStringLiteral("#111318"));
    const QColor border = QColor(QStringLiteral("#2B2F38"));
    const QColor label_color = dark_ ? QColor(QStringLiteral("#C9CED8"))
                                     : QColor(QStringLiteral("#3B404B"));
    const QColor muted = dark_ ? QColor(QStringLiteral("#858C99"))
                               : QColor(QStringLiteral("#98A0AC"));

    const QRectF area = QRectF(rect()).adjusted(14.0, 10.0, -14.0, -34.0);
    if (area.width() <= 4.0 || area.height() <= 4.0) return;
    const double wanted_aspect = std::clamp(aspect_, 1.0, 4.0);
    double screen_w = area.width();
    double screen_h = screen_w / wanted_aspect;
    if (screen_h > area.height()) {
        screen_h = area.height();
        screen_w = screen_h * wanted_aspect;
    }
    const QRectF screen(area.center().x() - screen_w / 2.0,
                        area.center().y() - screen_h / 2.0, screen_w, screen_h);

    painter.setPen(QPen(border, 1.0));
    painter.setBrush(base);
    painter.drawRoundedRect(screen, 8.0, 8.0);

    const bool show_move = layer_ == HeatLayer::Move || layer_ == HeatLayer::Both;
    const bool show_click = layer_ == HeatLayer::Click || layer_ == HeatLayer::Both;
    const bool move_empty = moves_.isEmpty();
    const bool click_empty = clicks_.isEmpty();

    painter.save();
    QPainterPath clip;
    clip.addRoundedRect(screen, 8.0, 8.0);
    painter.setClipPath(clip);

    if (show_move && !move_empty) {
        painter.drawImage(screen,
                          heat_image(moves_, QColor(QStringLiteral("#3482FF")),
                                     max_value(moves_)));
    }
    if (show_click && !click_empty) {
        painter.drawImage(screen,
                          heat_image(clicks_, QColor(QStringLiteral("#FF6B35")),
                                     max_value(clicks_)));
    }
    painter.restore();

    const bool has_data = (show_move && !move_empty) || (show_click && !click_empty);
    if (!has_data) {
        QFont empty_font = painter.font();
        empty_font.setPixelSize(12);
        painter.setFont(empty_font);
        painter.setPen(muted);
        painter.drawText(screen, Qt::AlignCenter, QStringLiteral("暂无热点数据"));
    }

    // Footer legend.
    const double footer_y = height() - 26.0;
    QFont footer_font = painter.font();
    footer_font.setPixelSize(10);
    painter.setFont(footer_font);
    const QLocale locale;

    double x = 14.0;
    const auto draw_dot = [&](const QColor& color) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawEllipse(QPointF(x + 4.0, footer_y + 8.0), 4.0, 4.0);
        x += 14.0;
    };
    painter.setPen(label_color);
    draw_dot(QColor(QStringLiteral("#3482FF")));
    const QString move_text =
        QStringLiteral("移动 %1").arg(locale.toString(sum_values(moves_)));
    painter.drawText(QPointF(x, footer_y + 12.0), move_text);
    x += QFontMetrics(footer_font).horizontalAdvance(move_text) + 18.0;
    draw_dot(QColor(QStringLiteral("#FF6B35")));
    const QString click_text =
        QStringLiteral("点击 %1").arg(locale.toString(sum_values(clicks_)));
    painter.drawText(QPointF(x, footer_y + 12.0), click_text);

    painter.setPen(muted);
    painter.drawText(QRectF(0, footer_y, width() - 14.0, 16.0),
                     Qt::AlignVCenter | Qt::AlignRight,
                     QStringLiteral("虚拟桌面 128×72 网格"));
}

}  // namespace fennec::ui