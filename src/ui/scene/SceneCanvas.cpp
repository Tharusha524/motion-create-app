#include "ui/scene/SceneCanvas.h"

#include <QDragEnterEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QShowEvent>
#include <QWheelEvent>

#include <cmath>

namespace cf::ui {

using namespace scene;

namespace {

constexpr double kMinViewZoom = 0.02;
constexpr double kMaxViewZoom = 8.0;
constexpr double kHandleRadius = 6.0;  ///< Screen pixels
constexpr double kRotateOffset = 26.0; ///< Screen pixels above the top edge
constexpr double kCameraEdgeGrab = 6.0;
constexpr int kNudgeMergeKey = 1;

const QColor kPasteboard(0x3A, 0x3F, 0x47);
const QColor kSelection(0x4F, 0x8C, 0xFF);

double normalizeAngle(double degrees)
{
    double a = std::fmod(degrees, 360.0);
    if (a > 180)
        a -= 360;
    if (a <= -180)
        a += 360;
    return a;
}

double length(const QPointF& p) { return std::hypot(p.x(), p.y()); }

} // namespace

SceneCanvas::SceneCanvas(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("SceneCanvas"));
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAcceptDrops(true);
    setAttribute(Qt::WA_OpaquePaintEvent);
}

void SceneCanvas::setScene(const std::optional<Scene>& scene)
{
    const QString previousId = m_scene ? m_scene->id : QString();
    m_scene = scene;
    m_drag = Drag::None;
    if (!m_scene || m_scene->id != previousId) {
        m_fitPending = true;
        if (width() > 0 && height() > 0)
            fitToCamera();
    }
    if (!m_selectedId.isEmpty() && (!m_scene || !m_scene->object(m_selectedId))) {
        m_selectedId.clear();
        emit selectionChanged(QString());
    }
    update();
}

void SceneCanvas::setTime(double seconds)
{
    if (m_context.time == seconds)
        return;
    m_context.time = seconds;
    update();
}

void SceneCanvas::setContext(const SceneContext& context)
{
    m_context = context;
    m_context.sprites = &m_sprites;
    m_sprites.clear();
    m_context.modelSprites = &m_modelSprites;
    m_modelSprites.clear();
    m_fitPending = true;
    fitToCamera();
    update();
}

void SceneCanvas::setRenderScale(double scale)
{
    const double s = std::clamp(scale, 0.1, 1.0);
    if (qFuzzyCompare(s, m_renderScale))
        return;
    m_renderScale = s;
    update();
}

void SceneCanvas::setBoneEditing(bool on)
{
    if (m_boneEditing == on)
        return;
    m_boneEditing = on;
    update();
}

const character::Character* SceneCanvas::selectedCharacter() const
{
    const SceneObject* o = selected();
    if (!o || o->kind != SceneObjectKind::Character || !m_context.characters)
        return nullptr;
    const character::Character* c = m_context.characters(o->refId);
    return (c && c->kind == character::CharacterKind::Parts) ? c : nullptr;
}

QList<QPointF> SceneCanvas::limbEndHandles() const
{
    QList<QPointF> out;
    const character::Character* c = selectedCharacter();
    if (!m_boneEditing || !c || selected()->locked)
        return out;
    const QTransform t = objectTransform(*selected()) * viewTransform();
    for (character::LimbId limb : character::kAllLimbs)
        out << t.map(character::limbPoints(*c, selected()->pose, limb).end);
    return out;
}

int SceneCanvas::limbHandleAt(const QPointF& w) const
{
    const QList<QPointF> ends = limbEndHandles();
    for (int i = 0; i < ends.size(); ++i) {
        if (length(w - ends.at(i)) <= kHandleRadius + 4)
            return i;
    }
    return -1;
}

void SceneCanvas::paintBones(QPainter& p) const
{
    const character::Character* c = selectedCharacter();
    if (!m_boneEditing || !c)
        return;
    const SceneObject* o = selected();
    const QTransform t = objectTransform(*o) * viewTransform();
    for (character::LimbId limb : character::kAllLimbs) {
        const character::LimbPoints lp = character::limbPoints(*c, o->pose, limb);
        const QPointF a = t.map(lp.root), b = t.map(lp.joint), e = t.map(lp.end);
        p.setPen(QPen(QColor(0, 0, 0, 140), 4, Qt::SolidLine, Qt::RoundCap));
        p.drawPolyline(QPolygonF{a, b, e});
        p.setPen(QPen(QColor(255, 196, 0), 2, Qt::SolidLine, Qt::RoundCap));
        p.drawPolyline(QPolygonF{a, b, e});
        p.setBrush(Qt::white);
        p.setPen(QPen(QColor(0, 0, 0, 160), 1));
        p.drawEllipse(a, 3, 3);
        p.drawEllipse(b, 3.5, 3.5);
        if (!o->locked) {
            p.setBrush(QColor(255, 196, 0));
            p.setPen(QPen(Qt::black, 1.5));
            p.drawEllipse(e, kHandleRadius, kHandleRadius);
        }
    }
}

void SceneCanvas::setPlaceholderText(const QString& text)
{
    m_placeholder = text;
    update();
}

void SceneCanvas::selectObject(const QString& id)
{
    const QString newId = (m_scene && m_scene->object(id)) ? id : QString();
    if (newId == m_selectedId)
        return;
    m_selectedId = newId;
    emit selectionChanged(m_selectedId);
    update();
}

const SceneObject* SceneCanvas::selected() const
{
    return (m_scene && !m_selectedId.isEmpty()) ? m_scene->object(m_selectedId) : nullptr;
}

SceneObject* SceneCanvas::selectedMutable()
{
    return (m_scene && !m_selectedId.isEmpty()) ? m_scene->object(m_selectedId) : nullptr;
}

// --------------------------------------------------------------------------
// View
// --------------------------------------------------------------------------

QTransform SceneCanvas::viewTransform() const
{
    QTransform t;
    t.translate(width() / 2.0, height() / 2.0);
    t.scale(m_zoom, m_zoom);
    t.translate(-m_viewCenter.x(), -m_viewCenter.y());
    return t;
}

QPointF SceneCanvas::mapToScene(const QPointF& widgetPoint) const
{
    return viewTransform().inverted().map(widgetPoint);
}

QPointF SceneCanvas::mapFromScene(const QPointF& scenePoint) const { return viewTransform().map(scenePoint); }

void SceneCanvas::setViewZoom(double zoom)
{
    const double z = std::clamp(zoom, kMinViewZoom, kMaxViewZoom);
    if (qFuzzyCompare(z, m_zoom))
        return;
    m_zoom = z;
    m_fitPending = false;
    emit viewZoomChanged(m_zoom);
    update();
}

void SceneCanvas::zoomBy(double factor) { setViewZoom(m_zoom * factor); }

void SceneCanvas::fitToCamera()
{
    // A hidden canvas has no real size yet: fit once it is shown.
    if (!isVisible()) {
        m_fitPending = true;
        return;
    }
    if (!m_scene || width() <= 0 || height() <= 0)
        return;
    const QRectF cam = cameraRect(m_scene->camera, m_context.videoSize);
    if (cam.isEmpty())
        return;
    const double margin = 48;
    const double z = std::min((width() - margin) / cam.width(), (height() - margin) / cam.height());
    m_viewCenter = cam.center();
    m_zoom = std::clamp(z, kMinViewZoom, kMaxViewZoom);
    m_fitPending = false;
    emit viewZoomChanged(m_zoom);
    update();
}

void SceneCanvas::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (m_fitPending)
        fitToCamera();
}

void SceneCanvas::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    if (m_fitPending)
        fitToCamera();
}

// --------------------------------------------------------------------------
// Painting
// --------------------------------------------------------------------------

QPolygonF SceneCanvas::selectedOutlineOnScreen() const
{
    const SceneObject* o = selected();
    if (!o)
        return {};
    return viewTransform().map(objectOutline(*o, m_context));
}

QPointF SceneCanvas::rotateHandlePos() const
{
    const QPolygonF poly = selectedOutlineOnScreen();
    if (poly.size() < 4)
        return {};
    const QPointF center = (poly[0] + poly[2]) / 2;
    const QPointF topMid = (poly[0] + poly[1]) / 2;
    QPointF dir = topMid - center;
    const double len = length(dir);
    dir = len > 0.001 ? dir / len : QPointF(0, -1);
    return topMid + dir * kRotateOffset;
}

void SceneCanvas::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    QPainter p(this);
    p.fillRect(rect(), m_scene ? kPasteboard : palette().color(QPalette::Base));

    if (!m_scene) {
        p.setPen(palette().color(QPalette::PlaceholderText));
        p.drawText(rect().adjusted(24, 24, -24, -24), Qt::AlignCenter | Qt::TextWordWrap, m_placeholder);
        return;
    }

    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    const QTransform view = viewTransform();
    const QRectF visible = view.inverted().mapRect(QRectF(rect()));
    const QRectF cam = cameraRect(m_scene->camera, m_context.videoSize);

    if (m_renderScale < 0.999) {
        // Lower-resolution preview: draw into a smaller image, then stretch.
        const QSize small(std::max(1, int(std::ceil(width() * m_renderScale))),
                          std::max(1, int(std::ceil(height() * m_renderScale))));
        QImage buffer(small, QImage::Format_ARGB32_Premultiplied);
        buffer.fill(kPasteboard);
        QPainter bp(&buffer);
        bp.setRenderHint(QPainter::Antialiasing, true);
        bp.setRenderHint(QPainter::SmoothPixmapTransform, true);
        bp.scale(double(small.width()) / width(), double(small.height()) / height());
        bp.setTransform(view, true);
        paintScene(bp, *m_scene, m_context, visible);
        paintWeather(bp, m_scene->weather, cam, m_context.time);
        bp.end();
        p.drawImage(QRectF(rect()), buffer);
    } else {
        p.setTransform(view);
        paintScene(p, *m_scene, m_context, visible);
        paintWeather(p, m_scene->weather, cam, m_context.time);
        p.resetTransform();
    }

    // Everything outside the camera frame is dimmed: it will not be in the video.
    const QRectF camOnScreen = view.mapRect(cam);
    QPainterPath outside;
    outside.addRect(QRectF(rect()));
    outside.addRect(camOnScreen);
    outside.setFillRule(Qt::OddEvenFill);
    p.fillPath(outside, QColor(20, 22, 26, 150));

    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(0, 0, 0, 160), 3));
    p.drawRect(camOnScreen);
    p.setPen(QPen(Qt::white, 1.5));
    p.drawRect(camOnScreen);
    p.setPen(Qt::white);
    QFont small = font();
    small.setPointSizeF(std::max(7.0, small.pointSizeF() - 1));
    p.setFont(small);
    p.drawText(camOnScreen.topLeft() + QPointF(2, -6),
               tr("Camera  %1 × %2  ·  %3 %")
                   .arg(int(m_context.videoSize.width()))
                   .arg(int(m_context.videoSize.height()))
                   .arg(qRound(m_scene->camera.zoom * 100)));

    // Selection
    if (const SceneObject* o = selected()) {
        const QPolygonF poly = selectedOutlineOnScreen();
        QPen outline(kSelection, 1.5);
        if (o->locked)
            outline.setStyle(Qt::DashLine);
        p.setPen(outline);
        p.drawPolygon(poly);
        if (!o->locked && poly.size() >= 4) {
            const QPointF topMid = (poly[0] + poly[1]) / 2;
            const QPointF rot = rotateHandlePos();
            p.drawLine(topMid, rot);
            p.setBrush(Qt::white);
            p.setPen(QPen(kSelection, 1.5));
            for (int i = 0; i < 4; ++i)
                p.drawRect(QRectF(poly[i] - QPointF(kHandleRadius - 1, kHandleRadius - 1),
                                  QSizeF(2 * kHandleRadius - 2, 2 * kHandleRadius - 2)));
            p.setBrush(kSelection);
            p.drawEllipse(rot, kHandleRadius, kHandleRadius);
        }
        paintBones(p);
    }
}

// --------------------------------------------------------------------------
// Mouse
// --------------------------------------------------------------------------

SceneCanvas::Handle SceneCanvas::handleAt(const QPointF& w) const
{
    const SceneObject* o = selected();
    if (!o || o->locked)
        return Handle::None;
    const QPolygonF poly = selectedOutlineOnScreen();
    if (poly.size() < 4)
        return Handle::None;
    const double grab = kHandleRadius + 3;
    if (length(w - rotateHandlePos()) <= grab)
        return Handle::Rotate;
    for (int i = 0; i < 4; ++i) {
        if (length(w - poly[i]) <= grab)
            return Handle(int(Handle::Scale0) + i);
    }
    return Handle::None;
}

bool SceneCanvas::nearCameraEdge(const QPointF& w) const
{
    if (!m_scene)
        return false;
    const QRectF cam = viewTransform().mapRect(cameraRect(m_scene->camera, m_context.videoSize));
    const QRectF outer = cam.adjusted(-kCameraEdgeGrab, -kCameraEdgeGrab, kCameraEdgeGrab, kCameraEdgeGrab);
    const QRectF inner = cam.adjusted(kCameraEdgeGrab, kCameraEdgeGrab, -kCameraEdgeGrab, -kCameraEdgeGrab);
    return outer.contains(w) && !inner.contains(w);
}

void SceneCanvas::updateCursor(const QPointF& w)
{
    if (!m_scene) {
        unsetCursor();
        return;
    }
    if (m_spaceDown) {
        setCursor(Qt::OpenHandCursor);
        return;
    }
    if (limbHandleAt(w) >= 0) {
        setCursor(Qt::PointingHandCursor);
        return;
    }
    switch (handleAt(w)) {
    case Handle::Rotate: setCursor(Qt::CrossCursor); return;
    case Handle::Scale0:
    case Handle::Scale2: setCursor(Qt::SizeFDiagCursor); return;
    case Handle::Scale1:
    case Handle::Scale3: setCursor(Qt::SizeBDiagCursor); return;
    case Handle::None: break;
    }
    const int hit = objectAt(*m_scene, m_context, mapToScene(w));
    if (hit >= 0)
        setCursor(Qt::SizeAllCursor);
    else if (nearCameraEdge(w))
        setCursor(Qt::PointingHandCursor);
    else
        unsetCursor();
}

void SceneCanvas::mousePressEvent(QMouseEvent* event)
{
    if (!m_scene)
        return;
    setFocus(Qt::MouseFocusReason);
    m_pressWidget = event->position();
    m_pressScene = mapToScene(m_pressWidget);
    m_changed = false;

    if (event->button() == Qt::MiddleButton || (event->button() == Qt::LeftButton && m_spaceDown)) {
        m_drag = Drag::Pan;
        m_viewCenterBefore = m_viewCenter;
        setCursor(Qt::ClosedHandCursor);
        return;
    }
    if (event->button() != Qt::LeftButton)
        return;

    if (const int limb = limbHandleAt(m_pressWidget); limb >= 0) {
        m_before = *selected();
        m_boneLimb = limb;
        m_drag = Drag::Bone;
        return;
    }
    const Handle handle = handleAt(m_pressWidget);
    if (handle != Handle::None) {
        m_before = *selected();
        m_drag = handle == Handle::Rotate ? Drag::Rotate : Drag::Scale;
        return;
    }

    const int hit = objectAt(*m_scene, m_context, m_pressScene);
    if (hit >= 0) {
        selectObject(m_scene->objects.at(hit).id);
        m_before = m_scene->objects.at(hit);
        m_drag = Drag::Move;
        return;
    }
    if (nearCameraEdge(m_pressWidget)) {
        m_cameraBefore = m_scene->camera;
        m_drag = Drag::Camera;
        return;
    }
    selectObject(QString());
}

void SceneCanvas::mouseMoveEvent(QMouseEvent* event)
{
    const QPointF w = event->position();
    if (m_drag == Drag::None) {
        updateCursor(w);
        return;
    }
    if (m_drag == Drag::Pan) {
        m_viewCenter = m_viewCenterBefore - (w - m_pressWidget) / m_zoom;
        update();
        return;
    }
    const QPointF sp = mapToScene(w);
    QPointF delta = sp - m_pressScene;

    if (m_drag == Drag::Camera) {
        m_scene->camera.center = m_cameraBefore.center + delta;
        m_changed = true;
        update();
        return;
    }

    SceneObject* o = selectedMutable();
    if (!o)
        return;
    const bool shift = event->modifiers() & Qt::ShiftModifier;
    switch (m_drag) {
    case Drag::Move:
        if (shift) { // constrain to the main direction
            if (std::abs(delta.x()) > std::abs(delta.y()))
                delta.setY(0);
            else
                delta.setX(0);
        }
        o->position = m_before.position + delta;
        break;
    case Drag::Scale: {
        const double d0 = length(m_pressScene - m_before.position);
        const double d1 = length(sp - m_before.position);
        if (d0 > 0.5)
            o->scale = std::clamp(m_before.scale * d1 / d0, kMinObjectScale, kMaxObjectScale);
        break;
    }
    case Drag::Rotate: {
        const QPointF a = m_pressScene - m_before.position;
        const QPointF b = sp - m_before.position;
        const double turned = qRadiansToDegrees(std::atan2(b.y(), b.x()) - std::atan2(a.y(), a.x()));
        double angle = normalizeAngle(m_before.rotation + turned);
        if (shift)
            angle = normalizeAngle(std::round(angle / 15.0) * 15.0);
        o->rotation = angle;
        break;
    }
    case Drag::Bone: {
        const character::Character* c = selectedCharacter();
        if (!c || m_boneLimb < 0 || m_boneLimb >= int(std::size(character::kAllLimbs)))
            return;
        const QPointF local = objectTransform(*o).inverted().map(sp);
        o->pose = character::solveLimbIK(*c, o->pose, character::kAllLimbs[m_boneLimb], local);
        break;
    }
    default: break;
    }
    m_changed = true;
    update();
}

void SceneCanvas::mouseReleaseEvent(QMouseEvent* event)
{
    Q_UNUSED(event)
    finishDrag();
    updateCursor(event->position());
}

void SceneCanvas::finishDrag()
{
    const Drag drag = m_drag;
    m_drag = Drag::None;
    if (!m_changed || !m_scene)
        return;
    m_changed = false;
    // Copies: the handlers replace m_scene while the signal is delivered.
    if (drag == Drag::Camera) {
        const Camera camera = m_scene->camera;
        emit cameraEdited(camera, tr("Move camera"));
        return;
    }
    const SceneObject* o = selected();
    if (!o)
        return;
    const SceneObject after = *o;
    switch (drag) {
    case Drag::Move: emit objectEdited(after, tr("Move \"%1\"").arg(after.name), -1); break;
    case Drag::Scale: emit objectEdited(after, tr("Resize \"%1\"").arg(after.name), -1); break;
    case Drag::Rotate: emit objectEdited(after, tr("Rotate \"%1\"").arg(after.name), -1); break;
    case Drag::Bone: emit objectEdited(after, tr("Pose \"%1\"").arg(after.name), -1); break;
    default: break;
    }
}

void SceneCanvas::wheelEvent(QWheelEvent* event)
{
    if (!m_scene)
        return;
    const QPointF w = event->position();
    const QPointF before = mapToScene(w);
    const double factor = std::pow(1.0015, event->angleDelta().y());
    const double z = std::clamp(m_zoom * factor, kMinViewZoom, kMaxViewZoom);
    if (qFuzzyCompare(z, m_zoom))
        return;
    m_zoom = z;
    m_fitPending = false;
    m_viewCenter += before - mapToScene(w); // keep the point under the cursor in place
    emit viewZoomChanged(m_zoom);
    update();
    event->accept();
}

// --------------------------------------------------------------------------
// Keyboard
// --------------------------------------------------------------------------

void SceneCanvas::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Space && !event->isAutoRepeat()) {
        m_spaceDown = true;
        setCursor(Qt::OpenHandCursor);
        return;
    }
    if (event->key() == Qt::Key_Escape && !m_selectedId.isEmpty()) {
        selectObject(QString());
        return;
    }
    if ((event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace) && selected()) {
        emit deleteRequested();
        return;
    }
    if (event->key() == Qt::Key_D && event->modifiers() == Qt::ControlModifier && selected()) {
        emit duplicateRequested();
        return;
    }
    QPointF step;
    const double amount = (event->modifiers() & Qt::ShiftModifier) ? 10 : 1;
    switch (event->key()) {
    case Qt::Key_Left: step = QPointF(-amount, 0); break;
    case Qt::Key_Right: step = QPointF(amount, 0); break;
    case Qt::Key_Up: step = QPointF(0, -amount); break;
    case Qt::Key_Down: step = QPointF(0, amount); break;
    default: QWidget::keyPressEvent(event); return;
    }
    const SceneObject* o = selected();
    if (!o || o->locked || m_drag != Drag::None) {
        QWidget::keyPressEvent(event);
        return;
    }
    SceneObject after = *o;
    after.position += step;
    emit objectEdited(after, tr("Nudge \"%1\"").arg(o->name), kNudgeMergeKey);
}

void SceneCanvas::keyReleaseEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Space && !event->isAutoRepeat()) {
        m_spaceDown = false;
        unsetCursor();
        return;
    }
    QWidget::keyReleaseEvent(event);
}

// --------------------------------------------------------------------------
// Drag and drop from the add palette
// --------------------------------------------------------------------------

void SceneCanvas::dragEnterEvent(QDragEnterEvent* event)
{
    if (m_scene && event->mimeData()->hasFormat(kSceneItemMimeType))
        event->acceptProposedAction();
}

void SceneCanvas::dragMoveEvent(QDragMoveEvent* event)
{
    if (m_scene && event->mimeData()->hasFormat(kSceneItemMimeType))
        event->acceptProposedAction();
}

void SceneCanvas::dropEvent(QDropEvent* event)
{
    if (!m_scene || !event->mimeData()->hasFormat(kSceneItemMimeType))
        return;
    const QString payload = QString::fromUtf8(event->mimeData()->data(kSceneItemMimeType));
    event->acceptProposedAction();
    emit itemDropped(payload, mapToScene(event->position()));
}

} // namespace cf::ui
