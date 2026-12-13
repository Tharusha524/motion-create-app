#include "core/scene/SceneRenderer.h"

#include "core/scene/CharacterSpriteCache.h"
#include "core/scene/ModelSpriteCache.h"

#include <QLinearGradient>
#include <QRadialGradient>

#include <cmath>
#include <numbers>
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

std::shared_ptr<const model3d::Model> findModel(const SceneObject& o, const SceneContext& ctx)
{
    return (o.kind == SceneObjectKind::Model && ctx.models) ? ctx.models(o.refId) : nullptr;
}

/// The model's picture fills its box plus kModelMargin all round, at the
/// painter's resolution.
void paintModel(QPainter& p, const model3d::Model& model, const SceneObject& o, const SceneContext& ctx,
                const QRectF& box)
{
    const double mx = box.width() * kModelMargin, my = box.height() * kModelMargin;
    const QRectF area = box.adjusted(-mx, -my, mx, my);
    const double pixelsPerUnit = std::sqrt(std::abs(p.worldTransform().determinant()));
    QSizeF px = area.size() * pixelsPerUnit;
    constexpr double kMaxEdge = 2048.0;
    if (px.width() > kMaxEdge || px.height() > kMaxEdge)
        px.scale(kMaxEdge, kMaxEdge, Qt::KeepAspectRatio);
    const QSize size(std::max(2, int(std::ceil(px.width()))), std::max(2, int(std::ceil(px.height()))));
    model3d::RenderOptions view;
    view.yaw = o.modelYaw;
    view.pitch = o.modelPitch;
    view.clip = model.clipIndex(o.modelClip);
    view.seconds = o.modelFrame / std::max(1.0, ctx.fps);
    view.style = model3d::styleFromString(o.modelStyle);
    view.outline = o.modelOutline;
    view.margin = kModelMargin;
    const QImage img = ctx.modelSprites ? ctx.modelSprites->image(model, view, size)
                                        : model3d::renderModel(model, view, size);
    p.drawImage(area, img);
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
    case SceneObjectKind::Model:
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
    case SceneObjectKind::Model:
        return findModel(o, ctx) == nullptr;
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
    case SceneObjectKind::Model: {
        const QRectF r = objectLocalRect(o, ctx);
        if (const auto model = findModel(o, ctx))
            paintModel(p, *model, o, ctx, r);
        else
            paintMissing(p, r);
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

namespace {

/// The point where an object stands: a character's feet, the bottom
/// middle of anything else.
QPointF groundPoint(const SceneObject& o, const SceneContext& ctx)
{
    if (o.kind == SceneObjectKind::Character)
        return o.position;
    const QRectF b = objectBounds(o, ctx);
    return QPointF(b.center().x(), b.bottom());
}

/// Ground-plane shadows look flatter than the object is tall.
constexpr double kShadowFlatten = 0.45;
/// Shadows are drawn at this fraction of the picture's resolution and
/// stretched back up, which softens their edges.
constexpr double kShadowResolution = 0.25;

void paintShadow(QPainter& p, const SceneObject& o, const SceneContext& ctx, const Lighting& light)
{
    if (!o.visible || o.opacity <= 0.0 || light.shadowOpacity <= 0.0)
        return;
    const QTransform toDevice = shadowTransform(o, ctx, light) * p.worldTransform();
    const QRectF window = QRectF(p.window());
    // Bounds of the shadow on the painter's device.
    const QRectF shadowBounds =
        (objectTransform(o) * toDevice).map(QPolygonF(objectLocalRect(o, ctx))).boundingRect();
    const double pad = 4.0 / kShadowResolution;
    const QRectF target = shadowBounds.adjusted(-pad, -pad, pad, pad).intersected(window);
    if (target.isEmpty())
        return;
    const QSize size(std::max(1, int(std::ceil(target.width() * kShadowResolution))),
                     std::max(1, int(std::ceil(target.height() * kShadowResolution))));
    QImage mask(size, QImage::Format_ARGB32_Premultiplied);
    mask.fill(Qt::transparent);
    {
        QPainter mp(&mask);
        mp.setRenderHint(QPainter::Antialiasing, true);
        QTransform t = toDevice;
        t *= QTransform::fromTranslate(-target.left(), -target.top());
        t *= QTransform::fromScale(double(size.width()) / target.width(), double(size.height()) / target.height());
        mp.setTransform(t);
        SceneObject solid = o;
        solid.opacity = 1.0;
        paintObject(mp, solid, ctx);
        mp.setCompositionMode(QPainter::CompositionMode_SourceIn);
        mp.resetTransform();
        mp.fillRect(mask.rect(), QColor(10, 12, 30));
    }
    p.save();
    p.resetTransform();
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.setOpacity(p.opacity() * light.shadowOpacity * o.opacity);
    p.drawImage(target, mask);
    p.restore();
}

void paintLight(QPainter& p, const Lighting& light, const QRectF& area)
{
    if (light.tint.isValid() && light.tintAmount > 0.0) {
        // Multiply darkens towards the light's colour; soft light then
        // shifts the hue without losing contrast (a sky turns orange at
        // sunset instead of grey).
        const double amount = std::clamp(light.tintAmount, 0.0, 1.0);
        QColor wash = light.tint;
        p.save();
        wash.setAlphaF(float(amount * 0.6));
        p.setCompositionMode(QPainter::CompositionMode_Multiply);
        p.fillRect(area, wash);
        wash.setAlphaF(float(std::min(1.0, amount * 1.6)));
        p.setCompositionMode(QPainter::CompositionMode_SoftLight);
        p.fillRect(area, wash);
        p.restore();
    }
    if (light.brightness < 1.0) {
        p.fillRect(area, QColor(0, 0, 0, int(std::lround((1.0 - std::max(0.0, light.brightness)) * 255))));
    } else if (light.brightness > 1.0) {
        p.save();
        p.setCompositionMode(QPainter::CompositionMode_Screen);
        p.fillRect(area, QColor(255, 255, 255, int(std::lround(std::min(1.0, light.brightness - 1.0) * 255))));
        p.restore();
    }
}

void paintGlow(QPainter& p, const SceneObject& o, const SceneContext& ctx)
{
    if (!o.visible || o.opacity <= 0.0 || o.glow <= 0.0)
        return;
    const QRectF b = objectBounds(o, ctx);
    const double size = std::max(b.width(), b.height());
    if (size <= 0.0)
        return;
    const double radius = size * (0.8 + 3.0 * o.glow);
    const QColor colour = o.kind == SceneObjectKind::Shape ? o.fill : QColor(255, 232, 176);
    auto withAlpha = [&colour](double a) {
        QColor c = colour;
        c.setAlphaF(float(std::clamp(a, 0.0, 1.0)));
        return c;
    };
    const double strength = 0.3 + 0.55 * o.glow;
    QRadialGradient g(b.center(), radius);
    g.setColorAt(0.0, withAlpha(strength));
    g.setColorAt(size / 2 / radius, withAlpha(strength * 0.8));
    g.setColorAt(std::min(0.99, size / radius), withAlpha(strength * 0.3));
    g.setColorAt(1.0, withAlpha(0.0));
    p.save();
    p.setCompositionMode(QPainter::CompositionMode_Screen);
    p.setOpacity(p.opacity() * o.opacity);
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawEllipse(b.center(), radius, radius);
    p.restore();
}

} // namespace

QTransform shadowTransform(const SceneObject& o, const SceneContext& ctx, const Lighting& light)
{
    // Height above the ground point h (= −dy) moves to
    // (h · len · sin a, −h · len · cos a · flatten).
    const QPointF g = groundPoint(o, ctx);
    const double a = std::clamp(light.shadowAngle, -kMaxShadowAngle, kMaxShadowAngle) * std::numbers::pi / 180.0;
    const double len = std::clamp(light.shadowLength, kMinShadowLength, kMaxShadowLength);
    const QTransform m(1.0, 0.0, -len * std::sin(a), len * std::cos(a) * kShadowFlatten, 0.0, 0.0);
    return QTransform::fromTranslate(-g.x(), -g.y()) * m * QTransform::fromTranslate(g.x(), g.y());
}

std::pair<QString, bool> parseHeldBy(const QString& heldBy)
{
    const qsizetype bar = heldBy.lastIndexOf(QLatin1Char('|'));
    if (bar < 0)
        return {heldBy, true};
    return {heldBy.left(bar), heldBy.mid(bar + 1) != QLatin1String("l")};
}

QString heldByText(const QString& characterObjectId, bool right)
{
    return characterObjectId.isEmpty() ? QString() : characterObjectId + (right ? QStringLiteral("|r") : QStringLiteral("|l"));
}

Scene withHeldThings(const Scene& scene, const SceneContext& ctx)
{
    const bool any = std::any_of(scene.objects.begin(), scene.objects.end(), [](const SceneObject& o) {
        return !o.heldBy.isEmpty() && o.kind != SceneObjectKind::Character;
    });
    if (!any)
        return scene;
    Scene s = scene;
    QList<SceneObject> held;
    for (qsizetype i = s.objects.size() - 1; i >= 0; --i) {
        SceneObject& o = s.objects[i];
        if (o.heldBy.isEmpty() || o.kind == SceneObjectKind::Character)
            continue;
        const auto [holderId, right] = parseHeldBy(o.heldBy);
        const SceneObject* holder = s.object(holderId);
        const character::Character* c = holder ? findCharacter(*holder, ctx) : nullptr;
        if (!c)
            continue;
        const QPointF hand = objectTransform(*holder).map(character::handPoint(*c, holder->pose, right, ctx.images));
        const QRectF r = objectLocalRect(o, ctx);
        o.position = hand + QPointF(0, r.height() * o.scale * 0.25);
        o.rotation = 0;
        held.prepend(o);
        s.objects.removeAt(i);
    }
    // Each one just after (in front of) its holder.
    for (const SceneObject& o : held) {
        const QString holderId = parseHeldBy(o.heldBy).first;
        qsizetype at = s.objects.size();
        for (qsizetype i = 0; i < s.objects.size(); ++i) {
            if (s.objects.at(i).id == holderId) {
                at = i + 1;
                break;
            }
        }
        s.objects.insert(at, o);
    }
    return s;
}

void paintScene(QPainter& p, const Scene& sceneIn, const SceneContext& ctx, const QRectF& area)
{
    const Scene scene = withHeldThings(sceneIn, ctx);
    p.fillRect(area, scene.background);
    const Lighting& light = scene.lighting;
    for (const SceneObject& o : scene.objects) {
        if (light.shadows && o.castShadow)
            paintShadow(p, o, ctx, light);
        paintObject(p, o, ctx);
    }
    paintLight(p, light, area);
    for (const SceneObject& o : scene.objects)
        paintGlow(p, o, ctx);
}

Scene withoutBackground(const Scene& scene)
{
    Scene out = scene;
    out.background = Qt::transparent;
    out.objects.removeIf([&](const SceneObject& o) {
        if (o.kind == SceneObjectKind::Character || o.kind == SceneObjectKind::Model)
            return false;
        // A thing held now, or at some time in the scene, stays.
        return o.heldBy.isEmpty() && scene.animation.track(o.id, anim::Property::HeldBy) == nullptr;
    });
    return out;
}

namespace {

/// A see-through frame: the scene's objects and shadows; the light's colour
/// only where something is drawn (it would tint the empty parts too).
QImage renderTransparentFrame(const Scene& sceneIn, const SceneContext& ctx, const QSize& size, const QRectF& cam)
{
    const Scene scene = withHeldThings(withoutBackground(sceneIn), ctx);
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(image.width() / cam.width(), image.height() / cam.height());
    p.translate(-cam.topLeft());
    const Lighting& light = scene.lighting;
    for (const SceneObject& o : scene.objects) {
        if (light.shadows && o.castShadow)
            paintShadow(p, o, ctx, light);
        paintObject(p, o, ctx);
    }
    p.end();
    const QImage drawn = image; // how much each pixel is covered
    p.begin(&image);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(image.width() / cam.width(), image.height() / cam.height());
    p.translate(-cam.topLeft());
    paintLight(p, light, cam);
    p.end();
    // Back to the drawn coverage, keeping the lit colour.
    for (int y = 0; y < image.height(); ++y) {
        auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
        const auto* cover = reinterpret_cast<const QRgb*>(drawn.constScanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const int a = qAlpha(cover[x]);
            if (a == 0) {
                line[x] = 0;
                continue;
            }
            const QRgb lit = qUnpremultiply(line[x]);
            line[x] = qPremultiply(qRgba(qRed(lit), qGreen(lit), qBlue(lit), a));
        }
    }
    p.begin(&image);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(image.width() / cam.width(), image.height() / cam.height());
    p.translate(-cam.topLeft());
    paintWeather(p, scene.weather, cam, ctx.time);
    p.end();
    applyPictureEffects(image, scene.effects);
    return image;
}

} // namespace

QImage renderCameraFrame(const Scene& scene, const SceneContext& ctx, const QSize& sizeIn, bool transparent)
{
    const QSize size = sizeIn.expandedTo(QSize(1, 1));
    if (transparent) {
        const QRectF cam = cameraRect(scene.camera, ctx.videoSize);
        if (cam.isEmpty()) {
            QImage empty(size, QImage::Format_ARGB32_Premultiplied);
            empty.fill(Qt::transparent);
            return empty;
        }
        return renderTransparentFrame(scene, ctx, size, cam);
    }
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(scene.background);
    const QRectF cam = cameraRect(scene.camera, ctx.videoSize);
    if (cam.isEmpty())
        return image;
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(image.width() / cam.width(), image.height() / cam.height());
    p.translate(-cam.topLeft());
    paintScene(p, scene, ctx, cam);
    paintWeather(p, scene.weather, cam, ctx.time);
    p.end();
    applyPictureEffects(image, scene.effects);
    return image;
}

} // namespace cf::scene
