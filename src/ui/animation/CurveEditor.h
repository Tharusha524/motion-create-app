#pragma once

#include <QPointF>
#include <QWidget>

namespace cf::ui {

/// Edits a Bézier easing curve (CSS cubic-bezier style) by dragging its two
/// control handles. x of each handle is kept in 0..1, y may overshoot.
class CurveEditor : public QWidget {
    Q_OBJECT

public:
    explicit CurveEditor(QWidget* parent = nullptr);

    void setCurve(const QPointF& out, const QPointF& in);
    QPointF outHandle() const { return m_out; }
    QPointF inHandle() const { return m_in; }

    QSize sizeHint() const override { return {200, 150}; }
    QSize minimumSizeHint() const override { return {120, 100}; }

signals:
    /// Emitted when a drag ends.
    void curveEdited(const QPointF& out, const QPointF& in);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    QRectF plotRect() const;
    QPointF toWidget(const QPointF& curvePoint) const;
    QPointF toCurve(const QPointF& widgetPoint) const;

    QPointF m_out{0.25, 0.1};
    QPointF m_in{0.25, 1.0};
    int m_dragging = 0; ///< 0 none, 1 out, 2 in
};

} // namespace cf::ui
