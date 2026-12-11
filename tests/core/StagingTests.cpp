// Phase 8: smarter scene building — time of day, staging, walking to things
// and the story camera (TD-031).

#include "core/scene/Lighting.h"
#include "core/scene/SceneRenderer.h"
#include "core/scene/Scene.h"
#include "core/scene/SceneAnimation.h"
#include "core/story/StoryBuilder.h"
#include "core/story/StoryParser.h"

#include <QDir>
#include <QPainter>

#include <gtest/gtest.h>

using namespace cf;
using namespace cf::story;

namespace {

QString s(const char* text) { return QString::fromUtf8(text); }

const QSizeF kVideo(1280, 720);

BuildContext context()
{
    BuildContext ctx;
    ctx.videoSize = kVideo;
    ctx.fps = 24;
    return ctx;
}

/// Builds the story and returns its scenes.
QList<scene::Scene> build(const QString& text)
{
    const ParseResult r = parseStory(text);
    auto plan = planBuild(r.board, context());
    EXPECT_TRUE(plan.ok()) << (plan.ok() ? std::string() : plan.error().toStdString());
    return plan.ok() ? plan.value().newScenes : QList<scene::Scene>{};
}

const scene::SceneObject* named(const scene::Scene& sc, const QString& name)
{
    for (const scene::SceneObject& o : sc.objects) {
        if (o.name == name)
            return &o;
    }
    return nullptr;
}

int lineStart(const scene::Scene& sc, const QString& speaker)
{
    for (const audio::AudioTrack& t : sc.audio.tracks)
        for (const audio::AudioClip& c : t.clips)
            if (c.speaker == speaker)
                return c.startFrame;
    return -1;
}

} // namespace

TEST(Staging, TimeOfDayFromTheWords)
{
    EXPECT_EQ(lightForText(s("The park at sunset")), s("evening"));
    EXPECT_EQ(lightForText(s("Early in the morning, until the night")), s("morning"));
    EXPECT_EQ(lightForText(s("INT. KITCHEN - NIGHT")), s("night"));
    EXPECT_EQ(lightForText(s("A sunny afternoon")), s("day"));
    EXPECT_TRUE(lightForText(s("Mia runs to Leo.")).isEmpty());

    const ParseResult r = parseStory(s("Scene 1: The park at sunset\nMia waves.\n\n"
                                       "Scene 2: Breakfast\nSetting: beach\nLeo jumps.\n\n"
                                       "Scene 3: Night at home\nMia sleeps.\n\n"
                                       "Scene 4: The moon\nLeo waves.\n"));
    ASSERT_EQ(r.board.scenes.size(), 4);
    EXPECT_EQ(r.board.scenes.at(0).setting, s("park"));
    EXPECT_EQ(r.board.scenes.at(0).light, s("evening"));
    EXPECT_EQ(r.board.scenes.at(1).setting, s("beach"));
    EXPECT_EQ(r.board.scenes.at(1).light, s("morning"));
    EXPECT_EQ(r.board.scenes.at(2).setting, s("room"));
    EXPECT_EQ(r.board.scenes.at(2).light, s("night")); // a room at night
    EXPECT_EQ(r.board.scenes.at(3).setting, s("night"));
    EXPECT_TRUE(r.board.scenes.at(3).light.isEmpty()); // already a night background

    // Saved with the storyboard and checked.
    StoryDocument doc;
    doc.board = r.board;
    doc.board.scenes[0].stillCamera = true;
    auto back = StoryDocument::fromJson(doc.toJson());
    ASSERT_TRUE(back.ok());
    EXPECT_EQ(back.value(), doc);
    EXPECT_TRUE(validateStory(doc).ok());
    doc.board.scenes[0].light = s("disco");
    EXPECT_FALSE(validateStory(doc).ok());
    EXPECT_EQ(storyLights(), (QStringList{s("day"), s("morning"), s("evening"), s("night"), s("indoor")}));
}

TEST(Staging, StoryLightChangesTheBackground)
{
    ParseResult r = parseStory(s("Scene 1: The park at sunset\nMia waves.\n\n"
                                 "Scene 2: The park\nMia waves.\n\n"
                                 "Scene 3: The park\nMia waves.\n"));
    ASSERT_EQ(r.board.scenes.size(), 3);
    r.board.scenes[1].light = s("night"); // chosen in the Story Studio
    auto plan = planBuild(r.board, context());
    ASSERT_TRUE(plan.ok());
    const QList<scene::Scene> scenes = plan.value().newScenes;
    ASSERT_EQ(scenes.size(), 3);
    const scene::Scene& evening = scenes.at(0);
    EXPECT_EQ(scene::matchingLightingPreset(evening.lighting), s("evening"));
    EXPECT_DOUBLE_EQ(evening.lighting.shadowAngle, scenes.at(2).lighting.shadowAngle); // the sun's side is kept
    EXPECT_GT(named(evening, s("Sun"))->position.y(), named(scenes.at(2), s("Sun"))->position.y() + 100);
    EXPECT_EQ(scene::matchingLightingPreset(scenes.at(1).lighting), s("night"));
    EXPECT_FALSE(named(scenes.at(1), s("Sun"))->visible);
    EXPECT_EQ(scene::matchingLightingPreset(scenes.at(2).lighting), s("day"));
}

TEST(Staging, ConversationsStandCloserThanWalks)
{
    const QList<scene::Scene> scenes = build(s("Scene 1: Talk\nMia: Hello!\nLeo: Hi!\n\n"
                                               "Scene 2: Walk\nMia walks.\nLeo: Wait!\n"));
    ASSERT_EQ(scenes.size(), 2);
    auto gapOf = [](const scene::Scene& sc) {
        return std::abs(named(sc, s("Mia"))->position.x() - named(sc, s("Leo"))->position.x());
    };
    EXPECT_LT(gapOf(scenes.at(0)), kVideo.width() * 0.3);
    EXPECT_NEAR(gapOf(scenes.at(1)), kVideo.width() / 3, 1.0);
    // Still centred and facing each other.
    const double middle = (named(scenes.at(0), s("Mia"))->position.x() + named(scenes.at(0), s("Leo"))->position.x()) / 2;
    EXPECT_NEAR(middle, kVideo.width() / 2, 1.0);
    EXPECT_FALSE(named(scenes.at(0), s("Mia"))->flipped);
    EXPECT_TRUE(named(scenes.at(0), s("Leo"))->flipped);
}

TEST(Staging, WalkingToSomethingEndsThere)
{
    // Mia stands on the left facing right; the bench is on the right.
    const QList<scene::Scene> scenes = build(s("Scene 1: Park\nCharacters: Mia, Leo\nMia walks to the bench.\n\n"
                                               "Scene 2: Park\nCharacters: Mia, Leo\nMia walks.\n\n"
                                               "Scene 3: Park\nMia waves. Leo waves.\nLeo walks to the bench.\n"));
    ASSERT_EQ(scenes.size(), 3);
    const scene::Scene& to = scenes.at(0);
    const scene::SceneObject* mia = named(to, s("Mia"));
    const double bench = named(to, s("Bench"))->position.x();
    const anim::Track* x = to.animation.track(mia->id, anim::Property::PositionX);
    ASSERT_NE(x, nullptr);
    EXPECT_NEAR(x->keys.last().value, bench, 2.0); // a seat: she stops on it
    // Without a target the walk is the usual length.
    const scene::Scene& plain = scenes.at(1);
    const double plainEnd =
        plain.animation.track(named(plain, s("Mia"))->id, anim::Property::PositionX)->keys.last().value;
    EXPECT_GT(std::abs(plainEnd - bench), 20);
    // Leo faces left, away from the bench: he does not turn round for it.
    const scene::Scene& away = scenes.at(2);
    const scene::SceneObject* leo = named(away, s("Leo"));
    const anim::Track* lx = away.animation.track(leo->id, anim::Property::PositionX);
    ASSERT_NE(lx, nullptr);
    EXPECT_LT(lx->keys.last().value, leo->position.x());
}

TEST(Staging, TheCameraMovesWithTheStory)
{
    const QString text = s("Scene 1: Park\nMia: Have you seen my kite?\nLeo: No, I have not.\nMia runs.\n");
    const QList<scene::Scene> scenes = build(text);
    ASSERT_EQ(scenes.size(), 1);
    const scene::Scene& sc = scenes.first();
    const anim::Track* zoom = sc.animation.track(anim::kCameraTarget, anim::Property::CameraZoom);
    const anim::Track* cx = sc.animation.track(anim::kCameraTarget, anim::Property::CameraX);
    ASSERT_NE(zoom, nullptr);
    ASSERT_NE(cx, nullptr);
    // Frame 0 is the wide shot (and the parallax rest camera).
    EXPECT_EQ(scene::sceneAtFrame(sc, 0).camera, sc.camera);
    const int mia = lineStart(sc, s("Mia"));
    const int leo = lineStart(sc, s("Leo"));
    ASSERT_GT(leo, mia);
    // While Mia speaks the camera is closer and a little toward her (left);
    // while Leo speaks a little toward him (right).
    const scene::Camera onMia = scene::sceneAtFrame(sc, mia + 20).camera;
    const scene::Camera onLeo = scene::sceneAtFrame(sc, leo + 20).camera;
    EXPECT_NEAR(onMia.zoom, sc.camera.zoom * 1.12, 1e-9);
    EXPECT_LT(onMia.center.x(), sc.camera.center.x());
    EXPECT_GT(onLeo.center.x(), sc.camera.center.x());
    // Running: back to wide by the end.
    const scene::Camera end = scene::sceneAtFrame(sc, sc.animation.durationFrames - 1).camera;
    EXPECT_EQ(end, sc.camera);
    // Both stay in the picture all the time.
    for (int f = 0; f < sc.animation.durationFrames; f += 4) {
        const scene::Scene at = scene::sceneToDraw(sc, f);
        const QRectF view = scene::cameraRect(at.camera, kVideo);
        for (const QString& who : {s("Mia"), s("Leo")}) {
            const double feet = named(at, who)->position.x();
            EXPECT_GT(feet, view.left() + 40) << who.toStdString() << " frame " << f;
            EXPECT_LT(feet, view.right() - 40) << who.toStdString() << " frame " << f;
        }
    }

    // "Keep the camera still".
    ParseResult r = parseStory(text);
    r.board.scenes[0].stillCamera = true;
    auto plan = planBuild(r.board, context());
    ASSERT_TRUE(plan.ok());
    EXPECT_EQ(plan.value().newScenes.first().animation.track(anim::kCameraTarget, anim::Property::CameraZoom),
              nullptr);
    // A single character doing quiet things: nothing to follow.
    const QList<scene::Scene> quiet = build(s("Scene 1: Room\nMia waves.\n"));
    EXPECT_EQ(quiet.first().animation.track(anim::kCameraTarget, anim::Property::CameraX), nullptr);
}

TEST(Staging, ExampleStoryPictures)
{
    const ParseResult r = parseStory(exampleStory());
    auto plan = planBuild(r.board, context());
    ASSERT_TRUE(plan.ok());
    const BuildPlan& p = plan.value();
    scene::SceneContext ctx;
    ctx.videoSize = kVideo;
    ctx.characters = [&p](const QString& id) -> const character::Character* {
        for (const character::Character& c : p.newCharacters)
            if (c.id == id)
                return &c;
        return nullptr;
    };
    // Scene 3 is "Night at home": a room lit for the night.
    EXPECT_EQ(scene::matchingLightingPreset(p.newScenes.at(2).lighting), s("night"));
    const QString dir = qEnvironmentVariable("CF_SCREENSHOT_DIR");
    if (dir.isEmpty())
        return;
    QImage sheet(480 * 4, 270 * 3, QImage::Format_ARGB32);
    sheet.fill(Qt::white);
    QPainter painter(&sheet);
    for (int row = 0; row < 3; ++row) {
        const scene::Scene& sc = p.newScenes.at(row);
        for (int col = 0; col < 4; ++col) {
            const int frame = (sc.animation.durationFrames - 1) * col / 3;
            painter.drawImage(480 * col, 270 * row,
                              scene::renderCameraFrame(scene::sceneToDraw(sc, frame), ctx, QSize(480, 270)));
        }
    }
    painter.end();
    QDir().mkpath(dir);
    sheet.save(QDir(dir).filePath(s("story-staging.png")));
}
