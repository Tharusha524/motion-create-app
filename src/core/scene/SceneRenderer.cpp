#include "core/scene/SceneRenderer.h"

#include "core/scene/CharacterSpriteCache.h"

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>

namespace cf::scene {

namespace {

const QRectF kMissingCharacterRect(-110, -400, 220, 400);

const character::Character* findCharacter(const SceneObject& o, const SceneContext& ctx)
{
    return (o.kind == SceneObjectKind::Character && ctx.characters) ? ctx.characters(o.refId) : nullptr;
}

QImage findImage(const SceneObject& o, const SceneContext& ctx)
{
    return (o.kind == SceneObjectKind::Image && ctx.images) ? ctx.images(o.refId) : QImage();
}

void paintMissing(QPainter& p, const QRectF& r)
{
    p.setPen(QPen(QColor(210, 70, 70), 3, Qt::DashLine));
    p.setBrush(QColor(210, 70, 70, 40));
    p.drawRect(r);
    p.setPen(QPen(QColor(210, 70, 70), 3));
    p.drawLine(r.topLeft(), r.bottomRight());
    p.drawLine(r.topRight(), r.bottomLeft());
}

QPainterPath shapePath(const SceneObject& o)
{
    const QRectF r(-o.size.width() / 2, -o.size.height() / 2, o.size.width(), o.size.height());
    QPainterPath path;
    switch (o.shape) {
    case ShapeType::Rectangle:
        path.addRect(r);
        break;
    case ShapeType::RoundedRect: {
        const double radius = std::min(r.width(), r.height()) * 0.15;
        path.addRoundedRect(r, radius, radius);
        break;
    }
    case ShapeType::Ellipse:
        path.addEllipse(r);
        break;
    case ShapeType::Triangle:
        path.moveTo(r.center().x(), r.top());
        path.lineTo(r.bottomRight());
        path.lineTo(r.bottomLeft());
        path.closeSubpath();
        break;
    }
    return path;
}

} // namespace

QTransform objectTransform(const SceneObject& o)
{
    QTransform t;
    t.translate(o.position.x(), o.position.y());
    t.rotate(o.rotation);
    t.scale(o.flipped ? -o.scale : o.scale, o.scale);
    return t;
}

QRectF objectLocalRect(const SceneObject& o, const SceneContext& ctx)
{
    switch (o.kind) {
    case SceneObjectKind::Character:
        if (const character::Character* c = findCharacter(o, ctx))
            return character::characterBounds(*c, ctx.images);
        return kMissingCharacterRect;
    case SceneObjectKind::Image:
    case SceneObjectKind::Shape:
        break;
    }
    return QRectF(-o.size.width() / 2, -o.size.height() / 2, o.size.width(), o.size.height());
}

QPolygonF objectOutline(const SceneObject& o, const SceneContext& ctx)
{
    return objectTransform(o).map(QPolygonF(objectLocalRect(o, ctx)));
}

QRectF objectBounds(const SceneObject& o, const SceneContext& ctx) { return objectOutline(o, ctx).boundingRect(); }

int objectAt(const Scene& scene, const SceneContext& ctx, const QPointF& point, bool includeLocked)
{
    for (int i = int(scene.objects.size()) - 1; i >= 0; --i) {
        const SceneObject& o = scene.objects.at(i);
        if (!o.visible || (o.locked && !includeLocked))
            continue;
        bool invertible = false;
        const QTransform inverse = objectTransform(o).inverted(&invertible);
        if (!invertible)
            continue;
        const QPointF local = inverse.map(point);
        if (o.kind == SceneObjectKind::Shape) {
            if (shapePath(o).contains(local))
                return i;
        } else if (objectLocalRect(o, ctx).contains(local)) {
            return i;
        }
    }
    return -1;
}

bool isObjectMissing(const SceneObject& o, const SceneContext& ctx)
{
    switch (o.kind) {
    case SceneObjectKind::Character:
        return findCharacter(o, ctx) == nullptr;
    case SceneObjectKind::Image:
        return findImage(o, ctx).isNull();
    case SceneObjectKind::Shape:
        return false;
    }
    return false;
}

void paintObject(QPainter& p, const SceneObject& o, const SceneContext& ctx)
{
    if (!o.visible || o.opacity <= 0.0)
        return;
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.setTransform(objectTransform(o), true);
    p.setOpacity(p.opacity() * o.opacity);

    switch (o.kind) {
    case SceneObjectKind::Character: {
        const character::Character* c = findCharacter(o, ctx);
        if (!c) {
            paintMissing(p, kMissingCharacterRect);
            break;
        }
        const character::Expression e =
            o.expressionId.isEmpty() ? c->defaultExpression() : c->expression(o.expressionId);
        if (ctx.sprites)
            ctx.sprites->paint(p, *c, e, o.pose, ctx.images);
        else
            character::paintCharacter(p, *c, e, o.pose, ctx.images);
        break;
    }
    case SceneObjectKind::Image: {
        const QImage img = findImage(o, ctx);
        const QRectF r = objectLocalRect(o, ctx);
        if (img.isNull())
            paintMissing(p, r);
        else
            p.drawImage(r, img);
        break;
    }
    case SceneObjectKind::Shape: {
        const QPainterPath path = shapePath(o);
        p.setPen(Qt::NoPen);
        if (o.fill2.isValid()) {
            const QRectF r = path.boundingRect();
            QLinearGradient g(r.topLeft(), r.bottomLeft());
            g.setColorAt(0, o.fill);
            g.setColorAt(1, o.fill2);
            p.setBrush(g);
        } else {
            p.setBrush(o.fill);
        }
        p.drawPath(path);
        break;
    }
    }
    p.restore();
}

void paintScene(QPainter& p, const Scene& scene, const SceneContext& ctx, const QRectF& area)
{
    p.fillRect(area, scene.background);
    for (const SceneObject& o : scene.objects)
        paintObject(p, o, ctx);
}

QImage renderCameraFrame(const Scene& scene, const SceneContext& ctx, const QSize& size)
{
    QImage image(size.expandedTo(QSize(1, 1)), QImage::Format_ARGB32_Premultiplied);
    image.fill(scene.background);
    const QRectF cam = cameraRect(scene.camera, ctx.videoSize);
    if (cam.isEmpty())
        return image;
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(image.width() / cam.width(), image.height() / cam.height());
    p.translate(-cam.topLeft());
    paintScene(p, scene, ctx, cam);
    p.end();
    return image;
}

} // namespace cf::scene
