#include "widgets_resources.h"

#include <QColor>
#include <QFontMetrics>
#include <QGridLayout>
#include <QHideEvent>
#include <QHBoxLayout>
#include <QJsonObject>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QResizeEvent>
#include <QShowEvent>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

#include "system_metrics.h"

namespace fennec::negone {
namespace {

enum class ResourceStyle { Bars, Rings, Numbers };
enum class MetricKind { Cpu, Memory, Gpu, Vram, Disk, Network };

struct MetricDisplay {
    MetricKind kind = MetricKind::Cpu;
    QString label;
    bool percent_valid = false;
    double percent = 0.0;
    QString value;
    QString detail;
    QString compact_detail;
    QColor color;
};

QColor metric_color(MetricKind kind) {
    switch (kind) {
        case MetricKind::Cpu:
            return QColor(0x34, 0x82, 0xFF);
        case MetricKind::Memory:
            return QColor(0x35, 0xC7, 0x59);
        case MetricKind::Gpu:
            return QColor(0xFF, 0x9F, 0x0A);
        case MetricKind::Vram:
            return QColor(0xBF, 0x5A, 0xF2);
        case MetricKind::Disk:
            return QColor(0x64, 0xD2, 0xFF);
        case MetricKind::Network:
            return QColor(0x8E, 0x8E, 0x93);
    }
    return QColor(0x34, 0x82, 0xFF);
}

QColor gate_color(const MetricDisplay& metric) {
    if (metric.percent_valid && metric.percent >= 90.0) {
        return QColor(0xFF, 0x45, 0x3A);
    }
    return metric.color;
}

QString percent_text(bool valid, double percent) {
    if (!valid) return QStringLiteral("—");
    return QStringLiteral("%1%").arg(static_cast<int>(std::lround(percent)));
}

QString short_gpu_name(const GpuMetrics& gpu) {
    QString name = gpu.name;
    if (name.startsWith(QStringLiteral("NVIDIA GeForce "))) {
        name.remove(0, 15);
    } else if (name.startsWith(QStringLiteral("AMD "))) {
        name.remove(0, 4);
    } else if (name.startsWith(QStringLiteral("Intel(R) "))) {
        name.remove(0, 10);
    }
    return name.isEmpty() ? QStringLiteral("显卡") : name;
}

QString short_gpu_error(const QString& error) {
    if (error.contains(QStringLiteral("计数器"))) return QStringLiteral("计数器不可用");
    return error;
}

QString compact_size_pair(quint64 used, quint64 total, bool whole_gb) {
    constexpr double gb = 1024.0 * 1024.0 * 1024.0;
    if (total >= static_cast<quint64>(gb)) {
        if (whole_gb) {
            return QStringLiteral("%1/%2 GB")
                .arg(static_cast<qulonglong>(std::llround(used / gb)))
                .arg(static_cast<qulonglong>(std::llround(total / gb)));
        }
        return QStringLiteral("%1/%2 GB")
            .arg(QString::number(used / gb, 'f', 1),
                 QString::number(total / gb, 'f', 1));
    }
    return QStringLiteral("%1/%2").arg(format_bytes(used), format_bytes(total));
}

MetricDisplay cpu_metric(const ResourceMetrics& metrics) {
    MetricDisplay metric;
    metric.kind = MetricKind::Cpu;
    metric.label = QStringLiteral("CPU");
    metric.color = metric_color(metric.kind);
    metric.percent_valid = metrics.cpu_valid;
    metric.percent = metrics.cpu_percent;
    metric.value = percent_text(metrics.cpu_valid, metrics.cpu_percent);
    return metric;
}

MetricDisplay memory_metric(const ResourceMetrics& metrics) {
    MetricDisplay metric;
    metric.kind = MetricKind::Memory;
    metric.label = QStringLiteral("内存");
    metric.color = metric_color(metric.kind);
    metric.percent_valid = metrics.memory_valid;
    metric.percent = metrics.memory_percent;
    metric.value = percent_text(metrics.memory_valid, metrics.memory_percent);
    if (metrics.memory_valid) {
        metric.detail = QStringLiteral("%1 / %2")
                            .arg(format_bytes(metrics.memory_used),
                                 format_bytes(metrics.memory_total));
        metric.compact_detail =
            compact_size_pair(metrics.memory_used, metrics.memory_total, false);
    }
    return metric;
}

MetricDisplay gpu_metric(const ResourceMetrics& metrics) {
    MetricDisplay metric;
    metric.kind = MetricKind::Gpu;
    metric.label = QStringLiteral("显卡");
    metric.color = metric_color(metric.kind);
    metric.percent_valid = metrics.gpu.available && metrics.gpu.utilization_valid;
    metric.percent = metrics.gpu.utilization_percent;
    metric.value = percent_text(metric.percent_valid, metric.percent);
    if (!metrics.gpu.available) {
        metric.detail =
            metrics.gpu.error.isEmpty() ? QStringLiteral("未检测到硬件显卡")
                                        : short_gpu_error(metrics.gpu.error);
    } else {
        metric.detail = short_gpu_name(metrics.gpu);
        if (!metrics.gpu.utilization_valid && !metrics.gpu.error.isEmpty()) {
            metric.detail += QStringLiteral(" · ") + short_gpu_error(metrics.gpu.error);
        }
        metric.compact_detail = short_gpu_name(metrics.gpu);
    }
    return metric;
}

MetricDisplay vram_metric(const ResourceMetrics& metrics) {
    MetricDisplay metric;
    metric.kind = MetricKind::Vram;
    metric.label = QStringLiteral("显存");
    metric.color = metric_color(metric.kind);
    const bool valid =
        metrics.gpu.available && metrics.gpu.memory_valid && metrics.gpu.memory_total > 0;
    metric.percent_valid = valid;
    if (valid) {
        metric.percent = used_percent(metrics.gpu.memory_used, metrics.gpu.memory_total);
        metric.value = percent_text(true, metric.percent);
        metric.detail = QStringLiteral("%1 / %2")
                            .arg(format_bytes(metrics.gpu.memory_used),
                                 format_bytes(metrics.gpu.memory_total));
        metric.compact_detail = compact_size_pair(metrics.gpu.memory_used,
                                                    metrics.gpu.memory_total, false);
    } else if (metrics.gpu.available && metrics.gpu.memory_total_known) {
        metric.value = QStringLiteral("—");
        metric.detail = QStringLiteral("容量 %1").arg(format_bytes(metrics.gpu.memory_total));
    } else {
        metric.value = QStringLiteral("—");
    }
    return metric;
}

MetricDisplay disk_metric(const ResourceMetrics& metrics) {
    MetricDisplay metric;
    metric.kind = MetricKind::Disk;
    metric.label = QStringLiteral("磁盘");
    metric.color = metric_color(metric.kind);
    metric.percent_valid = metrics.disk_valid;
    metric.percent = metrics.disk_percent;
    metric.value = percent_text(metrics.disk_valid, metrics.disk_percent);
    if (metrics.disk_valid) {
        metric.detail = QStringLiteral("%1 / %2")
                            .arg(format_bytes(metrics.disk_used),
                                 format_bytes(metrics.disk_total));
        metric.compact_detail =
            compact_size_pair(metrics.disk_used, metrics.disk_total, true);
    }
    return metric;
}

MetricDisplay network_metric(const ResourceMetrics& metrics) {
    MetricDisplay metric;
    metric.kind = MetricKind::Network;
    metric.label = QStringLiteral("网络");
    metric.color = metric_color(metric.kind);
    if (metrics.network_valid) {
        metric.value = QStringLiteral("↓ %1  ↑ %2")
                           .arg(format_rate(metrics.rx_bps), format_rate(metrics.tx_bps));
    } else {
        metric.value = QStringLiteral("—");
    }
    return metric;
}

QVector<MetricDisplay> build_metrics(const ResourceMetrics& metrics) {
    return {cpu_metric(metrics), memory_metric(metrics), gpu_metric(metrics),
            vram_metric(metrics), disk_metric(metrics), network_metric(metrics)};
}

QString network_text(const ResourceMetrics& metrics) {
    if (!metrics.network_valid) return QStringLiteral("网络 —");
    return QStringLiteral("↓ %1  ↑ %2")
        .arg(format_rate(metrics.rx_bps), format_rate(metrics.tx_bps));
}

QString footer_disk(const ResourceMetrics& metrics) {
    if (!metrics.disk_valid) return QStringLiteral("磁盘 —");
    return QStringLiteral("磁盘 %1").arg(percent_text(true, metrics.disk_percent));
}

QString footer_vram(const ResourceMetrics& metrics) {
    if (!metrics.gpu.available || !metrics.gpu.memory_valid || metrics.gpu.memory_total == 0) {
        return QStringLiteral("显存 —");
    }
    return QStringLiteral("显存 %1").arg(
        percent_text(true, used_percent(metrics.gpu.memory_used, metrics.gpu.memory_total)));
}

QColor track_color(bool dark) {
    return dark ? QColor(255, 255, 255, 26) : QColor(0, 0, 0, 22);
}

class MetricBar final : public QWidget {
public:
    explicit MetricBar(QWidget* parent = nullptr) : QWidget(parent) {
        setFixedHeight(6);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

    void setValue(bool valid, double percent, const QColor& color, bool dark) {
        valid_ = valid;
        percent_ = std::clamp(percent, 0.0, 100.0);
        color_ = color;
        dark_ = dark;
        update();
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const QRectF track = QRectF(rect()).adjusted(0.0, 0.5, 0.0, -0.5);
        painter.setPen(Qt::NoPen);
        painter.setBrush(track_color(dark_));
        painter.drawRoundedRect(track, track.height() / 2.0, track.height() / 2.0);
        if (!valid_ || percent_ <= 0.0) return;
        QRectF fill = track;
        fill.setWidth(std::max(4.0, track.width() * percent_ / 100.0));
        painter.setBrush(color_);
        painter.drawRoundedRect(fill, fill.height() / 2.0, fill.height() / 2.0);
    }

private:
    bool valid_ = false;
    double percent_ = 0.0;
    QColor color_;
    bool dark_ = true;
};

class HistoryChart final : public QWidget {
public:
    struct Series {
        QString label;
        QVector<double> values;
        QColor color;
    };

    explicit HistoryChart(bool dark, QWidget* parent = nullptr)
        : QWidget(parent), dark_(dark) {
        setMinimumHeight(40);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setAccessibleName(QStringLiteral("资源历史曲线"));
    }

    void setSeries(const QVector<Series>& series) {
        series_ = series;
        update();
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        painter.setPen(Qt::NoPen);
        painter.setBrush(dark_ ? QColor(255, 255, 255, 14) : QColor(0, 0, 0, 10));
        painter.drawRoundedRect(box, 8.0, 8.0);

        const bool show_legend = box.height() >= 55.0;
        const double left = 7.0;
        const double right = box.width() - 7.0;
        const double top = show_legend ? 20.0 : 6.0;
        const double bottom = box.height() - 6.0;
        if (right <= left || bottom <= top) return;

        if (show_legend) {
            QFont font = painter.font();
            font.setPixelSize(8);
            painter.setFont(font);
            const QFontMetrics metrics(font);
            const QColor text_color = dark_ ? QColor(0x8A, 0x8D, 0x96)
                                            : QColor(0x5A, 0x5D, 0x66);
            double x = 9.0;
            for (const auto& series : series_) {
                painter.setPen(QPen(series.color, 2.0, Qt::SolidLine, Qt::RoundCap));
                painter.drawLine(QPointF(x, 11.0), QPointF(x + 8.0, 11.0));
                painter.setPen(text_color);
                painter.drawText(QPointF(x + 11.0, 13.5), series.label);
                x += 11.0 + metrics.horizontalAdvance(series.label) + 12.0;
                if (x > right - 30.0) break;
            }
        }

        QColor grid = dark_ ? QColor(255, 255, 255, 32) : QColor(0, 0, 0, 22);
        painter.setPen(QPen(grid, 1.0));
        for (int i = 1; i < 4; ++i) {
            const double y = top + (bottom - top) * static_cast<double>(i) / 4.0;
            painter.drawLine(QPointF(left, y), QPointF(right, y));
        }

        for (const auto& series : series_) {
            if (series.values.size() < 2) continue;
            QPainterPath path;
            const int count = series.values.size();
            for (int i = 0; i < count; ++i) {
                const double x = left + (right - left) * static_cast<double>(i) /
                                            static_cast<double>(count - 1);
                const double value = std::clamp(series.values.at(i), 0.0, 100.0);
                const double y = top + (bottom - top) * (1.0 - value / 100.0);
                if (i == 0) {
                    path.moveTo(x, y);
                } else {
                    path.lineTo(x, y);
                }
            }
            QColor color = series.color;
            color.setAlpha(210);
            painter.setPen(QPen(color, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter.drawPath(path);
        }
    }

private:
    bool dark_ = true;
    QVector<Series> series_;
};

class MetricRing final : public QWidget {
public:
    explicit MetricRing(QWidget* parent = nullptr) : QWidget(parent) {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        value_ = new QLabel(QStringLiteral("—"), this);
        value_->setObjectName(QStringLiteral("negoneResourceRingValue"));
        value_->setAlignment(Qt::AlignCenter);
        layout->addWidget(value_, 1);
    }

    void setValue(bool valid, double percent, const QColor& color, bool dark) {
        valid_ = valid;
        percent_ = std::clamp(percent, 0.0, 100.0);
        color_ = color;
        dark_ = dark;
        value_->setText(percent_text(valid, percent_));
        setAccessibleName(percent_text(valid, percent_));
        update();
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const qreal pen_width = std::max(3.0, width() / 12.0);
        QRectF ring = QRectF(rect()).adjusted(pen_width, pen_width, -pen_width, -pen_width);
        QPen track(track_color(dark_), pen_width);
        track.setCapStyle(Qt::RoundCap);
        painter.setPen(track);
        painter.drawArc(ring, 0, 360 * 16);
        if (!valid_ || percent_ <= 0.0) return;
        QPen fill(color_, pen_width);
        fill.setCapStyle(Qt::RoundCap);
        painter.setPen(fill);
        painter.drawArc(ring, 90 * 16,
                        -static_cast<int>(std::lround(percent_ * 360.0 * 16.0 / 100.0)));
    }

private:
    bool valid_ = false;
    double percent_ = 0.0;
    QColor color_;
    bool dark_ = true;
    QLabel* value_ = nullptr;
};

class BarRow final : public QWidget {
public:
    BarRow(const QString& label, MetricKind kind, bool dark, QWidget* parent = nullptr)
        : QWidget(parent), kind_(kind), dark_(dark) {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(1);
        auto* top = new QHBoxLayout();
        top->setContentsMargins(0, 0, 0, 0);
        top->setSpacing(6);
        label_ = new QLabel(label, this);
        label_->setObjectName(QStringLiteral("negoneResourceLabel"));
        label_->setFixedWidth(34);
        label_->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        bar_ = new MetricBar(this);
        value_ = new QLabel(QStringLiteral("—"), this);
        value_->setObjectName(QStringLiteral("negoneResourceValue"));
        value_->setFixedWidth(42);
        value_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        top->addWidget(label_);
        top->addWidget(bar_, 1);
        top->addWidget(value_);
        layout->addLayout(top);

        auto* detail_row = new QHBoxLayout();
        detail_row->setContentsMargins(0, 0, 0, 0);
        detail_row->addSpacing(40);
        detail_ = new QLabel(this);
        detail_->setObjectName(QStringLiteral("negoneResourceDetail"));
        detail_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        detail_->setFixedHeight(13);
        detail_row->addWidget(detail_, 1);
        layout->addLayout(detail_row);

        setAttribute(Qt::WA_TransparentForMouseEvents);
    }

    void setMetric(const MetricDisplay& metric) {
        value_->setText(metric.value);
        bar_->setValue(metric.percent_valid, metric.percent, gate_color(metric), dark_);
        const QString visible_detail =
            metric.compact_detail.isEmpty() ? metric.detail : metric.compact_detail;
        detail_->setText(visible_detail);
        detail_->setToolTip(metric.detail);
        detail_->setVisible(show_detail_);
        label_->setText(metric.label);
        setToolTip(metric.detail.isEmpty() ? metric.value
                                           : metric.value + QStringLiteral(" · ") +
                                                 metric.detail);
        setAccessibleName(metric.label + QStringLiteral(" ") + metric.value +
                          (metric.detail.isEmpty() ? QString()
                                                   : QStringLiteral(" ") + metric.detail));
        update();
    }

    void setDetailVisible(bool visible) {
        show_detail_ = visible;
        detail_->setVisible(visible);
    }

private:
    MetricKind kind_ = MetricKind::Cpu;
    bool dark_ = true;
    bool show_detail_ = false;
    QLabel* label_ = nullptr;
    QLabel* value_ = nullptr;
    QLabel* detail_ = nullptr;
    MetricBar* bar_ = nullptr;
};

class ResourceView : public QWidget {
public:
    explicit ResourceView(bool dark, QWidget* parent = nullptr)
        : QWidget(parent), dark_(dark) {}
    virtual void setMetrics(const ResourceMetrics& metrics) = 0;

protected:
    bool dark_ = true;
};

class BarsView final : public ResourceView {
public:
    BarsView(bool dark, bool show_history, QWidget* parent = nullptr)
        : ResourceView(dark, parent), show_history_(show_history) {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(3);
        cpu_ = new BarRow(QStringLiteral("CPU"), MetricKind::Cpu, dark_, this);
        memory_ = new BarRow(QStringLiteral("内存"), MetricKind::Memory, dark_, this);
        gpu_ = new BarRow(QStringLiteral("显卡"), MetricKind::Gpu, dark_, this);
        vram_ = new BarRow(QStringLiteral("显存"), MetricKind::Vram, dark_, this);
        disk_ = new BarRow(QStringLiteral("磁盘"), MetricKind::Disk, dark_, this);
        history_ = new HistoryChart(dark_, this);
        history_->setVisible(false);
        footer_ = new QLabel(this);
        footer_->setObjectName(QStringLiteral("negoneResourceFooter"));
        footer_->setWordWrap(true);
        layout->addWidget(cpu_);
        layout->addWidget(memory_);
        layout->addWidget(gpu_);
        layout->addWidget(vram_);
        layout->addWidget(disk_);
        layout->addWidget(history_);
        layout->addWidget(footer_);
        layout->addStretch(1);
    }

    void setMetrics(const ResourceMetrics& metrics) override {
        metrics_ = metrics;
        const auto displays = build_metrics(metrics);
        cpu_->setMetric(displays.at(0));
        memory_->setMetric(displays.at(1));
        gpu_->setMetric(displays.at(2));
        vram_->setMetric(displays.at(3));
        disk_->setMetric(displays.at(4));
        if (metrics.cpu_valid) cpu_history_.push(metrics.cpu_percent);
        if (metrics.memory_valid) memory_history_.push(metrics.memory_percent);
        if (metrics.gpu.utilization_valid) gpu_history_.push(metrics.gpu.utilization_percent);
        update_history_chart();
        relayout();
        update_footer();
    }

protected:
    void resizeEvent(QResizeEvent* event) override {
        ResourceView::resizeEvent(event);
        relayout();
    }

private:
    void update_history_chart() {
        QVector<HistoryChart::Series> series;
        series.push_back({QStringLiteral("CPU"), cpu_history_.values(),
                          metric_color(MetricKind::Cpu)});
        series.push_back({QStringLiteral("内存"), memory_history_.values(),
                          metric_color(MetricKind::Memory)});
        series.push_back({QStringLiteral("显卡"), gpu_history_.values(),
                          metric_color(MetricKind::Gpu)});
        history_->setSeries(series);
    }

    void relayout() {
        const bool tall = height() >= 250;
        const bool narrow = width() < 260;
        const bool show_detail = (width() >= 300 && height() >= 140) ||
                                (width() >= 180 && height() >= 250);
        const bool show_vram = height() >= 130;
        const bool show_disk = tall;
        const bool show_history_chart = tall && show_history_ && width() >= 300;
        if (tall == tall_ && narrow == narrow_ && show_detail == show_detail_ &&
            show_vram == show_vram_ && show_disk == show_disk_ &&
            show_history_chart == show_history_chart_) {
            return;
        }
        tall_ = tall;
        narrow_ = narrow;
        show_detail_ = show_detail;
        show_vram_ = show_vram;
        show_disk_ = show_disk;
        show_history_chart_ = show_history_chart;
        vram_->setVisible(show_vram);
        disk_->setVisible(show_disk);
        for (BarRow* row : {cpu_, memory_, gpu_, vram_, disk_}) {
            row->setDetailVisible(show_detail);
        }
        history_->setVisible(show_history_chart_);
        if (show_history_chart_) {
            history_->setFixedHeight(std::clamp(height() - 190, 40, 150));
        }
        update_footer();
    }

    void update_footer() {
        if (show_disk_) {
            footer_->setText(network_text(metrics_));
            return;
        }
        if (!narrow_) {
            footer_->setText(QStringLiteral("%1  ·  %2")
                                 .arg(footer_disk(metrics_), network_text(metrics_)));
            return;
        }
        if (show_vram_) {
            footer_->setText(QStringLiteral("%1\n%2")
                                 .arg(footer_disk(metrics_), network_text(metrics_)));
            return;
        }
        footer_->setText(QStringLiteral("%1 · %2\n%3")
                             .arg(footer_vram(metrics_), footer_disk(metrics_),
                                  network_text(metrics_)));
    }

    bool show_history_ = true;
    bool tall_ = false;
    bool narrow_ = false;
    bool show_detail_ = false;
    bool show_vram_ = false;
    bool show_disk_ = false;
    bool show_history_chart_ = false;
    ResourceMetrics metrics_;
    BarRow* cpu_ = nullptr;
    BarRow* memory_ = nullptr;
    BarRow* gpu_ = nullptr;
    BarRow* vram_ = nullptr;
    BarRow* disk_ = nullptr;
    HistoryChart* history_ = nullptr;
    QLabel* footer_ = nullptr;
    MetricHistory cpu_history_{60};
    MetricHistory memory_history_{60};
    MetricHistory gpu_history_{60};
};

class RingCell final : public QWidget {
public:
    RingCell(const QString& label, MetricKind kind, bool dark, QWidget* parent = nullptr)
        : QWidget(parent), kind_(kind), dark_(dark) {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(1);
        layout->setAlignment(Qt::AlignHCenter);
        ring_ = new MetricRing(this);
        label_ = new QLabel(label, this);
        label_->setObjectName(QStringLiteral("negoneResourceLabel"));
        label_->setAlignment(Qt::AlignCenter);
        detail_ = new QLabel(this);
        detail_->setObjectName(QStringLiteral("negoneResourceDetail"));
        detail_->setAlignment(Qt::AlignCenter);
        detail_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        detail_->setFixedHeight(13);
        layout->addWidget(ring_, 0, Qt::AlignHCenter);
        layout->addWidget(label_, 0, Qt::AlignHCenter);
        layout->addWidget(detail_, 0, Qt::AlignHCenter);
    }

    void setRingSize(int size) { ring_->setFixedSize(size, size); }

    void setMetric(const MetricDisplay& metric) {
        ring_->setValue(metric.percent_valid, metric.percent, gate_color(metric), dark_);
        label_->setText(metric.label);
        const QString visible_detail =
            metric.compact_detail.isEmpty() ? metric.detail : metric.compact_detail;
        detail_->setText(visible_detail);
        detail_->setToolTip(metric.detail);
        detail_->setVisible(show_detail_);
        setToolTip(metric.detail.isEmpty() ? metric.value
                                           : metric.value + QStringLiteral(" · ") +
                                                 metric.detail);
        setAccessibleName(metric.label + QStringLiteral(" ") + metric.value +
                          (metric.detail.isEmpty() ? QString()
                                                   : QStringLiteral(" ") + metric.detail));
    }

    void setDetailVisible(bool visible) {
        show_detail_ = visible;
        detail_->setVisible(visible);
    }

private:
    MetricKind kind_ = MetricKind::Cpu;
    bool dark_ = true;
    bool show_detail_ = false;
    MetricRing* ring_ = nullptr;
    QLabel* label_ = nullptr;
    QLabel* detail_ = nullptr;
};

class RingsView final : public ResourceView {
public:
    explicit RingsView(bool dark, QWidget* parent = nullptr) : ResourceView(dark, parent) {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(2);
        grid_ = new QGridLayout();
        grid_->setContentsMargins(0, 0, 0, 0);
        grid_->setHorizontalSpacing(4);
        grid_->setVerticalSpacing(4);
        layout->addLayout(grid_);
        footer_ = new QLabel(this);
        footer_->setObjectName(QStringLiteral("negoneResourceFooter"));
        footer_->setAlignment(Qt::AlignCenter);
        footer_->setWordWrap(true);
        layout->addWidget(footer_);
        layout->addStretch(1);
        cpu_ = new RingCell(QStringLiteral("CPU"), MetricKind::Cpu, dark_, this);
        memory_ = new RingCell(QStringLiteral("内存"), MetricKind::Memory, dark_, this);
        gpu_ = new RingCell(QStringLiteral("显卡"), MetricKind::Gpu, dark_, this);
        vram_ = new RingCell(QStringLiteral("显存"), MetricKind::Vram, dark_, this);
        disk_ = new RingCell(QStringLiteral("磁盘"), MetricKind::Disk, dark_, this);
    }

    void setMetrics(const ResourceMetrics& metrics) override {
        metrics_ = metrics;
        const auto displays = build_metrics(metrics);
        cpu_->setMetric(displays.at(0));
        memory_->setMetric(displays.at(1));
        gpu_->setMetric(displays.at(2));
        vram_->setMetric(displays.at(3));
        disk_->setMetric(displays.at(4));
        update_footer();
    }

protected:
    void resizeEvent(QResizeEvent* event) override {
        ResourceView::resizeEvent(event);
        relayout();
    }

    void showEvent(QShowEvent* event) override {
        ResourceView::showEvent(event);
        relayout();
    }

private:
    void relayout() {
        const bool tall = height() >= 250;
        const bool narrow = width() < 260;
        const int columns = narrow ? 2 : 3;
        const int ring_size = tall ? (narrow ? 46 : 88)
                                   : (narrow ? 46 : 68);
        const bool show_detail = !narrow || tall;
        const bool show_vram = tall || narrow;
        const bool show_disk = tall;
        if (tall == tall_ && narrow == narrow_ && columns == columns_ &&
            ring_size == ring_size_ && show_detail == show_detail_ &&
            show_vram == show_vram_ && show_disk == show_disk_) {
            return;
        }
        tall_ = tall;
        narrow_ = narrow;
        columns_ = columns;
        ring_size_ = ring_size;
        show_detail_ = show_detail;
        show_vram_ = show_vram;
        show_disk_ = show_disk;

        while (QLayoutItem* item = grid_->takeAt(0)) delete item;
        QVector<RingCell*> cells;
        cells.push_back(cpu_);
        cells.push_back(memory_);
        cells.push_back(gpu_);
        if (show_vram_) cells.push_back(vram_);
        if (show_disk_) cells.push_back(disk_);
        vram_->setVisible(show_vram_);
        disk_->setVisible(show_disk_);
        for (int i = 0; i < cells.size(); ++i) {
            RingCell* cell = cells.at(i);
            cell->setRingSize(ring_size_);
            cell->setDetailVisible(show_detail_);
            grid_->addWidget(cell, i / columns_, i % columns_, Qt::AlignCenter);
        }
        update_footer();
    }

    void update_footer() {
        if (show_disk_) {
            footer_->setText(network_text(metrics_));
            return;
        }
        if (show_vram_) {
            footer_->setText(QStringLiteral("%1\n%2")
                                 .arg(footer_disk(metrics_), network_text(metrics_)));
            return;
        }
        footer_->setText(QStringLiteral("%1 · %2\n%3")
                             .arg(footer_vram(metrics_), footer_disk(metrics_),
                                  network_text(metrics_)));
    }

    bool tall_ = false;
    bool narrow_ = false;
    int columns_ = 0;
    int ring_size_ = 0;
    bool show_detail_ = false;
    bool show_vram_ = false;
    bool show_disk_ = false;
    ResourceMetrics metrics_;
    QGridLayout* grid_ = nullptr;
    QLabel* footer_ = nullptr;
    RingCell* cpu_ = nullptr;
    RingCell* memory_ = nullptr;
    RingCell* gpu_ = nullptr;
    RingCell* vram_ = nullptr;
    RingCell* disk_ = nullptr;
};

class NumberCell final : public QWidget {
public:
    NumberCell(MetricKind kind, bool dark, QWidget* parent = nullptr)
        : QWidget(parent), kind_(kind), dark_(dark) {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        label_ = new QLabel(this);
        label_->setObjectName(QStringLiteral("negoneResourceLabel"));
        value_ = new QLabel(QStringLiteral("—"), this);
        value_->setObjectName(kind == MetricKind::Network
                                  ? QStringLiteral("negoneResourceNetworkValue")
                                  : QStringLiteral("negoneResourceNumberValue"));
        value_->setWordWrap(true);
        detail_ = new QLabel(this);
        detail_->setObjectName(QStringLiteral("negoneResourceDetail"));
        detail_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        layout->addWidget(label_);
        layout->addWidget(value_);
        layout->addWidget(detail_);
    }

    void setMetric(const MetricDisplay& metric) {
        label_->setText(metric.label);
        value_->setText(metric.value);
        detail_->setText(metric.detail);
        detail_->setToolTip(metric.detail);
        detail_->setVisible(show_detail_ && !metric.detail.isEmpty());
        setToolTip(metric.detail.isEmpty() ? metric.value
                                           : metric.value + QStringLiteral(" · ") +
                                                 metric.detail);
        setAccessibleName(metric.label + QStringLiteral(" ") + metric.value +
                          (metric.detail.isEmpty() ? QString()
                                                   : QStringLiteral(" ") + metric.detail));
    }

    void setDetailVisible(bool visible) {
        show_detail_ = visible;
        detail_->setVisible(visible && !detail_->text().isEmpty());
    }

private:
    MetricKind kind_ = MetricKind::Cpu;
    bool dark_ = true;
    bool show_detail_ = false;
    QLabel* label_ = nullptr;
    QLabel* value_ = nullptr;
    QLabel* detail_ = nullptr;
};

class NumbersView final : public ResourceView {
public:
    explicit NumbersView(bool dark, QWidget* parent = nullptr) : ResourceView(dark, parent) {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        grid_ = new QGridLayout();
        grid_->setContentsMargins(0, 0, 0, 0);
        grid_->setHorizontalSpacing(8);
        grid_->setVerticalSpacing(4);
        grid_->setColumnStretch(0, 1);
        grid_->setColumnStretch(1, 1);
        layout->addLayout(grid_);
        layout->addStretch(1);
        cpu_ = new NumberCell(MetricKind::Cpu, dark_, this);
        memory_ = new NumberCell(MetricKind::Memory, dark_, this);
        gpu_ = new NumberCell(MetricKind::Gpu, dark_, this);
        vram_ = new NumberCell(MetricKind::Vram, dark_, this);
        disk_ = new NumberCell(MetricKind::Disk, dark_, this);
        network_ = new NumberCell(MetricKind::Network, dark_, this);
        grid_->addWidget(cpu_, 0, 0);
        grid_->addWidget(memory_, 0, 1);
        grid_->addWidget(gpu_, 1, 0);
        grid_->addWidget(vram_, 1, 1);
        grid_->addWidget(disk_, 2, 0);
        grid_->addWidget(network_, 2, 1);
    }

    void setMetrics(const ResourceMetrics& metrics) override {
        const auto displays = build_metrics(metrics);
        cpu_->setMetric(displays.at(0));
        memory_->setMetric(displays.at(1));
        gpu_->setMetric(displays.at(2));
        vram_->setMetric(displays.at(3));
        disk_->setMetric(displays.at(4));
        network_->setMetric(displays.at(5));
        relayout();
    }

protected:
    void resizeEvent(QResizeEvent* event) override {
        ResourceView::resizeEvent(event);
        relayout();
    }

private:
    void relayout() {
        const bool show_detail = width() >= 280 || (width() >= 180 && height() >= 250);
        if (show_detail == show_detail_) return;
        show_detail_ = show_detail;
        for (NumberCell* cell : {cpu_, memory_, gpu_, vram_, disk_, network_}) {
            cell->setDetailVisible(show_detail);
        }
    }

    bool show_detail_ = false;
    QGridLayout* grid_ = nullptr;
    NumberCell* cpu_ = nullptr;
    NumberCell* memory_ = nullptr;
    NumberCell* gpu_ = nullptr;
    NumberCell* vram_ = nullptr;
    NumberCell* disk_ = nullptr;
    NumberCell* network_ = nullptr;
};

class ResourceContent final : public QWidget {
public:
    ResourceContent(const QJsonObject& config, const WidgetEnvironment& environment,
                    QWidget* parent)
        : QWidget(parent), environment_(environment) {
        gpu_index_ = parse_gpu_index(config);
        interval_ms_ = parse_interval(config);
        show_history_ = config.value(QStringLiteral("showHistory")).toBool(true);
        style_ = parse_style(config);
        provider_ = std::make_unique<SystemMetricsProvider>(gpu_index_);
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        if (style_ == ResourceStyle::Rings) {
            view_ = new RingsView(environment_.dark, this);
        } else if (style_ == ResourceStyle::Numbers) {
            view_ = new NumbersView(environment_.dark, this);
        } else {
            view_ = new BarsView(environment_.dark, show_history_, this);
        }
        layout->addWidget(view_);
        timer_ = new QTimer(this);
        timer_->setTimerType(Qt::CoarseTimer);
        connect(timer_, &QTimer::timeout, this, [this]() { update_metrics(); });
        update_metrics(ResourceMetrics{});
        setAccessibleName(QStringLiteral("系统资源"));
    }

    ~ResourceContent() override = default;

protected:
    void showEvent(QShowEvent* event) override {
        QWidget::showEvent(event);
        if (timer_->isActive()) return;
        provider_->prime();
        update_metrics();
        timer_->start(std::clamp(interval_ms_, 1000, 5000));
    }

    void hideEvent(QHideEvent* event) override {
        QWidget::hideEvent(event);
        timer_->stop();
    }

private:
    static int parse_gpu_index(const QJsonObject& config) {
        const QString value = config.value(QStringLiteral("gpu")).toString();
        if (value == QStringLiteral("GPU 1")) return 1;
        if (value == QStringLiteral("GPU 2")) return 2;
        if (value == QStringLiteral("GPU 3")) return 3;
        return 0;
    }

    static int parse_interval(const QJsonObject& config) {
        const QString value = config.value(QStringLiteral("interval")).toString();
        if (value == QStringLiteral("1 秒")) return 1000;
        if (value == QStringLiteral("5 秒")) return 5000;
        return 2000;
    }

    static ResourceStyle parse_style(const QJsonObject& config) {
        const QString value = config.value(QStringLiteral("style")).toString();
        if (value == QStringLiteral("环形仪表")) return ResourceStyle::Rings;
        if (value == QStringLiteral("数字表")) return ResourceStyle::Numbers;
        return ResourceStyle::Bars;
    }

    void update_metrics() { update_metrics(provider_->sample()); }

    void update_metrics(const ResourceMetrics& metrics) {
        view_->setMetrics(metrics);
        const auto displays = build_metrics(metrics);
        setAccessibleName(QStringLiteral("系统资源 CPU %1 内存 %2 显卡 %3 显存 %4 "
                                         "磁盘 %5 网络 %6")
                              .arg(displays.at(0).value, displays.at(1).value,
                                   displays.at(2).value, displays.at(3).value,
                                   displays.at(4).value, displays.at(5).value));
        update();
    }

    WidgetEnvironment environment_;
    ResourceStyle style_ = ResourceStyle::Bars;
    int gpu_index_ = 0;
    int interval_ms_ = 2000;
    bool show_history_ = true;
    std::unique_ptr<SystemMetricsProvider> provider_;
    ResourceView* view_ = nullptr;
    QTimer* timer_ = nullptr;
};

}  // namespace

bool is_resource_widget_type(const QString& type) {
    return type == QStringLiteral("resources");
}

QWidget* create_resource_widget_content(const QString& type, const QJsonObject& config,
                                        const WidgetEnvironment& environment,
                                        WidgetConfigUpdate update, QWidget* parent) {
    Q_UNUSED(type);
    Q_UNUSED(update);
    return new ResourceContent(config, environment, parent);
}

}  // namespace fennec::negone