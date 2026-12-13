#include "core/character/Character.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QObject>
#include <QRandomGenerator>
#include <QUuid>

#include <algorithm>
#include <cmath>

namespace cf::character {

namespace {

QString toIso(const QDateTime& dt) { return dt.isValid() ? dt.toUTC().toString(Qt::ISODateWithMs) : QString(); }

QDateTime fromIso(const QJsonValue& v)
{
    const QDateTime dt = QDateTime::fromString(v.toString(), Qt::ISODateWithMs);
    return dt.isValid() ? dt.toUTC() : QDateTime();
}

QColor colorFrom(const QJsonObject& o, const QString& key, const QColor& fallback)
{
    const QColor c(o.value(key).toString());
    return c.isValid() ? c : fallback;
}

template <typename E>
QJsonArray enumListToJson(const QList<E>& values)
{
    QJsonArray array;
    for (E v : values)
        array.append(enumId(v));
    return array;
}

template <typename E>
QList<E> enumListFromJson(const QJsonValue& value)
{
    QList<E> out;
    for (const QJsonValue& v : value.toArray()) {
        if (auto e = tryEnumFromId<E>(v.toString()); e && !out.contains(*e))
            out << *e;
    }
    std::sort(out.begin(), out.end());
    return out;
}

QJsonObject designToJson(const CharacterDesign& d)
{
    QJsonObject o;
    o[QStringLiteral("head")] = enumId(d.head);
    o[QStringLiteral("body")] = enumId(d.body);
    o[QStringLiteral("legs")] = enumId(d.legs);
    o[QStringLiteral("hands")] = enumId(d.hands);
    o[QStringLiteral("skin")] = d.skin.name();
    o[QStringLiteral("eyes")] = enumId(d.eyes);
    o[QStringLiteral("eyeColor")] = d.eyeColor.name();
    o[QStringLiteral("brows")] = enumId(d.brows);
    o[QStringLiteral("nose")] = enumId(d.nose);
    o[QStringLiteral("mouth")] = enumId(d.mouth);
    o[QStringLiteral("hair")] = enumId(d.hair);
    o[QStringLiteral("hairColor")] = d.hairColor.name();
    o[QStringLiteral("top")] = enumId(d.top);
    o[QStringLiteral("topColor")] = d.topColor.name();
    o[QStringLiteral("bottom")] = enumId(d.bottom);
    o[QStringLiteral("bottomColor")] = d.bottomColor.name();
    o[QStringLiteral("shoes")] = enumId(d.shoes);
    o[QStringLiteral("shoeColor")] = d.shoeColor.name();
    o[QStringLiteral("accessories")] = enumListToJson(d.accessories);
    o[QStringLiteral("accessoryColor")] = d.accessoryColor.name();
    return o;
}

CharacterDesign designFromJson(const QJsonObject& o)
{
    CharacterDesign d;
    auto str = [&](const char* key) { return o.value(QLatin1String(key)).toString(); };
    d.head = enumFromId(str("head"), d.head);
    d.body = enumFromId(str("body"), d.body);
    d.legs = enumFromId(str("legs"), d.legs);
    d.hands = enumFromId(str("hands"), d.hands);
    d.skin = colorFrom(o, QStringLiteral("skin"), d.skin);
    d.eyes = enumFromId(str("eyes"), d.eyes);
    d.eyeColor = colorFrom(o, QStringLiteral("eyeColor"), d.eyeColor);
    d.brows = enumFromId(str("brows"), d.brows);
    d.nose = enumFromId(str("nose"), d.nose);
    d.mouth = enumFromId(str("mouth"), d.mouth);
    d.hair = enumFromId(str("hair"), d.hair);
    d.hairColor = colorFrom(o, QStringLiteral("hairColor"), d.hairColor);
    d.top = enumFromId(str("top"), d.top);
    d.topColor = colorFrom(o, QStringLiteral("topColor"), d.topColor);
    d.bottom = enumFromId(str("bottom"), d.bottom);
    d.bottomColor = colorFrom(o, QStringLiteral("bottomColor"), d.bottomColor);
    d.shoes = enumFromId(str("shoes"), d.shoes);
    d.shoeColor = colorFrom(o, QStringLiteral("shoeColor"), d.shoeColor);
    d.accessories = enumListFromJson<Accessory>(o.value(QStringLiteral("accessories")));
    d.accessoryColor = colorFrom(o, QStringLiteral("accessoryColor"), d.accessoryColor);
    return d;
}

QJsonObject expressionToJson(const Expression& e)
{
    QJsonObject o;
    o[QStringLiteral("id")] = e.id;
    o[QStringLiteral("name")] = e.name;
    o[QStringLiteral("eyes")] = enumId(e.eyes);
    o[QStringLiteral("brows")] = enumId(e.brows);
    o[QStringLiteral("mouth")] = enumId(e.mouth);
    o[QStringLiteral("extras")] = enumListToJson(e.extras);
    return o;
}

Expression expressionFromJson(const QJsonObject& o)
{
    Expression e;
    e.id = o.value(QStringLiteral("id")).toString();
    e.name = o.value(QStringLiteral("name")).toString().trimmed();
    e.eyes = enumFromId(o.value(QStringLiteral("eyes")).toString(), e.eyes);
    e.brows = enumFromId(o.value(QStringLiteral("brows")).toString(), e.brows);
    e.mouth = enumFromId(o.value(QStringLiteral("mouth")).toString(), e.mouth);
    e.extras = enumListFromJson<FaceExtra>(o.value(QStringLiteral("extras")));
    return e;
}

Expression builtIn(const char* id, const char* name, EyeState eyes, BrowState brows, MouthState mouth,
                   QList<FaceExtra> extras = {})
{
    Expression e;
    e.id = QString::fromLatin1(id);
    e.name = QString::fromLatin1(name);
    e.eyes = eyes;
    e.brows = brows;
    e.mouth = mouth;
    e.extras = std::move(extras);
    e.builtIn = true;
    return e;
}

template <typename E>
E randomEnum(QRandomGenerator& random)
{
    const auto& entries = enumEntries<E>();
    return entries.at(random.bounded(int(entries.size()))).value;
}

QColor randomColor(const QList<QColor>& palette, QRandomGenerator& random)
{
    return palette.at(random.bounded(int(palette.size())));
}

} // namespace

void CharacterDesign::setAccessory(Accessory a, bool on)
{
    if (on && !accessories.contains(a)) {
        accessories << a;
        std::sort(accessories.begin(), accessories.end());
    } else if (!on) {
        accessories.removeAll(a);
    }
}

const QList<Expression>& builtInExpressions()
{
    using enum EyeState;
    static const QList<Expression> list = {
        builtIn("neutral", "Neutral", Normal, BrowState::Neutral, MouthState::Neutral),
        builtIn("happy", "Happy", Normal, BrowState::Raised, MouthState::Smile),
        builtIn("sad", "Sad", Down, BrowState::Sad, MouthState::Frown),
        builtIn("angry", "Angry", Narrow, BrowState::Angry, MouthState::Frown),
        builtIn("surprised", "Surprised", Wide, BrowState::Raised, MouthState::OpenO),
        builtIn("scared", "Scared", Wide, BrowState::Sad, MouthState::Wavy, {FaceExtra::Sweat}),
        builtIn("laughing", "Laughing", Happy, BrowState::Raised, MouthState::Laugh, {FaceExtra::Blush}),
        builtIn("crying", "Crying", Closed, BrowState::Sad, MouthState::Cry, {FaceExtra::Tears}),
        builtIn("confused", "Confused", Normal, BrowState::Confused, MouthState::Smirk),
        builtIn("sleeping", "Sleeping", Closed, BrowState::Neutral, MouthState::Small, {FaceExtra::Sleep}),
    };
    return list;
}

bool isBuiltInExpressionId(const QString& id)
{
    return std::any_of(builtInExpressions().begin(), builtInExpressions().end(),
                       [&](const Expression& e) { return e.id == id; });
}

QList<Expression> Character::allExpressions() const { return builtInExpressions() + customExpressions; }

Expression Character::expression(const QString& expressionId) const
{
    for (const Expression& e : customExpressions) {
        if (e.id == expressionId)
            return e;
    }
    for (const Expression& e : builtInExpressions()) {
        if (e.id == expressionId)
            return e;
    }
    return builtInExpressions().constFirst();
}

QStringList Character::imageAssetIds() const
{
    QStringList ids;
    for (const ImageLayer& l : layers) {
        if (!l.assetId.isEmpty() && !ids.contains(l.assetId))
            ids << l.assetId;
    }
    for (const CharacterPicture& p : pictures) {
        if (!p.assetId.isEmpty() && !ids.contains(p.assetId))
            ids << p.assetId;
    }
    return ids;
}

QJsonObject Character::toJson() const
{
    QJsonObject o = unknownFields;
    o[QStringLiteral("format")] = kCharacterFormatId;
    o[QStringLiteral("formatVersion")] = kCharacterFormatVersion;
    o[QStringLiteral("id")] = id;
    o[QStringLiteral("name")] = name;
    o[QStringLiteral("category")] = category;
    o[QStringLiteral("kind")] = enumId(kind);
    o[QStringLiteral("createdUtc")] = toIso(createdUtc);
    o[QStringLiteral("modifiedUtc")] = toIso(modifiedUtc);
    o[QStringLiteral("defaultExpression")] = defaultExpressionId;
    o[QStringLiteral("design")] = designToJson(design);

    QJsonArray layerArray;
    for (const ImageLayer& l : layers) {
        QJsonObject lo;
        lo[QStringLiteral("assetId")] = l.assetId;
        lo[QStringLiteral("name")] = l.name;
        lo[QStringLiteral("offsetX")] = l.offsetX;
        lo[QStringLiteral("offsetY")] = l.offsetY;
        lo[QStringLiteral("scale")] = l.scale;
        layerArray.append(lo);
    }
    o[QStringLiteral("layers")] = layerArray;
    if (!pictures.isEmpty()) {
        QJsonArray pictureArray;
        auto point = [](const QPointF& p) { return QJsonArray{p.x(), p.y()}; };
        for (const CharacterPicture& p : pictures) {
            QJsonObject po{{QStringLiteral("role"), p.role},
                           {QStringLiteral("assetId"), p.assetId},
                           {QStringLiteral("scale"), p.scale},
                           {QStringLiteral("offsetX"), p.offsetX},
                           {QStringLiteral("offsetY"), p.offsetY}};
            if (p.hasFace()) {
                po[QStringLiteral("leftEye")] = point(p.leftEye);
                po[QStringLiteral("rightEye")] = point(p.rightEye);
                po[QStringLiteral("mouth")] = point(p.mouth);
            }
            if (p.isRigged()) {
                QJsonArray joints;
                for (const QPointF& j : p.joints)
                    joints.append(point(j));
                po[QStringLiteral("joints")] = joints;
                if (p.facing != 0)
                    po[QStringLiteral("facing")] = p.facing;
            }
            pictureArray.append(po);
        }
        o[QStringLiteral("pictures")] = pictureArray;
    }

    QJsonArray expressionArray;
    for (const Expression& e : customExpressions)
        expressionArray.append(expressionToJson(e));
    o[QStringLiteral("expressions")] = expressionArray;
    return o;
}

QByteArray Character::toJsonBytes() const { return QJsonDocument(toJson()).toJson(QJsonDocument::Indented); }

Result<Character> Character::fromJson(const QJsonObject& json)
{
    if (json.value(QStringLiteral("format")).toString() != kCharacterFormatId)
        return Status::failure(QStringLiteral("This is not a CartoonForge character file."));
    const int version = json.value(QStringLiteral("formatVersion")).toInt(-1);
    if (version < 1)
        return Status::failure(QStringLiteral("The character file has an invalid format version."));
    if (version > kCharacterFormatVersion) {
        return Status::failure(QStringLiteral("This character was saved by a newer version of CartoonForge Studio "
                                              "(character format %1). Please update the application.")
                                   .arg(version));
    }

    Character c;
    c.id = json.value(QStringLiteral("id")).toString();
    c.name = json.value(QStringLiteral("name")).toString().trimmed();
    c.category = json.value(QStringLiteral("category")).toString().trimmed();
    c.kind = enumFromId(json.value(QStringLiteral("kind")).toString(), CharacterKind::Parts);
    c.createdUtc = fromIso(json.value(QStringLiteral("createdUtc")));
    c.modifiedUtc = fromIso(json.value(QStringLiteral("modifiedUtc")));
    c.design = designFromJson(json.value(QStringLiteral("design")).toObject());

    for (const QJsonValue& v : json.value(QStringLiteral("layers")).toArray()) {
        const QJsonObject lo = v.toObject();
        ImageLayer l;
        l.assetId = lo.value(QStringLiteral("assetId")).toString();
        l.name = lo.value(QStringLiteral("name")).toString();
        l.offsetX = lo.value(QStringLiteral("offsetX")).toDouble();
        l.offsetY = lo.value(QStringLiteral("offsetY")).toDouble();
        l.scale = lo.value(QStringLiteral("scale")).toDouble(1.0);
        c.layers << l;
    }
    for (const QJsonValue& v : json.value(QStringLiteral("pictures")).toArray()) {
        const QJsonObject po = v.toObject();
        CharacterPicture p;
        p.role = po.value(QStringLiteral("role")).toString();
        p.assetId = po.value(QStringLiteral("assetId")).toString();
        p.scale = po.value(QStringLiteral("scale")).toDouble(1.0);
        p.offsetX = po.value(QStringLiteral("offsetX")).toDouble();
        p.offsetY = po.value(QStringLiteral("offsetY")).toDouble();
        auto point = [&](const char* key) {
            const QJsonArray a = po.value(QString::fromLatin1(key)).toArray();
            return a.size() == 2 ? QPointF(a.at(0).toDouble(-1), a.at(1).toDouble(-1)) : QPointF(-1, -1);
        };
        p.leftEye = point("leftEye");
        p.rightEye = point("rightEye");
        p.mouth = point("mouth");
        if (!p.hasFace())
            p.leftEye = p.rightEye = p.mouth = QPointF(-1, -1);
        for (const QJsonValue& j : po.value(QStringLiteral("joints")).toArray()) {
            const QJsonArray a = j.toArray();
            p.joints << (a.size() == 2 ? QPointF(a.at(0).toDouble(-1), a.at(1).toDouble(-1)) : QPointF(-1, -1));
        }
        p.facing = po.value(QStringLiteral("facing")).toInt(0);
        c.pictures << p;
    }
    for (const QJsonValue& v : json.value(QStringLiteral("expressions")).toArray())
        c.customExpressions << expressionFromJson(v.toObject());

    c.defaultExpressionId = json.value(QStringLiteral("defaultExpression")).toString();
    const QList<Expression> all = c.allExpressions();
    if (std::none_of(all.begin(), all.end(), [&](const Expression& e) { return e.id == c.defaultExpressionId; }))
        c.defaultExpressionId = QStringLiteral("neutral");

    static const QStringList known = {
        QStringLiteral("format"),     QStringLiteral("formatVersion"), QStringLiteral("id"),
        QStringLiteral("name"),       QStringLiteral("category"),      QStringLiteral("kind"),
        QStringLiteral("createdUtc"), QStringLiteral("modifiedUtc"),   QStringLiteral("defaultExpression"),
        QStringLiteral("design"),     QStringLiteral("layers"),        QStringLiteral("expressions"),
        QStringLiteral("pictures")};
    for (auto it = json.constBegin(); it != json.constEnd(); ++it) {
        if (!known.contains(it.key()))
            c.unknownFields.insert(it.key(), it.value());
    }

    if (auto st = validateCharacter(c); !st.ok())
        return st;
    return c;
}

Result<Character> Character::fromJsonBytes(const QByteArray& bytes)
{
    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) {
        return Status::failure(QStringLiteral("The character file is damaged (JSON error at byte %1: %2).")
                                   .arg(error.offset)
                                   .arg(error.errorString()));
    }
    return fromJson(doc.object());
}

Character makeCharacter(const QString& name, CharacterKind kind)
{
    Character c;
    c.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    c.name = name.trimmed();
    c.kind = kind;
    c.createdUtc = QDateTime::currentDateTimeUtc();
    c.modifiedUtc = c.createdUtc;
    return c;
}

Expression makeCustomExpression(const Expression& base, const QString& name)
{
    Expression e = base;
    e.id = QStringLiteral("custom-") + QUuid::createUuid().toString(QUuid::Id128).left(12);
    e.name = name.trimmed();
    e.builtIn = false;
    return e;
}

Status validateCharacter(const Character& c)
{
    if (QUuid::fromString(c.id).isNull())
        return Status::failure(QStringLiteral("The character has no valid id."));
    if (c.name.trimmed().isEmpty())
        return Status::failure(QStringLiteral("A character needs a name."));
    if (c.name.size() > kMaxNameLength)
        return Status::failure(QStringLiteral("Character names can be at most %1 characters.").arg(kMaxNameLength));
    if (c.category.size() > kMaxCategoryLength)
        return Status::failure(QStringLiteral("Categories can be at most %1 characters.").arg(kMaxCategoryLength));

    for (const ImageLayer& l : c.layers) {
        if (l.assetId.isEmpty())
            return Status::failure(QStringLiteral("An image layer has no image."));
        if (l.scale < kMinLayerScale || l.scale > kMaxLayerScale)
            return Status::failure(QStringLiteral("Layer scale must be between %1% and %2%.")
                                       .arg(kMinLayerScale * 100)
                                       .arg(kMaxLayerScale * 100));
        if (std::abs(l.offsetX) > kMaxLayerOffset || std::abs(l.offsetY) > kMaxLayerOffset)
            return Status::failure(QStringLiteral("A layer offset is out of range."));
    }

    QStringList roles;
    for (const CharacterPicture& p : c.pictures) {
        if (p.assetId.isEmpty() || p.role.isEmpty() || p.role.size() > 60)
            return Status::failure(QStringLiteral("A picture of the character has no image or no use."));
        if (roles.contains(p.role))
            return Status::failure(QStringLiteral("Two pictures of the character have the same use."));
        roles << p.role;
        if (!std::isfinite(p.scale) || p.scale < kMinLayerScale || p.scale > kMaxLayerScale)
            return Status::failure(QStringLiteral("A picture's size is out of range."));
        if (!std::isfinite(p.offsetX) || !std::isfinite(p.offsetY) || std::abs(p.offsetX) > kMaxLayerOffset ||
            std::abs(p.offsetY) > kMaxLayerOffset)
            return Status::failure(QStringLiteral("A picture's position is out of range."));
        for (const QPointF& m : {p.leftEye, p.rightEye, p.mouth}) {
            if (p.hasFace() && (m.x() < 0 || m.x() > 1 || m.y() < 0 || m.y() > 1))
                return Status::failure(QStringLiteral("A picture's face marks are outside it."));
        }
        if (!p.joints.isEmpty() && p.joints.size() != kRigJointCount)
            return Status::failure(QStringLiteral("A picture's joints are not all marked."));
        for (const QPointF& j : p.joints) {
            if (!std::isfinite(j.x()) || !std::isfinite(j.y()) || j.x() < 0 || j.x() > 1 || j.y() < 0 || j.y() > 1)
                return Status::failure(QStringLiteral("A picture's joints are outside it."));
        }
        if (p.facing < -1 || p.facing > 1)
            return Status::failure(QStringLiteral("A picture's direction is not known."));
    }

    QStringList ids;
    for (const Expression& e : c.customExpressions) {
        if (e.id.isEmpty() || e.name.trimmed().isEmpty())
            return Status::failure(QStringLiteral("Every custom expression needs a name."));
        if (isBuiltInExpressionId(e.id) || ids.contains(e.id))
            return Status::failure(QStringLiteral("Expression \"%1\" has a duplicate id.").arg(e.name));
        ids << e.id;
    }
    if (!isBuiltInExpressionId(c.defaultExpressionId) && !ids.contains(c.defaultExpressionId))
        return Status::failure(QStringLiteral("The default expression does not exist."));
    return Status::success();
}

namespace {
struct PoseField {
    const char* key;
    double Pose::*member;
};
const PoseField kPoseFields[] = {
    {"headTilt", &Pose::headTilt},       {"leftShoulder", &Pose::leftShoulder}, {"leftElbow", &Pose::leftElbow},
    {"rightShoulder", &Pose::rightShoulder}, {"rightElbow", &Pose::rightElbow}, {"leftHip", &Pose::leftHip},
    {"leftKnee", &Pose::leftKnee},       {"rightHip", &Pose::rightHip},         {"rightKnee", &Pose::rightKnee},
    {"mouthOpen", &Pose::mouthOpen},
};
} // namespace

QStringList mouthShapeIds()
{
    return {QStringLiteral("a"), QStringLiteral("e"), QStringLiteral("o"),
            QStringLiteral("u"), QStringLiteral("f"), QStringLiteral("m")};
}

QString mouthShapeLabel(const QString& id)
{
    if (id == QLatin1String("a")) return QObject::tr("A, I (wide open)");
    if (id == QLatin1String("e")) return QObject::tr("E (wide)");
    if (id == QLatin1String("o")) return QObject::tr("O (round)");
    if (id == QLatin1String("u")) return QObject::tr("U, W, OO (small)");
    if (id == QLatin1String("f")) return QObject::tr("F, V (teeth on lip)");
    if (id == QLatin1String("m")) return QObject::tr("M, B, P (closed)");
    return QObject::tr("Automatic");
}

bool isMouthShape(const QString& id) { return mouthShapeIds().contains(id); }

bool CharacterPicture::isRigged() const
{
    if (joints.size() != kRigJointCount)
        return false;
    return std::all_of(joints.begin(), joints.end(), [](const QPointF& j) { return j.x() >= 0 && j.y() >= 0; });
}

QJsonObject poseToJson(const Pose& pose)
{
    QJsonObject o;
    for (const PoseField& f : kPoseFields) {
        if (pose.*(f.member) != 0.0)
            o[QLatin1String(f.key)] = pose.*(f.member);
    }
    if (!pose.bodyOffset.isNull())
        o[QStringLiteral("bodyOffset")] = QJsonArray{pose.bodyOffset.x(), pose.bodyOffset.y()};
    // Face (Phase 8): optional keys, ignored by older builds.
    if (!pose.mouthShape.isEmpty())
        o[QStringLiteral("mouthShape")] = pose.mouthShape;
    if (pose.blink != 0.0)
        o[QStringLiteral("blink")] = pose.blink;
    if (pose.lookX != 0.0)
        o[QStringLiteral("lookX")] = pose.lookX;
    if (pose.lookY != 0.0)
        o[QStringLiteral("lookY")] = pose.lookY;
    return o;
}

Pose poseFromJson(const QJsonObject& json)
{
    Pose pose;
    for (const PoseField& f : kPoseFields) {
        const double v = json.value(QLatin1String(f.key)).toDouble();
        pose.*(f.member) = std::isfinite(v) ? std::clamp(v, -360.0, 360.0) : 0.0;
    }
    const QJsonArray offset = json.value(QStringLiteral("bodyOffset")).toArray();
    if (offset.size() == 2)
        pose.bodyOffset = QPointF(offset.at(0).toDouble(), offset.at(1).toDouble());
    const QString shape = json.value(QStringLiteral("mouthShape")).toString();
    pose.mouthShape = isMouthShape(shape) ? shape : QString();
    auto unit = [&json](const char* key, double lo) {
        const double v = json.value(QLatin1String(key)).toDouble();
        return std::isfinite(v) ? std::clamp(v, lo, 1.0) : 0.0;
    };
    pose.blink = unit("blink", 0.0);
    pose.lookX = unit("lookX", -1.0);
    pose.lookY = unit("lookY", -1.0);
    return pose;
}

const QList<QColor>& skinPalette()
{
    static const QList<QColor> list = {QColor(0xFF, 0xE0, 0xC4), QColor(0xF2, 0xC9, 0xA0), QColor(0xE0, 0xAC, 0x7E),
                                       QColor(0xC6, 0x8E, 0x5E), QColor(0x9C, 0x67, 0x40), QColor(0x6E, 0x45, 0x2A),
                                       QColor(0x4A, 0x2E, 0x1D), QColor(0xA8, 0xD8, 0x8C)};
    return list;
}

const QList<QColor>& hairPalette()
{
    static const QList<QColor> list = {QColor(0x1F, 0x1B, 0x1A), QColor(0x4A, 0x2F, 0x1E), QColor(0x8B, 0x5A, 0x2B),
                                       QColor(0xE8, 0xC1, 0x6A), QColor(0xC1, 0x44, 0x1E), QColor(0xB0, 0xB0, 0xB8),
                                       QColor(0xF4, 0x8F, 0xB1), QColor(0x5C, 0x6B, 0xF0)};
    return list;
}

const QList<QColor>& eyePalette()
{
    static const QList<QColor> list = {QColor(0x5B, 0x3A, 0x29), QColor(0x1E, 0x1E, 0x24), QColor(0x3D, 0x7E, 0xC8),
                                       QColor(0x3E, 0x8E, 0x5A), QColor(0x8A, 0x8F, 0x99), QColor(0x8E, 0x5C, 0xD9)};
    return list;
}

const QList<QColor>& clothingPalette()
{
    static const QList<QColor> list = {QColor(0x4F, 0x8C, 0xFF), QColor(0xE5, 0x4B, 0x4B), QColor(0x43, 0xA0, 0x47),
                                       QColor(0xFF, 0xC1, 0x07), QColor(0x8E, 0x5C, 0xD9), QColor(0xFF, 0x8A, 0x3D),
                                       QColor(0x2E, 0x3A, 0x59), QColor(0xF5, 0xF5, 0xF5), QColor(0x3A, 0x3A, 0x40),
                                       QColor(0xF4, 0x8F, 0xB1)};
    return list;
}

void randomizeDesign(CharacterDesign& d, QRandomGenerator& random)
{
    d.head = randomEnum<HeadShape>(random);
    d.body = randomEnum<BodyShape>(random);
    d.legs = randomEnum<LegLength>(random);
    d.hands = randomEnum<HandStyle>(random);
    d.skin = randomColor(skinPalette(), random);
    d.eyes = randomEnum<EyeStyle>(random);
    d.eyeColor = randomColor(eyePalette(), random);
    d.brows = randomEnum<BrowStyle>(random);
    d.nose = randomEnum<NoseStyle>(random);
    d.mouth = randomEnum<MouthSize>(random);
    d.hair = randomEnum<HairStyle>(random);
    d.hairColor = randomColor(hairPalette(), random);
    d.top = randomEnum<TopStyle>(random);
    d.topColor = randomColor(clothingPalette(), random);
    d.bottom = randomEnum<BottomStyle>(random);
    do {
        d.bottomColor = randomColor(clothingPalette(), random);
    } while (d.bottomColor == d.topColor);
    d.shoes = randomEnum<ShoeStyle>(random);
    d.shoeColor = randomColor(clothingPalette(), random);
    d.accessories.clear();
    for (const auto& entry : enumEntries<Accessory>()) {
        if (random.bounded(4) == 0)
            d.setAccessory(entry.value, true);
    }
    d.accessoryColor = randomColor(clothingPalette(), random);
}

} // namespace cf::character
