#include "core/scene/Scene.h"

#include "core/character/CharacterRenderer.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRectF>
#include <QSet>
#include <QUuid>

#include <algorithm>
#include <cmath>
#include <optional>

namespace cf::scene {

namespace {

QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }

QString toIso(const QDateTime& dt) { return dt.isValid() ? dt.toUTC().toString(Qt::ISODateWithMs) : QString(); }

QDateTime fromIso(const QJsonValue& v)
{
    const QDateTime dt = QDateTime::fromString(v.toString(), Qt::ISODateWithMs);
    return dt.isValid() ? dt.toUTC() : QDateTime();
}

QJsonArray pointToJson(const QPointF& p) { return {p.x(), p.y()}; }

QPointF pointFromJson(const QJsonValue& v, const QPointF& fallback = {})
{
    const QJsonArray a = v.toArray();
    if (a.size() != 2 || !a.at(0).isDouble() || !a.at(1).isDouble())
        return fallback;
    return {a.at(0).toDouble(), a.at(1).toDouble()};
}

double finiteOr(const QJsonValue& v, double fallback)
{
    const double d = v.toDouble(fallback);
    return std::isfinite(d) ? d : fallback;
}

const QList<std::pair<SceneObjectKind, QString>>& kindIds()
{
    static const QList<std::pair<SceneObjectKind, QString>> list = {
        {SceneObjectKind::Character, QStringLiteral("character")},
        {SceneObjectKind::Image, QStringLiteral("image")},
        {SceneObjectKind::Shape, QStringLiteral("shape")},
        {SceneObjectKind::Model, QStringLiteral("model")}};
    return list;
}

struct ShapeInfo {
    ShapeType type;
    const char* id;
    const char* label;
};
const ShapeInfo kShapes[] = {{ShapeType::Rectangle, "rectangle", "Rectangle"},
                             {ShapeType::RoundedRect, "rounded", "Rounded rectangle"},
                             {ShapeType::Ellipse, "ellipse", "Ellipse"},
                             {ShapeType::Triangle, "triangle", "Triangle"}};

std::optional<SceneObjectKind> kindFromString(const QString& id)
{
    for (const auto& [k, s] : kindIds()) {
        if (s == id)
            return k;
    }
    return std::nullopt;
}

ShapeType shapeFromString(const QString& id)
{
    for (const ShapeInfo& s : kShapes) {
        if (id == QLatin1String(s.id))
            return s.type;
    }
    return ShapeType::Rectangle;
}

/// Characters and 3D models stand on the ground; images and shapes are flat.
bool castsShadowByDefault(SceneObjectKind kind)
{
    return kind == SceneObjectKind::Character || kind == SceneObjectKind::Model;
}

QJsonObject objectToJson(const SceneObject& o)
{
    QJsonObject j = o.unknownFields;
    j[QStringLiteral("id")] = o.id;
    j[QStringLiteral("name")] = o.name;
    j[QStringLiteral("kind")] = toString(o.kind);
    if (!o.refId.isEmpty())
        j[QStringLiteral("ref")] = o.refId;
    j[QStringLiteral("position")] = pointToJson(o.position);
    j[QStringLiteral("rotation")] = o.rotation;
    j[QStringLiteral("scale")] = o.scale;
    j[QStringLiteral("flipped")] = o.flipped;
    j[QStringLiteral("opacity")] = o.opacity;
    j[QStringLiteral("visible")] = o.visible;
    j[QStringLiteral("locked")] = o.locked;
    if (o.depth != 1.0)
        j[QStringLiteral("depth")] = o.depth;
    if (o.castShadow != castsShadowByDefault(o.kind))
        j[QStringLiteral("shadow")] = o.castShadow;
    if (o.glow > 0.0)
        j[QStringLiteral("glow")] = o.glow;
    if (!o.heldBy.isEmpty() && o.kind != SceneObjectKind::Character)
        j[QStringLiteral("heldBy")] = o.heldBy;
    switch (o.kind) {
    case SceneObjectKind::Character:
        if (!o.expressionId.isEmpty())
            j[QStringLiteral("expression")] = o.expressionId;
        if (const QJsonObject pose = character::poseToJson(o.pose); !pose.isEmpty())
            j[QStringLiteral("pose")] = pose;
        break;
    case SceneObjectKind::Shape:
        j[QStringLiteral("shape")] = toString(o.shape);
        j[QStringLiteral("fill")] = o.fill.name(QColor::HexArgb);
        if (o.fill2.isValid())
            j[QStringLiteral("fill2")] = o.fill2.name(QColor::HexArgb);
        [[fallthrough]];
    case SceneObjectKind::Model: {
        QJsonObject m;
        if (o.modelYaw != 0.0)
            m[QStringLiteral("yaw")] = o.modelYaw;
        if (o.modelPitch != 0.0)
            m[QStringLiteral("pitch")] = o.modelPitch;
        if (!o.modelClip.isEmpty())
            m[QStringLiteral("clip")] = o.modelClip;
        if (!o.modelStyle.isEmpty())
            m[QStringLiteral("style")] = o.modelStyle;
        if (!o.modelOutline)
            m[QStringLiteral("outline")] = false;
        if (!m.isEmpty())
            j[QStringLiteral("model")] = m;
        [[fallthrough]];
    }
    case SceneObjectKind::Image:
        j[QStringLiteral("size")] = QJsonArray{o.size.width(), o.size.height()};
        break;
    }
    return j;
}

Result<SceneObject> objectFromJson(const QJsonObject& j)
{
    SceneObject o;
    const auto kind = kindFromString(j.value(QStringLiteral("kind")).toString());
    if (!kind)
        return Status::failure(QStringLiteral("An object has an unknown type \"%1\".")
                                   .arg(j.value(QStringLiteral("kind")).toString()));
    o.kind = *kind;
    o.id = j.value(QStringLiteral("id")).toString();
    o.name = j.value(QStringLiteral("name")).toString().trimmed();
    o.refId = j.value(QStringLiteral("ref")).toString();
    o.position = pointFromJson(j.value(QStringLiteral("position")));
    o.rotation = finiteOr(j.value(QStringLiteral("rotation")), 0.0);
    o.scale = finiteOr(j.value(QStringLiteral("scale")), 1.0);
    o.flipped = j.value(QStringLiteral("flipped")).toBool();
    o.opacity = std::clamp(finiteOr(j.value(QStringLiteral("opacity")), 1.0), 0.0, 1.0);
    o.visible = j.value(QStringLiteral("visible")).toBool(true);
    o.locked = j.value(QStringLiteral("locked")).toBool(false);
    o.depth = std::clamp(finiteOr(j.value(QStringLiteral("depth")), 1.0), kMinDepth, kMaxDepth);
    o.castShadow = j.value(QStringLiteral("shadow")).toBool(castsShadowByDefault(o.kind));
    o.glow = std::clamp(finiteOr(j.value(QStringLiteral("glow")), 0.0), 0.0, 1.0);
    o.expressionId = j.value(QStringLiteral("expression")).toString();
    o.pose = character::poseFromJson(j.value(QStringLiteral("pose")).toObject());
    const QJsonArray size = j.value(QStringLiteral("size")).toArray();
    if (size.size() == 2)
        o.size = QSizeF(finiteOr(size.at(0), 0), finiteOr(size.at(1), 0));
    o.shape = shapeFromString(j.value(QStringLiteral("shape")).toString());
    const QColor fill(j.value(QStringLiteral("fill")).toString());
    if (fill.isValid())
        o.fill = fill;
    o.fill2 = QColor(j.value(QStringLiteral("fill2")).toString());
    const QJsonObject model = j.value(QStringLiteral("model")).toObject();
    o.modelYaw = std::clamp(finiteOr(model.value(QStringLiteral("yaw")), 0.0), -36000.0, 36000.0);
    o.modelPitch = std::clamp(finiteOr(model.value(QStringLiteral("pitch")), 0.0), -kMaxModelPitch, kMaxModelPitch);
    o.modelClip = model.value(QStringLiteral("clip")).toString();
    o.modelStyle = model.value(QStringLiteral("style")).toString();
    o.modelOutline = model.value(QStringLiteral("outline")).toBool(true);
    if (o.kind != SceneObjectKind::Character)
        o.heldBy = j.value(QStringLiteral("heldBy")).toString().left(200);

    static const QStringList known = {
        QStringLiteral("id"),      QStringLiteral("name"),     QStringLiteral("kind"),     QStringLiteral("ref"),
        QStringLiteral("position"), QStringLiteral("rotation"), QStringLiteral("scale"),    QStringLiteral("flipped"),
        QStringLiteral("opacity"), QStringLiteral("visible"),  QStringLiteral("locked"),   QStringLiteral("expression"),
        QStringLiteral("pose"),    QStringLiteral("size"),     QStringLiteral("shape"),    QStringLiteral("fill"),
        QStringLiteral("fill2"),   QStringLiteral("depth"),    QStringLiteral("shadow"),   QStringLiteral("glow"),
        QStringLiteral("heldBy"),
        QStringLiteral("model")};
    for (auto it = j.constBegin(); it != j.constEnd(); ++it) {
        if (!known.contains(it.key()))
            o.unknownFields.insert(it.key(), it.value());
    }
    return o;
}

} // namespace

QString toString(SceneObjectKind kind)
{
    for (const auto& [k, s] : kindIds()) {
        if (k == kind)
            return s;
    }
    return {};
}

QString toString(ShapeType shape)
{
    for (const ShapeInfo& s : kShapes) {
        if (s.type == shape)
            return QString::fromLatin1(s.id);
    }
    return {};
}

QString displayName(ShapeType shape)
{
    for (const ShapeInfo& s : kShapes) {
        if (s.type == shape)
            return QString::fromLatin1(s.label);
    }
    return {};
}

QList<ShapeType> allShapeTypes()
{
    QList<ShapeType> list;
    for (const ShapeInfo& s : kShapes)
        list << s.type;
    return list;
}

int Scene::indexOf(const QString& objectId) const
{
    for (int i = 0; i < objects.size(); ++i) {
        if (objects.at(i).id == objectId)
            return i;
    }
    return -1;
}

const SceneObject* Scene::object(const QString& objectId) const
{
    const int i = indexOf(objectId);
    return i < 0 ? nullptr : &objects.at(i);
}

SceneObject* Scene::object(const QString& objectId)
{
    const int i = indexOf(objectId);
    return i < 0 ? nullptr : &objects[i];
}

QJsonObject Scene::toJson() const
{
    QJsonObject o = unknownFields;
    o[QStringLiteral("format")] = kSceneFormatId;
    const bool hasModel = std::any_of(objects.begin(), objects.end(),
                                      [](const SceneObject& obj) { return obj.kind == SceneObjectKind::Model; });
    o[QStringLiteral("formatVersion")] = hasModel ? kSceneFormatVersion : 4;
    o[QStringLiteral("id")] = id;
    o[QStringLiteral("name")] = name;
    o[QStringLiteral("background")] = background.name();
    o[QStringLiteral("camera")] =
        QJsonObject{{QStringLiteral("center"), pointToJson(camera.center)}, {QStringLiteral("zoom"), camera.zoom}};
    if (lighting != Lighting{})
        o[QStringLiteral("lighting")] = lightingToJson(lighting);
    if (!weather.isNone())
        o[QStringLiteral("weather")] = weatherToJson(weather);
    if (!effects.isNone())
        o[QStringLiteral("effects")] = pictureEffectsToJson(effects);
    if (transitionIn != Transition{})
        o[QStringLiteral("transition")] = transitionToJson(transitionIn);
    o[QStringLiteral("createdUtc")] = toIso(createdUtc);
    o[QStringLiteral("modifiedUtc")] = toIso(modifiedUtc);
    QJsonArray array;
    for (const SceneObject& obj : objects)
        array.append(objectToJson(obj));
    o[QStringLiteral("objects")] = array;
    if (!animation.isEmpty() || animation.durationFrames != anim::kDefaultDurationFrames)
        o[QStringLiteral("animation")] = animation.toJson();
    if (!audio.isEmpty())
        o[QStringLiteral("audio")] = audio.toJson();
    return o;
}

QByteArray Scene::toJsonBytes() const { return QJsonDocument(toJson()).toJson(QJsonDocument::Indented); }

Result<Scene> Scene::fromJson(const QJsonObject& json)
{
    if (json.value(QStringLiteral("format")).toString() != kSceneFormatId)
        return Status::failure(QStringLiteral("This is not a CartoonForge scene file."));
    const int version = json.value(QStringLiteral("formatVersion")).toInt(-1);
    if (version < 1)
        return Status::failure(QStringLiteral("The scene file has an invalid format version."));
    if (version > kSceneFormatVersion) {
        return Status::failure(QStringLiteral("This scene was saved by a newer version of CartoonForge Studio "
                                              "(scene format %1). Please update the application.")
                                   .arg(version));
    }

    Scene s;
    s.id = json.value(QStringLiteral("id")).toString();
    s.name = json.value(QStringLiteral("name")).toString().trimmed();
    const QColor bg(json.value(QStringLiteral("background")).toString());
    if (bg.isValid())
        s.background = bg;
    const QJsonObject cam = json.value(QStringLiteral("camera")).toObject();
    s.camera.center = pointFromJson(cam.value(QStringLiteral("center")));
    s.camera.zoom = std::clamp(finiteOr(cam.value(QStringLiteral("zoom")), 1.0), kMinCameraZoom, kMaxCameraZoom);
    if (json.contains(QStringLiteral("lighting")))
        s.lighting = lightingFromJson(json.value(QStringLiteral("lighting")).toObject());
    if (json.contains(QStringLiteral("weather")))
        s.weather = weatherFromJson(json.value(QStringLiteral("weather")).toObject());
    if (json.contains(QStringLiteral("effects")))
        s.effects = pictureEffectsFromJson(json.value(QStringLiteral("effects")).toObject());
    if (json.contains(QStringLiteral("transition")))
        s.transitionIn = transitionFromJson(json.value(QStringLiteral("transition")).toObject());
    s.createdUtc = fromIso(json.value(QStringLiteral("createdUtc")));
    s.modifiedUtc = fromIso(json.value(QStringLiteral("modifiedUtc")));

    for (const QJsonValue& v : json.value(QStringLiteral("objects")).toArray()) {
        auto obj = objectFromJson(v.toObject());
        if (!obj.ok())
            return obj.status();
        s.objects << obj.value();
    }
    if (json.contains(QStringLiteral("animation"))) {
        auto animation = anim::Animation::fromJson(json.value(QStringLiteral("animation")).toObject());
        if (!animation.ok())
            return animation.status();
        s.animation = animation.value();
    }
    if (json.contains(QStringLiteral("audio"))) {
        auto audio = audio::SceneAudio::fromJson(json.value(QStringLiteral("audio")).toArray());
        if (!audio.ok())
            return audio.status();
        s.audio = audio.value();
    }

    static const QStringList known = {QStringLiteral("format"),     QStringLiteral("formatVersion"),
                                      QStringLiteral("id"),         QStringLiteral("name"),
                                      QStringLiteral("background"), QStringLiteral("camera"),
                                      QStringLiteral("createdUtc"), QStringLiteral("modifiedUtc"),
                                      QStringLiteral("objects"),    QStringLiteral("animation"),
                                      QStringLiteral("audio"),      QStringLiteral("lighting"),
                                      QStringLiteral("weather"),    QStringLiteral("effects"),
                                      QStringLiteral("transition")};
    for (auto it = json.constBegin(); it != json.constEnd(); ++it) {
        if (!known.contains(it.key()))
            s.unknownFields.insert(it.key(), it.value());
    }

    if (auto st = validateScene(s); !st.ok())
        return st;
    return s;
}

Result<Scene> Scene::fromJsonBytes(const QByteArray& bytes)
{
    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) {
        return Status::failure(QStringLiteral("The scene file is damaged (JSON error at byte %1: %2).")
                                   .arg(error.offset)
                                   .arg(error.errorString()));
    }
    return fromJson(doc.object());
}

Scene makeScene(const QString& name, const QSizeF& videoSize)
{
    Scene s;
    s.id = newId();
    s.name = name.trimmed();
    s.camera.center = QPointF(videoSize.width() / 2, videoSize.height() / 2);
    s.createdUtc = QDateTime::currentDateTimeUtc();
    s.modifiedUtc = s.createdUtc;
    return s;
}

QRectF cameraRect(const Camera& camera, const QSizeF& videoSize)
{
    const double z = std::clamp(camera.zoom, kMinCameraZoom, kMaxCameraZoom);
    const QSizeF size(videoSize.width() / z, videoSize.height() / z);
    return QRectF(camera.center - QPointF(size.width() / 2, size.height() / 2), size);
}

SceneObject makeCharacterObject(const character::Character& c, const QPointF& feet, double videoHeight)
{
    SceneObject o;
    o.id = newId();
    o.name = c.name;
    o.kind = SceneObjectKind::Character;
    o.refId = c.id;
    o.position = feet;
    o.castShadow = true;
    // A standing character is about 55 % of the frame height.
    o.scale = std::clamp(videoHeight * 0.55 / character::kStandardHeight, kMinObjectScale, kMaxObjectScale);
    return o;
}

SceneObject makeImageObject(const QString& assetId, const QString& name, const QSizeF& imagePixels,
                            const QPointF& center, const QSizeF& videoSize)
{
    SceneObject o;
    o.id = newId();
    o.name = name;
    o.kind = SceneObjectKind::Image;
    o.refId = assetId;
    o.position = center;
    QSizeF size = imagePixels.isEmpty() ? QSizeF(400, 300) : imagePixels;
    // Large images start at most frame size; small ones keep their pixel size.
    if (size.width() > videoSize.width() || size.height() > videoSize.height())
        size.scale(videoSize, Qt::KeepAspectRatio);
    o.size = size;
    return o;
}

SceneObject makeModelObject(const QString& assetId, const QString& name, double aspect, const QPointF& bottomCenter,
                            const QSizeF& videoSize)
{
    SceneObject o;
    o.id = newId();
    o.name = name;
    o.kind = SceneObjectKind::Model;
    o.refId = assetId;
    const double h = videoSize.height() * 0.45;
    const double w = std::clamp(h * (std::isfinite(aspect) && aspect > 0 ? aspect : 0.6), 10.0, kMaxObjectSize);
    o.size = QSizeF(w, h);
    o.position = bottomCenter - QPointF(0, h / 2);
    o.castShadow = true;
    return o;
}

SceneObject makeShapeObject(ShapeType shape, const QString& name, const QRectF& rect, const QColor& fill,
                            const QColor& fill2)
{
    SceneObject o;
    o.id = newId();
    o.name = name;
    o.kind = SceneObjectKind::Shape;
    o.shape = shape;
    o.position = rect.center();
    o.size = rect.size();
    o.fill = fill;
    o.fill2 = fill2;
    return o;
}

SceneObject duplicateObject(const SceneObject& object)
{
    SceneObject copy = object;
    copy.id = newId();
    copy.name = object.name + QStringLiteral(" copy");
    copy.position += QPointF(30, 30);
    copy.locked = false;
    return copy;
}

Status validateScene(const Scene& s)
{
    if (QUuid::fromString(s.id).isNull())
        return Status::failure(QStringLiteral("The scene has no valid id."));
    if (s.name.trimmed().isEmpty())
        return Status::failure(QStringLiteral("A scene needs a name."));
    if (s.name.size() > kMaxSceneNameLength)
        return Status::failure(QStringLiteral("Scene names can be at most %1 characters.").arg(kMaxSceneNameLength));
    if (s.objects.size() > kMaxObjectsPerScene)
        return Status::failure(QStringLiteral("A scene can hold at most %1 objects.").arg(kMaxObjectsPerScene));
    if (std::abs(s.camera.center.x()) > kMaxCoordinate || std::abs(s.camera.center.y()) > kMaxCoordinate)
        return Status::failure(QStringLiteral("The camera position is out of range."));

    if (auto st = anim::validateAnimation(s.animation); !st.ok())
        return st;

    QSet<QString> ids;
    ids.reserve(s.objects.size());
    for (const SceneObject& o : s.objects) {
        if (o.id.isEmpty() || ids.contains(o.id))
            return Status::failure(QStringLiteral("Object \"%1\" has a missing or duplicate id.").arg(o.name));
        ids.insert(o.id);
        if (std::abs(o.position.x()) > kMaxCoordinate || std::abs(o.position.y()) > kMaxCoordinate)
            return Status::failure(QStringLiteral("Object \"%1\" is placed too far away.").arg(o.name));
        if (o.scale < kMinObjectScale || o.scale > kMaxObjectScale)
            return Status::failure(QStringLiteral("Object \"%1\" has a scale outside %2–%3 %.")
                                       .arg(o.name)
                                       .arg(kMinObjectScale * 100)
                                       .arg(kMaxObjectScale * 100));
        if (o.kind != SceneObjectKind::Shape && o.refId.isEmpty())
            return Status::failure(
                QStringLiteral("Object \"%1\" does not refer to a character, image or 3D model.").arg(o.name));
        if (o.kind != SceneObjectKind::Character &&
            (o.size.width() <= 0 || o.size.height() <= 0 || o.size.width() > kMaxObjectSize ||
             o.size.height() > kMaxObjectSize))
            return Status::failure(QStringLiteral("Object \"%1\" has an invalid size.").arg(o.name));
    }
    return audio::validateSceneAudio(s.audio);
}

} // namespace cf::scene
