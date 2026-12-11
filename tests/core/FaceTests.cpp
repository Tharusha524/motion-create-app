// Phase 8: face animation — mouth shapes, blinks and eye looks (TD-028).

#include "core/animation/Animation.h"
#include "core/character/Character.h"
#include "core/character/CharacterRenderer.h"
#include "core/scene/AnimationPresets.h"
#include "core/scene/Scene.h"
#include "core/scene/SceneAnimation.h"
#include "core/speech/LipSync.h"
#include "core/story/StoryBuilder.h"
#include "core/story/StoryParser.h"

#include <QDir>
#include <QJsonDocument>
#include <QPainter>

#include <gtest/gtest.h>

using namespace cf;

namespace {

QString s(const char* text) { return QString::fromUtf8(text); }

const QSize kSize(240, 320);

QImage render(const character::Character& c, const character::Pose& pose)
{
    return character::renderCharacter(c, kSize, c.defaultExpression(), pose, {}, Qt::white);
}

int differingPixels(const QImage& a, const QImage& b)
{
    int count = 0;
    for (int y = 0; y < a.height(); ++y) {
        const auto* la = reinterpret_cast<const QRgb*>(a.constScanLine(y));
        const auto* lb = reinterpret_cast<const QRgb*>(b.constScanLine(y));
        for (int x = 0; x < a.width(); ++x)
            count += la[x] != lb[x];
    }
    return count;
}

struct OneCharacter {
    character::Character character = character::makeCharacter(s("Mia"));
    scene::Scene scene;
    QString id;

    OneCharacter()
    {
        scene = scene::makeScene(s("Test"), QSizeF(1280, 720));
        scene::SceneObject o = scene::makeCharacterObject(character, QPointF(400, 650), 720);
        o.name = s("Mia");
        id = o.id;
        scene.objects << o;
        scene.animation.durationFrames = 240;
    }
};

} // namespace

TEST(FaceModel, MouthShapesAndPoseJson)
{
    EXPECT_EQ(character::mouthShapeIds(), (QStringList{s("a"), s("e"), s("o"), s("u"), s("f"), s("m")}));
    for (const QString& id : character::mouthShapeIds()) {
        EXPECT_TRUE(character::isMouthShape(id));
        EXPECT_FALSE(character::mouthShapeLabel(id).isEmpty());
    }
    EXPECT_FALSE(character::isMouthShape(QString()));
    EXPECT_FALSE(character::isMouthShape(s("x")));

    character::Pose pose;
    pose.mouthShape = s("o");
    pose.blink = 0.4;
    pose.lookX = -0.7;
    pose.lookY = 0.25;
    EXPECT_EQ(character::poseFromJson(character::poseToJson(pose)), pose);

    // Bad values are fixed on load; a default pose writes no face keys.
    QJsonObject bad = character::poseToJson(pose);
    bad[s("mouthShape")] = s("zz");
    bad[s("blink")] = 7.0;
    bad[s("lookX")] = -9.0;
    const character::Pose fixed = character::poseFromJson(bad);
    EXPECT_TRUE(fixed.mouthShape.isEmpty());
    EXPECT_DOUBLE_EQ(fixed.blink, 1.0);
    EXPECT_DOUBLE_EQ(fixed.lookX, -1.0);
    const QJsonObject plain = character::poseToJson(character::Pose{});
    EXPECT_FALSE(plain.contains(s("mouthShape")));
    EXPECT_FALSE(plain.contains(s("blink")));
}

TEST(FaceModel, NewPropertiesAreAnimated)
{
    using anim::Property;
    EXPECT_TRUE(anim::isPoseProperty(Property::Blink));
    EXPECT_TRUE(anim::isPoseProperty(Property::LookY));
    EXPECT_TRUE(anim::isTextProperty(Property::MouthShape));
    EXPECT_FALSE(anim::isTextProperty(Property::Blink));
    for (Property p : {Property::Blink, Property::LookX, Property::LookY, Property::MouthShape})
        EXPECT_EQ(anim::propertyFromString(anim::toString(p)), p);

    OneCharacter c;
    scene::Scene& sc = c.scene;
    anim::Track& blink = sc.animation.ensureTrack(c.id, Property::Blink);
    blink.setKey(anim::Keyframe{0, 0.0});
    blink.setKey(anim::Keyframe{10, 1.0});
    anim::Track& look = sc.animation.ensureTrack(c.id, Property::LookX);
    look.setKey(anim::Keyframe{0, -5.0}); // clamped when applied
    anim::Track& shape = sc.animation.ensureTrack(c.id, Property::MouthShape);
    anim::Keyframe a;
    a.frame = 0;
    a.text = s("o");
    shape.setKey(a);
    a.frame = 20;
    a.text = s("nope"); // unknown shapes are ignored
    shape.setKey(a);

    const scene::Scene at5 = scene::sceneAtFrame(sc, 5);
    const scene::SceneObject* o = at5.object(c.id);
    EXPECT_NEAR(o->pose.blink, 0.5, 0.01);
    EXPECT_DOUBLE_EQ(o->pose.lookX, -1.0);
    EXPECT_EQ(o->pose.mouthShape, s("o"));
    EXPECT_EQ(scene::propertyText(*o, Property::MouthShape), s("o"));
    EXPECT_TRUE(scene::sceneAtFrame(sc, 25).object(c.id)->pose.mouthShape.isEmpty()); // unknown → automatic

    // Only characters have faces.
    scene::SceneObject box;
    box.kind = scene::SceneObjectKind::Shape;
    EXPECT_FALSE(scene::animatableProperties(box).contains(Property::MouthShape));
    EXPECT_TRUE(scene::animatableProperties(*o).contains(Property::MouthShape));
    EXPECT_TRUE(scene::animatableProperties(*o).contains(Property::Blink));
}

TEST(FaceRenderer, MouthShapesBlinksAndLooksChangeTheDrawing)
{
    const character::Character mia = character::makeCharacter(s("Mia"));
    const QImage base = render(mia, {});
    QList<QImage> shapes;
    for (const QString& id : character::mouthShapeIds()) {
        character::Pose pose;
        pose.mouthShape = id;
        pose.mouthOpen = 0.65;
        shapes << render(mia, pose);
        EXPECT_GT(differingPixels(base, shapes.last()), 5) << id.toStdString();
    }
    for (int i = 0; i < shapes.size(); ++i)
        for (int j = i + 1; j < shapes.size(); ++j)
            EXPECT_GT(differingPixels(shapes.at(i), shapes.at(j)), 5) << i << " vs " << j;

    // Every eye style blinks and looks around.
    for (const auto& style : character::enumEntries<character::EyeStyle>()) {
        character::Character c = mia;
        c.design.eyes = style.value;
        const QImage open = render(c, {});
        character::Pose half;
        half.blink = 0.5;
        character::Pose shut;
        shut.blink = 1.0;
        EXPECT_GT(differingPixels(open, render(c, half)), 5) << style.id.toStdString();
        EXPECT_GT(differingPixels(open, render(c, shut)), 5) << style.id.toStdString();
        character::Pose left;
        left.lookX = -1;
        character::Pose right;
        right.lookX = 1;
        character::Pose up;
        up.lookY = -1;
        EXPECT_GT(differingPixels(render(c, left), render(c, right)), 5) << style.id.toStdString();
        EXPECT_GT(differingPixels(open, render(c, up)), 5) << style.id.toStdString();
    }

    const QString dir = qEnvironmentVariable("CF_SCREENSHOT_DIR");
    if (!dir.isEmpty()) {
        QImage strip(kSize.width() * int(shapes.size() + 3), kSize.height(), QImage::Format_ARGB32);
        strip.fill(Qt::white);
        QPainter p(&strip);
        int x = 0;
        for (const QImage& img : shapes) {
            p.drawImage(x, 0, img);
            x += kSize.width();
        }
        character::Pose pose;
        pose.blink = 0.5;
        p.drawImage(x, 0, render(mia, pose));
        x += kSize.width();
        pose = {};
        pose.lookX = -1;
        p.drawImage(x, 0, render(mia, pose));
        x += kSize.width();
        pose.lookX = 1;
        pose.lookY = 1;
        p.drawImage(x, 0, render(mia, pose));
        p.end();
        QDir().mkpath(dir);
        strip.save(QDir(dir).filePath(s("face-shapes.png")));
    }
}

TEST(FaceLipSync, MouthShapesFromWords)
{
    using speech::mouthShapesForText;
    EXPECT_EQ(mouthShapesForText(s("Mama")), (QStringList{s("m"), s("a"), s("a"), s("m"), s("a"), s("a")}));
    EXPECT_EQ(mouthShapesForText(s("boo")), (QStringList{s("m"), s("u"), s("u")}));
    EXPECT_EQ(mouthShapesForText(s("five")), (QStringList{s("f"), s("a"), s("a"), s("f")})); // silent e
    EXPECT_EQ(mouthShapesForText(s("We see!")), (QStringList{s("u"), s("e"), s("e"), s("e"), s("e")}));
    EXPECT_EQ(mouthShapesForText(s("go")), (QStringList{s("o"), s("o")}));
    EXPECT_TRUE(mouthShapesForText(s("你好")).isEmpty());
    EXPECT_TRUE(mouthShapesForText(s("  ... ")).isEmpty());
    for (const QString& shape : mouthShapesForText(s("The quick brown fox jumps over the lazy dog.")))
        EXPECT_TRUE(character::isMouthShape(shape)) << shape.toStdString();

    // Open frames share the shapes in order; closed frames get none.
    const std::vector<double> open{0, 1, 1, 0.35, 0, 0.65, 0};
    const QStringList frames = speech::frameMouthShapes(open, s("boo"));
    ASSERT_EQ(frames.size(), qsizetype(open.size()));
    EXPECT_EQ(frames, (QStringList{QString(), s("m"), s("u"), s("u"), QString(), s("u"), QString()}));
    EXPECT_TRUE(speech::frameMouthShapes(open, s("你好")).isEmpty());
    EXPECT_TRUE(speech::frameMouthShapes({0, 0, 0}, s("boo")).isEmpty());
}

TEST(FaceLipSync, ShapeKeysAreWrittenAndCleared)
{
    OneCharacter c;
    const std::vector<double> open{1, 1, 0.65, 0, 0.35, 0};
    const QStringList shapes = speech::frameMouthShapes(open, s("Oh my"));
    ASSERT_EQ(shapes.size(), 6);
    const scene::Scene out = speech::applyMouth(c.scene, c.id, 30, open, 0, shapes);
    const anim::Track* t = out.animation.track(c.id, anim::Property::MouthShape);
    ASSERT_NE(t, nullptr);
    EXPECT_EQ(t->keys.first().frame, 0); // holds "automatic" before the line
    EXPECT_TRUE(t->textAt(10).isEmpty());
    EXPECT_EQ(t->textAt(30), shapes.at(0));
    EXPECT_FALSE(t->textAt(30).isEmpty());
    EXPECT_TRUE(t->textAt(33).isEmpty());
    EXPECT_TRUE(t->textAt(36).isEmpty()); // back to automatic after the line
    EXPECT_EQ(scene::sceneAtFrame(out, 30).object(c.id)->pose.mouthShape, shapes.at(0));

    // Lip sync again without words: the old shapes go, and so does the
    // track once nothing is left in it.
    const scene::Scene plain = speech::applyMouth(out, c.id, 30, open, 0);
    EXPECT_EQ(plain.animation.track(c.id, anim::Property::MouthShape), nullptr);
    EXPECT_NE(plain.animation.track(c.id, anim::Property::MouthOpen), nullptr);

    // A second line keeps the first line's shapes.
    scene::Scene two = speech::applyMouth(out, c.id, 100, open, 0, shapes);
    const anim::Track* both = two.animation.track(c.id, anim::Property::MouthShape);
    EXPECT_EQ(both->textAt(30), shapes.at(0));
    EXPECT_EQ(both->textAt(100), shapes.at(0));
}

TEST(FacePresets, BlinkAndLookPresets)
{
    OneCharacter c;
    auto blink = scene::applyAnimationPreset(c.scene, c.id, s("blink"), 0, 8 * 24, 24, &c.character);
    ASSERT_TRUE(blink.ok()) << blink.error().toStdString();
    const anim::Track* b = blink.value().animation.track(c.id, anim::Property::Blink);
    ASSERT_NE(b, nullptr);
    int closed = 0;
    for (int f = 0; f <= 8 * 24; ++f) {
        const double v = b->valueAt(f);
        EXPECT_GE(v, 0.0);
        EXPECT_LE(v, 1.0);
        closed += v > 0.99 ? 1 : 0;
    }
    EXPECT_GE(closed, 2);       // blinks happen…
    EXPECT_LE(closed, 3 * 3);   // …but the eyes are open nearly all the time
    EXPECT_DOUBLE_EQ(b->valueAt(0), 0.0);
    EXPECT_DOUBLE_EQ(b->valueAt(8 * 24), 0.0);

    auto look = scene::applyAnimationPreset(c.scene, c.id, s("look"), 10, 48, 24, &c.character);
    ASSERT_TRUE(look.ok());
    const anim::Track* x = look.value().animation.track(c.id, anim::Property::LookX);
    ASSERT_NE(x, nullptr);
    EXPECT_LT(x->valueAt(10 + 48 * 0.3), -0.5);
    EXPECT_GT(x->valueAt(10 + 48 * 0.6), 0.5);
    EXPECT_DOUBLE_EQ(x->valueAt(10 + 48), 0.0);
}

TEST(FacePresets, AddBlinksAndKeyLook)
{
    OneCharacter c;
    const scene::Scene a = scene::addBlinks(c.scene, c.id, 24, 24 * 20, 24, 7);
    const scene::Scene again = scene::addBlinks(c.scene, c.id, 24, 24 * 20, 24, 7);
    const scene::Scene other = scene::addBlinks(c.scene, c.id, 24, 24 * 20, 24, 8);
    EXPECT_EQ(a, again); // same seed, same blinks
    const anim::Track* t = a.animation.track(c.id, anim::Property::Blink);
    ASSERT_NE(t, nullptr);
    EXPECT_NE(*t, *other.animation.track(c.id, anim::Property::Blink));
    EXPECT_EQ(t->keys.first().frame, 0);
    // A blink every 2.5–5 s: 20 s gives about 4–8 blinks.
    int blinks = 0;
    for (int i = 1; i < t->keys.size(); ++i)
        blinks += t->keys.at(i).value > 0.99 && t->keys.at(i - 1).value < 0.01 ? 1 : 0;
    EXPECT_GE(blinks, 3);
    EXPECT_LE(blinks, 8);
    // Adding again over the same time replaces, not doubles.
    EXPECT_EQ(scene::addBlinks(a, c.id, 24, 24 * 20, 24, 7), a);
    EXPECT_EQ(scene::addBlinks(c.scene, s("nobody"), 0, 100, 24, 1), c.scene);

    const scene::Scene looked = scene::keyLook(c.scene, c.id, 50, 0.6, -2.0);
    const anim::Track* lx = looked.animation.track(c.id, anim::Property::LookX);
    const anim::Track* ly = looked.animation.track(c.id, anim::Property::LookY);
    ASSERT_NE(lx, nullptr);
    ASSERT_NE(ly, nullptr);
    EXPECT_DOUBLE_EQ(lx->valueAt(0), 0.0);
    EXPECT_DOUBLE_EQ(lx->valueAt(50), 0.0);
    EXPECT_DOUBLE_EQ(lx->valueAt(52), 0.6);
    EXPECT_DOUBLE_EQ(ly->valueAt(60), -1.0);
    const scene::Scene back = scene::keyLook(looked, c.id, 80, 0, 0);
    EXPECT_DOUBLE_EQ(back.animation.track(c.id, anim::Property::LookX)->valueAt(70), 0.6);
    EXPECT_DOUBLE_EQ(back.animation.track(c.id, anim::Property::LookX)->valueAt(82), 0.0);
}

TEST(FaceStory, BuiltScenesBlinkAndListenersLookAtTheSpeaker)
{
    const story::ParseResult r = story::parseStory(s("Mia and Leo are in the park.\n"
                                                     "Mia: Have you seen my kite?\n"
                                                     "Leo: It flew over the trees!\n"));
    story::BuildContext ctx;
    ctx.videoSize = QSizeF(1280, 720);
    ctx.fps = 24;
    auto plan = story::planBuild(r.board, ctx);
    ASSERT_TRUE(plan.ok()) << plan.error().toStdString();
    ASSERT_FALSE(plan.value().newScenes.isEmpty());
    const scene::Scene& sc = plan.value().newScenes.first();

    const scene::SceneObject* mia = nullptr;
    const scene::SceneObject* leo = nullptr;
    for (const scene::SceneObject& o : sc.objects) {
        if (o.name == s("Mia"))
            mia = &o;
        if (o.name == s("Leo"))
            leo = &o;
    }
    ASSERT_NE(mia, nullptr);
    ASSERT_NE(leo, nullptr);
    for (const scene::SceneObject* o : {mia, leo})
        EXPECT_NE(sc.animation.track(o->id, anim::Property::Blink), nullptr) << o->name.toStdString();
    // Blinks differ between the two, so they do not blink together.
    EXPECT_NE(*sc.animation.track(mia->id, anim::Property::Blink),
              *sc.animation.track(leo->id, anim::Property::Blink));

    // While Mia (left) speaks, Leo (right, facing left) looks toward her and
    // she looks toward him. Both face the middle, so both look "forward".
    int miaLine = -1;
    for (const audio::AudioTrack& t : sc.audio.tracks)
        for (const audio::AudioClip& clip : t.clips)
            if (clip.speaker == s("Mia") && miaLine < 0)
                miaLine = clip.startFrame;
    ASSERT_GE(miaLine, 0);
    const scene::Scene during = scene::sceneAtFrame(sc, miaLine + 6);
    EXPECT_GT(during.object(leo->id)->pose.lookX, 0.3);
    EXPECT_GT(during.object(mia->id)->pose.lookX, 0.3);
    EXPECT_TRUE(scene::validateScene(sc).ok());

    // Building again gives the same scene animation.
    auto again = story::planBuild(r.board, ctx);
    ASSERT_TRUE(again.ok());
    const scene::Scene& sc2 = again.value().newScenes.first();
    EXPECT_EQ(sc2.animation.tracks.size(), sc.animation.tracks.size());
}
