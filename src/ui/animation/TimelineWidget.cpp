#include "ui/animation/TimelineWidget.h"

#include <QContextMenuEvent>
#include <QHash>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QWheelEvent>

#include <cmath>

namespace cf::ui {

using anim::Interpolation;
using anim::Property;

namespace {

constexpr int kBarSize = 12;
constexpr int kLeftPad = 10; ///< Space before frame 0
constexpr double kKeyRadius = 5.0;
constexpr double kSnapPixels = 6.0;
constexpr double kMinPpf = 0.5;
constexpr double kMaxPpf = 60.0;

const QColor kPlayhead(0xE5, 0x48, 0x4D);
const QColor kSelectedKey(0xFF, 0xB0, 0x20);

QPainterPath keyShape(Interpolation i, const QPointF& c, double r)
{
    QPainterPath path;
    switch (i) {
    case Interpolation::Step:
        path.addRect(QRectF(c.x() - r * 0.8, c.y() - r * 0.8, r * 1.6, r * 1.6));
        break;
    case Interpolation::Linear:
    case Interpolation::Bezier:
        path.moveTo(c.x(), c.y() - r);
        path.lineTo(c.x() + r, c.y());
        path.lineTo(c.x(), c.y() + r);
        path.lineTo(c.x() - r, c.y());
        path.closeSubpath();
        break;
    case Interpolation::EaseIn:
    case Interpolation::EaseOut:
    case Interpolation::EaseInOut:
        path.addEllipse(c, r * 0.9, r * 0.9);
        break;
    }
    return path;
}

QColor keyColor(Interpolation i)
{
    switch (i) {
    case Interpolation::Step: return QColor(0xB8, 0xBE, 0xC8);
    case Interpolation::Linear: return QColor(0x6F, 0xA8, 0xFF);
    case Interpolation::Bezier: return QColor(0xD0, 0x8C, 0xFF);
    default: return QColor(0x6C, 0xD4, 0x8E);
    }
}

} // namespace

size_t qHash(const KeyRef& key, size_t seed) { return qHashMulti(seed, key.targetId, int(key.property), key.frame); }

TimelineWidget::TimelineWidget(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("Timeline"));
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAttribute(Qt::WA_OpaquePaintEvent);
    m_hBar = new QScrollBar(Qt::Horizontal, this);
    m_vBar = new QScrollBar(Qt::Vertical, this);
    connect(m_hBar, &QScrollBar::valueChanged, this, qOverload<>(&QWidget::update));
    connect(m_vBar, &QScrollBar::valueChanged, this, qOverload<>(&QWidget::update));
}

// --------------------------------------------------------------------------
// Data
// --------------------------------------------------------------------------

void TimelineWidget::setScene(const std::optional<scene::Scene>& scene)
{
    const bool newScene = !m_scene || !scene || m_scene->id != scene->id;
    m_scene = scene;
    if (newScene) {
        m_selection.clear();
        m_expanded.clear();
        m_drag = Drag::None;
    }
    if (m_scene)
        m_frame = std::clamp(m_frame, 0, m_scene->animation.durationFrames - 1);
    rebuildRows();
    pruneSelection();
    updateScrollBars();
    update();
}

void TimelineWidget::setFps(double fps)
{
    m_fps = std::max(1.0, fps);
    update();
}

void TimelineWidget::setCurrentFrame(int frame)
{
    const int max = m_scene ? m_scene->animation.durationFrames - 1 : 0;
    const int f = std::clamp(frame, 0, std::max(0, max));
    if (f == m_frame)
        return;
    m_frame = f;
    // Keep the playhead visible.
    const QRect area = keyArea();
    const double x = xForFrame(f);
    if (x < area.left())
        m_hBar->setValue(m_hBar->value() - int(area.left() - x) - 20);
    else if (x > area.right())
        m_hBar->setValue(m_hBar->value() + int(x - area.right()) + 20);
    update();
    emit currentFrameChanged(m_frame);
}

void TimelineWidget::setSelectedObject(const QString& targetId)
{
    if (m_selectedObject == targetId)
        return;
    m_selectedObject = targetId;
    rebuildRows();
    updateScrollBars();
    update();
}

QList<KeyRef> TimelineWidget::selectedKeys() const
{
    QList<KeyRef> out(m_selection.begin(), m_selection.end());
    std::sort(out.begin(), out.end(), [](const KeyRef& a, const KeyRef& b) {
        if (a.frame != b.frame)
            return a.frame < b.frame;
        if (a.targetId != b.targetId)
            return a.targetId < b.targetId;
        return int(a.property) < int(b.property);
    });
    return out;
}

void TimelineWidget::setSelectedKeys(const QList<KeyRef>& keys)
{
    m_selection = QSet<KeyRef>(keys.begin(), keys.end());
    pruneSelection();
    update();
    emit selectionChanged();
}

void TimelineWidget::selectAll()
{
    m_selection.clear();
    if (m_scene) {
        for (const anim::Track& t : m_scene->animation.tracks) {
            for (const anim::Keyframe& k : t.keys)
                m_selection.insert({t.targetId, t.property, k.frame});
        }
    }
    update();
    emit selectionChanged();
}

void TimelineWidget::pruneSelection()
{
    if (!m_scene) {
        m_selection.clear();
        return;
    }
    for (auto it = m_selection.begin(); it != m_selection.end();) {
        const anim::Track* t = m_scene->animation.track(it->targetId, it->property);
        if (!t || !t->keyAt(it->frame))
            it = m_selection.erase(it);
        else
            ++it;
    }
}

void TimelineWidget::rebuildRows()
{
    m_rows.clear();
    if (!m_scene)
        return;
    const anim::Animation& a = m_scene->animation;
    auto addTarget = [&](const QString& id, const QString& name) {
        const QList<const anim::Track*> tracks = a.tracksFor(id);
        if (tracks.isEmpty() && id != m_selectedObject)
            return;
        m_rows << Row{id, std::nullopt, name};
        if (id != m_selectedObject && !m_expanded.contains(id))
            return;
        QList<Property> props;
        for (const anim::Track* t : tracks)
            props << t->property;
        std::sort(props.begin(), props.end(), [](Property x, Property y) { return int(x) < int(y); });
        for (Property p : props)
            m_rows << Row{id, p, anim::displayName(p)};
    };
    addTarget(anim::kCameraTarget, tr("Camera"));
    addTarget(anim::kLightTarget, tr("Light"));
    for (int i = m_scene->objects.size() - 1; i >= 0; --i) // top layer first, like the layer list
        addTarget(m_scene->objects.at(i).id, m_scene->objects.at(i).name);
}

int TimelineWidget::rowIndexOf(const QString& targetId, std::optional<Property> property) const
{
    for (int i = 0; i < m_rows.size(); ++i) {
        if (m_rows.at(i).targetId == targetId && m_rows.at(i).property == property)
            return i;
    }
    return -1;
}

QList<int> TimelineWidget::rowFrames(const Row& row) const
{
    if (!m_scene)
        return {};
    if (row.property) {
        QList<int> out;
        if (const anim::Track* t = m_scene->animation.track(row.targetId, *row.property)) {
            for (const anim::Keyframe& k : t->keys)
                out << k.frame;
        }
        return out;
    }
    return m_scene->animation.keyFrames(row.targetId);
}

QList<KeyRef> TimelineWidget::keysAt(const Row& row, int frame) const
{
    QList<KeyRef> out;
    if (!m_scene)
        return out;
    for (const anim::Track* t : m_scene->animation.tracksFor(row.targetId)) {
        if (row.property && t->property != *row.property)
            continue;
        if (t->keyAt(frame))
            out << KeyRef{row.targetId, t->property, frame};
    }
    return out;
}

bool TimelineWidget::isSelected(const Row& row, int frame) const
{
    const QList<KeyRef> keys = keysAt(row, frame);
    if (keys.isEmpty())
        return false;
    for (const KeyRef& k : keys) {
        if (!m_selection.contains(k))
            return false;
    }
    return true;
}

// --------------------------------------------------------------------------
// Geometry
// --------------------------------------------------------------------------

QRect TimelineWidget::keyArea() const
{
    return QRect(kLabelWidth, kRulerHeight, std::max(0, width() - kLabelWidth - kBarSize),
                 std::max(0, height() - kRulerHeight - kBarSize));
}

double TimelineWidget::xForFrame(double frame) const { return kLabelWidth + kLeftPad + frame * m_ppf - m_hBar->value(); }

int TimelineWidget::frameAtX(double x) const
{
    return int(std::lround((x - kLabelWidth - kLeftPad + m_hBar->value()) / m_ppf));
}

double TimelineWidget::rowCenterY(int row) const { return kRulerHeight + row * kRowHeight + kRowHeight / 2.0 - m_vBar->value(); }

int TimelineWidget::rowAtY(double y) const
{
    if (y < kRulerHeight)
        return -1;
    const int row = int(std::floor((y - kRulerHeight + m_vBar->value()) / kRowHeight));
    return (row >= 0 && row < m_rows.size()) ? row : -1;
}

QPointF TimelineWidget::keyPosition(const KeyRef& key) const
{
    int row = rowIndexOf(key.targetId, key.property);
    if (row < 0)
        row = rowIndexOf(key.targetId, std::nullopt);
    return {xForFrame(key.frame), row >= 0 ? rowCenterY(row) : -1.0};
}

std::optional<std::pair<int, int>> TimelineWidget::markAt(const QPointF& p) const
{
    const int row = rowAtY(p.y());
    if (row < 0 || p.x() < kLabelWidth)
        return std::nullopt;
    std::optional<std::pair<int, int>> best;
    double bestDistance = kKeyRadius + 3;
    for (int f : rowFrames(m_rows.at(row))) {
        const double d = std::abs(xForFrame(f) - p.x());
        if (d <= bestDistance) {
            bestDistance = d;
            best = std::make_pair(row, f);
        }
    }
    return best;
}

void TimelineWidget::setPixelsPerFrame(double ppf)
{
    m_ppf = std::clamp(ppf, kMinPpf, kMaxPpf);
    updateScrollBars();
    update();
}

void TimelineWidget::zoomToFit()
{
    if (!m_scene)
        return;
    const double available = std::max(50, keyArea().width() - kLeftPad - 20);
    setPixelsPerFrame(available / std::max(1, m_scene->animation.durationFrames));
    m_hBar->setValue(0);
}

void TimelineWidget::updateScrollBars()
{
    const int duration = m_scene ? m_scene->animation.durationFrames : 0;
    const int contentWidth = int(kLeftPad + (duration + 10) * m_ppf);
    m_hBar->setRange(0, std::max(0, contentWidth - keyArea().width()));
    m_hBar->setPageStep(std::max(1, keyArea().width()));
    m_hBar->setSingleStep(std::max(1, int(m_ppf * 5)));
    const int contentHeight = int(m_rows.size()) * kRowHeight;
    m_vBar->setRange(0, std::max(0, contentHeight - keyArea().height()));
    m_vBar->setPageStep(std::max(1, keyArea().height()));
    m_vBar->setSingleStep(kRowHeight);
}

void TimelineWidget::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    m_hBar->setGeometry(kLabelWidth, height() - kBarSize, width() - kLabelWidth - kBarSize, kBarSize);
    m_vBar->setGeometry(width() - kBarSize, kRulerHeight, kBarSize, height() - kRulerHeight - kBarSize);
    updateScrollBars();
}

// --------------------------------------------------------------------------
// Painting
// --------------------------------------------------------------------------

void TimelineWidget::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    QPainter p(this);
    const QPalette pal = palette();
    const QColor base = pal.color(QPalette::Base);
    const QColor window = pal.color(QPalette::Window);
    const QColor text = pal.color(QPalette::Text);
    const QColor muted = pal.color(QPalette::PlaceholderText);
    QColor grid = text;
    grid.setAlpha(28);
    p.fillRect(rect(), base);

    const QRect area = keyArea();
    if (!m_scene) {
        p.setPen(muted);
        p.drawText(rect().adjusted(12, 12, -12, -12), Qt::AlignCenter | Qt::TextWordWrap,
                   tr("Choose a scene to see its timeline."));
        return;
    }
    const int duration = m_scene->animation.durationFrames;

    // Rows
    p.save();
    p.setClipRect(QRect(0, kRulerHeight, width() - kBarSize, area.height()));
    QFont rowFont = font();
    for (int i = 0; i < m_rows.size(); ++i) {
        const Row& row = m_rows.at(i);
        const double top = rowCenterY(i) - kRowHeight / 2.0;
        const QRectF rowRect(0, top, width(), kRowHeight);
        if (!row.property) {
            QColor head = window;
            if (row.targetId == m_selectedObject)
                head = pal.color(QPalette::Highlight).darker(row.targetId == m_selectedObject ? 160 : 100);
            p.fillRect(rowRect, head);
        } else if (i % 2) {
            QColor alt = text;
            alt.setAlpha(8);
            p.fillRect(rowRect, alt);
        }
        p.setPen(grid);
        p.drawLine(QPointF(0, top + kRowHeight - 0.5), QPointF(width(), top + kRowHeight - 0.5));

        // Label
        rowFont.setBold(!row.property);
        p.setFont(rowFont);
        p.setPen(row.property ? muted : text);
        QRectF labelRect(row.property ? 26 : 18, top, kLabelWidth - 30, kRowHeight);
        if (!row.property) {
            const bool open = row.targetId == m_selectedObject || m_expanded.contains(row.targetId);
            const bool hasTracks = !m_scene->animation.tracksFor(row.targetId).isEmpty();
            if (hasTracks)
                p.drawText(QRectF(4, top, 14, kRowHeight), Qt::AlignCenter, open ? QStringLiteral("▾") : QStringLiteral("▸"));
        }
        p.drawText(labelRect, Qt::AlignVCenter | Qt::AlignLeft,
                   p.fontMetrics().elidedText(row.label, Qt::ElideRight, int(labelRect.width())));
    }
    p.restore();

    // Label column divider
    p.setPen(grid);
    p.drawLine(kLabelWidth - 1, 0, kLabelWidth - 1, height());

    // Key area: ticks, end of animation, keys
    p.save();
    p.setClipRect(area);
    // Beyond the end of the animation
    const double endX = xForFrame(duration - 0.5);
    if (endX < area.right())
        p.fillRect(QRectF(endX, area.top(), area.right() - endX + 1, area.height()), QColor(0, 0, 0, 50));
    // Second lines
    const int fpsInt = std::max(1, int(std::lround(m_fps)));
    int secondStep = fpsInt;
    while (secondStep * m_ppf < 40)
        secondStep *= 2;
    for (int f = (frameAtX(area.left()) / secondStep) * secondStep; xForFrame(f) <= area.right(); f += secondStep) {
        if (f < 0)
            continue;
        p.setPen(grid);
        p.drawLine(QPointF(xForFrame(f), area.top()), QPointF(xForFrame(f), area.bottom()));
    }

    const double moveOffset = m_drag == Drag::Keys ? m_dragDelta * m_ppf : 0.0;
    p.setRenderHint(QPainter::Antialiasing, true);
    for (int i = 0; i < m_rows.size(); ++i) {
        const Row& row = m_rows.at(i);
        const double cy = rowCenterY(i);
        if (cy < area.top() - kRowHeight || cy > area.bottom() + kRowHeight)
            continue;
        const anim::Track* track = row.property ? m_scene->animation.track(row.targetId, *row.property) : nullptr;
        for (int f : rowFrames(row)) {
            const bool selected = isSelected(row, f);
            double x = xForFrame(f) + (selected ? moveOffset : 0.0);
            if (x < area.left() - 10 || x > area.right() + 10)
                continue;
            Interpolation interp = Interpolation::Linear;
            if (track) {
                if (const anim::Keyframe* k = track->keyAt(f))
                    interp = k->interpolation;
            }
            const double r = row.property ? kKeyRadius : kKeyRadius - 1;
            const QPainterPath shape =
                row.property ? keyShape(interp, QPointF(x, cy), r) : keyShape(Interpolation::Linear, QPointF(x, cy), r);
            p.setPen(QPen(QColor(0, 0, 0, 170), 1));
            p.setBrush(selected ? kSelectedKey : (row.property ? keyColor(interp) : QColor(0xC8, 0xCC, 0xD4)));
            p.drawPath(shape);
        }
    }
    p.setRenderHint(QPainter::Antialiasing, false);

    if (m_rows.isEmpty() || (m_rows.size() == 1 && m_scene->animation.isEmpty())) {
        p.setPen(muted);
        p.drawText(area.adjusted(12, m_rows.size() * kRowHeight, -12, -6), Qt::AlignCenter | Qt::TextWordWrap,
                   tr("No keyframes yet. Turn on Auto-key and move, rotate or pose something, "
                      "use Set Key, or apply a motion preset."));
    }

    if (m_drag == Drag::Band) {
        QColor fill = pal.color(QPalette::Highlight);
        fill.setAlpha(50);
        p.setPen(QPen(pal.color(QPalette::Highlight), 1));
        p.setBrush(fill);
        p.drawRect(m_band.normalized());
    }
    p.restore();

    // Ruler
    p.fillRect(QRect(0, 0, width(), kRulerHeight), window);
    p.setPen(grid);
    p.drawLine(0, kRulerHeight - 1, width(), kRulerHeight - 1);
    p.save();
    p.setClipRect(QRect(kLabelWidth, 0, area.width(), kRulerHeight));
    QFont small = font();
    small.setPointSizeF(std::max(7.0, small.pointSizeF() - 1.5));
    p.setFont(small);
    int labelStep = 1;
    for (int candidate : {1, 2, 5, 10, 12, 24, 48, 60, 120, 240, 480, 960, 1920, 4800, 9600}) {
        labelStep = candidate;
        if (candidate * m_ppf >= 48)
            break;
    }
    const int first = std::max(0, frameAtX(kLabelWidth) - labelStep);
    for (int f = (first / labelStep) * labelStep; xForFrame(f) <= width(); f += labelStep) {
        const double x = xForFrame(f);
        p.setPen(muted);
        p.drawLine(QPointF(x, kRulerHeight - 8), QPointF(x, kRulerHeight - 1));
        p.drawText(QPointF(x + 3, kRulerHeight - 10), QString::number(f));
    }
    if (m_ppf >= 5) {
        for (int f = first; xForFrame(f) <= width(); ++f)
            p.drawLine(QPointF(xForFrame(f), kRulerHeight - 4), QPointF(xForFrame(f), kRulerHeight - 1));
    }
    p.restore();
    p.setPen(muted);
    p.setFont(small);
    p.drawText(QRect(8, 0, kLabelWidth - 12, kRulerHeight), Qt::AlignVCenter | Qt::AlignLeft,
               tr("Frame %1 / %2").arg(m_frame).arg(duration - 1));

    // Playhead
    const double px = xForFrame(m_frame);
    if (px >= kLabelWidth - 1 && px <= area.right() + 1) {
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(kPlayhead, 1.5));
        p.drawLine(QPointF(px, 4), QPointF(px, area.bottom()));
        QPainterPath head;
        head.moveTo(px - 6, 2);
        head.lineTo(px + 6, 2);
        head.lineTo(px + 6, 10);
        head.lineTo(px, 16);
        head.lineTo(px - 6, 10);
        head.closeSubpath();
        p.setPen(Qt::NoPen);
        p.setBrush(kPlayhead);
        p.drawPath(head);
    }

    // Corner between the scroll bars
    p.fillRect(QRect(width() - kBarSize, height() - kBarSize, kBarSize, kBarSize), window);
    p.fillRect(QRect(0, height() - kBarSize, kLabelWidth, kBarSize), window);
}

// --------------------------------------------------------------------------
// Mouse
// --------------------------------------------------------------------------

void TimelineWidget::setFrameFromX(double x) { setCurrentFrame(frameAtX(x)); }

void TimelineWidget::mousePressEvent(QMouseEvent* event)
{
    setFocus(Qt::MouseFocusReason);
    if (!m_scene)
        return;
    const QPointF pos = event->position();
    m_pressPos = pos;
    m_dragDelta = 0;

    if (pos.y() < kRulerHeight) {
        if (pos.x() >= kLabelWidth && event->button() == Qt::LeftButton) {
            m_drag = Drag::Scrub;
            setFrameFromX(pos.x());
        }
        return;
    }
    if (pos.x() < kLabelWidth) {
        const int row = rowAtY(pos.y());
        if (row < 0)
            return;
        const Row& r = m_rows.at(row);
        if (!r.property && pos.x() < 18 && r.targetId != m_selectedObject) {
            if (m_expanded.contains(r.targetId))
                m_expanded.remove(r.targetId);
            else
                m_expanded.insert(r.targetId);
            rebuildRows();
            updateScrollBars();
            update();
            return;
        }
        emit objectClicked(r.targetId);
        return;
    }

    const auto mark = markAt(pos);
    if (event->button() == Qt::RightButton) {
        if (mark && !isSelected(m_rows.at(mark->first), mark->second)) {
            m_selection.clear();
            for (const KeyRef& k : keysAt(m_rows.at(mark->first), mark->second))
                m_selection.insert(k);
            update();
            emit selectionChanged();
        }
        return;
    }
    if (event->button() != Qt::LeftButton)
        return;

    if (mark) {
        const Row& row = m_rows.at(mark->first);
        const QList<KeyRef> keys = keysAt(row, mark->second);
        const bool ctrl = event->modifiers() & Qt::ControlModifier;
        if (ctrl) {
            const bool all = isSelected(row, mark->second);
            for (const KeyRef& k : keys) {
                if (all)
                    m_selection.remove(k);
                else
                    m_selection.insert(k);
            }
        } else if (!isSelected(row, mark->second)) {
            m_selection.clear();
            for (const KeyRef& k : keys)
                m_selection.insert(k);
        }
        emit selectionChanged();
        if (!m_selection.isEmpty() && isSelected(row, mark->second)) {
            m_drag = Drag::Keys;
            m_pressFrame = mark->second;
        }
        update();
        return;
    }
    m_drag = Drag::Band;
    m_band = QRectF(pos, QSizeF(0, 0));
    if (!(event->modifiers() & Qt::ControlModifier) && !m_selection.isEmpty()) {
        m_selection.clear();
        emit selectionChanged();
    }
    update();
}

void TimelineWidget::mouseMoveEvent(QMouseEvent* event)
{
    const QPointF pos = event->position();
    switch (m_drag) {
    case Drag::Scrub:
        setFrameFromX(pos.x());
        return;
    case Drag::Keys: {
        int target = frameAtX(pos.x());
        // Snap to the playhead.
        if (std::abs(xForFrame(m_frame) - pos.x()) <= kSnapPixels)
            target = m_frame;
        int delta = target - m_pressFrame;
        int minFrame = std::numeric_limits<int>::max();
        for (const KeyRef& k : std::as_const(m_selection))
            minFrame = std::min(minFrame, k.frame);
        delta = std::max(delta, -minFrame);
        if (delta != m_dragDelta) {
            m_dragDelta = delta;
            update();
        }
        return;
    }
    case Drag::Band:
        m_band.setBottomRight(pos);
        update();
        return;
    case Drag::None:
        if (pos.y() < kRulerHeight && pos.x() >= kLabelWidth)
            setCursor(Qt::SizeHorCursor);
        else if (markAt(pos))
            setCursor(Qt::PointingHandCursor);
        else
            unsetCursor();
        return;
    }
}

void TimelineWidget::mouseReleaseEvent(QMouseEvent* event)
{
    const Drag drag = m_drag;
    m_drag = Drag::None;
    if (drag == Drag::Keys) {
        const int delta = m_dragDelta;
        m_dragDelta = 0;
        if (delta != 0) {
            const QList<KeyRef> keys = selectedKeys();
            QSet<KeyRef> moved;
            for (KeyRef k : keys) {
                k.frame += delta;
                moved.insert(k);
            }
            m_selection = moved; // the workspace's setScene() keeps these if they exist
            emit keysMoved(keys, delta);
        }
        update();
        return;
    }
    if (drag == Drag::Band) {
        const QRectF band = m_band.normalized();
        if (band.width() < 3 && band.height() < 3) {
            setFrameFromX(event->position().x()); // a plain click moves the playhead
        } else {
            for (int i = 0; i < m_rows.size(); ++i) {
                const double cy = rowCenterY(i);
                if (cy < band.top() || cy > band.bottom())
                    continue;
                for (int f : rowFrames(m_rows.at(i))) {
                    const double x = xForFrame(f);
                    if (x >= band.left() && x <= band.right()) {
                        for (const KeyRef& k : keysAt(m_rows.at(i), f))
                            m_selection.insert(k);
                    }
                }
            }
            emit selectionChanged();
        }
        update();
    }
}

void TimelineWidget::wheelEvent(QWheelEvent* event)
{
    const int dy = event->angleDelta().y();
    if (event->modifiers() & Qt::ControlModifier) {
        const double x = event->position().x();
        const double frameUnder = (x - kLabelWidth - kLeftPad + m_hBar->value()) / m_ppf;
        setPixelsPerFrame(m_ppf * std::pow(1.0015, dy));
        m_hBar->setValue(int(frameUnder * m_ppf - (x - kLabelWidth - kLeftPad)));
    } else if (event->modifiers() & Qt::ShiftModifier) {
        m_hBar->setValue(m_hBar->value() - dy);
    } else {
        m_vBar->setValue(m_vBar->value() - dy / 3);
    }
    event->accept();
}

void TimelineWidget::contextMenuEvent(QContextMenuEvent* event)
{
    if (m_selection.isEmpty() || event->pos().x() < kLabelWidth || event->pos().y() < kRulerHeight)
        return;
    const QList<KeyRef> keys = selectedKeys();
    QMenu menu(this);
    menu.setObjectName(QStringLiteral("KeyMenu"));
    QSet<Interpolation> current;
    for (const KeyRef& k : keys) {
        if (const anim::Track* t = m_scene->animation.track(k.targetId, k.property)) {
            if (const anim::Keyframe* key = t->keyAt(k.frame))
                current.insert(key->interpolation);
        }
    }
    for (Interpolation i : anim::allInterpolations()) {
        QAction* a = menu.addAction(anim::displayName(i));
        a->setCheckable(true);
        a->setChecked(current.size() == 1 && current.contains(i));
        connect(a, &QAction::triggered, this, [this, keys, i] { emit interpolationRequested(keys, i); });
    }
    menu.addSeparator();
    menu.addAction(tr("Copy Keys"), this, [this, keys] { emit copyRequested(keys); });
    menu.addAction(tr("Delete Keys"), this, [this, keys] { emit deleteRequested(keys); });
    menu.exec(event->globalPos());
}

// --------------------------------------------------------------------------
// Keyboard
// --------------------------------------------------------------------------

void TimelineWidget::keyPressEvent(QKeyEvent* event)
{
    if (!m_scene) {
        QWidget::keyPressEvent(event);
        return;
    }
    const bool ctrl = event->modifiers() & Qt::ControlModifier;
    switch (event->key()) {
    case Qt::Key_Delete:
    case Qt::Key_Backspace:
        if (!m_selection.isEmpty())
            emit deleteRequested(selectedKeys());
        return;
    case Qt::Key_C:
        if (ctrl) {
            if (!m_selection.isEmpty())
                emit copyRequested(selectedKeys());
            return;
        }
        break;
    case Qt::Key_V:
        if (ctrl) {
            emit pasteRequested(m_frame);
            return;
        }
        break;
    case Qt::Key_A:
        if (ctrl) {
            selectAll();
            return;
        }
        break;
    case Qt::Key_Left: setCurrentFrame(m_frame - (event->modifiers() & Qt::ShiftModifier ? 10 : 1)); return;
    case Qt::Key_Right: setCurrentFrame(m_frame + (event->modifiers() & Qt::ShiftModifier ? 10 : 1)); return;
    case Qt::Key_Home: setCurrentFrame(0); return;
    case Qt::Key_Space: emit playToggleRequested(); return;
    case Qt::Key_End: setCurrentFrame(m_scene->animation.durationFrames - 1); return;
    default: break;
    }
    QWidget::keyPressEvent(event);
}

} // namespace cf::ui
