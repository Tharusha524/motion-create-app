// Fixable limits, step 1: the light changes during a scene (TD-035).

#include "core/animation/Animation.h"
#include "core/character/Character.h"
#include "core/scene/AnimationPresets.h"
#include "core/scene/Lighting.h"
#include "core/scene/Scene.h"
#include "core/scene/SceneAnimation.h"
#include "core/scene/SceneRenderer.h"
#include "core/scene/SceneTemplates.h"
#include "core/story/Story.h"
#include "core/story/StoryBuilder.h"
#include "core/story/StoryParser.h"

#include <QDir>
#include <QJsonArray>
#include <QPainter>

#include <gtest/gtest.h>

using namespace cf;
using namespace cf::scene;
using anim::Property;

namespace {

QString s(const char* text) { return QString::fromUtf8(text); }

const QSizeF kVideo(1280, 720);

Scene parkAt(const QString& light)
{
    Scene sc = makeSceneFromTemplate(QStringLiteral("park"), QStringLiteral("Park"), kVideo);
    const double angle = sc.lighting.shadowAngle;
    sc.lighting = lightingPreset(light);
    sc.lighting.shadowAngle = angle;
    sc.animation.durationFrames = 120;
    return sc;
}

QString presetAt(const Scene& sc, double frame) { return matchingLightingPreset(sceneAtFrame(sc, frame).lighting); }

double brightness(const QImage& img)
{
    double sum = 0;
    for (int y = 0; y < img.height(); y += 4)
        for (int x = 0; x < img.width(); x += 4) {
            const QColor c = img.pixelColor(x, y);
            sum += 0.299 * c.red() + 0.587 * c.green() + 0.114 * c.blue();
        }
    return sum / ((img.width() / 4.0) * (img.height() / 4.0));
}

const SceneObject* named(const Scene& sc, const QString& name)
{
    for (const SceneObject& o : sc.objects) {
        if (o.name == name)
            return &o;
    }
    return nullptr;
}

} // namespace

TEST(LightChange, LightValuesAreAnimatable)
{
    // Eight light values, on the "light" target only.
    EXPECT_EQ(lightingProperties().size(), 8);
    for (Property p : lightingProperties()) {
        EXPECT_TRUE(anim::isLightProperty(p));
        EXPECT_EQ(anim::propertyFromString(anim::toString(p)), p) << anim::toString(p).toStdString();
    }
    EXPECT_FALSE(anim::isLightProperty(Property::CameraZoom));
    EXPECT_TRUE(isSceneTarget(anim::kLightTarget));
    EXPECT_TRUE(isSceneTarget(anim::kCameraTarget));

    anim::Animation a;
    a.ensureTrack(anim::kLightTarget, Property::LightBrightness).setKey({0, 1.0});
    EXPECT_TRUE(anim::validateAnimation(a).ok());
    anim::Animation wrong;
    wrong.ensureTrack(s("object-1"), Property::LightBrightness).setKey({0, 1.0});
    EXPECT_FALSE(anim::validateAnimation(wrong).ok());
    anim::Animation wrong2;
    wrong2.ensureTrack(anim::kLightTarget, Property::CameraX).setKey({0, 1.0});
    EXPECT_FALSE(anim::validateAnimation(wrong2).ok());

    // No light colour reads as white; setting one channel starts from white.
    Lighting l;
    EXPECT_EQ(lightingValue(l, Property::LightRed), 255);
    EXPECT_EQ(lightingValue(l, Property::ShadowOpacity), 0.0) << "no shadows = darkness 0";
    setLightingValue(l, Property::LightBlue, 100);
    EXPECT_EQ(l.tint, QColor(255, 255, 100));
    setLightingValue(l, Property::ShadowOpacity, 0.4);
    EXPECT_TRUE(l.shadows);
    setLightingValue(l, Property::ShadowOpacity, 0.0);
    EXPECT_FALSE(l.shadows);
    setLightingValue(l, Property::LightBrightness, 99);
    EXPECT_DOUBLE_EQ(l.brightness, kMaxBrightness);
    // Objects cannot take light values.
    const SceneObject shape = makeShapeObject(ShapeType::Rectangle, s("Box"), QRectF(0, 0, 10, 10), Qt::red);
    for (Property p : animatableProperties(shape))
        EXPECT_FALSE(anim::isLightProperty(p));
}

TEST(LightChange, SunsetNightAndLightsOff)
{
    Scene sc = parkAt(s("day"));
    auto r = applyLightChange(sc, s("light-sunset"), 24, 48);
    ASSERT_TRUE(r.ok()) << r.error().toStdString();
    Scene sunset = r.value();
    EXPECT_EQ(presetAt(sunset, 0), s("day")) << "before the change nothing moves";
    EXPECT_EQ(presetAt(sunset, 24), s("day"));
    EXPECT_EQ(presetAt(sunset, 72), s("evening"));
    EXPECT_EQ(presetAt(sunset, 110), s("evening"));
    const Lighting middle = sceneAtFrame(sunset, 48).lighting;
    EXPECT_GT(middle.tintAmount, lightingPreset(s("day")).tintAmount);
    EXPECT_LT(middle.tintAmount, lightingPreset(s("evening")).tintAmount);
    EXPECT_DOUBLE_EQ(sceneAtFrame(sunset, 72).lighting.shadowAngle, sc.lighting.shadowAngle) << "the sun's side is kept";

    // Night falls after the sunset: one change follows the other.
    r = applyLightChange(sunset, s("light-night"), 80, 30);
    ASSERT_TRUE(r.ok());
    const Scene night = r.value();
    EXPECT_EQ(presetAt(night, 72), s("evening"));
    EXPECT_EQ(presetAt(night, 110), s("night"));

    // The picture gets darker.
    SceneContext ctx;
    ctx.videoSize = kVideo;
    const double day = brightness(renderCameraFrame(sceneAtFrame(night, 0), ctx, QSize(320, 180)));
    const double dusk = brightness(renderCameraFrame(sceneAtFrame(night, 72), ctx, QSize(320, 180)));
    const double dark = brightness(renderCameraFrame(sceneAtFrame(night, 110), ctx, QSize(320, 180)));
    EXPECT_GT(day, dusk);
    EXPECT_GT(dusk, dark + 10);

    // Lights off is a switch: one frame it is on, the next it is off.
    Scene room = parkAt(s("indoor"));
    r = applyLightChange(room, s("light-off"), 40, 1);
    ASSERT_TRUE(r.ok());
    EXPECT_EQ(presetAt(r.value(), 40), s("indoor"));
    EXPECT_LT(sceneAtFrame(r.value(), 41).lighting.brightness, 0.5);
    r = applyLightChange(r.value(), s("light-on"), 80, 1);
    ASSERT_TRUE(r.ok());
    EXPECT_LT(sceneAtFrame(r.value(), 80).lighting.brightness, 0.5);
    EXPECT_EQ(presetAt(r.value(), 81), s("indoor"));

    // Back to plain: no colour, no shadows (nothing drawn for them).
    r = applyLightChange(sc, s("light-plain"), 0, 24);
    ASSERT_TRUE(r.ok());
    EXPECT_TRUE(sceneAtFrame(r.value(), 24).lighting.isNeutral());

    // Bad input.
    EXPECT_FALSE(applyLightChange(sc, s("light-disco"), 0, 10).ok());
    EXPECT_FALSE(applyLightChange(sc, s("light-sunset"), 0, 0).ok());
    EXPECT_FALSE(applyLightChange(sc, s("light-sunset"), -5, 10).ok());
    for (const AnimationPreset& p : lightChanges()) {
        EXPECT_TRUE(isLightChange(p.id));
        EXPECT_TRUE(applyLightChange(sc, p.id, 10, 20).ok()) << p.id.toStdString();
    }
}

TEST(LightChange, SavedWithTheScene)
{
    auto r = applyLightChange(parkAt(s("day")), s("light-sunset"), 12, 36);
    ASSERT_TRUE(r.ok());
    const Scene before = r.value();
    auto back = Scene::fromJson(before.toJson());
    ASSERT_TRUE(back.ok()) << back.error().toStdString();
    EXPECT_EQ(back.value().animation, before.animation);
    EXPECT_EQ(presetAt(back.value(), 48), s("evening"));
    EXPECT_EQ(before.toJson().value(QStringLiteral("formatVersion")).toInt(), 4)
        << "older versions still open the scene (they ignore the light keys)";

    // An older version drops what it does not know and keeps the rest.
    QJsonObject json = before.toJson();
    QJsonObject animation = json.value(QStringLiteral("animation")).toObject();
    QJsonArray tracks = animation.value(QStringLiteral("tracks")).toArray();
    tracks.append(QJsonObject{{QStringLiteral("target"), anim::kLightTarget},
                              {QStringLiteral("property"), s("lightFromTheFuture")},
                              {QStringLiteral("keys"), QJsonArray{}}});
    animation[QStringLiteral("tracks")] = tracks;
    json[QStringLiteral("animation")] = animation;
    auto future = Scene::fromJson(json);
    ASSERT_TRUE(future.ok());
    EXPECT_EQ(future.value().animation, before.animation);
}

TEST(LightChange, EditingTheLightAtAFrame)
{
    // Without light keys an edit changes the scene's light, and presets
    // still match afterwards.
    const Scene plain = parkAt(s("none"));
    Scene edited = applyLightingEdit(plain, lightingPreset(s("night")), 0, false);
    EXPECT_TRUE(edited.animation.tracksFor(anim::kLightTarget).isEmpty());
    EXPECT_EQ(matchingLightingPreset(edited.lighting), s("night"));
    edited = applyLightingEdit(edited, lightingPreset(s("none")), 0, false);
    EXPECT_EQ(matchingLightingPreset(edited.lighting), s("none"));
    EXPECT_FALSE(edited.lighting.tint.isValid()) << "no colour stays no colour";

    // With keys: the value is keyed at the frame and later frames follow.
    auto r = applyLightChange(parkAt(s("day")), s("light-sunset"), 24, 48);
    ASSERT_TRUE(r.ok());
    Lighting brighter = sceneAtFrame(r.value(), 0).lighting;
    brighter.brightness = 1.3;
    const Scene keyed = applyLightingEdit(r.value(), brighter, 0, false);
    EXPECT_DOUBLE_EQ(sceneAtFrame(keyed, 0).lighting.brightness, 1.3);
    EXPECT_EQ(presetAt(keyed, 72), s("evening")) << "the sunset is unchanged";
    // Auto-key makes a track for a value that had none.
    Lighting angled = sceneAtFrame(keyed, 60).lighting;
    angled.shadowAngle = -40;
    const Scene autoKeyed = applyLightingEdit(keyed, angled, 60, true);
    ASSERT_NE(autoKeyed.animation.track(anim::kLightTarget, Property::ShadowAngle), nullptr);
    EXPECT_DOUBLE_EQ(sceneAtFrame(autoKeyed, 60).lighting.shadowAngle, -40);
    EXPECT_DOUBLE_EQ(sceneAtFrame(autoKeyed, 0).lighting.shadowAngle, keyed.lighting.shadowAngle);

    // Deleting the last key keeps its value as the scene's light.
    Scene deleted = autoKeyed;
    anim::Track* t = deleted.animation.track(anim::kLightTarget, Property::ShadowAngle);
    const anim::Keyframe last = t->keys.last();
    setBaseValue(deleted, anim::kLightTarget, Property::ShadowAngle, last);
    EXPECT_DOUBLE_EQ(deleted.lighting.shadowAngle, -40);
}

TEST(LightChange, StorySentencesChangeTheLight)
{
    using namespace cf::story;
    EXPECT_EQ(lightChangeForText(s("The sun sets.")), s("light-sunset"));
    EXPECT_EQ(lightChangeForText(s("Slowly the sun went down behind the hills.")), s("light-sunset"));
    EXPECT_EQ(lightChangeForText(s("Night falls.")), s("light-night"));
    EXPECT_EQ(lightChangeForText(s("It gets dark.")), s("light-night"));
    EXPECT_EQ(lightChangeForText(s("The sun rises over the sea.")), s("light-sunrise"));
    EXPECT_EQ(lightChangeForText(s("Dawn breaks.")), s("light-sunrise"));
    EXPECT_EQ(lightChangeForText(s("The sun comes out.")), s("light-day"));
    EXPECT_EQ(lightChangeForText(s("Mia turns off the light.")), s("light-off"));
    EXPECT_EQ(lightChangeForText(s("Leo switched the lights off.")), s("light-off"));
    EXPECT_EQ(lightChangeForText(s("Suddenly the lights go out!")), s("light-off"));
    EXPECT_EQ(lightChangeForText(s("Grandma turns on the lamp.")), s("light-on"));
    EXPECT_EQ(lightChangeForText(s("The lights came back.")), s("light-on"));
    EXPECT_EQ(lightChangeForText(s("Leo turns around.")), QString());
    EXPECT_EQ(lightChangeForText(s("Mia walks to the lamp.")), QString());
    EXPECT_EQ(lightChangeForText(s("The park at night.")), QString());
    EXPECT_EQ(lightChangeForText(s("Mia sets the table.")), QString());

    const ParseResult r = parseStory(s("Scene 1: The park\n"
                                       "Mia and Leo play on the grass.\n"
                                       "The sun sets.\n"
                                       "Night falls.\n"
                                       "Mia: Time to go home!\n\n"
                                       "Scene 2: At home\n"
                                       "Leo sits on the sofa.\n"
                                       "Mia turns off the light.\n"
                                       "Leo turns around.\n"));
    ASSERT_EQ(r.board.scenes.size(), 2);
    const StoryScene& park = r.board.scenes.at(0);
    EXPECT_EQ(park.setting, s("park")) << "\"Night falls\" does not pick the night background";
    EXPECT_TRUE(park.light.isEmpty()) << "the scene starts in its own (day) light";
    QStringList changes;
    for (const StoryBeat& b : park.beats) {
        if (!b.light.isEmpty()) {
            changes << b.light;
            EXPECT_EQ(b.kind, BeatKind::Narration);
            EXPECT_GE(b.seconds, 3.0);
        }
    }
    EXPECT_EQ(changes, (QStringList{s("light-sunset"), s("light-night")}));
    const StoryScene& home = r.board.scenes.at(1);
    const StoryBeat* off = nullptr;
    const StoryBeat* turn = nullptr;
    for (const StoryBeat& b : home.beats) {
        if (b.light == s("light-off"))
            off = &b;
        if (b.motion == s("turn"))
            turn = &b;
    }
    ASSERT_NE(off, nullptr);
    EXPECT_EQ(off->kind, BeatKind::Action);
    EXPECT_EQ(off->character, s("Mia"));
    EXPECT_TRUE(off->motion.isEmpty()) << "\"turns off\" is not a turn round";
    EXPECT_TRUE(off->note.isEmpty());
    ASSERT_NE(turn, nullptr) << "\"turns around\" still turns";

    // Saved with the story.
    StoryDocument doc{s("text"), r.board, {}, {}};
    auto back = StoryDocument::fromJson(doc.toJson());
    ASSERT_TRUE(back.ok());
    EXPECT_EQ(back.value().board, r.board);
    StoryDocument bad = doc;
    bad.board.scenes[0].beats[0].light = s("light-disco");
    EXPECT_FALSE(validateStory(bad).ok());

    // Built: the park scene gets darker and the sun goes down and away.
    BuildContext ctx;
    ctx.videoSize = kVideo;
    ctx.fps = 24;
    auto plan = planBuild(r.board, ctx);
    ASSERT_TRUE(plan.ok()) << plan.error().toStdString();
    const Scene& built = plan.value().newScenes.at(0);
    ASSERT_FALSE(built.animation.tracksFor(anim::kLightTarget).isEmpty());
    const int end = built.animation.durationFrames - 1;
    EXPECT_EQ(presetAt(built, 0), s("day"));
    EXPECT_EQ(presetAt(built, end), s("night"));
    const SceneObject* sun = named(built, s("Sun"));
    ASSERT_NE(sun, nullptr);
    const SceneObject* sunLater = named(sceneAtFrame(built, end), s("Sun"));
    EXPECT_GT(sunLater->position.y(), sun->position.y() + 100) << "the sun sets";
    EXPECT_LT(sunLater->opacity, 0.01) << "and is gone at night";
    // The room goes dark in the middle of Mia's moment.
    const Scene& room = plan.value().newScenes.at(1);
    const Lighting startLight = sceneAtFrame(room, 0).lighting;
    EXPECT_LT(sceneAtFrame(room, room.animation.durationFrames - 1).lighting.brightness, startLight.brightness - 0.3);

    if (const QString dir = qEnvironmentVariable("CF_SCREENSHOT_DIR"); !dir.isEmpty()) {
        QDir().mkpath(dir);
        SceneContext sctx;
        sctx.videoSize = kVideo;
        QImage sheet(960, 180, QImage::Format_ARGB32_Premultiplied);
        QPainter p(&sheet);
        for (int i = 0; i < 3; ++i) {
            const double f = end * (i == 0 ? 0.0 : i == 1 ? 0.55 : 1.0);
            p.drawImage(i * 320, 0, renderCameraFrame(sceneToDraw(built, f), sctx, QSize(320, 180)));
        }
        p.end();
        sheet.save(dir + QStringLiteral("/light-change-sunset-night.png"));
    }
}
