// Picture characters (TD-038): a character made of pictures, one per pose
// and face, chosen from the pose; blinking, talking and faces on top.

#include "core/character/CharacterPictures.h"
#include "core/scene/SceneAnimation.h"
#include "core/story/StoryBuilder.h"
#include "core/story/StoryParser.h"
#include "support/TestSupport.h"

#include <QDir>
#include <QHash>
#include <QImage>
#include <QPainter>

#include <gtest/gtest.h>

#include <iostream>

using namespace cf;
using namespace cf::character;

namespace {

QString s(const char* text) { return QString::fromUtf8(text); }

const QColor kSkin(0xE8, 0xB0, 0x88);

/// A simple "person": a body of one colour with a skin face, dark eyes and
/// a dark mouth, on a transparent background. Face marks match.
QImage person(const QColor& body, int w = 120, int h = 300, const QColor& skin = kSkin)
{
    QImage img(w, h, QImage::Format_ARGB32);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setPen(Qt::NoPen);
    p.setBrush(body);
    p.drawRect(QRectF(w * 0.2, h * 0.3, w * 0.6, h * 0.7));
    p.setBrush(skin);
    p.drawEllipse(QRectF(w * 0.2, 0, w * 0.6, h * 0.3));
    p.setBrush(QColor(20, 20, 20));
    p.drawEllipse(QPointF(w * 0.38, h * 0.12), w * 0.05, w * 0.05);
    p.drawEllipse(QPointF(w * 0.62, h * 0.12), w * 0.05, w * 0.05);
    p.drawRect(QRectF(w * 0.42, h * 0.215, w * 0.16, h * 0.012));
    return img;
}

void markFace(CharacterPicture& pic)
{
    pic.leftEye = QPointF(0.38, 0.12);
    pic.rightEye = QPointF(0.62, 0.12);
    pic.mouth = QPointF(0.5, 0.22);
}

struct Fixture {
    QHash<QString, QImage> images;
    Character c = makeCharacter(s("Nila"), CharacterKind::Image);

    Fixture()
    {
        images.insert(s("a-stand"), person(QColor(200, 40, 40)));
        images.insert(s("a-walk"), person(QColor(40, 160, 40)));
        images.insert(s("a-sit"), person(QColor(40, 40, 200), 120, 220));
        images.insert(s("a-happy"), person(QColor(250, 250, 0), 120, 300, QColor(250, 250, 0)));
        CharacterPicture stand{kStandRole, s("a-stand")};
        markFace(stand);
        CharacterPicture walk{s("walk"), s("a-walk")};
        markFace(walk);
        CharacterPicture sit{s("sit"), s("a-sit")};
        CharacterPicture happy{faceRole(s("happy")), s("a-happy")};
        markFace(happy);
        c.pictures = {stand, walk, sit, happy};
    }
    ImageResolver resolver() const
    {
        return [this](const QString& id) { return images.value(id); };
    }
    /// The picture drawn, at 2× size, feet at the bottom middle.
    QImage draw(const Pose& pose, const QString& expression = s("neutral")) const
    {
        QImage out(400, 900, QImage::Format_ARGB32);
        out.fill(Qt::white);
        QPainter p(&out);
        p.translate(200, 860);
        p.scale(2, 2);
        paintCharacter(p, c, c.expression(expression), pose, resolver(), false);
        return out;
    }
};

double colourDistance(const QColor& a, const QColor& b)
{
    return std::abs(a.red() - b.red()) + std::abs(a.green() - b.green()) + std::abs(a.blue() - b.blue());
}

} // namespace

TEST(PictureCharacter, ChoosesThePictureFromThePose)
{
    const QStringList all{s("stand"), s("walk"), s("walk2"), s("run"), s("sit"), s("wave"), s("cheer")};
    Pose p;
    EXPECT_EQ(poseRoleFor(p, all), s("stand"));
    p.leftHip = 14; // left foot lifted while walking
    EXPECT_EQ(poseRoleFor(p, all), s("walk"));
    p.leftHip = 0;
    p.rightHip = 14;
    EXPECT_EQ(poseRoleFor(p, all), s("walk2"));
    EXPECT_EQ(poseRoleFor(p, {s("stand"), s("walk")}), s("walk")); // one walking picture for both steps
    p.leftElbow = p.rightElbow = -70; // running keeps the elbows bent
    EXPECT_EQ(poseRoleFor(p, all), s("run"));
    EXPECT_EQ(poseRoleFor(p, {s("stand"), s("walk")}), s("walk")); // no running picture
    Pose sit;
    sit.bodyOffset = QPointF(0, 46);
    EXPECT_EQ(poseRoleFor(sit, all), s("sit"));
    EXPECT_EQ(poseRoleFor(sit, {s("stand")}), s("stand"));
    Pose wave;
    wave.rightShoulder = 150;
    EXPECT_EQ(poseRoleFor(wave, all), s("wave"));
    wave.leftShoulder = 140;
    EXPECT_EQ(poseRoleFor(wave, all), s("cheer"));
    EXPECT_EQ(poseRoleFor(wave, {s("stand"), s("wave")}), s("wave"));
    EXPECT_EQ(poseRoleFor(Pose{}, {s("walk")}), s("walk")); // no standing picture: the first
    EXPECT_EQ(poseRoleFor(Pose{}, {}), QString());

    EXPECT_TRUE(isFaceRole(faceRole(s("happy"))));
    EXPECT_FALSE(isFaceRole(s("sit")));
    EXPECT_EQ(pictureRoles().first().id, s("stand"));
    EXPECT_EQ(pictureRoleName(s("face:sad")), s("Face: Sad"));
}

TEST(PictureCharacter, SavedLoadedAndChecked)
{
    Fixture f;
    f.c.layers << ImageLayer{s("a-stand"), s("old layer")};
    EXPECT_TRUE(f.c.isPictureCharacter());
    EXPECT_EQ(f.c.imageAssetIds(), (QStringList{s("a-stand"), s("a-walk"), s("a-sit"), s("a-happy")}));
    ASSERT_TRUE(validateCharacter(f.c).ok());
    const auto loaded = Character::fromJson(f.c.toJson());
    ASSERT_TRUE(loaded.ok()) << loaded.error().toStdString();
    EXPECT_EQ(loaded.value().pictures, f.c.pictures);
    EXPECT_FALSE(loaded.value().pictures.at(2).hasFace());
    EXPECT_TRUE(loaded.value().unknownFields.isEmpty());

    Character twice = f.c;
    twice.pictures[1].role = kStandRole;
    EXPECT_FALSE(validateCharacter(twice).ok());
    Character outside = f.c;
    outside.pictures[0].mouth = QPointF(1.5, 0.2);
    EXPECT_FALSE(validateCharacter(outside).ok());
    Character tiny = f.c;
    tiny.pictures[0].scale = 0.001;
    EXPECT_FALSE(validateCharacter(tiny).ok());
    Character parts = makeCharacter(s("Mia"));
    EXPECT_FALSE(parts.isPictureCharacter());
}

TEST(PictureCharacter, SizesAndPlaces)
{
    Fixture f;
    const ImageResolver images = f.resolver();
    const QRectF stand = pictureRect(f.c, f.c.pictures[0], images);
    EXPECT_DOUBLE_EQ(stand.height(), kStandardHeight);
    EXPECT_DOUBLE_EQ(stand.width(), kStandardHeight * 120 / 300);
    EXPECT_DOUBLE_EQ(stand.bottom(), 0.0); // feet at the origin
    EXPECT_DOUBLE_EQ(stand.center().x(), 0.0);
    // Same eyes, same picture size: the same size on screen.
    EXPECT_DOUBLE_EQ(pictureRect(f.c, f.c.pictures[1], images).height(), kStandardHeight);
    // The sitting picture has no face marks: the usual sitting height.
    EXPECT_NEAR(pictureRect(f.c, f.c.pictures[2], images).height(), kStandardHeight * 0.74, 1e-9);
    // A walking picture drawn twice as big is shown as big as the standing one.
    f.images[s("a-walk")] = person(QColor(40, 160, 40), 240, 600);
    EXPECT_NEAR(pictureRect(f.c, f.c.pictures[1], images).height(), kStandardHeight, 1e-6);
    // Scale and offset of a picture.
    f.c.pictures[0].scale = 1.5;
    f.c.pictures[0].offsetX = 10;
    const QRectF bigger = pictureRect(f.c, f.c.pictures[0], images);
    EXPECT_DOUBLE_EQ(bigger.height(), kStandardHeight * 1.5);
    EXPECT_DOUBLE_EQ(bigger.center().x(), 10.0);
    EXPECT_TRUE(characterBounds(f.c, images).contains(bigger));
}

TEST(PictureCharacter, DrawsThePictureForThePose)
{
    Fixture f;
    auto bodyColour = [&](const Pose& pose) { return f.draw(pose).pixelColor(200, 860 - 200); };
    EXPECT_LT(colourDistance(bodyColour(Pose{}), QColor(200, 40, 40)), 30);
    Pose walk;
    walk.leftHip = 14;
    EXPECT_LT(colourDistance(bodyColour(walk), QColor(40, 160, 40)), 30);
    Pose sit;
    sit.bodyOffset = QPointF(0, 46);
    EXPECT_LT(colourDistance(bodyColour(sit), QColor(40, 40, 200)), 30);
    // The sitting picture stands on the ground: the motion's lowering is not added.
    const QImage seated = f.draw(sit);
    EXPECT_EQ(seated.pixelColor(200, 858).rgb(), QColor(40, 40, 200).rgb());

    // Face: picture 400 × 1000 units at 2× = eyes at y = 860 − 2 × 400 × 0.88.
    const int eyeY = int(860 - 2 * 400 * (1 - 0.12)), eyeX = int(200 + 2 * 160 * (0.38 - 0.5));
    EXPECT_LT(f.draw(Pose{}).pixelColor(eyeX, eyeY).lightness(), 60); // an open eye
    Pose blink;
    blink.blink = 1.0;
    EXPECT_LT(colourDistance(f.draw(blink).pixelColor(eyeX, eyeY - 4), kSkin), 40); // the lid covers it

    const int mouthY = int(860 - 2 * 400 * (1 - 0.22));
    Pose talk;
    talk.mouthShape = s("a");
    talk.mouthOpen = 1.0;
    const QColor inside = f.draw(talk).pixelColor(200, mouthY - 4); // above the tongue
    EXPECT_GT(inside.red(), inside.green() + 40) << "an open mouth"; // dark red
    EXPECT_LT(inside.lightness(), 130);

    // Happy: the happy face picture (yellow here) over the face.
    const QColor cheek = f.draw(Pose{}, s("happy")).pixelColor(200, int(860 - 2 * 400 * (1 - 0.17)));
    // Its colours move a little toward the body picture's skin (at most ±20–25 %).
    EXPECT_LT(colourDistance(cheek, QColor(232, 200, 0)), 40);
    const QColor plain = f.draw(Pose{}, s("sad")).pixelColor(200, int(860 - 2 * 400 * (1 - 0.17)));
    EXPECT_LT(colourDistance(plain, kSkin), 30); // no sad picture: the picture's own face
}

TEST(PictureCharacter, BackgroundsAndSheets)
{
    // A sheet: a pale background, three figures in a row (white inside an
    // outline), a label under one, a dividing line, and a speck.
    const QColor paper(0xF0, 0xF3, 0xFA);
    QImage sheet(600, 400, QImage::Format_RGB32);
    sheet.fill(paper);
    QPainter p(&sheet);
    p.setRenderHint(QPainter::Antialiasing, true);
    for (int i = 0; i < 3; ++i) {
        p.setPen(QPen(QColor(30, 30, 30), 3));
        p.setBrush(Qt::white);
        p.drawEllipse(QRectF(40 + i * 190, 30, 110, 260));
        p.setBrush(QColor(200, 60, 60));
        p.drawEllipse(QRectF(80 + i * 190, 120, 30, 30)); // a button inside
    }
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0xD6, 0xE4, 0xF8));
    p.drawRoundedRect(QRectF(50, 310, 100, 24), 10, 10); // label
    p.fillRect(QRectF(0, 360, 600, 2), QColor(120, 140, 200)); // line
    p.fillRect(QRectF(570, 20, 3, 3), QColor(0, 0, 0)); // speck
    p.end();

    const QImage cut = removeBackground(sheet);
    EXPECT_EQ(qAlpha(cut.pixel(5, 5)), 0);
    EXPECT_EQ(qAlpha(cut.pixel(95, 200)), 255) << "white inside the outline stays";
    EXPECT_EQ(QColor(cut.pixel(95, 200)), QColor(Qt::white));
    EXPECT_EQ(removeBackground(cut), cut) << "already cut out";

    const QList<QRect> pieces = findPictures(cut);
    ASSERT_EQ(pieces.size(), 3);
    for (int i = 0; i < 3; ++i) {
        EXPECT_NEAR(pieces[i].center().x(), 95 + i * 190, 3);
        EXPECT_NEAR(pieces[i].height(), 263, 4);
    }
    const QImage one = cropToContent(cut.copy(pieces[1]), 2);
    EXPECT_NEAR(one.width(), 114 + 4, 6);
    EXPECT_TRUE(findPictures(QImage()).isEmpty());
}

TEST(PictureCharacter, StoryMotionsShowTheirPictures)
{
    Fixture f;
    story::BuildContext ctx;
    ctx.videoSize = QSizeF(1280, 720);
    ctx.fps = 24;
    const Character* c = &f.c;
    ctx.findCharacter = [c](const QString& id) { return id == c->id ? c : nullptr; };
    auto parsed = story::parseStory(s("Scene 1: The park\nCharacters: Nila\nNila walks.\nNila sits down.\nNila "
                                      "(happy): Hello!\n"));
    ASSERT_EQ(parsed.board.scenes.size(), 1);
    parsed.board.cast = {story::CastMember{s("Nila"), f.c.id}};
    auto plan = story::planBuild(parsed.board, ctx);
    ASSERT_TRUE(plan.ok()) << plan.error().toStdString();
    EXPECT_TRUE(plan.value().newCharacters.isEmpty());
    const scene::Scene& sc = plan.value().newScenes.at(0);
    QString objectId;
    for (const scene::SceneObject& o : sc.objects) {
        if (o.refId == f.c.id)
            objectId = o.id;
    }
    ASSERT_FALSE(objectId.isEmpty());
    QSet<QString> shown;
    bool happy = false, blinked = false;
    for (int frame = 0; frame < sc.animation.durationFrames; frame += 2) {
        const scene::Scene at = scene::sceneAtFrame(sc, frame);
        const scene::SceneObject* o = at.object(objectId);
        shown.insert(poseRoleFor(o->pose, poseRoles(f.c)));
        happy = happy || o->expressionId == QLatin1String("happy");
        blinked = blinked || o->pose.blink > 0.5;
    }
    EXPECT_TRUE(shown.contains(s("walk")));
    EXPECT_TRUE(shown.contains(s("sit")));
    EXPECT_TRUE(shown.contains(s("stand")));
    EXPECT_TRUE(happy) << "a face picture for happy exists";
    EXPECT_TRUE(blinked) << "face marks: the character blinks";
    for (const QString& w : plan.value().warnings)
        EXPECT_FALSE(w.contains(s("expression"))) << w.toStdString();
}

// Splits a real character sheet when CF_TEST_PICTURE_SHEET names one;
// CF_TEST_PICTURE_OUT keeps the pieces.
TEST(PictureCharacter, RealSheet)
{
    const QString file = qEnvironmentVariable("CF_TEST_PICTURE_SHEET");
    if (file.isEmpty())
        GTEST_SKIP() << "set CF_TEST_PICTURE_SHEET to a character sheet picture";
    const QImage sheet(file);
    ASSERT_FALSE(sheet.isNull());
    const QImage cut = removeBackground(sheet);
    const QList<QRect> pieces = findPictures(cut);
    std::cout << pieces.size() << " pictures found on " << sheet.width() << "x" << sheet.height() << "\n";
    EXPECT_GT(pieces.size(), 3);
    const QString out = qEnvironmentVariable("CF_TEST_PICTURE_OUT");
    if (!out.isEmpty()) {
        QDir().mkpath(out);
        for (int i = 0; i < pieces.size(); ++i) {
            const QRect& r = pieces[i];
            std::cout << i << ": " << r.x() << "," << r.y() << " " << r.width() << "x" << r.height() << "\n";
            cropToContent(cut.copy(r)).save(QDir(out).filePath(QStringLiteral("piece-%1.png").arg(i, 2, 10,
                                                                                                QLatin1Char('0'))));
        }
    }
}


// The fix-up brush (TD-048): mend covers a stray line with the colours
// around it, paint and erase change only what the stroke covers.
TEST(PictureCharacter, FixUpBrush)
{
    QImage img(100, 100, QImage::Format_ARGB32);
    img.fill(Qt::transparent);
    {
        QPainter p(&img);
        p.fillRect(QRect(10, 10, 80, 80), QColor(200, 60, 60)); // a red shirt
        p.fillRect(QRect(48, 10, 3, 80), Qt::black);            // a stray line across it
    }
    // Mend: drag down the line; it turns red like the shirt around it.
    const QImage mended = brushStroke(img, {QPointF(49.5, 15), QPointF(49.5, 85)}, 4, BrushMode::Mend);
    const QColor mid = mended.pixelColor(49, 50);
    EXPECT_GT(mid.red(), 180);
    EXPECT_LT(mid.green(), 90);
    EXPECT_EQ(mid.alpha(), 255);
    EXPECT_EQ(mended.pixelColor(20, 50), img.pixelColor(20, 50)); // away from the stroke: unchanged
    EXPECT_EQ(mended.pixel(2, 2), img.pixel(2, 2));               // see-through stays see-through

    // Mend at the edge fills from the see-through outside too.
    const QImage edge = brushStroke(img, {QPointF(5, 50)}, 3, BrushMode::Mend);
    EXPECT_EQ(qAlpha(edge.pixel(2, 50)), 0);

    // Paint and erase.
    const QImage painted = brushStroke(img, {QPointF(30, 30)}, 5, BrushMode::Paint, QColor(0, 0, 255));
    EXPECT_EQ(painted.pixelColor(30, 30), QColor(0, 0, 255));
    EXPECT_EQ(painted.pixelColor(30, 40), img.pixelColor(30, 40));
    const QImage erased = brushStroke(img, {QPointF(30, 30), QPointF(70, 30)}, 5, BrushMode::Erase);
    EXPECT_EQ(qAlpha(erased.pixel(50, 30)), 0);
    EXPECT_EQ(qAlpha(erased.pixel(50, 60)), 255);

    // Nothing to do: the same picture back.
    EXPECT_EQ(brushStroke(img, {}, 5, BrushMode::Paint), img);
    EXPECT_EQ(brushStroke(QImage(), {QPointF(1, 1)}, 5, BrushMode::Paint), QImage());
}
