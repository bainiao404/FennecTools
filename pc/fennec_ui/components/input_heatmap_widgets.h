// Heatmap visuals for the 0.44.0 screen-time page: a 104-key ANSI keyboard and a
// coarse virtual-desktop pointer grid. Drawing only; the page owns the data/range.
#pragma once

#include <QHash>
#include <QPoint>
#include <QRectF>
#include <QString>
#include <QVector>
#include <QWidget>

namespace fennec::ui {

enum class HeatLayer {
    Move,
    Click,
    Both,
};

class KeyboardHeatmapWidget final : public QWidget {
public:
    explicit KeyboardHeatmapWidget(QWidget* parent = nullptr);

    void set_data(const QHash<int, qint64>& counts, bool dark);
    void set_theme(bool dark);
    [[nodiscard]] QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    struct Hit {
        QRectF rect;
        int code = 0;
        QString label;
    };

    QHash<int, qint64> counts_;
    bool dark_ = false;
    QVector<Hit> hits_;
    int hovered_code_ = -1;
};

class PointerHeatmapWidget final : public QWidget {
public:
    explicit PointerHeatmapWidget(QWidget* parent = nullptr);

    void set_data(const QHash<int, qint64>& moves, const QHash<int, qint64>& clicks,
                  double aspect, bool dark);
    void set_layer(HeatLayer layer);
    void set_theme(bool dark);
    [[nodiscard]] QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QHash<int, qint64> moves_;
    QHash<int, qint64> clicks_;
    double aspect_ = 16.0 / 9.0;
    bool dark_ = false;
    HeatLayer layer_ = HeatLayer::Both;
};

}  // namespace fennec::ui