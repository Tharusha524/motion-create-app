// Holding things (TD-044): a thing follows a character's hand, and stories
// give, take, pick up, hold and eat things.

#include "core/character/CharacterRenderer.h"
#include "core/scene/AnimationPresets.h"
#include "core/scene/SceneAnimation.h"
#include "core/scene/SceneRenderer.h"
#include "core/story/StoryBuilder.h"
#include "core/story/StoryParser.h"

#include <QHash>
#include <QJsonDocument>
#include <QPainter>

#include <gtest/gtest.h>

using namespace cf;

namespace {

QString s(const char* text) { return QString::fromUtf8(text); }
std::string str(const QString& text) { return text.toStdString(); }

struct Built {
    story::BuildPlan plan;
    const scene::Scene& scene() const { return plan.newScenes.first(); }
    const scene::SceneObject* named(const QString& name) const
    {
        for (const scene::SceneObject& o : scene().objects) {
            if (o.name.compare(name, Qt::CaseInsensitive) == 0)
                return &o;
        }
        return nullptr;
    }
    QString heldAt(const QString& thing, int frame) const
    {
        const scene::SceneObject* o = named(thing);
        if (!o)
            return s("(no thing)");
        const anim::Track* t = scene().animation.track(o->id, anim::Property::HeldBy);
        return t ? scene::parseHeldBy(t->textAt(frame)).first : o->heldBy;
    }
    QString idOf(const QString& name) const
    {
        const scene::SceneObject* o = named(name);
        return o ? o->id : QString();
    }
};

Built build(const QString& text, const QList<story::StoryProp>& props = {},
            std::function<QSize(const QString&)> pictureSize = {})
{
    story::ParseResult r = story::parseStory(text);
    for (story::StoryScene& sc : r.board.scenes)
        sc.props = props;
    story::BuildContext ctx;
    ctx.videoSize = QSizeF(1280, 720);
    ctx.fps = 24;
    ctx.pictureSize = std::move(pictureSize);
    auto plan = story::planBuild(r.board, ctx);
    EXPECT_TRUE(plan.ok()) << str(plan.error());
    Built b;
    if (plan.ok())
        b.plan = plan.value();
    return b;
}

} // namespace

TEST(Holding, HeldByIsSavedAndAnimated)
{
    scene::Scene sc = scene::makeScene(s("Test"), QSizeF(1280, 720));
    scene::SceneObject ball = scene::makeShapeObject(scene::ShapeType::Ellipse, s("ball"), QRectF(0, 0, 40, 40), Qt::red);
    ball.heldBy = scene::heldByText(s("abc"));
    sc.objects << ball;
    auto back = scene::Scene::fromJson(QJsonDocument::fromJson(QJsonDocument(sc.toJson()).toJson()).object());
    ASSERT_TRUE(back.ok()) << str(back.error());
    EXPECT_EQ(back.value().objects.first().heldBy, s("abc|r"));
    EXPECT_EQ(scene::parseHeldBy(s("abc|l")), (std::pair{s("abc"), false}));
    EXPECT_EQ(scene::parseHeldBy(s("abc|r")), (std::pair{s("abc"), true}));
    EXPECT_TRUE(scene::heldByText({}).isEmpty());

    // Things can be held; characters hold, they are not held.
    EXPECT_TRUE(scene::animatableProperties(ball).contains(anim::Property::HeldBy));
    const character::Character mia = character::makeCharacter(s("Mia"));
    const scene::SceneObject o = scene::makeCharacterObject(mia, QPointF(400, 650), 720);
    EXPECT_FALSE(scene::animatableProperties(o).contains(anim::Property::HeldBy));
    EXPECT_TRUE(anim::isTextProperty(anim::Property::HeldBy));
}

TEST(Holding, ThingsFollowTheHand)
{
    const character::Character mia = character::makeCharacter(s("Mia"));
    character::Pose rest;
    character::Pose reach;
    reach.rightShoulder = 75;
    const QPointF h0 = character::handPoint(mia, rest, true);
    const QPointF h1 = character::handPoint(mia, reach, true);
    EXPECT_GT(h0.x(), 0); // the right hand, as drawn
    EXPECT_LT(character::handPoint(mia, rest, false).x(), 0);
    EXPECT_GT(h1.x(), h0.x() + 20); // reaching out
    EXPECT_LT(h1.y(), h0.y() - 20); // and up

    scene::Scene sc = scene::makeScene(s("Test"), QSizeF(1280, 720));
    scene::SceneObject girl = scene::makeCharacterObject(mia, QPointF(400, 650), 720);
    girl.pose = reach;
    scene::SceneObject ball = scene::makeShapeObject(scene::ShapeType::Ellipse, s("ball"), QRectF(900, 600, 40, 40), Qt::red);
    ball.heldBy = scene::heldByText(girl.id);
    sc.objects << ball << girl; // the ball is behind her in the list
    scene::SceneContext ctx;
    ctx.characters = [&](const QString& id) { return id == mia.id ? &mia : nullptr; };
    const scene::Scene held = scene::withHeldThings(sc, ctx);
    ASSERT_EQ(held.objects.size(), 2);
    EXPECT_EQ(held.objects.at(1).name, s("ball")); // drawn in front of her
    const QPointF hand = scene::objectTransform(girl).map(h1);
    EXPECT_NEAR(held.objects.at(1).position.x(), hand.x(), 1.0);
    EXPECT_GT(held.objects.at(1).position.y(), hand.y()); // hangs a little below the hand
    EXPECT_LT(held.objects.at(1).position.y(), hand.y() + 40);
    // Flipped, the right hand is on the other side.
    girl.flipped = true;
    sc.objects[1] = girl;
    EXPECT_LT(scene::withHeldThings(sc, ctx).objects.at(1).position.x(), girl.position.x());
    // Nobody holding it: it stays where it is.
    ball.heldBy = scene::heldByText(s("nobody"));
    sc.objects[0] = ball;
    EXPECT_EQ(scene::withHeldThings(sc, ctx).objects.at(0).position, ball.position);
}

TEST(Holding, MotionsForHoldingThings)
{
    for (const char* id : {"give", "take", "hold", "pick"}) {
        EXPECT_TRUE(std::any_of(scene::animationPresets().begin(), scene::animationPresets().end(),
                                [&](const scene::AnimationPreset& p) { return p.id == QLatin1String(id); }))
            << id;
    }
    const character::Character mia = character::makeCharacter(s("Mia"));
    scene::Scene sc = scene::makeScene(s("Test"), QSizeF(1280, 720));
    scene::SceneObject girl = scene::makeCharacterObject(mia, QPointF(400, 650), 720);
    sc.objects << girl;
    auto given = scene::applyAnimationPreset(sc, girl.id, s("give"), 0, 36, 24, &mia);
    ASSERT_TRUE(given.ok());
    EXPECT_GT(scene::sceneAtFrame(given.value(), 18).object(girl.id)->pose.rightShoulder, 60); // reaching
    EXPECT_NEAR(scene::sceneAtFrame(given.value(), 36).object(girl.id)->pose.rightShoulder, 0, 1); // arm down again
    auto taken = scene::applyAnimationPreset(sc, girl.id, s("take"), 0, 36, 24, &mia);
    ASSERT_TRUE(taken.ok());
    EXPECT_LT(scene::sceneAtFrame(taken.value(), 36).object(girl.id)->pose.rightElbow, -50); // holding it after
    auto picked = scene::applyAnimationPreset(sc, girl.id, s("pick"), 0, 36, 24, &mia);
    ASSERT_TRUE(picked.ok());
    EXPECT_GT(scene::sceneAtFrame(picked.value(), 16).object(girl.id)->pose.bodyOffset.y(), 20); // bending down
}

TEST(Holding, StoriesGiveTakeAndEatThings)
{
    // "gives … to Leo": Mia holds the ball, then Leo does.
    const Built give = build(s("Characters: Mia, Leo\nMia gives a ball to Leo."));
    ASSERT_FALSE(give.plan.newScenes.isEmpty());
    ASSERT_NE(give.named(s("ball")), nullptr);
    const scene::Scene& sc = give.scene();
    const int start = int(std::lround(0.5 * 24));
    EXPECT_EQ(give.heldAt(s("ball"), start + 1), give.idOf(s("Mia")));
    EXPECT_EQ(give.heldAt(s("ball"), sc.animation.durationFrames - 1), give.idOf(s("Leo")));
    // Leo reaches out to take it; they face each other.
    const anim::Track* leoArm = sc.animation.track(give.idOf(s("Leo")), anim::Property::RightShoulder);
    ASSERT_NE(leoArm, nullptr);
    const scene::Scene mid = scene::sceneAtFrame(sc, start + 12);
    const scene::SceneObject* mia = mid.object(give.idOf(s("Mia")));
    const scene::SceneObject* leo = mid.object(give.idOf(s("Leo")));
    EXPECT_EQ(mia->flipped, leo->position.x() < mia->position.x());
    EXPECT_NE(mia->flipped, leo->flipped);

    // The kid and the shop owner (roles), a biscuit packet with a picture.
    const Built shop = build(s("The shop owner gives a biscuit packet to the kid. The kid eats the biscuit packet."),
                             {story::StoryProp{s("biscuit packet"), s("asset-1")}},
                             [](const QString& id) { return id == QLatin1String("asset-1") ? QSize(300, 200) : QSize(); });
    const scene::SceneObject* packet = shop.named(s("biscuit packet"));
    ASSERT_NE(packet, nullptr);
    EXPECT_EQ(packet->kind, scene::SceneObjectKind::Image);
    EXPECT_EQ(packet->refId, s("asset-1"));
    const int end = shop.scene().animation.durationFrames - 1;
    EXPECT_EQ(shop.heldAt(s("biscuit packet"), start + 1), shop.idOf(s("Shop owner")));
    // Eaten at the end.
    const anim::Track* opacity = shop.scene().animation.track(packet->id, anim::Property::Opacity);
    ASSERT_NE(opacity, nullptr);
    EXPECT_NEAR(opacity->valueAt(end), 0.0, 1e-9);
    EXPECT_EQ(shop.heldAt(s("biscuit packet"), end - 30), shop.idOf(s("Kid")));

    // Picking up: on the ground, then in the hand; no picture → a shape.
    const Built pick = build(s("Characters: Mia\nMia picks up a book."));
    const scene::SceneObject* book = pick.named(s("book"));
    ASSERT_NE(book, nullptr);
    EXPECT_EQ(book->kind, scene::SceneObjectKind::Shape);
    EXPECT_TRUE(pick.heldAt(s("book"), start).isEmpty());
    EXPECT_EQ(pick.heldAt(s("book"), pick.scene().animation.durationFrames - 1), pick.idOf(s("Mia")));

    // A thing the scene already has is not added again.
    const Built bench = build(s("Setting: park\nCharacters: Mia\nMia walks to the bench."));
    int benches = 0;
    for (const scene::SceneObject& o : bench.scene().objects)
        benches += o.name.toLower().startsWith(s("bench")) ? 1 : 0;
    EXPECT_EQ(benches, 1);
}

// Draws a story moment of giving at three times when CF_TEST_HOLD_OUT names
// a picture file (to look at).
TEST(Holding, PicturePreview)
{
    const QString out = qEnvironmentVariable("CF_TEST_HOLD_OUT");
    if (out.isEmpty())
        GTEST_SKIP() << "set CF_TEST_HOLD_OUT to a picture file";
    const Built b = build(s("Setting: park\nThe shop owner gives a biscuit packet to the kid."));
    QHash<QString, character::Character> chars;
    for (const character::Character& c : b.plan.newCharacters)
        chars.insert(c.id, c);
    scene::SceneContext ctx;
    ctx.videoSize = QSizeF(1280, 720);
    ctx.characters = [&](const QString& id) { auto it = chars.constFind(id); return it == chars.constEnd() ? nullptr : &*it; };
    const int end = b.scene().animation.durationFrames - 1;
    QImage strip(3 * 640, 360, QImage::Format_ARGB32);
    QPainter p(&strip);
    int i = 0;
    for (int frame : {14, 30, end}) {
        const QImage f = scene::renderCameraFrame(scene::sceneAtFrame(b.scene(), frame), ctx, QSize(640, 360));
        p.drawImage(640 * i++, 0, f);
    }
    p.end();
    strip.save(out);
}
