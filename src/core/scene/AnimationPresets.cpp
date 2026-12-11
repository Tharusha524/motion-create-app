#include "core/scene/AnimationPresets.h"

#include "core/character/CharacterRenderer.h"
#include "core/scene/SceneAnimation.h"

#include <QMap>

#include <cmath>

namespace cf::scene {

using anim::Interpolation;
using anim::Property;

namespace {

/// Collects keys relative to the character's pose at the start frame.
class Writer {
public:
    Writer(const SceneObject& current, int start, int frames)
        : m_current(current)
        , m_start(start)
        , m_frames(std::max(1, frames))
    {
    }

    int frames() const { return m_frames; }
    const SceneObject& current() const { return m_current; }

    /// Key at time fraction t (0..1 of the preset) = current value + offset.
    void at(double t, Property p, double offset, Interpolation i = Interpolation::EaseInOut)
    {
        absolute(t, p, propertyValue(m_current, p) + offset, i);
    }
    void absolute(double t, Property p, double value, Interpolation i = Interpolation::EaseInOut)
    {
        anim::Keyframe k;
        k.frame = m_start + int(std::lround(std::clamp(t, 0.0, 1.0) * m_frames));
        k.value = value;
        k.interpolation = i;
        put(p, k);
    }
    void expression(double t, const QString& id)
    {
        anim::Keyframe k;
        k.frame = m_start + int(std::lround(std::clamp(t, 0.0, 1.0) * m_frames));
        k.text = id;
        k.interpolation = Interpolation::Step;
        put(Property::Expression, k);
    }
    /// Offsets of every pose value between `from` and `to` (used with IK).
    void poseAt(double t, const character::Pose& pose, Interpolation i = Interpolation::EaseInOut)
    {
        SceneObject o = m_current;
        o.pose = pose;
        for (Property p : {Property::LeftHip, Property::LeftKnee, Property::RightHip, Property::RightKnee,
                           Property::BodyX, Property::BodyY})
            absolute(t, p, propertyValue(o, p), i);
    }

    const QMap<Property, QList<anim::Keyframe>>& keys() const { return m_keys; }

private:
    void put(Property p, const anim::Keyframe& k)
    {
        auto& list = m_keys[p];
        for (anim::Keyframe& existing : list) {
            if (existing.frame == k.frame) {
                existing = k;
                return;
            }
        }
        list << k;
    }

    SceneObject m_current;
    int m_start;
    int m_frames;
    QMap<Property, QList<anim::Keyframe>> m_keys;
};

/// Number of whole cycles of about cycleSeconds that fit.
int cyclesFor(const Writer& w, double fps, double cycleSeconds)
{
    return std::max(1, int(std::lround(w.frames() / std::max(1.0, fps * cycleSeconds))));
}

/// Pose with the body lowered by `drop` and both feet kept where they were.
character::Pose crouchPose(const character::Character* c, const character::Pose& pose, double drop)
{
    character::Pose out = pose;
    out.bodyOffset.ry() += drop;
    if (!c || c->kind != character::CharacterKind::Parts)
        return out;
    for (character::LimbId leg : {character::LimbId::LeftLeg, character::LimbId::RightLeg}) {
        const QPointF ankle = character::limbPoints(*c, pose, leg).end;
        out = character::solveLimbIK(*c, out, leg, ankle);
    }
    return out;
}

double heightOf(const SceneObject& o) { return character::kStandardHeight * o.scale; }

void writeIdle(Writer& w, double fps)
{
    const int n = cyclesFor(w, fps, 2.0);
    for (int c = 0; c < n; ++c) {
        const double t0 = double(c) / n, step = 1.0 / n;
        w.at(t0, Property::BodyY, 0);
        w.at(t0 + step * 0.5, Property::BodyY, 3);
        w.at(t0, Property::LeftShoulder, 0);
        w.at(t0 + step * 0.5, Property::LeftShoulder, 3);
        w.at(t0, Property::RightShoulder, 0);
        w.at(t0 + step * 0.5, Property::RightShoulder, 3);
        w.at(t0, Property::HeadTilt, 0);
        w.at(t0 + step * 0.5, Property::HeadTilt, c % 2 ? -2 : 2);
    }
    for (Property p : {Property::BodyY, Property::LeftShoulder, Property::RightShoulder, Property::HeadTilt})
        w.at(1, p, 0);
}

void writeWalk(Writer& w, double fps, bool run)
{
    const double cycle = run ? 0.6 : 1.0;
    const int n = cyclesFor(w, fps, cycle);
    const double hip = run ? 24 : 14;
    const double knee = run ? -40 : -24;
    const double arm = run ? 22 : 12;
    const double bob = run ? -10 : -5;
    for (int c = 0; c < n; ++c) {
        const double t0 = double(c) / n, q = 0.25 / n;
        for (int phase = 0; phase < 4; ++phase) {
            const double t = t0 + phase * q;
            // 0 = passing, 1 = left foot lifted, 2 = passing, 3 = right foot lifted
            const double l = phase == 1 ? 1 : 0, r = phase == 3 ? 1 : 0;
            w.at(t, Property::LeftHip, l * hip);
            w.at(t, Property::LeftKnee, l * knee);
            w.at(t, Property::RightHip, r * hip);
            w.at(t, Property::RightKnee, r * knee);
            w.at(t, Property::LeftShoulder, (r - l) * arm);
            w.at(t, Property::RightShoulder, (l - r) * arm);
            w.at(t, Property::BodyY, (phase % 2) ? bob : 0);
        }
    }
    for (Property p : {Property::LeftHip, Property::LeftKnee, Property::RightHip, Property::RightKnee,
                       Property::LeftShoulder, Property::RightShoulder, Property::BodyY})
        w.at(1, p, 0);
    if (run) {
        w.at(0, Property::LeftElbow, 0);
        w.at(0.1, Property::LeftElbow, -70);
        w.at(0.9, Property::LeftElbow, -70);
        w.at(1, Property::LeftElbow, 0);
        w.at(0, Property::RightElbow, 0);
        w.at(0.1, Property::RightElbow, -70);
        w.at(0.9, Property::RightElbow, -70);
        w.at(1, Property::RightElbow, 0);
    }
    // Travel: about 0.9 (walk) or 2.2 (run) body heights per second.
    const double seconds = w.frames() / std::max(1.0, fps);
    const double direction = w.current().flipped ? -1 : 1;
    w.at(0, Property::PositionX, 0, Interpolation::Linear);
    w.at(1, Property::PositionX, direction * heightOf(w.current()) * (run ? 2.2 : 0.9) * seconds,
         Interpolation::Linear);
}

void writeJump(Writer& w, const character::Character* c)
{
    const character::Pose start = w.current().pose;
    const character::Pose crouch = crouchPose(c, start, 22);
    const double rise = -heightOf(w.current()) * 0.45;
    w.poseAt(0, start);
    w.poseAt(0.25, crouch);
    w.poseAt(0.4, start);
    w.poseAt(0.75, start);
    w.poseAt(0.85, crouch);
    w.poseAt(1, start);
    w.at(0, Property::PositionY, 0);
    w.at(0.3, Property::PositionY, 0, Interpolation::EaseOut);
    w.at(0.55, Property::PositionY, rise, Interpolation::EaseIn);
    w.at(0.8, Property::PositionY, 0);
    w.at(1, Property::PositionY, 0);
    for (Property p : {Property::LeftShoulder, Property::RightShoulder}) {
        w.at(0, p, 0);
        w.at(0.25, p, -10);
        w.at(0.5, p, 140);
        w.at(0.8, p, 20);
        w.at(1, p, 0);
    }
}

void writeSit(Writer& w, const character::Character* c)
{
    const character::Pose start = w.current().pose;
    const double legs = c && c->kind == character::CharacterKind::Parts ? 0.5 : 0.25;
    const character::Pose seated = crouchPose(c, start, character::kStandardHeight * 0.23 * legs * 2);
    w.poseAt(0, start);
    w.poseAt(0.6, seated);
    w.poseAt(1, seated);
    for (Property p : {Property::LeftShoulder, Property::RightShoulder}) {
        w.at(0, p, 0);
        w.at(0.6, p, 25);
        w.at(1, p, 25);
    }
    for (Property p : {Property::LeftElbow, Property::RightElbow}) {
        w.at(0, p, 0);
        w.at(0.6, p, 35);
        w.at(1, p, 35);
    }
}

void writeStand(Writer& w)
{
    for (Property p : {Property::HeadTilt, Property::LeftShoulder, Property::LeftElbow, Property::RightShoulder,
                       Property::RightElbow, Property::LeftHip, Property::LeftKnee, Property::RightHip,
                       Property::RightKnee, Property::BodyX, Property::BodyY}) {
        w.at(0, p, 0);
        w.absolute(1, p, 0);
    }
}

void writeFall(Writer& w)
{
    const double direction = w.current().flipped ? -1 : 1;
    w.expression(0, QStringLiteral("scared"));
    w.at(0, Property::Rotation, 0);
    w.at(0.15, Property::Rotation, direction * -8, Interpolation::EaseOut);
    w.at(0.8, Property::Rotation, direction * 90, Interpolation::EaseIn);
    w.at(0.9, Property::Rotation, direction * 84);
    w.at(1, Property::Rotation, direction * 90);
    for (Property p : {Property::LeftShoulder, Property::RightShoulder}) {
        w.at(0, p, 0);
        w.at(0.3, p, 120);
        w.at(0.8, p, 160);
        w.at(1, p, 160);
    }
}

void writeWave(Writer& w, double fps)
{
    w.at(0, Property::RightShoulder, 0);
    w.at(0.15, Property::RightShoulder, 150);
    w.at(0.85, Property::RightShoulder, 150);
    w.at(1, Property::RightShoulder, 0);
    w.at(0, Property::HeadTilt, 0);
    w.at(0.15, Property::HeadTilt, -5);
    w.at(0.85, Property::HeadTilt, -5);
    w.at(1, Property::HeadTilt, 0);
    const double seconds = w.frames() / std::max(1.0, fps);
    const int swings = std::max(2, int(std::lround(seconds * 0.7 / 0.25)));
    w.at(0, Property::RightElbow, 0);
    for (int i = 0; i <= swings; ++i)
        w.at(0.15 + 0.7 * i / swings, Property::RightElbow, i % 2 ? -35 : 25);
    w.at(1, Property::RightElbow, 0);
}

void writeDance(Writer& w, double fps)
{
    const int n = cyclesFor(w, fps, 1.0);
    for (int c = 0; c < n; ++c) {
        const double t0 = double(c) / n, h = 0.5 / n;
        for (int half = 0; half < 2; ++half) {
            const double t = t0 + half * h;
            const double s = half ? -1 : 1;
            w.at(t, Property::LeftShoulder, half ? 140 : 30);
            w.at(t, Property::RightShoulder, half ? 30 : 140);
            w.at(t, Property::BodyX, 0);
            w.at(t + h * 0.5, Property::BodyX, s * 10);
            w.at(t, Property::BodyY, 0);
            w.at(t + h * 0.5, Property::BodyY, 6);
            w.at(t + h * 0.5, Property::HeadTilt, s * 8);
        }
    }
    for (Property p : {Property::LeftShoulder, Property::RightShoulder, Property::BodyX, Property::BodyY,
                       Property::HeadTilt})
        w.at(1, p, 0);
    w.at(0, Property::LeftShoulder, 0);
    w.at(0, Property::RightShoulder, 0);
}

void writeTalk(Writer& w, double fps)
{
    // Mouth flaps every ~3-4 frames with small variations, plus a few nods.
    const int frames = w.frames();
    const int step = std::max(2, int(std::lround(fps / 7.0)));
    int i = 0;
    for (int f = 0; f < frames; f += step + (i % 3 == 2 ? 1 : 0), ++i)
        w.absolute(double(f) / frames, Property::MouthOpen, i % 2 == 0 ? 1.0 : 0.0, Interpolation::Step);
    w.absolute(1, Property::MouthOpen, 0.0, Interpolation::Step);
    const int nods = std::max(1, int(frames / std::max(1.0, fps)));
    for (int n = 0; n < nods; ++n) {
        w.at(double(n) / nods, Property::HeadTilt, 0);
        w.at((n + 0.5) / nods, Property::HeadTilt, n % 2 ? -4 : 4);
    }
    w.at(1, Property::HeadTilt, 0);
}

void writeCry(Writer& w, double fps)
{
    w.expression(0, QStringLiteral("crying"));
    w.at(0, Property::HeadTilt, 0);
    w.at(0.15, Property::HeadTilt, 8);
    w.at(1, Property::HeadTilt, 8);
    for (Property p : {Property::LeftShoulder, Property::RightShoulder}) {
        w.at(0, p, 0);
        w.at(0.2, p, 25);
        w.at(1, p, 25);
    }
    for (Property p : {Property::LeftElbow, Property::RightElbow}) {
        w.at(0, p, 0);
        w.at(0.2, p, 120);
        w.at(1, p, 120);
    }
    const int sobs = std::max(2, int(w.frames() / std::max(2.0, fps / 4)));
    for (int i = 0; i <= sobs; ++i)
        w.at(0.2 + 0.8 * i / sobs, Property::BodyY, i % 2 ? 3 : 0);
    w.at(0, Property::BodyY, 0);
}

void writeLaugh(Writer& w, double fps)
{
    w.expression(0, QStringLiteral("laughing"));
    w.at(0, Property::HeadTilt, 0);
    w.at(0.1, Property::HeadTilt, -6);
    w.at(0.9, Property::HeadTilt, -6);
    w.at(1, Property::HeadTilt, 0);
    const int bounces = std::max(2, int(w.frames() / std::max(2.0, fps / 3)));
    w.at(0, Property::BodyY, 0);
    for (int i = 1; i <= bounces; ++i)
        w.at(double(i) / bounces, Property::BodyY, i % 2 ? 5 : 0);
    w.at(1, Property::BodyY, 0);
}

} // namespace

QList<AnimationPreset> animationPresets()
{
    return {
        {QStringLiteral("idle"), QStringLiteral("Idle"), QStringLiteral("Gentle breathing and sway."), 4.0},
        {QStringLiteral("walk"), QStringLiteral("Walk"), QStringLiteral("Walk cycle that moves forward."), 3.0},
        {QStringLiteral("run"), QStringLiteral("Run"), QStringLiteral("Fast run cycle that moves forward."), 2.0},
        {QStringLiteral("jump"), QStringLiteral("Jump"), QStringLiteral("Crouch, jump up and land."), 1.0},
        {QStringLiteral("sit"), QStringLiteral("Sit"), QStringLiteral("Bend the knees and stay down."), 1.0},
        {QStringLiteral("stand"), QStringLiteral("Stand"), QStringLiteral("Return to the standing pose."), 0.75},
        {QStringLiteral("fall"), QStringLiteral("Fall"), QStringLiteral("Tip over and land on the ground."), 1.0},
        {QStringLiteral("wave"), QStringLiteral("Wave"), QStringLiteral("Raise the right hand and wave."), 2.0},
        {QStringLiteral("dance"), QStringLiteral("Dance"), QStringLiteral("Arms up, hips sway."), 4.0},
        {QStringLiteral("talk"), QStringLiteral("Talk"), QStringLiteral("Mouth opens and closes, small nods."), 2.0},
        {QStringLiteral("cry"), QStringLiteral("Cry"), QStringLiteral("Crying face, hands up, sobbing."), 2.0},
        {QStringLiteral("laugh"), QStringLiteral("Laugh"), QStringLiteral("Laughing face, bouncing."), 2.0},
    };
}

Result<Scene> applyAnimationPreset(const Scene& scene, const QString& objectId, const QString& presetId,
                                   int startFrame, int frames, double fps, const character::Character* character)
{
    const SceneObject* object = scene.object(objectId);
    if (!object)
        return Status::failure(QStringLiteral("The object no longer exists."));
    if (object->kind != SceneObjectKind::Character)
        return Status::failure(QStringLiteral("Motion presets work on characters only."));
    if (frames < 1)
        return Status::failure(QStringLiteral("The preset needs at least one frame."));
    if (startFrame < 0 || startFrame + frames > anim::kMaxDurationFrames)
        return Status::failure(QStringLiteral("The preset does not fit in the timeline."));

    const Scene atStart = sceneAtFrame(scene, startFrame);
    Writer w(*atStart.object(objectId), startFrame, frames);
    if (presetId == QLatin1String("idle")) writeIdle(w, fps);
    else if (presetId == QLatin1String("walk")) writeWalk(w, fps, false);
    else if (presetId == QLatin1String("run")) writeWalk(w, fps, true);
    else if (presetId == QLatin1String("jump")) writeJump(w, character);
    else if (presetId == QLatin1String("sit")) writeSit(w, character);
    else if (presetId == QLatin1String("stand")) writeStand(w);
    else if (presetId == QLatin1String("fall")) writeFall(w);
    else if (presetId == QLatin1String("wave")) writeWave(w, fps);
    else if (presetId == QLatin1String("dance")) writeDance(w, fps);
    else if (presetId == QLatin1String("talk")) writeTalk(w, fps);
    else if (presetId == QLatin1String("cry")) writeCry(w, fps);
    else if (presetId == QLatin1String("laugh")) writeLaugh(w, fps);
    else return Status::failure(QStringLiteral("Unknown motion preset \"%1\".").arg(presetId));

    Scene out = scene;
    const int endFrame = startFrame + frames;
    for (auto it = w.keys().begin(); it != w.keys().end(); ++it) {
        const Property p = it.key();
        const bool isNew = out.animation.track(objectId, p) == nullptr;
        anim::Track& track = out.animation.ensureTrack(objectId, p);
        if (isNew && startFrame > 0) {
            // Hold the earlier value until the preset starts.
            anim::Keyframe hold;
            hold.frame = 0;
            hold.interpolation = Interpolation::Step;
            if (p == Property::Expression)
                hold.text = scene.object(objectId)->expressionId;
            else
                hold.value = propertyValue(*atStart.object(objectId), p);
            track.setKey(hold);
        }
        track.keys.removeIf([&](const anim::Keyframe& k) { return k.frame >= startFrame && k.frame <= endFrame; });
        for (const anim::Keyframe& k : it.value())
            track.setKey(k);
    }
    out.animation.durationFrames = std::max(out.animation.durationFrames, endFrame + 1);
    if (auto st = validateScene(out); !st.ok())
        return st;
    return out;
}

} // namespace cf::scene
