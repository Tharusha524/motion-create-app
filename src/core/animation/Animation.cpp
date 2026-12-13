#include "core/animation/Animation.h"

#include <QJsonArray>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace cf::anim {

namespace {

struct InterpolationInfo {
    Interpolation value;
    const char* id;
    const char* label;
};

constexpr InterpolationInfo kInterpolations[] = {
    {Interpolation::Step, "step", "Hold (step)"},       {Interpolation::Linear, "linear", "Linear"},
    {Interpolation::EaseIn, "ease-in", "Ease in"},      {Interpolation::EaseOut, "ease-out", "Ease out"},
    {Interpolation::EaseInOut, "ease-in-out", "Ease in and out"}, {Interpolation::Bezier, "bezier", "Bézier curve"},
};

struct PropertyInfo {
    Property value;
    const char* id;
    const char* label;
};

constexpr PropertyInfo kProperties[] = {
    {Property::PositionX, "x", "Position X"},
    {Property::PositionY, "y", "Position Y"},
    {Property::Rotation, "rotation", "Rotation"},
    {Property::Scale, "scale", "Scale"},
    {Property::Opacity, "opacity", "Opacity"},
    {Property::Flipped, "flipped", "Facing (mirrored)"},
    {Property::ModelYaw, "modelYaw", "3D turn"},
    {Property::ModelPitch, "modelPitch", "3D tilt"},
    {Property::ModelClip, "modelClip", "3D motion"},
    {Property::HeldBy, "heldBy", "Held by"},
    {Property::HeadTilt, "headTilt", "Head tilt"},
    {Property::LeftShoulder, "leftShoulder", "Left shoulder"},
    {Property::LeftElbow, "leftElbow", "Left elbow"},
    {Property::RightShoulder, "rightShoulder", "Right shoulder"},
    {Property::RightElbow, "rightElbow", "Right elbow"},
    {Property::LeftHip, "leftHip", "Left hip"},
    {Property::LeftKnee, "leftKnee", "Left knee"},
    {Property::RightHip, "rightHip", "Right hip"},
    {Property::RightKnee, "rightKnee", "Right knee"},
    {Property::BodyX, "bodyX", "Body X"},
    {Property::BodyY, "bodyY", "Body Y"},
    {Property::MouthOpen, "mouthOpen", "Mouth open"},
    {Property::Blink, "blink", "Blink"},
    {Property::LookX, "lookX", "Look left/right"},
    {Property::LookY, "lookY", "Look up/down"},
    {Property::Expression, "expression", "Expression"},
    {Property::MouthShape, "mouthShape", "Mouth shape"},
    {Property::CameraX, "cameraX", "Camera X"},
    {Property::CameraY, "cameraY", "Camera Y"},
    {Property::CameraZoom, "cameraZoom", "Camera zoom"},
    {Property::LightRed, "lightRed", "Light colour: red"},
    {Property::LightGreen, "lightGreen", "Light colour: green"},
    {Property::LightBlue, "lightBlue", "Light colour: blue"},
    {Property::LightAmount, "lightAmount", "Light colour strength"},
    {Property::LightBrightness, "lightBrightness", "Brightness"},
    {Property::ShadowAngle, "shadowAngle", "Shadow direction"},
    {Property::ShadowLength, "shadowLength", "Shadow length"},
    {Property::ShadowOpacity, "shadowOpacity", "Shadow darkness"},
};

double finiteOr(const QJsonValue& v, double fallback)
{
    const double d = v.toDouble(fallback);
    return std::isfinite(d) ? d : fallback;
}

double cubic(double a, double b, double t)
{
    // Bézier from 0 to 1 with control values a and b.
    const double u = 1 - t;
    return 3 * u * u * t * a + 3 * u * t * t * b + t * t * t;
}

double cubicDerivative(double a, double b, double t)
{
    const double u = 1 - t;
    return 3 * u * u * a + 6 * u * t * (b - a) + 3 * t * t * (1 - b);
}

} // namespace

// --- Names --------------------------------------------------------------------

QString toString(Interpolation interpolation)
{
    for (const auto& i : kInterpolations) {
        if (i.value == interpolation)
            return QString::fromLatin1(i.id);
    }
    return {};
}

QString displayName(Interpolation interpolation)
{
    for (const auto& i : kInterpolations) {
        if (i.value == interpolation)
            return QString::fromUtf8(i.label);
    }
    return {};
}

std::optional<Interpolation> interpolationFromString(const QString& id)
{
    for (const auto& i : kInterpolations) {
        if (id == QLatin1String(i.id))
            return i.value;
    }
    return std::nullopt;
}

QList<Interpolation> allInterpolations()
{
    QList<Interpolation> out;
    for (const auto& i : kInterpolations)
        out << i.value;
    return out;
}

QString toString(Property property)
{
    for (const auto& p : kProperties) {
        if (p.value == property)
            return QString::fromLatin1(p.id);
    }
    return {};
}

QString displayName(Property property)
{
    for (const auto& p : kProperties) {
        if (p.value == property)
            return QString::fromUtf8(p.label);
    }
    return {};
}

std::optional<Property> propertyFromString(const QString& id)
{
    for (const auto& p : kProperties) {
        if (id == QLatin1String(p.id))
            return p.value;
    }
    return std::nullopt;
}

QList<Property> allProperties()
{
    QList<Property> out;
    for (const auto& p : kProperties)
        out << p.value;
    return out;
}

bool isCameraProperty(Property p)
{
    return p == Property::CameraX || p == Property::CameraY || p == Property::CameraZoom;
}

bool isLightProperty(Property p) { return p >= Property::LightRed && p <= Property::ShadowOpacity; }

bool isPoseProperty(Property p) { return p >= Property::HeadTilt && p <= Property::LookY; }

bool isTextProperty(Property p)
{
    return p == Property::Expression || p == Property::MouthShape || p == Property::ModelClip ||
           p == Property::HeldBy;
}

bool isModelProperty(Property p)
{
    return p == Property::ModelYaw || p == Property::ModelPitch || p == Property::ModelClip;
}

bool isSteppedProperty(Property p) { return isTextProperty(p) || p == Property::Flipped; }

// --- Curves -------------------------------------------------------------------

double ease(Interpolation interpolation, double t, const QPointF& out, const QPointF& in)
{
    t = std::clamp(t, 0.0, 1.0);
    switch (interpolation) {
    case Interpolation::Step: return t >= 1.0 ? 1.0 : 0.0;
    case Interpolation::Linear: return t;
    case Interpolation::EaseIn: return t * t * t;
    case Interpolation::EaseOut: {
        const double u = 1 - t;
        return 1 - u * u * u;
    }
    case Interpolation::EaseInOut: return t < 0.5 ? 4 * t * t * t : 1 - std::pow(-2 * t + 2, 3) / 2;
    case Interpolation::Bezier: {
        // Solve x(u) = t (x is monotonic because x1, x2 are clamped to 0..1).
        const double x1 = std::clamp(out.x(), 0.0, 1.0);
        const double x2 = std::clamp(in.x(), 0.0, 1.0);
        double u = t;
        for (int i = 0; i < 8; ++i) {
            const double x = cubic(x1, x2, u) - t;
            const double dx = cubicDerivative(x1, x2, u);
            if (std::abs(x) < 1e-7)
                break;
            if (std::abs(dx) < 1e-6)
                break;
            u = std::clamp(u - x / dx, 0.0, 1.0);
        }
        // Bisection fallback for flat regions.
        if (std::abs(cubic(x1, x2, u) - t) > 1e-5) {
            double lo = 0, hi = 1;
            for (int i = 0; i < 40; ++i) {
                u = (lo + hi) / 2;
                (cubic(x1, x2, u) < t ? lo : hi) = u;
            }
        }
        return cubic(out.y(), in.y(), u);
    }
    }
    return t;
}

// --- Track --------------------------------------------------------------------

int Track::indexOfFrame(int frame) const
{
    for (int i = 0; i < keys.size(); ++i) {
        if (keys.at(i).frame == frame)
            return i;
    }
    return -1;
}

const Keyframe* Track::keyAt(int frame) const
{
    const int i = indexOfFrame(frame);
    return i < 0 ? nullptr : &keys.at(i);
}

void Track::setKey(const Keyframe& key)
{
    auto it = std::lower_bound(keys.begin(), keys.end(), key.frame,
                               [](const Keyframe& k, int frame) { return k.frame < frame; });
    if (it != keys.end() && it->frame == key.frame)
        *it = key;
    else
        keys.insert(it, key);
}

bool Track::removeKeyAt(int frame)
{
    const int i = indexOfFrame(frame);
    if (i < 0)
        return false;
    keys.removeAt(i);
    return true;
}

double Track::valueAt(double frame) const
{
    if (keys.isEmpty())
        return 0.0;
    if (frame <= keys.first().frame)
        return keys.first().value;
    if (frame >= keys.last().frame)
        return keys.last().value;
    auto next = std::upper_bound(keys.begin(), keys.end(), frame,
                                 [](double f, const Keyframe& k) { return f < k.frame; });
    const Keyframe& b = *next;
    const Keyframe& a = *(next - 1);
    const double span = b.frame - a.frame;
    const double t = span > 0 ? (frame - a.frame) / span : 1.0;
    const double p = ease(a.interpolation, t, a.bezierOut, a.bezierIn);
    return a.value + (b.value - a.value) * p;
}

QString Track::textAt(double frame) const
{
    if (keys.isEmpty())
        return {};
    QString text = keys.first().text;
    for (const Keyframe& k : keys) {
        if (k.frame > frame)
            break;
        text = k.text;
    }
    return text;
}

// --- Animation ----------------------------------------------------------------

int Animation::indexOfTrack(const QString& targetId, Property property) const
{
    for (int i = 0; i < tracks.size(); ++i) {
        if (tracks.at(i).property == property && tracks.at(i).targetId == targetId)
            return i;
    }
    return -1;
}

const Track* Animation::track(const QString& targetId, Property property) const
{
    const int i = indexOfTrack(targetId, property);
    return i < 0 ? nullptr : &tracks.at(i);
}

Track* Animation::track(const QString& targetId, Property property)
{
    const int i = indexOfTrack(targetId, property);
    return i < 0 ? nullptr : &tracks[i];
}

Track& Animation::ensureTrack(const QString& targetId, Property property)
{
    if (Track* t = track(targetId, property))
        return *t;
    tracks << Track{targetId, property, {}};
    return tracks.last();
}

QList<const Track*> Animation::tracksFor(const QString& targetId) const
{
    QList<const Track*> out;
    for (const Track& t : tracks) {
        if (t.targetId == targetId)
            out << &t;
    }
    return out;
}

QList<int> Animation::keyFrames(const QString& targetId) const
{
    QList<int> frames;
    for (const Track& t : tracks) {
        if (!targetId.isEmpty() && t.targetId != targetId)
            continue;
        for (const Keyframe& k : t.keys)
            frames << k.frame;
    }
    std::sort(frames.begin(), frames.end());
    frames.erase(std::unique(frames.begin(), frames.end()), frames.end());
    return frames;
}

void Animation::removeTracksFor(const QString& targetId)
{
    tracks.removeIf([&](const Track& t) { return t.targetId == targetId; });
}

void Animation::removeEmptyTracks()
{
    tracks.removeIf([](const Track& t) { return t.keys.isEmpty(); });
}

QJsonObject Animation::toJson() const
{
    QJsonArray trackArray;
    for (const Track& t : tracks) {
        QJsonArray keyArray;
        for (const Keyframe& k : t.keys) {
            QJsonObject j{{QStringLiteral("f"), k.frame}};
            if (isTextProperty(t.property)) {
                j[QStringLiteral("t")] = k.text;
            } else {
                j[QStringLiteral("v")] = k.value;
                if (k.interpolation != Interpolation::EaseInOut)
                    j[QStringLiteral("i")] = toString(k.interpolation);
                if (k.interpolation == Interpolation::Bezier)
                    j[QStringLiteral("b")] =
                        QJsonArray{k.bezierOut.x(), k.bezierOut.y(), k.bezierIn.x(), k.bezierIn.y()};
            }
            keyArray.append(j);
        }
        trackArray.append(QJsonObject{{QStringLiteral("target"), t.targetId},
                                      {QStringLiteral("property"), toString(t.property)},
                                      {QStringLiteral("keys"), keyArray}});
    }
    return {{QStringLiteral("duration"), durationFrames}, {QStringLiteral("tracks"), trackArray}};
}

Result<Animation> Animation::fromJson(const QJsonObject& json)
{
    Animation a;
    a.durationFrames = json.value(QStringLiteral("duration")).toInt(kDefaultDurationFrames);
    for (const QJsonValue& tv : json.value(QStringLiteral("tracks")).toArray()) {
        const QJsonObject tj = tv.toObject();
        const auto property = propertyFromString(tj.value(QStringLiteral("property")).toString());
        if (!property)
            continue; // property from a newer version: ignored, as documented
        Track t;
        t.targetId = tj.value(QStringLiteral("target")).toString();
        t.property = *property;
        for (const QJsonValue& kv : tj.value(QStringLiteral("keys")).toArray()) {
            const QJsonObject kj = kv.toObject();
            Keyframe k;
            k.frame = kj.value(QStringLiteral("f")).toInt();
            k.value = finiteOr(kj.value(QStringLiteral("v")), 0.0);
            k.text = kj.value(QStringLiteral("t")).toString();
            k.interpolation = interpolationFromString(kj.value(QStringLiteral("i")).toString())
                                  .value_or(Interpolation::EaseInOut);
            if (isTextProperty(*property))
                k.interpolation = Interpolation::Step;
            const QJsonArray b = kj.value(QStringLiteral("b")).toArray();
            if (b.size() == 4) {
                k.bezierOut = QPointF(std::clamp(finiteOr(b.at(0), 0.25), 0.0, 1.0), finiteOr(b.at(1), 0.1));
                k.bezierIn = QPointF(std::clamp(finiteOr(b.at(2), 0.25), 0.0, 1.0), finiteOr(b.at(3), 1.0));
            }
            t.setKey(k);
        }
        a.tracks << t;
    }
    if (auto st = validateAnimation(a); !st.ok())
        return st;
    return a;
}

Status validateAnimation(const Animation& a)
{
    if (a.durationFrames < 1 || a.durationFrames > kMaxDurationFrames)
        return Status::failure(QStringLiteral("The animation length must be 1–%1 frames.").arg(kMaxDurationFrames));
    if (a.tracks.size() > kMaxTracks)
        return Status::failure(QStringLiteral("An animation can have at most %1 tracks.").arg(kMaxTracks));
    QSet<QString> seen;
    for (const Track& t : a.tracks) {
        if (t.targetId.isEmpty())
            return Status::failure(QStringLiteral("An animation track has no target."));
        if (isCameraProperty(t.property) != (t.targetId == kCameraTarget) ||
            isLightProperty(t.property) != (t.targetId == kLightTarget))
            return Status::failure(QStringLiteral("An animation track has the wrong target for \"%1\".")
                                       .arg(displayName(t.property)));
        const QString key = t.targetId + QLatin1Char('|') + toString(t.property);
        if (seen.contains(key))
            return Status::failure(QStringLiteral("Two animation tracks animate the same value."));
        seen.insert(key);
        if (t.keys.size() > kMaxKeysPerTrack)
            return Status::failure(QStringLiteral("A track can have at most %1 keyframes.").arg(kMaxKeysPerTrack));
        for (int i = 0; i < t.keys.size(); ++i) {
            const Keyframe& k = t.keys.at(i);
            if (k.frame < 0 || k.frame > kMaxDurationFrames)
                return Status::failure(QStringLiteral("A keyframe is outside the allowed frame range."));
            if (i > 0 && t.keys.at(i - 1).frame >= k.frame)
                return Status::failure(QStringLiteral("Keyframes must be in order with one key per frame."));
            if (!std::isfinite(k.value) || std::abs(k.value) > 1e6)
                return Status::failure(QStringLiteral("A keyframe value is out of range."));
        }
    }
    return Status::success();
}

} // namespace cf::anim
