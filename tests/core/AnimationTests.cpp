#include "core/animation/Animation.h"
#include "core/character/CharacterRenderer.h"
#include "core/scene/AnimationPresets.h"
#include "core/scene/CharacterSpriteCache.h"
#include "core/scene/SceneAnimation.h"
#include "core/scene/SceneRenderer.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainter>

#include <gtest/gtest.h>

#include <cmath>

using namespace cf;
using namespace cf::scene;
using anim::Interpolation;
using anim::Keyframe;
using anim::Property;
using anim::Track;

namespace {

const QSizeF kVideo(1280, 720);

Keyframe key(int frame, double value, Interpolation i = Interpolation::Linear)
{
    Keyframe k;
    k.frame = frame;
    k.value = value;
    k.interpolation = i;
    return k;
}

struct CharacterScene {
    character::Character character = character::makeCharacter(QStringLiteral("Mia"));
    Scene scene;
    QString objectId;

    CharacterScene()
    {
        scene = makeScene(QStringLiteral("Test"), kVideo);
        SceneObject o = makeCharacterObject(character, QPointF(400, 650), kVideo.height());
        objectId = o.id;
        scene.objects << o;
    }
    SceneContext context() const
    {
        SceneContext ctx;
        ctx.videoSize = kVideo;
        ctx.characters = [this](const QString& id) { return id == character.id ? &character : nullptr; };
        return ctx;
    }
};

/// Average absolute difference per channel (0..255).
double imageDifference(const QImage& a, const QImage& b)
{
    const QImage x = a.convertToFormat(QImage::Format_ARGB32);
    const QImage y = b.convertToFormat(QImage::Format_ARGB32);
    if (x.size() != y.size())
        return 255;
    double sum = 0;
    for (int r = 0; r < x.height(); ++r) {
        const auto* p = reinterpret_cast<const QRgb*>(x.constScanLine(r));
        const auto* q = reinterpret_cast<const QRgb*>(y.constScanLine(r));
        for (int c = 0; c < x.width(); ++c) {
            sum += std::abs(qRed(p[c]) - qRed(q[c])) + std::abs(qGreen(p[c]) - qGreen(q[c])) +
                   std::abs(qBlue(p[c]) - qBlue(q[c])) + std::abs(qAlpha(p[c]) - qAlpha(q[c]));
        }
    }
    return sum / (4.0 * x.width() * x.height());
}

} // namespace

// --- Curves -----------------------------------------------------------------

TEST(Animation, CurvesStartAndEndAtTheKeys)
{
    for (Interpolation i : anim::allInterpolations()) {
        EXPECT_NEAR(anim::ease(i, 0.0), i == Interpolation::Step ? 0.0 : 0.0, 1e-9) << anim::toString(i).toStdString();
        EXPECT_NEAR(anim::ease(i, 1.0), 1.0, 1e-6) << anim::toString(i).toStdString();
    }
    EXPECT_EQ(anim::ease(Interpolation::Step, 0.99), 0.0);
    EXPECT_NEAR(anim::ease(Interpolation::Linear, 0.3), 0.3, 1e-12);
    EXPECT_NEAR(anim::ease(Interpolation::EaseIn, 0.5), 0.125, 1e-12);
    EXPECT_NEAR(anim::ease(Interpolation::EaseOut, 0.5), 0.875, 1e-12);
    EXPECT_NEAR(anim::ease(Interpolation::EaseInOut, 0.5), 0.5, 1e-12);
    EXPECT_LT(anim::ease(Interpolation::EaseInOut, 0.25), 0.25);
    EXPECT_GT(anim::ease(Interpolation::EaseInOut, 0.75), 0.75);
}

TEST(Animation, BezierMatchesKnownShapes)
{
    // Control points on the diagonal = straight line.
    for (double t : {0.1, 0.33, 0.5, 0.9})
        EXPECT_NEAR(anim::ease(Interpolation::Bezier, t, {0.3, 0.3}, {0.7, 0.7}), t, 1e-5);
    // CSS ease-in-out (0.42, 0, 0.58, 1) is symmetric around the middle.
    EXPECT_NEAR(anim::ease(Interpolation::Bezier, 0.5, {0.42, 0}, {0.58, 1}), 0.5, 1e-5);
    const double a = anim::ease(Interpolation::Bezier, 0.2, {0.42, 0}, {0.58, 1});
    const double b = anim::ease(Interpolation::Bezier, 0.8, {0.42, 0}, {0.58, 1});
    EXPECT_NEAR(a + b, 1.0, 1e-5);
    // Overshoot ("back out") goes above 1 before settling.
    double peak = 0;
    for (int i = 0; i <= 100; ++i)
        peak = std::max(peak, anim::ease(Interpolation::Bezier, i / 100.0, {0.34, 1.56}, {0.64, 1}));
    EXPECT_GT(peak, 1.05);
    // Steep control points must not break the solver.
    for (int i = 0; i <= 50; ++i) {
        const double v = anim::ease(Interpolation::Bezier, i / 50.0, {0, 1}, {1, 0});
        EXPECT_TRUE(std::isfinite(v));
    }
}

// --- Tracks -----------------------------------------------------------------

TEST(Animation, TrackValuesBetweenKeys)
{
    Track t;
    t.setKey(key(10, 100));
    t.setKey(key(0, 0));
    t.setKey(key(20, 50, Interpolation::Step));
    ASSERT_EQ(t.keys.size(), 3);
    EXPECT_EQ(t.keys.at(0).frame, 0);
    EXPECT_EQ(t.keys.at(2).frame, 20);

    EXPECT_DOUBLE_EQ(t.valueAt(-5), 0);
    EXPECT_DOUBLE_EQ(t.valueAt(5), 50);
    EXPECT_DOUBLE_EQ(t.valueAt(7.5), 75);
    EXPECT_DOUBLE_EQ(t.valueAt(10), 100);
    EXPECT_DOUBLE_EQ(t.valueAt(15), 75);
    EXPECT_DOUBLE_EQ(t.valueAt(25), 50);

    t.keys[1].interpolation = Interpolation::Step;
    EXPECT_DOUBLE_EQ(t.valueAt(19.9), 100);

    t.setKey(key(10, 40));
    EXPECT_EQ(t.keys.size(), 3);
    EXPECT_DOUBLE_EQ(t.keyAt(10)->value, 40);
    EXPECT_TRUE(t.removeKeyAt(10));
    EXPECT_FALSE(t.removeKeyAt(10));
    EXPECT_EQ(t.keyAt(10), nullptr);
}

TEST(Animation, TextTrackIsAlwaysStepped)
{
    Track t;
    t.property = Property::Expression;
    Keyframe a;
    a.frame = 0;
    a.text = QStringLiteral("happy");
    Keyframe b;
    b.frame = 12;
    b.text = QStringLiteral("sad");
    t.setKey(b);
    t.setKey(a);
    EXPECT_EQ(t.textAt(-1), QStringLiteral("happy"));
    EXPECT_EQ(t.textAt(11.9), QStringLiteral("happy"));
    EXPECT_EQ(t.textAt(12), QStringLiteral("sad"));
    EXPECT_EQ(t.textAt(500), QStringLiteral("sad"));
}

TEST(Animation, JsonRoundTripAndValidation)
{
    anim::Animation a;
    a.durationFrames = 240;
    Track& x = a.ensureTrack(QStringLiteral("obj-1"), Property::PositionX);
    x.setKey(key(0, 10));
    Keyframe bez = key(24, 500, Interpolation::Bezier);
    bez.bezierOut = QPointF(0.1, -0.4);
    bez.bezierIn = QPointF(0.6, 1.3);
    x.setKey(bez);
    Track& e = a.ensureTrack(QStringLiteral("obj-1"), Property::Expression);
    Keyframe ek;
    ek.frame = 5;
    ek.text = QStringLiteral("angry");
    ek.interpolation = Interpolation::Step;
    e.setKey(ek);
    a.ensureTrack(anim::kCameraTarget, Property::CameraZoom).setKey(key(0, 1.5));

    const QJsonObject json = a.toJson();
    auto loaded = anim::Animation::fromJson(json);
    ASSERT_TRUE(loaded.ok()) << loaded.error().toStdString();
    EXPECT_EQ(loaded.value(), a);
    EXPECT_EQ(loaded.value().keyFrames(QStringLiteral("obj-1")), (QList<int>{0, 5, 24}));

    // A property from a newer version is skipped, not an error.
    QJsonObject newer = json;
    QJsonArray tracks = newer.value(QStringLiteral("tracks")).toArray();
    tracks.append(QJsonObject{{QStringLiteral("target"), QStringLiteral("obj-1")},
                              {QStringLiteral("property"), QStringLiteral("wingFlap")},
                              {QStringLiteral("keys"), QJsonArray{}}});
    newer[QStringLiteral("tracks")] = tracks;
    auto skipped = anim::Animation::fromJson(newer);
    ASSERT_TRUE(skipped.ok());
    EXPECT_EQ(skipped.value().tracks.size(), 3);

    // Invalid data is rejected with a message.
    anim::Animation bad = a;
    bad.tracks[0].keys[1].value = std::nan("");
    EXPECT_FALSE(anim::validateAnimation(bad).ok());
    bad = a;
    bad.tracks << bad.tracks.at(0);
    EXPECT_FALSE(anim::validateAnimation(bad).ok());
    bad = a;
    bad.ensureTrack(QStringLiteral("obj-1"), Property::CameraX);
    EXPECT_FALSE(anim::validateAnimation(bad).ok());
    bad = a;
    bad.durationFrames = 0;
    EXPECT_FALSE(anim::validateAnimation(bad).ok());
    bad = a;
    std::swap(bad.tracks[0].keys[0], bad.tracks[0].keys[1]);
    EXPECT_FALSE(anim::validateAnimation(bad).ok());
}

// --- Scenes -----------------------------------------------------------------

TEST(SceneAnimation, OldSceneFilesStillOpen)
{
    CharacterScene cs;
    QJsonObject json = cs.scene.toJson();
    EXPECT_FALSE(json.contains(QStringLiteral("animation"))); // nothing to store yet
    json[QStringLiteral("formatVersion")] = 1;
    auto loaded = Scene::fromJson(json);
    ASSERT_TRUE(loaded.ok()) << loaded.error().toStdString();
    EXPECT_TRUE(loaded.value().animation.isEmpty());
    EXPECT_EQ(loaded.value().animation.durationFrames, anim::kDefaultDurationFrames);
}

TEST(SceneAnimation, AnimationIsSavedInsideTheScene)
{
    CharacterScene cs;
    cs.scene.animation.durationFrames = 300;
    Track& t = cs.scene.animation.ensureTrack(cs.objectId, Property::LeftShoulder);
    t.setKey(key(0, 0));
    t.setKey(key(30, 90));
    auto loaded = Scene::fromJsonBytes(cs.scene.toJsonBytes());
    ASSERT_TRUE(loaded.ok()) << loaded.error().toStdString();
    EXPECT_EQ(loaded.value(), cs.scene);
    // Without 3D models a scene stays at format 4, which older builds open.
    EXPECT_EQ(loaded.value().toJson().value(QStringLiteral("formatVersion")).toInt(), 4);
}

TEST(SceneAnimation, SceneAtFrameAppliesTracks)
{
    CharacterScene cs;
    Scene& s = cs.scene;
    s.animation.ensureTrack(cs.objectId, Property::PositionX).setKey(key(0, 100));
    s.animation.ensureTrack(cs.objectId, Property::PositionX).setKey(key(10, 300));
    s.animation.ensureTrack(cs.objectId, Property::RightElbow).setKey(key(0, 0));
    s.animation.ensureTrack(cs.objectId, Property::RightElbow).setKey(key(10, 60));
    s.animation.ensureTrack(cs.objectId, Property::Opacity).setKey(key(0, 7)); // clamped
    s.animation.ensureTrack(anim::kCameraTarget, Property::CameraZoom).setKey(key(0, 1));
    s.animation.ensureTrack(anim::kCameraTarget, Property::CameraZoom).setKey(key(10, 2));
    s.animation.ensureTrack(QStringLiteral("gone"), Property::PositionY).setKey(key(0, 5)); // ignored

    const Scene mid = sceneAtFrame(s, 5);
    EXPECT_DOUBLE_EQ(mid.objects.at(0).position.x(), 200);
    EXPECT_DOUBLE_EQ(mid.objects.at(0).pose.rightElbow, 30);
    EXPECT_DOUBLE_EQ(mid.objects.at(0).opacity, 1.0);
    EXPECT_DOUBLE_EQ(mid.camera.zoom, 1.5);
    EXPECT_DOUBLE_EQ(mid.objects.at(0).position.y(), s.objects.at(0).position.y()); // no track: base
    EXPECT_DOUBLE_EQ(s.objects.at(0).position.x(), 400); // base untouched
}

TEST(SceneAnimation, EditsWithoutAutoKeyChangeTheBase)
{
    CharacterScene cs;
    SceneObject edited = sceneAtFrame(cs.scene, 20).objects.at(0);
    edited.position.rx() += 50;
    edited.name = QStringLiteral("Renamed");
    const Scene out = applyObjectEdit(cs.scene, edited, 20, false);
    EXPECT_TRUE(out.animation.isEmpty());
    EXPECT_DOUBLE_EQ(out.objects.at(0).position.x(), 450);
    EXPECT_EQ(out.objects.at(0).name, QStringLiteral("Renamed"));
}

TEST(SceneAnimation, AutoKeyCreatesTracksAndKeepsEarlierFrames)
{
    CharacterScene cs;
    SceneObject edited = sceneAtFrame(cs.scene, 24).objects.at(0);
    edited.position.rx() += 200;
    edited.pose.leftShoulder = 80;
    edited.expressionId = QStringLiteral("happy");
    edited.name = QStringLiteral("Hero");
    Scene out = applyObjectEdit(cs.scene, edited, 24, true);

    EXPECT_DOUBLE_EQ(out.objects.at(0).position.x(), 400); // base unchanged
    EXPECT_EQ(out.objects.at(0).name, QStringLiteral("Hero"));
    const Track* x = out.animation.track(cs.objectId, Property::PositionX);
    ASSERT_NE(x, nullptr);
    ASSERT_EQ(x->keys.size(), 2);
    EXPECT_DOUBLE_EQ(x->keys.at(0).value, 400);
    EXPECT_DOUBLE_EQ(x->keys.at(1).value, 600);
    EXPECT_NE(out.animation.track(cs.objectId, Property::LeftShoulder), nullptr);
    EXPECT_NE(out.animation.track(cs.objectId, Property::Expression), nullptr);
    EXPECT_EQ(out.animation.track(cs.objectId, Property::PositionY), nullptr); // unchanged value

    EXPECT_DOUBLE_EQ(sceneAtFrame(out, 0).objects.at(0).position.x(), 400);
    EXPECT_DOUBLE_EQ(sceneAtFrame(out, 24).objects.at(0).position.x(), 600);
    EXPECT_EQ(sceneAtFrame(out, 0).objects.at(0).expressionId, cs.scene.objects.at(0).expressionId);
    EXPECT_EQ(sceneAtFrame(out, 24).objects.at(0).expressionId, QStringLiteral("happy"));

    // With a track, later edits set keys even with auto-key off.
    SceneObject again = sceneAtFrame(out, 12).objects.at(0);
    again.position.setX(1000);
    out = applyObjectEdit(out, again, 12, false);
    EXPECT_EQ(out.animation.track(cs.objectId, Property::PositionX)->keys.size(), 3);
    EXPECT_DOUBLE_EQ(sceneAtFrame(out, 12).objects.at(0).position.x(), 1000);
    EXPECT_TRUE(validateScene(out).ok());
}

TEST(SceneAnimation, CameraEditsAreKeyed)
{
    CharacterScene cs;
    Camera cam = sceneAtFrame(cs.scene, 48).camera;
    const double startZoom = cam.zoom;
    cam.zoom = 2.0;
    const Scene out = applyCameraEdit(cs.scene, cam, 48, true);
    EXPECT_DOUBLE_EQ(sceneAtFrame(out, 0).camera.zoom, startZoom);
    EXPECT_DOUBLE_EQ(sceneAtFrame(out, 48).camera.zoom, 2.0);
    EXPECT_EQ(out.animation.track(anim::kCameraTarget, Property::CameraX), nullptr);
}

TEST(SceneAnimation, DeleteAndDuplicateCarryTracks)
{
    CharacterScene cs;
    Track& t = cs.scene.animation.ensureTrack(cs.objectId, Property::PositionX);
    t.setKey(key(0, 400));
    t.setKey(key(10, 500));
    cs.scene.animation.ensureTrack(cs.objectId, Property::HeadTilt).setKey(key(0, 5));

    SceneObject copy = cs.scene.objects.at(0);
    copy.id = QStringLiteral("copy-1");
    copy.position.rx() += 30;
    const Scene dup = insertDuplicate(cs.scene, cs.objectId, copy);
    ASSERT_EQ(dup.objects.size(), 2);
    EXPECT_EQ(dup.objects.at(1).id, copy.id);
    EXPECT_EQ(dup.animation.tracksFor(copy.id).size(), 2);
    EXPECT_DOUBLE_EQ(sceneAtFrame(dup, 10).objects.at(1).position.x(), 530);
    EXPECT_TRUE(validateScene(dup).ok());

    const Scene removed = removeObjectAndTracks(dup, cs.objectId);
    EXPECT_EQ(removed.objects.size(), 1);
    EXPECT_TRUE(removed.animation.tracksFor(cs.objectId).isEmpty());
    EXPECT_EQ(removed.animation.tracksFor(copy.id).size(), 2);
}

// --- Bones / IK -------------------------------------------------------------

TEST(CharacterIK, HandReachesTargetInReach)
{
    const character::Character c = character::makeCharacter(QStringLiteral("Bo"));
    for (character::LimbId limb : character::kAllLimbs) {
        const character::Pose pose;
        const character::LimbPoints rest = character::limbPoints(c, pose, limb);
        const double upper = QLineF(rest.root, rest.joint).length();
        const double lower = QLineF(rest.joint, rest.end).length();
        ASSERT_GT(upper, 1);
        ASSERT_GT(lower, 1);
        // A point inside the reachable ring, off to the side.
        const QPointF dir = QPointF(0.6, 0.8);
        const QPointF target = rest.root + dir * ((upper + lower) * 0.7);
        const character::Pose solved = character::solveLimbIK(c, pose, limb, target);
        const character::LimbPoints after = character::limbPoints(c, solved, limb);
        EXPECT_LT(QLineF(after.end, target).length(), 0.5) << int(limb);
        EXPECT_NEAR(QLineF(after.root, after.joint).length(), upper, 1e-6);
        EXPECT_EQ(after.root, rest.root);
    }
}

TEST(CharacterIK, OutOfReachStretchesTowardTarget)
{
    const character::Character c = character::makeCharacter(QStringLiteral("Bo"));
    const character::Pose pose;
    const character::LimbPoints rest = character::limbPoints(c, pose, character::LimbId::RightArm);
    const QPointF far = rest.root + QPointF(1000, -1000);
    const character::Pose solved = character::solveLimbIK(c, pose, character::LimbId::RightArm, far);
    const character::LimbPoints after = character::limbPoints(c, solved, character::LimbId::RightArm);
    const QLineF toTarget = QLineF(after.root, far).unitVector();
    const QLineF toHand = QLineF(after.root, after.end).unitVector();
    const double dot = toTarget.dx() * toHand.dx() + toTarget.dy() * toHand.dy();
    EXPECT_GT(dot, std::cos(1.0 * M_PI / 180.0)); // pointing at the target within 1°
    // Other joints untouched.
    EXPECT_EQ(solved.leftShoulder, pose.leftShoulder);
    EXPECT_EQ(solved.leftHip, pose.leftHip);
}

TEST(CharacterIK, KeepsTheBendClosestToTheCurrentPose)
{
    const character::Character c = character::makeCharacter(QStringLiteral("Bo"));
    character::Pose pose;
    pose.leftKnee = -40;
    const character::LimbPoints p = character::limbPoints(c, pose, character::LimbId::LeftLeg);
    // Asking for the same ankle position must give back the same angles.
    const character::Pose solved = character::solveLimbIK(c, pose, character::LimbId::LeftLeg, p.end);
    EXPECT_NEAR(solved.leftHip, pose.leftHip, 0.01);
    EXPECT_NEAR(solved.leftKnee, pose.leftKnee, 0.01);
}

// --- Presets ----------------------------------------------------------------

TEST(AnimationPresets, EveryPresetProducesValidKeys)
{
    CharacterScene cs;
    const auto presets = animationPresets();
    EXPECT_EQ(presets.size(), 15);
    for (const AnimationPreset& p : presets) {
        // "Stand" returns to rest, so start it from a bent pose.
        cs.scene.objects[0].pose = character::Pose{};
        if (p.id == QLatin1String("stand")) {
            cs.scene.objects[0].pose.leftShoulder = 40;
            cs.scene.objects[0].pose.rightKnee = -30;
        }
        const int frames = int(std::lround(p.defaultSeconds * 24));
        auto r = applyAnimationPreset(cs.scene, cs.objectId, p.id, 10, frames, 24, &cs.character);
        ASSERT_TRUE(r.ok()) << p.id.toStdString() << ": " << r.error().toStdString();
        const Scene& s = r.value();
        EXPECT_FALSE(s.animation.tracksFor(cs.objectId).isEmpty()) << p.id.toStdString();
        EXPECT_GE(s.animation.durationFrames, 10 + frames + 1);
        // Before the preset starts nothing moves.
        const SceneObject before = sceneAtFrame(s, 5).objects.at(0);
        EXPECT_EQ(before.pose, cs.scene.objects.at(0).pose) << p.id.toStdString();
        EXPECT_EQ(before.position, cs.scene.objects.at(0).position) << p.id.toStdString();
        // Something changes during the preset.
        bool changed = false;
        for (int f = 10; f <= 10 + frames && !changed; ++f) {
            const SceneObject o = sceneAtFrame(s, f).objects.at(0);
            changed = !(o.pose == before.pose) || o.position != before.position || o.rotation != before.rotation ||
                      o.expressionId != before.expressionId;
        }
        EXPECT_TRUE(changed) << p.id.toStdString();
        // Still loads after a save.
        auto loaded = Scene::fromJsonBytes(s.toJsonBytes());
        EXPECT_TRUE(loaded.ok()) << p.id.toStdString();
    }
}

TEST(AnimationPresets, WalkMovesForwardAndCycles)
{
    CharacterScene cs;
    auto r = applyAnimationPreset(cs.scene, cs.objectId, QStringLiteral("walk"), 0, 72, 24, &cs.character);
    ASSERT_TRUE(r.ok());
    const double x0 = sceneAtFrame(r.value(), 0).objects.at(0).position.x();
    const double x1 = sceneAtFrame(r.value(), 72).objects.at(0).position.x();
    EXPECT_GT(x1 - x0, 100);
    const Track* hip = r.value().animation.track(cs.objectId, Property::LeftHip);
    ASSERT_NE(hip, nullptr);
    EXPECT_GE(hip->keys.size(), 3 * 4); // a key per phase for 3 steps
    EXPECT_DOUBLE_EQ(hip->valueAt(72), 0); // ends back at rest

    cs.scene.objects[0].flipped = true;
    auto back = applyAnimationPreset(cs.scene, cs.objectId, QStringLiteral("walk"), 0, 72, 24, &cs.character);
    ASSERT_TRUE(back.ok());
    EXPECT_LT(sceneAtFrame(back.value(), 72).objects.at(0).position.x(), x0);
}

TEST(AnimationPresets, SitKeepsFeetOnTheGround)
{
    CharacterScene cs;
    auto r = applyAnimationPreset(cs.scene, cs.objectId, QStringLiteral("sit"), 0, 24, 24, &cs.character);
    ASSERT_TRUE(r.ok());
    const character::Pose sat = sceneAtFrame(r.value(), 24).objects.at(0).pose;
    EXPECT_GT(sat.bodyOffset.y(), 40); // body went down
    for (character::LimbId leg : {character::LimbId::LeftLeg, character::LimbId::RightLeg}) {
        const QPointF rest = character::limbPoints(cs.character, {}, leg).end;
        const QPointF now = character::limbPoints(cs.character, sat, leg).end;
        EXPECT_LT(QLineF(rest, now).length(), 1.0) << int(leg);
    }
}

TEST(AnimationPresets, TalkFlapsTheMouthAndPresetsChain)
{
    CharacterScene cs;
    auto talk = applyAnimationPreset(cs.scene, cs.objectId, QStringLiteral("talk"), 0, 48, 24, &cs.character);
    ASSERT_TRUE(talk.ok());
    const Track* mouth = talk.value().animation.track(cs.objectId, Property::MouthOpen);
    ASSERT_NE(mouth, nullptr);
    int opens = 0;
    for (const Keyframe& k : mouth->keys) {
        EXPECT_EQ(k.interpolation, Interpolation::Step);
        opens += k.value > 0.5 ? 1 : 0;
    }
    EXPECT_GE(opens, 5);
    EXPECT_EQ(mouth->valueAt(48), 0.0);

    // A wave after the talk keeps the talk's keys before frame 48.
    auto wave = applyAnimationPreset(talk.value(), cs.objectId, QStringLiteral("wave"), 48, 48, 24, &cs.character);
    ASSERT_TRUE(wave.ok());
    EXPECT_EQ(wave.value().animation.track(cs.objectId, Property::MouthOpen)->keys, mouth->keys);
    EXPECT_GT(sceneAtFrame(wave.value(), 60).objects.at(0).pose.rightShoulder, 90);
}

TEST(AnimationPresets, RejectsBadInput)
{
    CharacterScene cs;
    EXPECT_FALSE(applyAnimationPreset(cs.scene, QStringLiteral("nope"), QStringLiteral("walk"), 0, 24, 24, nullptr).ok());
    EXPECT_FALSE(applyAnimationPreset(cs.scene, cs.objectId, QStringLiteral("fly"), 0, 24, 24, nullptr).ok());
    EXPECT_FALSE(applyAnimationPreset(cs.scene, cs.objectId, QStringLiteral("walk"), 0, 0, 24, nullptr).ok());
    SceneObject shape = makeShapeObject(ShapeType::Rectangle, QStringLiteral("Box"), QRectF(0, 0, 10, 10),
                                        Qt::red, QColor());
    cs.scene.objects << shape;
    EXPECT_FALSE(applyAnimationPreset(cs.scene, shape.id, QStringLiteral("walk"), 0, 24, 24, nullptr).ok());
    // Without the character design the preset still works (no IK).
    EXPECT_TRUE(applyAnimationPreset(cs.scene, cs.objectId, QStringLiteral("jump"), 0, 24, 24, nullptr).ok());
}

// --- Sprite cache -----------------------------------------------------------

TEST(CharacterSpriteCache, CachedDrawingLooksTheSame)
{
    CharacterScene cs;
    cs.scene.objects[0].pose.leftShoulder = 120;
    cs.scene.objects[0].pose.rightKnee = -60;
    cs.scene.objects[0].rotation = 15;
    SceneContext direct = cs.context();
    CharacterSpriteCache cache;
    SceneContext cached = cs.context();
    cached.sprites = &cache;

    const QImage expected = renderCameraFrame(cs.scene, direct, QSize(640, 360));
    const QImage first = renderCameraFrame(cs.scene, cached, QSize(640, 360));
    EXPECT_EQ(cache.count(), 0); // first time: drawn directly
    EXPECT_EQ(first, expected);
    const QImage second = renderCameraFrame(cs.scene, cached, QSize(640, 360));
    EXPECT_EQ(cache.count(), 1);
    const QImage third = renderCameraFrame(cs.scene, cached, QSize(640, 360));
    EXPECT_EQ(cache.hits(), 1);
    EXPECT_LT(imageDifference(second, expected), 1.5);
    EXPECT_LT(imageDifference(third, expected), 1.5);

    // A pose change is a new key.
    cs.scene.objects[0].pose.leftShoulder = 10;
    const QImage changed = renderCameraFrame(cs.scene, cached, QSize(640, 360));
    EXPECT_EQ(changed, renderCameraFrame(cs.scene, direct, QSize(640, 360)));
}

TEST(CharacterSpriteCache, BusySceneIsMuchFaster)
{
    CharacterScene cs;
    for (int i = 1; i < 20; ++i) {
        SceneObject o = makeCharacterObject(cs.character, QPointF(60 + i * 60, 400 + (i % 4) * 80), kVideo.height());
        o.pose.leftShoulder = i * 7;
        cs.scene.objects << o;
    }
    SceneContext direct = cs.context();
    CharacterSpriteCache cache(64ll * 1024 * 1024);
    SceneContext cached = cs.context();
    cached.sprites = &cache;

    auto timeFrames = [&](const SceneContext& ctx) {
        renderCameraFrame(cs.scene, ctx, QSize(1280, 720));
        renderCameraFrame(cs.scene, ctx, QSize(1280, 720));
        QElapsedTimer t;
        t.start();
        for (int i = 0; i < 10; ++i)
            renderCameraFrame(cs.scene, ctx, QSize(1280, 720));
        return t.nsecsElapsed() / 1e7; // ms per frame
    };
    const double directMs = timeFrames(direct);
    const double cachedMs = timeFrames(cached);
    std::printf("20 characters: direct %.1f ms, cached %.1f ms per frame, cache %.1f MB\n", directMs, cachedMs,
                cache.bytes() / 1048576.0);
    EXPECT_EQ(cache.count(), 20);
    EXPECT_LT(cachedMs, directMs * 0.6);
    EXPECT_LT(cache.bytes(), 64ll * 1024 * 1024);
}

TEST(CharacterSpriteCache, StaysWithinItsMemoryLimit)
{
    CharacterScene cs;
    CharacterSpriteCache cache(2ll * 1024 * 1024);
    SceneContext cached = cs.context();
    cached.sprites = &cache;
    for (int i = 0; i < 40; ++i) {
        cs.scene.objects[0].pose.headTilt = i;
        renderCameraFrame(cs.scene, cached, QSize(640, 360));
        renderCameraFrame(cs.scene, cached, QSize(640, 360));
    }
    EXPECT_LE(cache.bytes(), 2ll * 1024 * 1024);
    EXPECT_GT(cache.count(), 0);
    cache.clear();
    EXPECT_EQ(cache.count(), 0);
    EXPECT_EQ(cache.bytes(), 0);
}
