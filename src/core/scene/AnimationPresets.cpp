#include "core/scene/AnimationPresets.h"

#include "core/character/CharacterRenderer.h"
#include "core/scene/SceneAnimation.h"

#include <QMap>

#include <cmath>
#include <tuple>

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

/// Blink pattern: closes in ~0.06 s, stays ~0.03 s, opens in ~0.08 s.
struct BlinkTiming {
    int down, hold, up;
};
BlinkTiming blinkTiming(double fps)
{
    return {std::max(1, int(std::lround(fps * 0.06))), std::max(0, int(std::lround(fps * 0.03))),
            std::max(1, int(std::lround(fps * 0.08)))};
}

void writeBlink(Writer& w, double fps)
{
    const int frames = w.frames();
    const BlinkTiming b = blinkTiming(fps);
    const double gaps[] = {2.8, 4.1, 3.3, 4.7};
    w.absolute(0, Property::Blink, 0.0, Interpolation::Linear);
    int i = 0;
    for (double at = 0.6 * fps; at + b.down + b.hold + b.up < frames; at += gaps[i++ % 4] * fps) {
        const int f = int(std::lround(at));
        w.absolute(double(f) / frames, Property::Blink, 0.0, Interpolation::Linear);
        w.absolute(double(f + b.down) / frames, Property::Blink, 1.0, Interpolation::Linear);
        if (b.hold > 0)
            w.absolute(double(f + b.down + b.hold) / frames, Property::Blink, 1.0, Interpolation::Linear);
        w.absolute(double(f + b.down + b.hold + b.up) / frames, Property::Blink, 0.0, Interpolation::Linear);
    }
    w.absolute(1, Property::Blink, 0.0, Interpolation::Linear);
}

void writeLook(Writer& w, double /*fps*/)
{
    // A glance to one side, then the other, then back to the front.
    const double move = std::min(0.08, 2.0 / std::max(1.0, double(w.frames()))); // about 2 frames
    for (const auto& [t, x] : {std::pair{0.0, 0.0}, {0.15, 0.0}, {0.15 + move, -0.9}, {0.45, -0.9},
                               {0.45 + move, 0.9}, {0.8, 0.9}, {0.8 + move, 0.0}, {1.0, 0.0}})
        w.absolute(t, Property::LookX, x, Interpolation::Linear);
    w.absolute(0, Property::LookY, 0.0, Interpolation::Linear);
    w.absolute(1, Property::LookY, 0.0, Interpolation::Linear);
}

void writeTurn(Writer& w)
{
    // Turns at once, with a little bob so it reads as a movement.
    const double facing = w.current().flipped ? 1.0 : 0.0;
    w.absolute(0, Property::Flipped, 1.0 - facing, Interpolation::Step);
    w.at(0, Property::BodyY, 0);
    w.at(0.4, Property::BodyY, -6);
    w.at(1, Property::BodyY, 0);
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


// ---- More motions (story words, fixable limits step 2) ----------------

/// Holds `p` at `value` from tIn to tOut, easing from and back to the start.
void hold(Writer& w, Property p, double value, double tIn = 0.2, double tOut = 0.8)
{
    w.at(0, p, 0);
    w.at(tIn, p, value);
    w.at(tOut, p, value);
    w.at(1, p, 0);
}

void writeClap(Writer& w, double fps)
{
    hold(w, Property::LeftShoulder, 35, 0.12, 0.88);
    hold(w, Property::RightShoulder, 35, 0.12, 0.88);
    const int claps = std::max(2, int(std::lround(w.frames() / std::max(1.0, fps) * 3.0)));
    w.at(0, Property::LeftElbow, 0);
    w.at(0, Property::RightElbow, 0);
    for (int i = 0; i <= claps; ++i) {
        const double t = 0.12 + 0.76 * i / claps;
        const double e = i % 2 ? 128 : 100; // together, apart
        w.at(t, Property::LeftElbow, e);
        w.at(t, Property::RightElbow, e);
    }
    w.at(1, Property::LeftElbow, 0);
    w.at(1, Property::RightElbow, 0);
    w.expression(0, QStringLiteral("happy"));
}

void writePoint(Writer& w)
{
    hold(w, Property::RightShoulder, 88, 0.2, 0.85);
    hold(w, Property::RightElbow, -5, 0.2, 0.85);
    hold(w, Property::HeadTilt, -4, 0.2, 0.85);
    w.absolute(0, Property::LookX, propertyValue(w.current(), Property::LookX), Interpolation::Linear);
    w.absolute(0.2, Property::LookX, 0.9, Interpolation::Linear);
    w.absolute(0.85, Property::LookX, 0.9, Interpolation::Linear);
    w.absolute(1, Property::LookX, propertyValue(w.current(), Property::LookX), Interpolation::Linear);
}

void writeNod(Writer& w)
{
    // Seen from the front a nod is the eyes and head dipping twice.
    const double ly = propertyValue(w.current(), Property::LookY);
    for (const auto& [t, y, body] : {std::tuple{0.0, 0.0, 0.0}, {0.2, 0.8, 4.0}, {0.4, 0.0, 0.0},
                                     {0.6, 0.8, 4.0}, {0.8, 0.0, 0.0}, {1.0, 0.0, 0.0}}) {
        w.absolute(t, Property::LookY, ly + y);
        w.at(t, Property::BodyY, body);
    }
}

void writeShake(Writer& w, double fps)
{
    const int shakes = std::max(3, int(std::lround(w.frames() / std::max(1.0, fps) * 4.0)));
    w.at(0, Property::HeadTilt, 0);
    w.absolute(0, Property::LookX, 0.0);
    for (int i = 1; i < shakes; ++i) {
        const double t = 0.1 + 0.8 * i / shakes;
        const double side = i % 2 ? 1.0 : -1.0;
        w.at(t, Property::HeadTilt, side * 9);
        w.absolute(t, Property::LookX, side * 0.8);
    }
    w.at(1, Property::HeadTilt, 0);
    w.absolute(1, Property::LookX, 0.0);
}

void writeBow(Writer& w)
{
    const double direction = w.current().flipped ? -1 : 1;
    hold(w, Property::Rotation, direction * 14, 0.3, 0.7);
    hold(w, Property::BodyY, 8, 0.3, 0.7);
    hold(w, Property::HeadTilt, direction * 6, 0.3, 0.7);
    hold(w, Property::LeftShoulder, 8, 0.3, 0.7);
    hold(w, Property::RightShoulder, 8, 0.3, 0.7);
    w.absolute(0, Property::LookY, propertyValue(w.current(), Property::LookY));
    w.absolute(0.3, Property::LookY, 1.0);
    w.absolute(0.7, Property::LookY, 1.0);
    w.absolute(1, Property::LookY, propertyValue(w.current(), Property::LookY));
}

void writeHug(Writer& w)
{
    hold(w, Property::LeftShoulder, 62, 0.25, 0.85);
    hold(w, Property::RightShoulder, 62, 0.25, 0.85);
    hold(w, Property::LeftElbow, 105, 0.25, 0.85);
    hold(w, Property::RightElbow, 105, 0.25, 0.85);
    hold(w, Property::HeadTilt, 6, 0.25, 0.85);
    w.expression(0, QStringLiteral("happy"));
}

void writeCheer(Writer& w, double fps, const character::Character* c)
{
    hold(w, Property::LeftShoulder, 165, 0.15, 0.85);
    hold(w, Property::RightShoulder, 165, 0.15, 0.85);
    hold(w, Property::LeftElbow, -10, 0.15, 0.85);
    hold(w, Property::RightElbow, -10, 0.15, 0.85);
    const int hops = std::max(1, int(std::lround(w.frames() / std::max(1.0, fps) / 0.6)));
    const double rise = -heightOf(w.current()) * 0.12;
    w.at(0, Property::PositionY, 0);
    for (int i = 0; i < hops; ++i) {
        const double t0 = 0.15 + 0.7 * i / hops, step = 0.7 / hops;
        w.at(t0, Property::PositionY, 0, Interpolation::EaseOut);
        w.at(t0 + step * 0.5, Property::PositionY, rise, Interpolation::EaseIn);
        w.at(t0 + step, Property::PositionY, 0);
    }
    w.at(1, Property::PositionY, 0);
    (void)c;
    w.expression(0, QStringLiteral("laughing"));
}

void writeThink(Writer& w)
{
    hold(w, Property::RightShoulder, 30, 0.2, 0.85);
    hold(w, Property::RightElbow, 145, 0.2, 0.85);
    hold(w, Property::HeadTilt, 7, 0.2, 0.85);
    const double lx = propertyValue(w.current(), Property::LookX);
    const double ly = propertyValue(w.current(), Property::LookY);
    for (const auto& [t, x, y] : {std::tuple{0.0, lx, ly}, {0.2, 0.5, -0.8}, {0.85, 0.5, -0.8}, {1.0, lx, ly}}) {
        w.absolute(t, Property::LookX, x);
        w.absolute(t, Property::LookY, y);
    }
}

void writeShrug(Writer& w)
{
    for (Property p : {Property::LeftShoulder, Property::RightShoulder})
        hold(w, p, 28, 0.25, 0.7);
    for (Property p : {Property::LeftElbow, Property::RightElbow})
        hold(w, p, -85, 0.25, 0.7);
    hold(w, Property::BodyY, -5, 0.25, 0.7);
    hold(w, Property::HeadTilt, 9, 0.25, 0.7);
    w.expression(0, QStringLiteral("confused"));
}

void writeKick(Writer& w)
{
    w.at(0, Property::RightHip, 0);
    w.at(0.25, Property::RightHip, -12);
    w.at(0.25, Property::RightKnee, -35);
    w.at(0.45, Property::RightHip, 60, Interpolation::EaseOut);
    w.at(0.45, Property::RightKnee, 0);
    w.at(0.7, Property::RightHip, 55);
    w.at(1, Property::RightHip, 0);
    w.at(0, Property::RightKnee, 0);
    w.at(1, Property::RightKnee, 0);
    hold(w, Property::LeftShoulder, 30, 0.3, 0.75);
    hold(w, Property::RightShoulder, 20, 0.3, 0.75);
    hold(w, Property::BodyX, w.current().flipped ? 6 : -6, 0.3, 0.75);
}

void writeClimb(Writer& w, double fps)
{
    const int n = cyclesFor(w, fps, 0.8);
    for (int c = 0; c < n; ++c) {
        const double t0 = double(c) / n, h = 0.5 / n;
        for (int half = 0; half < 2; ++half) {
            const double t = t0 + half * h;
            const bool left = half == 0;
            w.at(t, Property::LeftShoulder, left ? 165 : 120);
            w.at(t, Property::RightShoulder, left ? 120 : 165);
            w.at(t, Property::LeftElbow, left ? -15 : 45);
            w.at(t, Property::RightElbow, left ? 45 : -15);
            w.at(t, Property::LeftHip, left ? 0 : 40);
            w.at(t, Property::RightHip, left ? 40 : 0);
            w.at(t, Property::LeftKnee, left ? 0 : -55);
            w.at(t, Property::RightKnee, left ? -55 : 0);
        }
    }
    for (Property p : {Property::LeftShoulder, Property::RightShoulder, Property::LeftElbow, Property::RightElbow,
                       Property::LeftHip, Property::RightHip, Property::LeftKnee, Property::RightKnee})
        w.at(1, p, 0);
    // Up a third of the body height per second, and stays up there.
    const double seconds = w.frames() / std::max(1.0, fps);
    w.at(0, Property::PositionY, 0, Interpolation::Linear);
    w.at(0.95, Property::PositionY, -heightOf(w.current()) * std::min(1.2, 0.33 * seconds), Interpolation::Linear);
    w.at(1, Property::PositionY, -heightOf(w.current()) * std::min(1.2, 0.33 * seconds));
}

void writeSneak(Writer& w, double fps)
{
    const int n = cyclesFor(w, fps, 1.4);
    for (int c = 0; c < n; ++c) {
        const double t0 = double(c) / n, q = 0.25 / n;
        for (int phase = 0; phase < 4; ++phase) {
            const double t = t0 + phase * q;
            const double l = phase == 1 ? 1 : 0, r = phase == 3 ? 1 : 0;
            w.at(t, Property::LeftHip, l * 12);
            w.at(t, Property::LeftKnee, -12 - l * 22);
            w.at(t, Property::RightHip, r * 12);
            w.at(t, Property::RightKnee, -12 - r * 22);
            w.at(t, Property::BodyY, 9 + ((phase % 2) ? -2 : 0));
        }
    }
    for (Property p : {Property::LeftHip, Property::LeftKnee, Property::RightHip, Property::RightKnee, Property::BodyY})
        w.at(1, p, 0);
    for (Property p : {Property::LeftShoulder, Property::RightShoulder})
        hold(w, p, 30, 0.1, 0.9);
    for (Property p : {Property::LeftElbow, Property::RightElbow})
        hold(w, p, 70, 0.1, 0.9);
    const double seconds = w.frames() / std::max(1.0, fps);
    const double direction = w.current().flipped ? -1 : 1;
    w.at(0, Property::PositionX, 0, Interpolation::Linear);
    w.at(1, Property::PositionX, direction * heightOf(w.current()) * 0.4 * seconds, Interpolation::Linear);
}

void writeShiver(Writer& w, double fps)
{
    hold(w, Property::LeftShoulder, 18, 0.1, 0.9);
    hold(w, Property::RightShoulder, 18, 0.1, 0.9);
    hold(w, Property::LeftElbow, 110, 0.1, 0.9);
    hold(w, Property::RightElbow, 110, 0.1, 0.9);
    const int step = std::max(1, int(std::lround(fps / 12.0)));
    const int frames = w.frames();
    w.at(0, Property::BodyX, 0, Interpolation::Linear);
    int i = 0;
    for (int f = step; f < frames; f += step, ++i)
        w.at(double(f) / frames, Property::BodyX, i % 2 ? -2.5 : 2.5, Interpolation::Linear);
    w.at(1, Property::BodyX, 0, Interpolation::Linear);
    w.expression(0, QStringLiteral("scared"));
}

void writeLie(Writer& w)
{
    const double direction = w.current().flipped ? -1 : 1;
    w.at(0, Property::Rotation, 0);
    w.at(0.7, Property::Rotation, direction * -90);
    w.at(1, Property::Rotation, direction * -90);
    for (Property p : {Property::LeftShoulder, Property::RightShoulder}) {
        w.at(0, p, 0);
        w.at(0.7, p, 15);
        w.at(1, p, 15);
    }
}

void writeEat(Writer& w, double fps)
{
    hold(w, Property::RightShoulder, 25, 0.1, 0.9);
    const int bites = std::max(1, int(std::lround(w.frames() / std::max(1.0, fps) / 0.9)));
    w.at(0, Property::RightElbow, 0);
    w.absolute(0, Property::MouthOpen, 0.0, Interpolation::Step);
    for (int i = 0; i < bites; ++i) {
        const double t0 = 0.1 + 0.8 * i / bites, step = 0.8 / bites;
        w.at(t0, Property::RightElbow, 85);
        w.at(t0 + step * 0.4, Property::RightElbow, 140);
        w.absolute(t0 + step * 0.35, Property::MouthOpen, 1.0, Interpolation::Step);
        w.absolute(t0 + step * 0.55, Property::MouthOpen, 0.0, Interpolation::Step);
        w.at(t0 + step, Property::RightElbow, 85);
    }
    w.at(1, Property::RightElbow, 0);
    w.absolute(1, Property::MouthOpen, 0.0, Interpolation::Step);
}

// Holding things (TD-044): the right hand reaches out at chest height to
// give or take, or holds a thing in front of the body. The arm's values are
// written as they are (not added), so a take can follow a give.
constexpr double kReachShoulder = 75.0, kReachElbow = -10.0;
constexpr double kHoldShoulder = 20.0, kHoldElbow = -75.0;

void armTo(Writer& w, double t, double shoulder, double elbow)
{
    w.absolute(t, Property::RightShoulder, shoulder);
    w.absolute(t, Property::RightElbow, elbow);
}

void armFromHere(Writer& w)
{
    w.absolute(0, Property::RightShoulder, propertyValue(w.current(), Property::RightShoulder));
    w.absolute(0, Property::RightElbow, propertyValue(w.current(), Property::RightElbow));
}

void writeGive(Writer& w)
{
    armFromHere(w);
    armTo(w, 0.35, kReachShoulder, kReachElbow);
    armTo(w, 0.7, kReachShoulder, kReachElbow);
    armTo(w, 1, 0, 0);
    w.absolute(0, Property::LookX, propertyValue(w.current(), Property::LookX), Interpolation::Linear);
    w.absolute(0.25, Property::LookX, 0.8, Interpolation::Linear);
    w.absolute(1, Property::LookX, propertyValue(w.current(), Property::LookX), Interpolation::Linear);
}

void writeTake(Writer& w)
{
    armFromHere(w);
    armTo(w, 0.35, kReachShoulder, kReachElbow);
    armTo(w, 0.6, kReachShoulder, kReachElbow);
    armTo(w, 1, kHoldShoulder, kHoldElbow);
    w.absolute(0, Property::LookX, propertyValue(w.current(), Property::LookX), Interpolation::Linear);
    w.absolute(0.25, Property::LookX, 0.8, Interpolation::Linear);
    w.absolute(1, Property::LookX, propertyValue(w.current(), Property::LookX), Interpolation::Linear);
}

void writeHold(Writer& w)
{
    armFromHere(w);
    armTo(w, 0.2, kHoldShoulder, kHoldElbow);
    armTo(w, 1, kHoldShoulder, kHoldElbow);
}

void writePickUp(Writer& w, const character::Character* c)
{
    const character::Pose start = w.current().pose;
    const character::Pose down = crouchPose(c, start, character::kStandardHeight * 0.16);
    w.poseAt(0, start);
    w.poseAt(0.4, down);
    w.poseAt(0.55, down);
    w.poseAt(1, start);
    armFromHere(w);
    armTo(w, 0.4, 8, 0);
    armTo(w, 0.55, 8, 0);
    armTo(w, 1, kHoldShoulder, kHoldElbow);
}

void writeThrow(Writer& w)
{
    const double lean = w.current().flipped ? 6 : -6;
    w.at(0, Property::RightShoulder, 0);
    w.at(0.4, Property::RightShoulder, 160);
    w.at(0.55, Property::RightShoulder, 60, Interpolation::EaseIn);
    w.at(0.75, Property::RightShoulder, 50);
    w.at(1, Property::RightShoulder, 0);
    w.at(0, Property::RightElbow, 0);
    w.at(0.4, Property::RightElbow, -60);
    w.at(0.55, Property::RightElbow, 0);
    w.at(1, Property::RightElbow, 0);
    w.at(0, Property::BodyX, 0);
    w.at(0.4, Property::BodyX, lean);
    w.at(0.55, Property::BodyX, -lean);
    w.at(1, Property::BodyX, 0);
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
        {QStringLiteral("blink"), QStringLiteral("Blink"), QStringLiteral("Blinks every few seconds."), 8.0},
        {QStringLiteral("turn"), QStringLiteral("Turn around"), QStringLiteral("Faces the other way."), 0.4},
        {QStringLiteral("look"), QStringLiteral("Look around"),
         QStringLiteral("Glances to one side, then the other, then back."), 2.0},
        {QStringLiteral("clap"), QStringLiteral("Clap"), QStringLiteral("Claps the hands, smiling."), 2.0},
        {QStringLiteral("point"), QStringLiteral("Point"), QStringLiteral("Points ahead with the right arm."), 1.5},
        {QStringLiteral("nod"), QStringLiteral("Nod"), QStringLiteral("Nods twice: yes."), 1.0},
        {QStringLiteral("shake"), QStringLiteral("Shake head"), QStringLiteral("Shakes the head: no."), 1.0},
        {QStringLiteral("bow"), QStringLiteral("Bow"), QStringLiteral("Bows forward and comes back up."), 1.5},
        {QStringLiteral("hug"), QStringLiteral("Hug"), QStringLiteral("Arms around someone, happy."), 2.0},
        {QStringLiteral("cheer"), QStringLiteral("Cheer"), QStringLiteral("Arms up, little hops of joy."), 2.0},
        {QStringLiteral("think"), QStringLiteral("Think"), QStringLiteral("Hand to the chin, looking up."), 2.0},
        {QStringLiteral("shrug"), QStringLiteral("Shrug"), QStringLiteral("Shoulders up, palms out: who knows?"), 1.2},
        {QStringLiteral("kick"), QStringLiteral("Kick"), QStringLiteral("Kicks with the right leg."), 1.0},
        {QStringLiteral("climb"), QStringLiteral("Climb"), QStringLiteral("Climbs up, hand over hand, and stays up."), 3.0},
        {QStringLiteral("sneak"), QStringLiteral("Sneak"), QStringLiteral("Tiptoes forward, crouched and quiet."), 3.0},
        {QStringLiteral("shiver"), QStringLiteral("Shiver"), QStringLiteral("Trembles with fear or cold."), 2.0},
        {QStringLiteral("lie"), QStringLiteral("Lie down"), QStringLiteral("Lies down and stays down."), 1.5},
        {QStringLiteral("eat"), QStringLiteral("Eat / drink"), QStringLiteral("Hand to the mouth a few times."), 2.5},
        {QStringLiteral("throw"), QStringLiteral("Throw"), QStringLiteral("Winds up and throws with the right arm."), 1.0},
        {QStringLiteral("give"), QStringLiteral("Give"), QStringLiteral("Reaches out with the right hand to give something."), 1.5},
        {QStringLiteral("take"), QStringLiteral("Take"), QStringLiteral("Reaches out, takes something and holds it."), 1.5},
        {QStringLiteral("hold"), QStringLiteral("Hold"), QStringLiteral("Holds something in front of the body."), 2.0},
        {QStringLiteral("pick"), QStringLiteral("Pick up"), QStringLiteral("Bends down, picks something up and holds it."), 1.5},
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
    else if (presetId == QLatin1String("blink")) writeBlink(w, fps);
    else if (presetId == QLatin1String("look")) writeLook(w, fps);
    else if (presetId == QLatin1String("turn")) writeTurn(w);
    else if (presetId == QLatin1String("clap")) writeClap(w, fps);
    else if (presetId == QLatin1String("point")) writePoint(w);
    else if (presetId == QLatin1String("nod")) writeNod(w);
    else if (presetId == QLatin1String("shake")) writeShake(w, fps);
    else if (presetId == QLatin1String("bow")) writeBow(w);
    else if (presetId == QLatin1String("hug")) writeHug(w);
    else if (presetId == QLatin1String("cheer")) writeCheer(w, fps, character);
    else if (presetId == QLatin1String("think")) writeThink(w);
    else if (presetId == QLatin1String("shrug")) writeShrug(w);
    else if (presetId == QLatin1String("kick")) writeKick(w);
    else if (presetId == QLatin1String("climb")) writeClimb(w, fps);
    else if (presetId == QLatin1String("sneak")) writeSneak(w, fps);
    else if (presetId == QLatin1String("shiver")) writeShiver(w, fps);
    else if (presetId == QLatin1String("lie")) writeLie(w);
    else if (presetId == QLatin1String("eat")) writeEat(w, fps);
    else if (presetId == QLatin1String("throw")) writeThrow(w);
    else if (presetId == QLatin1String("give")) writeGive(w);
    else if (presetId == QLatin1String("take")) writeTake(w);
    else if (presetId == QLatin1String("hold")) writeHold(w);
    else if (presetId == QLatin1String("pick")) writePickUp(w, character);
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
            if (anim::isTextProperty(p))
                hold.text = propertyText(*scene.object(objectId), p);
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

Scene addBlinks(Scene s, const QString& objectId, int from, int to, double fps, quint32 seed)
{
    const SceneObject* o = s.object(objectId);
    if (!o || o->kind != SceneObjectKind::Character || fps <= 0 || to <= from || from < 0)
        return s;
    to = std::min(to, anim::kMaxDurationFrames - 1);
    const BlinkTiming b = blinkTiming(fps);
    const bool isNew = s.animation.track(objectId, Property::Blink) == nullptr;
    anim::Track& t = s.animation.ensureTrack(objectId, Property::Blink);
    t.keys.removeIf([&](const anim::Keyframe& k) { return k.frame >= from && k.frame <= to; });
    auto key = [&t](int frame, double value) {
        anim::Keyframe k;
        k.frame = frame;
        k.value = value;
        k.interpolation = Interpolation::Linear;
        t.setKey(k);
    };
    if (isNew && from > 0)
        key(0, 0.0);
    key(from, 0.0);
    quint32 state = seed * 2654435761u + 12345u;
    auto next = [&state] { // small LCG: 0..1
        state = state * 1664525u + 1013904223u;
        return double(state >> 8) / double(1u << 24);
    };
    for (double at = from + (0.3 + 1.7 * next()) * fps; at + b.down + b.hold + b.up < to;
         at += (2.5 + 2.5 * next()) * fps) {
        const int f = int(std::lround(at));
        key(f, 0.0);
        key(f + b.down, 1.0);
        if (b.hold > 0)
            key(f + b.down + b.hold, 1.0);
        key(f + b.down + b.hold + b.up, 0.0);
    }
    key(to, 0.0);
    return s;
}

bool flippedAt(const Scene& s, const QString& objectId, int frame)
{
    if (const anim::Track* t = s.animation.track(objectId, Property::Flipped); t && !t->keys.isEmpty())
        return t->valueAt(frame) >= 0.5;
    const SceneObject* o = s.object(objectId);
    return o && o->flipped;
}

Scene keyFacing(Scene s, const QString& objectId, int frame, bool flipped)
{
    const SceneObject* o = s.object(objectId);
    if (!o || frame < 0 || frame >= anim::kMaxDurationFrames || flippedAt(s, objectId, frame) == flipped)
        return s;
    const bool isNew = s.animation.track(objectId, Property::Flipped) == nullptr;
    anim::Track& t = s.animation.ensureTrack(objectId, Property::Flipped);
    auto key = [&t](int f, bool value) {
        anim::Keyframe k;
        k.frame = f;
        k.value = value ? 1.0 : 0.0;
        k.interpolation = Interpolation::Step;
        t.setKey(k);
    };
    if (isNew && frame > 0)
        key(0, o->flipped);
    key(frame, flipped);
    s.animation.durationFrames = std::max(s.animation.durationFrames, frame + 1);
    return s;
}

Scene keyLook(Scene s, const QString& objectId, int frame, double lookX, double lookY)
{
    const SceneObject* o = s.object(objectId);
    if (!o || o->kind != SceneObjectKind::Character || frame < 0 || frame + 2 >= anim::kMaxDurationFrames)
        return s;
    for (const auto& [p, value] : {std::pair{Property::LookX, std::clamp(lookX, -1.0, 1.0)},
                                   std::pair{Property::LookY, std::clamp(lookY, -1.0, 1.0)}}) {
        const bool isNew = s.animation.track(objectId, p) == nullptr;
        anim::Track& t = s.animation.ensureTrack(objectId, p);
        const double before = isNew ? propertyValue(*o, p) : t.valueAt(frame);
        if (isNew && frame > 0) {
            anim::Keyframe hold;
            hold.frame = 0;
            hold.value = before;
            hold.interpolation = Interpolation::Linear;
            t.setKey(hold);
        }
        t.keys.removeIf([&](const anim::Keyframe& k) { return k.frame > frame && k.frame <= frame + 2; });
        anim::Keyframe a;
        a.frame = frame;
        a.value = before;
        a.interpolation = Interpolation::Linear;
        t.setKey(a);
        anim::Keyframe b = a;
        b.frame = frame + 2;
        b.value = value;
        b.interpolation = Interpolation::Step;
        t.setKey(b);
    }
    s.animation.durationFrames = std::max(s.animation.durationFrames, frame + 3);
    return s;
}

QList<AnimationPreset> cameraMoves()
{
    return {
        {QStringLiteral("camera-pan-left"), QStringLiteral("Camera: pan left"),
         QStringLiteral("The camera slides left by a quarter of the picture."), 3.0},
        {QStringLiteral("camera-pan-right"), QStringLiteral("Camera: pan right"),
         QStringLiteral("The camera slides right by a quarter of the picture."), 3.0},
        {QStringLiteral("camera-zoom-in"), QStringLiteral("Camera: zoom in"),
         QStringLiteral("The camera moves closer (1.4×)."), 2.0},
        {QStringLiteral("camera-zoom-out"), QStringLiteral("Camera: zoom out"),
         QStringLiteral("The camera moves back (1 / 1.4×)."), 2.0},
        {QStringLiteral("camera-drift"), QStringLiteral("Camera: slow drift"),
         QStringLiteral("A slow, gentle pan and push-in for a calm shot."), 6.0},
    };
}

bool isCameraMove(const QString& id) { return id.startsWith(QLatin1String("camera-")); }

QList<AnimationPreset> lightChanges()
{
    return {
        {QStringLiteral("light-sunrise"), QStringLiteral("Light: sunrise"),
         QStringLiteral("The light turns soft and golden, as in the morning."), 4.0},
        {QStringLiteral("light-day"), QStringLiteral("Light: full daylight"),
         QStringLiteral("Warm sunshine with clear shadows."), 3.0},
        {QStringLiteral("light-sunset"), QStringLiteral("Light: sunset"),
         QStringLiteral("The light turns orange and the shadows grow long."), 4.0},
        {QStringLiteral("light-night"), QStringLiteral("Light: night falls"),
         QStringLiteral("It gets dark and blue; lamps glow."), 4.0},
        {QStringLiteral("light-off"), QStringLiteral("Light: lights off"),
         QStringLiteral("The room goes dark at once."), 0.2},
        {QStringLiteral("light-on"), QStringLiteral("Light: lights on"),
         QStringLiteral("Warm lamp light comes on at once."), 0.2},
        {QStringLiteral("light-plain"), QStringLiteral("Light: back to plain"),
         QStringLiteral("Plain colours, no light colour and no shadows."), 1.0},
    };
}

bool isLightChange(const QString& id) { return id.startsWith(QLatin1String("light-")); }

Lighting lightChangeTarget(const QString& id)
{
    if (id == QLatin1String("light-sunrise"))
        return lightingPreset(QStringLiteral("morning"));
    if (id == QLatin1String("light-day"))
        return lightingPreset(QStringLiteral("day"));
    if (id == QLatin1String("light-sunset"))
        return lightingPreset(QStringLiteral("evening"));
    if (id == QLatin1String("light-night"))
        return lightingPreset(QStringLiteral("night"));
    if (id == QLatin1String("light-on"))
        return lightingPreset(QStringLiteral("indoor"));
    if (id == QLatin1String("light-off")) {
        Lighting l;
        l.tint = QColor(55, 65, 125);
        l.tintAmount = 0.5;
        l.brightness = 0.45;
        l.shadows = true;
        l.shadowLength = 0.9;
        l.shadowOpacity = 0.12;
        return l;
    }
    return {}; // light-plain
}

Result<Scene> applyLightChange(const Scene& scene, const QString& changeId, int startFrame, int frames)
{
    bool known = false;
    for (const AnimationPreset& p : lightChanges())
        known = known || p.id == changeId;
    if (!known)
        return Status::failure(QStringLiteral("Unknown light change \"%1\".").arg(changeId));
    if (frames < 1)
        return Status::failure(QStringLiteral("The light change needs at least one frame."));
    if (startFrame < 0 || startFrame + frames > anim::kMaxDurationFrames)
        return Status::failure(QStringLiteral("The light change does not fit in the timeline."));
    const Lighting from = sceneAtFrame(scene, startFrame).lighting;
    Lighting to = lightChangeTarget(changeId);
    to.shadowAngle = from.shadowAngle;
    if (!to.tint.isValid()) {
        // No light colour: fade the strength out and keep the colour.
        to.tint = from.tint.isValid() ? from.tint : QColor(Qt::white);
        to.tintAmount = 0.0;
    }
    if (!to.shadows)
        to.shadowOpacity = 0.0;
    // A quick change (lights off / on) jumps; a slow one eases.
    const Interpolation curve = frames <= 2 ? Interpolation::Step : Interpolation::EaseInOut;

    Scene out = scene;
    const int endFrame = startFrame + frames;
    for (Property p : lightingProperties()) {
        const double a = lightingValue(from, p);
        const double b = lightingValue(to, p);
        const bool isNew = out.animation.track(anim::kLightTarget, p) == nullptr;
        if (isNew && std::abs(a - b) < 1e-9)
            continue; // this value does not change
        anim::Track& track = out.animation.ensureTrack(anim::kLightTarget, p);
        if (isNew && startFrame > 0) {
            anim::Keyframe hold;
            hold.frame = 0;
            hold.value = a;
            hold.interpolation = Interpolation::Step;
            track.setKey(hold);
        }
        track.keys.removeIf([&](const anim::Keyframe& k) { return k.frame >= startFrame && k.frame <= endFrame; });
        anim::Keyframe k;
        k.frame = startFrame;
        k.value = a;
        k.interpolation = curve;
        track.setKey(k);
        k.frame = endFrame;
        k.value = b;
        track.setKey(k);
    }
    out.animation.durationFrames = std::max(out.animation.durationFrames, endFrame + 1);
    if (auto st = validateScene(out); !st.ok())
        return st;
    return out;
}

Result<Scene> applyCameraMove(const Scene& scene, const QString& moveId, int startFrame, int frames,
                              const QSizeF& videoSize)
{
    if (frames < 1)
        return Status::failure(QStringLiteral("The camera move needs at least one frame."));
    if (startFrame < 0 || startFrame + frames > anim::kMaxDurationFrames)
        return Status::failure(QStringLiteral("The camera move does not fit in the timeline."));
    const Camera from = sceneAtFrame(scene, startFrame).camera;
    const double width = cameraRect(from, videoSize).width();
    Camera to = from;
    Interpolation curve = Interpolation::EaseInOut;
    if (moveId == QLatin1String("camera-pan-left"))
        to.center.rx() -= 0.25 * width;
    else if (moveId == QLatin1String("camera-pan-right"))
        to.center.rx() += 0.25 * width;
    else if (moveId == QLatin1String("camera-zoom-in"))
        to.zoom = from.zoom * 1.4;
    else if (moveId == QLatin1String("camera-zoom-out"))
        to.zoom = from.zoom / 1.4;
    else if (moveId == QLatin1String("camera-drift")) {
        to.center.rx() += 0.08 * width;
        to.zoom = from.zoom * 1.06;
        curve = Interpolation::Linear;
    } else
        return Status::failure(QStringLiteral("Unknown camera move \"%1\".").arg(moveId));
    to.zoom = std::clamp(to.zoom, kMinCameraZoom, kMaxCameraZoom);
    to.center.setX(std::clamp(to.center.x(), -kMaxCoordinate, kMaxCoordinate));

    Scene out = scene;
    const int endFrame = startFrame + frames;
    for (Property p : {Property::CameraX, Property::CameraY, Property::CameraZoom}) {
        const double a = cameraValue(from, p);
        const double b = cameraValue(to, p);
        const bool isNew = out.animation.track(anim::kCameraTarget, p) == nullptr;
        if (isNew && a == b)
            continue; // this value does not move
        anim::Track& track = out.animation.ensureTrack(anim::kCameraTarget, p);
        if (isNew && startFrame > 0) {
            anim::Keyframe hold;
            hold.frame = 0;
            hold.value = a;
            hold.interpolation = Interpolation::Step;
            track.setKey(hold);
        }
        track.keys.removeIf([&](const anim::Keyframe& k) { return k.frame >= startFrame && k.frame <= endFrame; });
        anim::Keyframe k;
        k.frame = startFrame;
        k.value = a;
        k.interpolation = curve;
        track.setKey(k);
        k.frame = endFrame;
        k.value = b;
        track.setKey(k);
    }
    out.animation.durationFrames = std::max(out.animation.durationFrames, endFrame + 1);
    if (auto st = validateScene(out); !st.ok())
        return st;
    return out;
}

} // namespace cf::scene
