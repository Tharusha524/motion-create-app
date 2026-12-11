#include "ui/animation/CurveEditor.h"

#include "core/animation/Animation.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include <cmath>

namespace cf::ui {

namespace {
constexpr double kMinY = -0.5; ///< Room for overshoot below / above the plot
constexpr double kMaxY = 1.5;
constexpr double kHandle = 6.0;
} // namespace

CurveEditor::CurveEditor(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("CurveEditor"));
    setMouseTracking(true);
    setToolTip(tr("Drag the two round handles to shape the curve"));
}

void CurveEditor::setCurve(const QPointF& out, const QPointF& in)
{
    m_out = out;
    m_in = in;
    update();
}

QRectF CurveEditor::plotRect() const { return QRectF(rect()).adjusted(10, 8, -10, -8); }

QPointF CurveEditor::toWidget(const QPointF& c) const
{
    const QRectF r = plotRect();
    return {r.left() + c.x() * r.width(), r.bottom() - (c.y() - kMinY) / (kMaxY - kMinY) * r.height()};
}

QPointF CurveEditor::toCurve(const QPointF& w) const
{
    const QRectF r = plotRect();
    const double x = std::clamp((w.x() - r.left()) / r.width(), 0.0, 1.0);
    const double y = std::clamp(kMinY + (r.bottom() - w.y()) / r.height() * (kMaxY - kMinY), kMinY, kMaxY);
    return {std::round(x * 100) / 100, std::round(y * 100) / 100};
}

void CurveEditor::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QPalette pal = palette();
    p.fillRect(rect(), pal.color(QPalette::Base));
    QColor grid = pal.color(QPalette::Text);
    grid.setAlpha(40);
    const QPointF a = toWidget({0, 0}), b = toWidget({1, 1});
    p.setPen(QPen(grid, 1, Qt::DashLine));
    p.drawLine(QPointF(a.x(), a.y()), QPointF(b.x(), a.y()));
    p.drawLine(QPointF(a.x(), b.y()), QPointF(b.x(), b.y()));
    p.drawLine(a, b);

    QPainterPath curve;
    for (int i = 0; i <= 60; ++i) {
        const double t = i / 60.0;
        const QPointF pt = toWidget({t, anim::ease(anim::Interpolation::Bezier, t, m_out, m_in)});
        if (i == 0)
            curve.moveTo(pt);
        else
            curve.lineTo(pt);
    }
    p.setPen(QPen(QColor(0xD0, 0x8C, 0xFF), 2));
    p.drawPath(curve);

    const QPointF h1 = toWidget(m_out), h2 = toWidget(m_in);
    p.setPen(QPen(pal.color(QPalette::Text), 1));
    p.drawLine(a, h1);
    p.drawLine(b, h2);
    p.setBrush(QColor(0xFF, 0xB0, 0x20));
    p.drawEllipse(h1, kHandle, kHandle);
    p.drawEllipse(h2, kHandle, kHandle);
}

void CurveEditor::mousePressEvent(QMouseEvent* event)
{
    const QPointF w = event->position();
    if (QLineF(w, toWidget(m_out)).length() <= kHandle + 4)
        m_dragging = 1;
    else if (QLineF(w, toWidget(m_in)).length() <= kHandle + 4)
        m_dragging = 2;
}

void CurveEditor::mouseMoveEvent(QMouseEvent* event)
{
    if (!m_dragging) {
        const QPointF w = event->position();
        const bool over = QLineF(w, toWidget(m_out)).length() <= kHandle + 4 ||
                          QLineF(w, toWidget(m_in)).length() <= kHandle + 4;
        setCursor(over ? Qt::PointingHandCursor : Qt::ArrowCursor);
        return;
    }
    (m_dragging == 1 ? m_out : m_in) = toCurve(event->position());
    update();
}

void CurveEditor::mouseReleaseEvent(QMouseEvent* event)
{
    Q_UNUSED(event)
    if (!m_dragging)
        return;
    m_dragging = 0;
    emit curveEdited(m_out, m_in);
}

} // namespace cf::ui
