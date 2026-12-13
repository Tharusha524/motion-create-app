#include "core/scene/SceneAnimation.h"

#include <algorithm>
#include <cmath>

namespace cf::scene {

using anim::Property;

namespace {

bool differs(double a, double b) { return std::abs(a - b) > 1e-9; }

anim::Keyframe makeKey(int frame, double value, const QString& text, Property property,
                       const anim::Keyframe* existing)
{
    anim::Keyframe k = existing ? *existing : anim::Keyframe{};
    k.frame = frame;
    k.value = value;
    k.text = text;
    if (anim::isSteppedProperty(property))
        k.interpolation = anim::Interpolation::Step;
    return k;
}

/// Shared logic of applyObjectEdit / applyCameraEdit for one value.
/// Returns true if the base value should be changed instead.
bool keyValue(anim::Animation& animation, const QString& target, Property property, int frame, double oldValue,
              double newValue, const QString& oldText, const QString& newText, bool autoKey)
{
    if (anim::Track* t = animation.track(target, property)) {
        t->setKey(makeKey(frame, newValue, newText, property, t->keyAt(frame)));
        return false;
    }
    if (!autoKey)
        return true;
    anim::Track& t = animation.ensureTrack(target, property);
    if (frame != 0)
        t.setKey(makeKey(0, oldValue, oldText, property, nullptr));
    t.setKey(makeKey(frame, newValue, newText, property, nullptr));
    return false;
}

} // namespace

double propertyValue(const SceneObject& o, Property p)
{
    const character::Pose& pose = o.pose;
    switch (p) {
    case Property::PositionX: return o.position.x();
    case Property::PositionY: return o.position.y();
    case Property::Rotation: return o.rotation;
    case Property::Scale: return o.scale;
    case Property::Opacity: return o.opacity;
    case Property::Flipped: return o.flipped ? 1.0 : 0.0;
    case Property::HeadTilt: return pose.headTilt;
    case Property::LeftShoulder: return pose.leftShoulder;
    case Property::LeftElbow: return pose.leftElbow;
    case Property::RightShoulder: return pose.rightShoulder;
    case Property::RightElbow: return pose.rightElbow;
    case Property::LeftHip: return pose.leftHip;
    case Property::LeftKnee: return pose.leftKnee;
    case Property::RightHip: return pose.rightHip;
    case Property::RightKnee: return pose.rightKnee;
    case Property::BodyX: return pose.bodyOffset.x();
    case Property::BodyY: return pose.bodyOffset.y();
    case Property::MouthOpen: return pose.mouthOpen;
    case Property::Blink: return pose.blink;
    case Property::LookX: return pose.lookX;
    case Property::LookY: return pose.lookY;
    case Property::ModelYaw: return o.modelYaw;
    case Property::ModelPitch: return o.modelPitch;
    case Property::Expression:
    case Property::MouthShape:
    case Property::ModelClip:
    case Property::HeldBy:
    case Property::CameraX:
    case Property::CameraY:
    case Property::CameraZoom:
    case Property::LightRed:
    case Property::LightGreen:
    case Property::LightBlue:
    case Property::LightAmount:
    case Property::LightBrightness:
    case Property::ShadowAngle:
    case Property::ShadowLength:
    case Property::ShadowOpacity: return 0.0;
    }
    return 0.0;
}

void setPropertyValue(SceneObject& o, Property p, double v)
{
    if (anim::isPoseProperty(p) && o.kind != SceneObjectKind::Character)
        return;
    if (anim::isModelProperty(p) && o.kind != SceneObjectKind::Model)
        return;
    character::Pose& pose = o.pose;
    switch (p) {
    case Property::PositionX: o.position.setX(std::clamp(v, -kMaxCoordinate, kMaxCoordinate)); break;
    case Property::PositionY: o.position.setY(std::clamp(v, -kMaxCoordinate, kMaxCoordinate)); break;
    case Property::Rotation: o.rotation = v; break;
    case Property::Scale: o.scale = std::clamp(v, kMinObjectScale, kMaxObjectScale); break;
    case Property::Opacity: o.opacity = std::clamp(v, 0.0, 1.0); break;
    case Property::Flipped: o.flipped = v >= 0.5; break;
    case Property::HeadTilt: pose.headTilt = v; break;
    case Property::LeftShoulder: pose.leftShoulder = v; break;
    case Property::LeftElbow: pose.leftElbow = v; break;
    case Property::RightShoulder: pose.rightShoulder = v; break;
    case Property::RightElbow: pose.rightElbow = v; break;
    case Property::LeftHip: pose.leftHip = v; break;
    case Property::LeftKnee: pose.leftKnee = v; break;
    case Property::RightHip: pose.rightHip = v; break;
    case Property::RightKnee: pose.rightKnee = v; break;
    case Property::BodyX: pose.bodyOffset.setX(v); break;
    case Property::BodyY: pose.bodyOffset.setY(v); break;
    case Property::MouthOpen: pose.mouthOpen = v; break;
    case Property::Blink: pose.blink = std::clamp(v, 0.0, 1.0); break;
    case Property::LookX: pose.lookX = std::clamp(v, -1.0, 1.0); break;
    case Property::LookY: pose.lookY = std::clamp(v, -1.0, 1.0); break;
    case Property::ModelYaw: o.modelYaw = std::clamp(v, -36000.0, 36000.0); break;
    case Property::ModelPitch: o.modelPitch = std::clamp(v, -kMaxModelPitch, kMaxModelPitch); break;
    case Property::Expression:
    case Property::MouthShape:
    case Property::ModelClip:
    case Property::HeldBy:
    case Property::CameraX:
    case Property::CameraY:
    case Property::CameraZoom:
    case Property::LightRed:
    case Property::LightGreen:
    case Property::LightBlue:
    case Property::LightAmount:
    case Property::LightBrightness:
    case Property::ShadowAngle:
    case Property::ShadowLength:
    case Property::ShadowOpacity: break;
    }
}

QString propertyText(const SceneObject& o, Property p)
{
    if (p == Property::Expression)
        return o.expressionId;
    if (p == Property::MouthShape)
        return o.pose.mouthShape;
    if (p == Property::ModelClip)
        return o.modelClip;
    if (p == Property::HeldBy)
        return o.heldBy;
    return {};
}

void setPropertyText(SceneObject& o, Property p, const QString& text)
{
    if (p == Property::Expression)
        o.expressionId = text;
    else if (p == Property::MouthShape && o.kind == SceneObjectKind::Character)
        o.pose.mouthShape = character::isMouthShape(text) ? text : QString();
    else if (p == Property::ModelClip && o.kind == SceneObjectKind::Model)
        o.modelClip = text;
    else if (p == Property::HeldBy && o.kind != SceneObjectKind::Character)
        o.heldBy = text;
}

double cameraValue(const Camera& c, Property p)
{
    switch (p) {
    case Property::CameraX: return c.center.x();
    case Property::CameraY: return c.center.y();
    case Property::CameraZoom: return c.zoom;
    default: return 0.0;
    }
}

void setCameraValue(Camera& c, Property p, double v)
{
    switch (p) {
    case Property::CameraX: c.center.setX(std::clamp(v, -kMaxCoordinate, kMaxCoordinate)); break;
    case Property::CameraY: c.center.setY(std::clamp(v, -kMaxCoordinate, kMaxCoordinate)); break;
    case Property::CameraZoom: c.zoom = std::clamp(v, kMinCameraZoom, kMaxCameraZoom); break;
    default: break;
    }
}

double lightingValue(const Lighting& l, Property p)
{
    const QColor tint = l.tint.isValid() ? l.tint : QColor(Qt::white);
    switch (p) {
    case Property::LightRed: return tint.red();
    case Property::LightGreen: return tint.green();
    case Property::LightBlue: return tint.blue();
    case Property::LightAmount: return l.tintAmount;
    case Property::LightBrightness: return l.brightness;
    case Property::ShadowAngle: return l.shadowAngle;
    case Property::ShadowLength: return l.shadowLength;
    case Property::ShadowOpacity: return l.shadows ? l.shadowOpacity : 0.0;
    default: return 0.0;
    }
}

void setLightingValue(Lighting& l, Property p, double v)
{
    auto channel = [&](auto set) {
        if (!l.tint.isValid())
            l.tint = QColor(Qt::white);
        (l.tint.*set)(int(std::lround(std::clamp(v, 0.0, 255.0))));
    };
    switch (p) {
    case Property::LightRed: channel(&QColor::setRed); break;
    case Property::LightGreen: channel(&QColor::setGreen); break;
    case Property::LightBlue: channel(&QColor::setBlue); break;
    case Property::LightAmount: l.tintAmount = std::clamp(v, 0.0, 1.0); break;
    case Property::LightBrightness: l.brightness = std::clamp(v, kMinBrightness, kMaxBrightness); break;
    case Property::ShadowAngle: l.shadowAngle = std::clamp(v, -kMaxShadowAngle, kMaxShadowAngle); break;
    case Property::ShadowLength: l.shadowLength = std::clamp(v, kMinShadowLength, kMaxShadowLength); break;
    case Property::ShadowOpacity:
        l.shadowOpacity = std::clamp(v, 0.0, 1.0);
        l.shadows = l.shadowOpacity > 0.001;
        break;
    default: break;
    }
}

QList<Property> lightingProperties()
{
    QList<Property> out;
    for (Property p : anim::allProperties()) {
        if (anim::isLightProperty(p))
            out << p;
    }
    return out;
}

bool isSceneTarget(const QString& id) { return id == anim::kCameraTarget || id == anim::kLightTarget; }

void setBaseValue(Scene& s, const QString& id, Property p, const anim::Keyframe& key)
{
    if (id == anim::kCameraTarget)
        setCameraValue(s.camera, p, key.value);
    else if (id == anim::kLightTarget)
        setLightingValue(s.lighting, p, key.value);
    else if (SceneObject* o = s.object(id)) {
        if (anim::isTextProperty(p))
            setPropertyText(*o, p, key.text);
        else
            setPropertyValue(*o, p, key.value);
    }
}

QList<Property> animatableProperties(const SceneObject& o)
{
    QList<Property> out;
    for (Property p : anim::allProperties()) {
        if (anim::isCameraProperty(p) || anim::isLightProperty(p))
            continue;
        if (p == Property::HeldBy) {
            if (o.kind == SceneObjectKind::Character)
                continue; // characters hold things; things are held
        } else if (anim::isModelProperty(p)) {
            if (o.kind != SceneObjectKind::Model)
                continue;
        } else if ((anim::isPoseProperty(p) || anim::isTextProperty(p)) && o.kind != SceneObjectKind::Character) {
            continue;
        }
        out << p;
    }
    return out;
}

namespace {

/// Frame where the motion playing at frame started: the last key that
/// changed the motion (a key repeating the same motion does not restart it).
double clipStartFrame(const Scene& scene, const QString& objectId, double frame)
{
    const anim::Track* t = scene.animation.track(objectId, Property::ModelClip);
    if (!t)
        return 0.0;
    double start = 0.0;
    QString previous;
    bool first = true;
    for (const anim::Keyframe& k : t->keys) {
        if (k.frame > frame)
            break;
        if (first || k.text != previous)
            start = k.frame;
        previous = k.text;
        first = false;
    }
    return start;
}

} // namespace

Scene sceneAtFrame(const Scene& scene, double frame)
{
    const bool hasModel = std::any_of(scene.objects.begin(), scene.objects.end(),
                                      [](const SceneObject& o) { return o.kind == SceneObjectKind::Model; });
    if (scene.animation.isEmpty() && !hasModel)
        return scene;
    Scene s = scene;
    if (hasModel) {
        for (SceneObject& o : s.objects) {
            if (o.kind == SceneObjectKind::Model)
                o.modelFrame = std::max(0.0, frame - clipStartFrame(scene, o.id, frame));
        }
    }
    for (const anim::Track& t : scene.animation.tracks) {
        if (t.keys.isEmpty())
            continue;
        if (t.targetId == anim::kCameraTarget) {
            setCameraValue(s.camera, t.property, t.valueAt(frame));
            continue;
        }
        if (t.targetId == anim::kLightTarget) {
            setLightingValue(s.lighting, t.property, t.valueAt(frame));
            continue;
        }
        SceneObject* o = s.object(t.targetId);
        if (!o)
            continue;
        if (anim::isTextProperty(t.property))
            setPropertyText(*o, t.property, t.textAt(frame));
        else
            setPropertyValue(*o, t.property, t.valueAt(frame));
    }
    return s;
}

Camera restCamera(const Scene& base) { return base.animation.isEmpty() ? base.camera : sceneAtFrame(base, 0).camera; }

namespace {

/// Scale k and the layer's camera centre for a depth.
std::pair<double, QPointF> parallaxOf(double depth, const Camera& camera, const Camera& rest)
{
    const double z = std::max(kMinCameraZoom, camera.zoom);
    const double zr = std::max(kMinCameraZoom, rest.zoom);
    const double layerZoom = zr * std::pow(z / zr, depth);
    const QPointF layerCenter = rest.center + (camera.center - rest.center) * depth;
    return {layerZoom / z, layerCenter};
}

bool hasParallax(double depth, const Camera& camera, const Camera& rest)
{
    return depth != 1.0 && camera != rest;
}

} // namespace

QTransform parallaxTransform(double depth, const Camera& camera, const Camera& rest)
{
    if (!hasParallax(depth, camera, rest))
        return {};
    // drawn = c + k (p − layerCenter)
    const auto [k, layerCenter] = parallaxOf(depth, camera, rest);
    QTransform t;
    t.translate(camera.center.x(), camera.center.y());
    t.scale(k, k);
    t.translate(-layerCenter.x(), -layerCenter.y());
    return t;
}

Scene withParallax(Scene s, const Camera& rest)
{
    for (SceneObject& o : s.objects) {
        if (!hasParallax(o.depth, s.camera, rest))
            continue;
        const auto [k, layerCenter] = parallaxOf(o.depth, s.camera, rest);
        o.position = s.camera.center + (o.position - layerCenter) * k;
        o.scale *= k;
    }
    return s;
}

SceneObject withoutParallax(SceneObject o, const Camera& camera, const Camera& rest)
{
    if (!hasParallax(o.depth, camera, rest))
        return o;
    const auto [k, layerCenter] = parallaxOf(o.depth, camera, rest);
    if (k <= 0)
        return o;
    o.position = layerCenter + (o.position - camera.center) / k;
    o.scale /= k;
    return o;
}

Scene sceneToDraw(const Scene& base, double frame)
{
    if (base.animation.isEmpty())
        return base;
    return withParallax(sceneAtFrame(base, frame), restCamera(base));
}

Scene applyObjectEdit(const Scene& base, const SceneObject& edited, int frame, bool autoKey)
{
    Scene out = base;
    const int index = out.indexOf(edited.id);
    if (index < 0)
        return out;
    const Scene evaluated = sceneAtFrame(base, frame);
    const SceneObject& before = *evaluated.object(edited.id);

    // Non-animatable fields: copy over, keeping the base values of everything
    // that can be animated.
    SceneObject merged = edited;
    for (Property p : animatableProperties(edited)) {
        if (anim::isTextProperty(p))
            setPropertyText(merged, p, propertyText(out.objects[index], p));
        else
            setPropertyValue(merged, p, propertyValue(out.objects[index], p));
    }
    merged.expressionId = out.objects[index].expressionId;
    merged.modelFrame = 0.0; // worked out per frame, never stored
    if (edited.kind != SceneObjectKind::Character)
        merged.pose = out.objects[index].pose;
    out.objects[index] = merged;

    for (Property p : animatableProperties(edited)) {
        if (anim::isTextProperty(p)) {
            const QString oldText = propertyText(before, p);
            const QString newText = propertyText(edited, p);
            if (oldText == newText)
                continue;
            if (keyValue(out.animation, edited.id, p, frame, 0, 0, oldText, newText, autoKey))
                setPropertyText(out.objects[index], p, newText);
            continue;
        }
        const double oldValue = propertyValue(before, p);
        const double newValue = propertyValue(edited, p);
        if (!differs(oldValue, newValue))
            continue;
        if (keyValue(out.animation, edited.id, p, frame, oldValue, newValue, {}, {}, autoKey))
            setPropertyValue(out.objects[index], p, newValue);
    }
    return out;
}

Scene applyCameraEdit(const Scene& base, const Camera& edited, int frame, bool autoKey)
{
    Scene out = base;
    const Camera before = sceneAtFrame(base, frame).camera;
    for (Property p : {Property::CameraX, Property::CameraY, Property::CameraZoom}) {
        const double oldValue = cameraValue(before, p);
        const double newValue = cameraValue(edited, p);
        if (!differs(oldValue, newValue))
            continue;
        if (keyValue(out.animation, anim::kCameraTarget, p, frame, oldValue, newValue, {}, {}, autoKey))
            setCameraValue(out.camera, p, newValue);
    }
    return out;
}

Scene applyLightingEdit(const Scene& base, const Lighting& edited, int frame, bool autoKey)
{
    Scene out = base;
    const Lighting before = sceneAtFrame(base, frame).lighting;
    // Shadows switched on or off by hand: the darkness value says so.
    Lighting wanted = edited;
    if (!wanted.shadows)
        wanted.shadowOpacity = 0.0;
    else if (wanted.shadowOpacity <= 0.001)
        wanted.shadowOpacity = 0.3;
    for (Property p : lightingProperties()) {
        if (p == Property::ShadowOpacity && !autoKey && !out.animation.track(anim::kLightTarget, p)) {
            // Not animated: on/off and darkness stay separate values.
            out.lighting.shadows = edited.shadows;
            out.lighting.shadowOpacity = edited.shadowOpacity;
            continue;
        }
        const double oldValue = lightingValue(before, p);
        const double newValue = lightingValue(wanted, p);
        if (!differs(oldValue, newValue))
            continue;
        if (keyValue(out.animation, anim::kLightTarget, p, frame, oldValue, newValue, {}, {}, autoKey))
            setLightingValue(out.lighting, p, newValue);
    }
    if (!edited.tint.isValid() && !out.animation.track(anim::kLightTarget, Property::LightRed) &&
        !out.animation.track(anim::kLightTarget, Property::LightGreen) &&
        !out.animation.track(anim::kLightTarget, Property::LightBlue))
        out.lighting.tint = QColor(); // "no colour" stays no colour
    return out;
}

Scene removeObjectAndTracks(const Scene& scene, const QString& objectId)
{
    Scene out = scene;
    const int i = out.indexOf(objectId);
    if (i >= 0)
        out.objects.removeAt(i);
    out.animation.removeTracksFor(objectId);
    return out;
}

Scene insertDuplicate(const Scene& scene, const QString& originalId, const SceneObject& copy)
{
    Scene out = scene;
    const int i = out.indexOf(originalId);
    out.objects.insert(i < 0 ? out.objects.size() : i + 1, copy);
    QList<anim::Track> copies;
    for (const anim::Track& t : scene.animation.tracks) {
        if (t.targetId != originalId)
            continue;
        anim::Track c = t;
        c.targetId = copy.id;
        if (t.property == Property::PositionX || t.property == Property::PositionY) {
            const SceneObject* original = scene.object(originalId);
            const double shift = original ? propertyValue(copy, t.property) - propertyValue(*original, t.property) : 0;
            for (anim::Keyframe& k : c.keys)
                k.value += shift;
        }
        copies << c;
    }
    out.animation.tracks << copies;
    return out;
}

} // namespace cf::scene
