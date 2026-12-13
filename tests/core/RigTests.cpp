// Rigged pictures (TD-040): a picture cut into body parts at its joints,
// bent smoothly with the pose.

#include "core/character/CharacterPictures.h"
#include "core/character/CharacterRig.h"

#include <QHash>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>

#include <gtest/gtest.h>
#include <iostream>

using namespace cf;
using namespace cf::character;

namespace {

QString s(const char* text) { return QString::fromUtf8(text); }

const QColor kHead(230, 200, 60), kBody(40, 60, 200), kLeftArm(200, 40, 40), kRightArm(40, 160, 40),
    kLeftLeg(120, 40, 140), kRightLeg(230, 130, 30);
const QSize kSize(200, 400);

/// A figure with each part in its own colour; the joints (pixels) match.
/// crossArm puts the right forearm across the body.
QList<QPointF> figureJoints(bool crossArm = false)
{
    QList<QPointF> j(kRigJointCount);
    j[kNeck] = {100, 100};
    j[kLeftShoulder] = {62, 110};
    j[kLeftElbow] = {55, 170};
    j[kLeftHand] = {50, 225};
    j[kRightShoulder] = {138, 110};
    j[kRightElbow] = crossArm ? QPointF(125, 165) : QPointF(145, 170);
    j[kRightHand] = crossArm ? QPointF(95, 215) : QPointF(150, 225);
    j[kLeftHip] = {85, 240};
    j[kLeftKnee] = {83, 315};
    j[kLeftFoot] = {82, 385};
    j[kRightHip] = {115, 240};
    j[kRightKnee] = {117, 315};
    j[kRightFoot] = {118, 385};
    return j;
}

QImage figure(bool crossArm = false)
{
    const QList<QPointF> j = figureJoints(crossArm);
    QImage img(kSize, QImage::Format_ARGB32);
    img.fill(Qt::transparent);
    QPainter p(&img);
    auto limb = [&](int a, int b, int c, const QColor& colour, double width) {
        p.setPen(QPen(colour, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(QPolygonF{j[a], j[b], j[c]});
    };
    limb(kLeftHip, kLeftKnee, kLeftFoot, kLeftLeg, 24);
    limb(kRightHip, kRightKnee, kRightFoot, kRightLeg, 24);
    p.setPen(Qt::NoPen);
    p.setBrush(kBody);
    p.drawRect(QRectF(70, 100, 60, 145));
    p.setBrush(kHead);
    p.drawEllipse(QPointF(100, 60), 35, 40);
    limb(kLeftShoulder, kLeftElbow, kLeftHand, kLeftArm, 14);
    limb(kRightShoulder, kRightElbow, kRightHand, kRightArm, 14);
    return img;
}

CharacterPicture riggedPicture(bool crossArm = false)
{
    CharacterPicture pic{kStandRole, s("fig")};
    for (const QPointF& j : figureJoints(crossArm))
        pic.joints << QPointF(j.x() / kSize.width(), j.y() / kSize.height());
    return pic;
}

QColor pieceColour(const RigPieces& pieces, Bone bone, int x, int y)
{
    const RigPiece* p = pieces.piece(bone);
    if (!p)
        return Qt::transparent;
    const QPoint at = QPoint(x, y) - p->topLeft;
    if (!p->image.rect().contains(at))
        return Qt::transparent;
    return p->image.pixelColor(at);
}

bool near(const QColor& a, const QColor& b, int tolerance = 40)
{
    return a.alpha() > 200 && std::abs(a.red() - b.red()) + std::abs(a.green() - b.green()) +
                                      std::abs(a.blue() - b.blue()) <=
                                  tolerance;
}

} // namespace

TEST(Rig, SavedLoadedAndChecked)
{
    Character c = makeCharacter(s("Nila"), CharacterKind::Image);
    CharacterPicture pic = riggedPicture();
    pic.assetId = s("a");
    pic.facing = 1;
    EXPECT_TRUE(pic.isRigged());
    c.pictures = {pic};
    ASSERT_TRUE(validateCharacter(c).ok());
    auto back = Character::fromJson(QJsonDocument::fromJson(c.toJsonBytes()).object());
    ASSERT_TRUE(back.ok()) << back.error().toStdString();
    ASSERT_EQ(back.value().pictures.size(), 1);
    EXPECT_EQ(back.value().pictures[0].facing, 1);
    ASSERT_EQ(back.value().pictures[0].joints.size(), kRigJointCount);
    EXPECT_NEAR(back.value().pictures[0].joints[kLeftElbow].x(), 55.0 / 200, 1e-9);
    EXPECT_TRUE(back.value().pictures[0].isRigged());

    // Not rigged: no joints saved.
    CharacterPicture plain{kStandRole, s("a")};
    EXPECT_FALSE(plain.isRigged());
    c.pictures = {plain};
    EXPECT_FALSE(c.toJson().value(s("pictures")).toArray().at(0).toObject().contains(s("joints")));

    Character bad = c;
    bad.pictures = {pic};
    bad.pictures[0].joints.removeLast();
    EXPECT_FALSE(validateCharacter(bad).ok());
    bad.pictures = {pic};
    bad.pictures[0].joints[kNeck] = QPointF(1.5, 0.2);
    EXPECT_FALSE(validateCharacter(bad).ok());
    bad.pictures = {pic};
    bad.pictures[0].facing = 3;
    EXPECT_FALSE(validateCharacter(bad).ok());
    EXPECT_FALSE(rigJointName(kLeftElbow).isEmpty());
    EXPECT_NE(rigJointName(kLeftElbow, 0), rigJointName(kLeftElbow, 1));
}

TEST(Rig, CutsThePictureIntoParts)
{
    const RigPieces pieces = cutRigPieces(figure(), figureJoints(), 0);
    ASSERT_EQ(pieces.pieces.size(), kBoneCount);
    EXPECT_GT(pieces.armWidth, 5);
    EXPECT_GT(pieces.legWidth, pieces.armWidth);
    // Each part has its own colour …
    EXPECT_TRUE(near(pieceColour(pieces, Bone::Head, 100, 50), kHead));
    EXPECT_TRUE(near(pieceColour(pieces, Bone::Torso, 100, 170), kBody));
    EXPECT_TRUE(near(pieceColour(pieces, Bone::LeftUpperArm, 58, 140), kLeftArm));
    EXPECT_TRUE(near(pieceColour(pieces, Bone::LeftForearm, 52, 200), kLeftArm));
    EXPECT_TRUE(near(pieceColour(pieces, Bone::RightForearm, 148, 200), kRightArm));
    EXPECT_TRUE(near(pieceColour(pieces, Bone::LeftThigh, 84, 280), kLeftLeg));
    EXPECT_TRUE(near(pieceColour(pieces, Bone::RightShin, 118, 350), kRightLeg));
    // … and not the others'.
    EXPECT_EQ(pieceColour(pieces, Bone::Torso, 100, 50).alpha(), 0);
    EXPECT_EQ(pieceColour(pieces, Bone::Torso, 52, 200).alpha(), 0);
    EXPECT_EQ(pieceColour(pieces, Bone::Head, 100, 170).alpha(), 0);
    EXPECT_EQ(pieceColour(pieces, Bone::LeftUpperArm, 52, 215).alpha(), 0);
    EXPECT_EQ(pieceColour(pieces, Bone::LeftThigh, 82, 370).alpha(), 0);
    // Joints are in both parts that meet there.
    EXPECT_TRUE(near(pieceColour(pieces, Bone::LeftUpperArm, 55, 170), kLeftArm));
    EXPECT_TRUE(near(pieceColour(pieces, Bone::LeftForearm, 55, 170), kLeftArm));
    EXPECT_GT(pieceColour(pieces, Bone::Torso, 62, 110).alpha(), 200);
    EXPECT_GT(pieceColour(pieces, Bone::LeftUpperArm, 62, 110).alpha(), 200);
    EXPECT_GT(pieceColour(pieces, Bone::LeftShin, 83, 315).alpha(), 200);
    EXPECT_GT(pieceColour(pieces, Bone::LeftThigh, 83, 315).alpha(), 200);

    // An arm across the body: the body behind it is filled in.
    const RigPieces crossed = cutRigPieces(figure(true), figureJoints(true), 0);
    const QColor behind = pieceColour(crossed, Bone::Torso, 110, 190);
    EXPECT_TRUE(near(behind, kBody)) << behind.name().toStdString() << " " << behind.alpha();
    EXPECT_TRUE(near(pieceColour(crossed, Bone::RightForearm, 110, 190), kRightArm));

    // Kept for the next frame.
    const QImage img = figure();
    const RigPieces a = rigPiecesFor(img, riggedPicture()), b = rigPiecesFor(img, riggedPicture());
    ASSERT_EQ(a.pieces.size(), b.pieces.size());
    EXPECT_EQ(a.pieces[0].image.cacheKey(), b.pieces[0].image.cacheKey());
}

TEST(Rig, PartsTurnAtTheirJoints)
{
    const QList<QPointF> j = figureJoints();
    auto at = [&](const std::array<QTransform, kBoneCount>& t, Bone b, int joint) { return t[int(b)].map(j[joint]); };

    // Standing: nothing moves.
    auto rest = boneTransforms(j, 0, Pose{}, {});
    EXPECT_EQ(at(rest, Bone::LeftForearm, kLeftHand), j[kLeftHand]);

    // From the front, a positive shoulder lifts the arm outward: 90° holds
    // it out sideways, 160° up above the shoulder.
    Pose wave;
    wave.leftShoulder = 90;
    wave.rightShoulder = 160;
    auto t = boneTransforms(j, 0, wave, {});
    EXPECT_EQ(at(t, Bone::LeftUpperArm, kLeftShoulder), j[kLeftShoulder]);
    EXPECT_LT(at(t, Bone::LeftForearm, kLeftHand).x(), j[kLeftShoulder].x() - 80);
    EXPECT_NEAR(at(t, Bone::LeftForearm, kLeftHand).y(), j[kLeftShoulder].y(), 25);
    EXPECT_LT(at(t, Bone::RightForearm, kRightHand).y(), j[kRightShoulder].y() - 80);
    // The elbow bends the forearm only.
    Pose bend;
    bend.leftElbow = -90;
    t = boneTransforms(j, 0, bend, {});
    EXPECT_EQ(at(t, Bone::LeftUpperArm, kLeftElbow), j[kLeftElbow]);
    EXPECT_GT(at(t, Bone::LeftForearm, kLeftHand).x(), j[kLeftElbow].x() + 40); // across the body

    // The head turns about the neck.
    Pose tilt;
    tilt.headTilt = 20;
    t = boneTransforms(j, 0, tilt, {});
    EXPECT_EQ(at(t, Bone::Head, kNeck), j[kNeck]);
    EXPECT_GT(t[int(Bone::Head)].map(QPointF(100, 20)).x(), 100 + 10);

    // Walking: the lifted leg swings out and its knee bends.
    Pose step;
    step.leftHip = 14;
    step.leftKnee = -24;
    t = boneTransforms(j, 0, step, {});
    EXPECT_LT(at(t, Bone::LeftThigh, kLeftKnee).x(), j[kLeftKnee].x() - 10);
    EXPECT_EQ(at(t, Bone::RightShin, kRightFoot), j[kRightFoot]);

    // Lowered body: hips go down, feet stay, knees bend outward.
    t = boneTransforms(j, 0, Pose{}, QPointF(0, 30));
    EXPECT_NEAR(at(t, Bone::Torso, kNeck).y(), j[kNeck].y() + 30, 1e-9);
    EXPECT_NEAR(at(t, Bone::LeftThigh, kLeftHip).y(), j[kLeftHip].y() + 30, 1e-6);
    for (auto [shin, foot] : {std::pair{Bone::LeftShin, kLeftFoot}, std::pair{Bone::RightShin, kRightFoot}}) {
        EXPECT_NEAR(at(t, shin, foot).x(), j[foot].x(), 0.6);
        EXPECT_NEAR(at(t, shin, foot).y(), j[foot].y(), 0.6);
    }
    EXPECT_LT(at(t, Bone::LeftThigh, kLeftKnee).x(), j[kLeftKnee].x() - 10);
    EXPECT_GT(at(t, Bone::RightThigh, kRightKnee).x(), j[kRightKnee].x() + 10);
    // The knee joins thigh and shin.
    EXPECT_NEAR(at(t, Bone::LeftThigh, kLeftKnee).x(), at(t, Bone::LeftShin, kLeftKnee).x(), 0.6);
    EXPECT_NEAR(at(t, Bone::LeftThigh, kLeftKnee).y(), at(t, Bone::LeftShin, kLeftKnee).y(), 0.6);
    // A hop lifts everything.
    t = boneTransforms(j, 0, Pose{}, QPointF(0, -20));
    EXPECT_NEAR(at(t, Bone::LeftShin, kLeftFoot).y(), j[kLeftFoot].y() - 20, 1e-9);

    // From the side (facing right) a positive shoulder or hip goes forward.
    Pose forward;
    forward.rightShoulder = 40;
    forward.rightHip = 30;
    forward.rightKnee = -40;
    t = boneTransforms(j, 1, forward, {});
    EXPECT_GT(at(t, Bone::RightForearm, kRightHand).x(), j[kRightHand].x() + 30);
    EXPECT_GT(at(t, Bone::RightThigh, kRightKnee).x(), j[kRightKnee].x() + 20);
    EXPECT_LT(at(t, Bone::RightShin, kRightFoot).x(), at(t, Bone::RightThigh, kRightKnee).x() + 5);
    t = boneTransforms(j, -1, forward, {});
    EXPECT_LT(at(t, Bone::RightForearm, kRightHand).x(), j[kRightHand].x() - 30);
}

TEST(Rig, RiggedCharactersBendInsteadOfSwitching)
{
    QHash<QString, QImage> images;
    images.insert(s("fig"), figure());
    QImage walkImg(kSize, QImage::Format_ARGB32);
    walkImg.fill(QColor(0, 0, 0));
    images.insert(s("walk"), walkImg);
    const ImageResolver resolve = [&](const QString& id) { return images.value(id); };
    Character c = makeCharacter(s("Nila"), CharacterKind::Image);
    c.pictures = {riggedPicture(), CharacterPicture{s("walk"), s("walk")}};
    const QRectF rect = pictureRect(c, c.pictures[0], resolve);

    auto draw = [&](const Pose& pose) {
        QImage out(600, 900, QImage::Format_ARGB32);
        out.fill(Qt::white);
        QPainter p(&out);
        p.translate(300, 860);
        paintCharacter(p, c, c.defaultExpression(), pose, resolve, false);
        return out;
    };
    // Picture pixels to the drawn image.
    auto where = [&](const QPointF& px) {
        return QPoint(int(300 + rect.left() + px.x() * rect.width() / kSize.width()),
                      int(860 + rect.top() + px.y() * rect.height() / kSize.height()));
    };

    // At rest the picture looks as drawn.
    const QImage still = draw(Pose{});
    EXPECT_TRUE(near(still.pixelColor(where({58, 140})), kLeftArm));
    EXPECT_TRUE(near(still.pixelColor(where({100, 170})), kBody));
    EXPECT_TRUE(near(still.pixelColor(where({100, 50})), kHead));

    // Waving: the arm goes up, and the body where it was is clear.
    Pose wave;
    wave.leftShoulder = 160;
    const QImage waving = draw(wave);
    const auto t = boneTransforms(figureJoints(), 0, wave, {});
    const QPointF hand = t[int(Bone::LeftForearm)].map(QPointF(52, 210));
    EXPECT_TRUE(near(waving.pixelColor(where(hand)), kLeftArm)) << waving.pixelColor(where(hand)).name().toStdString();
    EXPECT_EQ(waving.pixelColor(where({52, 210})), QColor(Qt::white));

    // Walking shows the bent standing picture, not the walking one.
    Pose step;
    step.leftHip = 14;
    step.leftKnee = -24;
    const QImage walking = draw(step);
    EXPECT_TRUE(near(walking.pixelColor(where({100, 170})), kBody));
    // Wider than the picture: arms can reach out.
    EXPECT_GT(picturesBounds(c, resolve).width(), rect.width() * 1.4);
}

// Draws a real rigged picture in several poses when CF_TEST_RIG_PICTURE
// names a picture and CF_TEST_RIG_JOINTS gives its 13 joints as fractions
// ("x,y;x,y;…"); CF_TEST_RIG_OUT keeps the strip of poses.
TEST(Rig, RealPicture)
{
    const QString file = qEnvironmentVariable("CF_TEST_RIG_PICTURE");
    if (file.isEmpty())
        GTEST_SKIP() << "set CF_TEST_RIG_PICTURE and CF_TEST_RIG_JOINTS";
    const QImage img(file);
    ASSERT_FALSE(img.isNull());
    CharacterPicture pic{kStandRole, s("real")};
    if (qEnvironmentVariable("CF_TEST_RIG_JOINTS") == QLatin1String("auto")) {
        pic.joints = findTPoseJoints(img);
        for (const QPointF& j : pic.joints)
            std::cout << int(j.x() * img.width()) << "," << int(j.y() * img.height()) << " ";
        std::cout << "\n";
    }
    for (const QString& pair : qEnvironmentVariable("CF_TEST_RIG_JOINTS").split(u';', Qt::SkipEmptyParts)) {
        if (pair == QLatin1String("auto"))
            break;
        const QStringList xy = pair.split(u',');
        ASSERT_EQ(xy.size(), 2);
        pic.joints << QPointF(xy[0].toDouble(), xy[1].toDouble());
    }
    pic.facing = qEnvironmentVariableIntValue("CF_TEST_RIG_FACING");
    ASSERT_TRUE(pic.isRigged());
    Character c = makeCharacter(s("Real"), CharacterKind::Image);
    c.pictures = {pic};
    const ImageResolver resolve = [&](const QString&) { return img; };

    QList<Pose> poses;
    poses << Pose{};
    Pose wave;
    wave.rightShoulder = 150;
    wave.rightElbow = -30;
    wave.headTilt = -6;
    poses << wave;
    Pose step1;
    step1.leftHip = 14;
    step1.leftKnee = -24;
    step1.leftShoulder = -12;
    step1.rightShoulder = 12;
    step1.bodyOffset = QPointF(0, -5);
    poses << step1;
    Pose step2 = step1;
    std::swap(step2.leftHip, step2.rightHip);
    std::swap(step2.leftKnee, step2.rightKnee);
    std::swap(step2.leftShoulder, step2.rightShoulder);
    poses << step2;
    Pose crouch;
    crouch.bodyOffset = QPointF(0, 60);
    crouch.leftShoulder = crouch.rightShoulder = 25;
    crouch.leftElbow = crouch.rightElbow = 35;
    poses << crouch;
    Pose cheer;
    cheer.leftShoulder = cheer.rightShoulder = 160;
    poses << cheer;

    const int cell = 420;
    QImage out(cell * int(poses.size()), 900, QImage::Format_ARGB32);
    out.fill(QColor(200, 225, 200));
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing, true);
    for (int i = 0; i < poses.size(); ++i) {
        p.save();
        p.translate(cell * i + cell / 2.0, 860);
        p.scale(1.9, 1.9);
        paintCharacter(p, c, c.defaultExpression(), poses[i], resolve, true);
        p.restore();
    }
    p.end();
    if (const QString keep = qEnvironmentVariable("CF_TEST_RIG_OUT"); !keep.isEmpty())
        out.save(keep);
    if (const QString dir = qEnvironmentVariable("CF_TEST_RIG_PIECES"); !dir.isEmpty()) {
        const RigPieces pieces = rigPiecesFor(img, pic);
        for (const RigPiece& piece : pieces.pieces)
            piece.image.save(QStringLiteral("%1/piece-%2-%3-%4.png").arg(dir).arg(int(piece.bone)).arg(piece.topLeft.x()).arg(piece.topLeft.y()));
    }
}

// Arms and legs bend smoothly at elbows and knees (TD-045): the bent limb
// has no gap at the joint and its whole length is drawn.
TEST(Rig, LimbsBendSmoothlyAtTheJoint)
{
    const QImage img = figure();
    const CharacterPicture pic = riggedPicture();
    const RigPieces pieces = rigPiecesFor(img, pic);
    ASSERT_EQ(pieces.limbs.size(), 4);
    ASSERT_NE(pieces.limb(Bone::LeftUpperArm), nullptr);
    EXPECT_EQ(pieces.limb(Bone::LeftUpperArm)->lower, Bone::LeftForearm);

    Pose bent;
    bent.leftElbow = -70;
    const QRectF rect(0, 0, kSize.width(), kSize.height()); // one unit per pixel
    QImage out(kSize * 2, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::white);
    QPainter p(&out);
    p.translate(100, 0);
    paintRigged(p, img, pic, rect, bent, {});
    p.end();
    // Along the bent forearm, from the elbow to the hand: arm colour all the way.
    const auto t = boneTransforms(figureJoints(), 0, bent, {});
    const QPointF elbow = figureJoints()[kLeftElbow], hand = figureJoints()[kLeftHand];
    int arm = 0, samples = 0;
    for (double f = 0.0; f <= 1.0; f += 0.05) {
        const QPointF src = elbow + (hand - elbow) * f;
        // Upper side of the joint moves with the upper arm, the rest with the forearm.
        const QPointF at = (f < 0.15 ? t[int(Bone::LeftUpperArm)] : t[int(Bone::LeftForearm)]).map(src) + QPointF(100, 0);
        ++samples;
        arm += near(out.pixelColor(at.toPoint()), kLeftArm, 60) ? 1 : 0;
    }
    EXPECT_GE(arm, samples - 1) << arm << " of " << samples;
    // The elbow's outside corner is filled (no notch).
    const QPointF outside = t[int(Bone::LeftUpperArm)].map(elbow + QPointF(-4, 3)) + QPointF(100, 0);
    EXPECT_TRUE(near(out.pixelColor(outside.toPoint()), kLeftArm, 60)) << out.pixelColor(outside.toPoint()).name().toStdString();
}

// A T-pose picture (TD-046): the joints are found by themselves, and the
// arms hang down when the pose says nothing.
TEST(Rig, TPosePictures)
{
    // A figure with its arms straight out.
    QImage img(400, 420, QImage::Format_ARGB32);
    img.fill(Qt::transparent);
    {
        QPainter p(&img);
        p.setPen(QPen(kLeftArm, 16, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(20, 110), QPointF(380, 110)); // both arms
        p.setPen(QPen(kLeftLeg, 26, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(185, 250), QPointF(170, 400));
        p.drawLine(QPointF(215, 250), QPointF(230, 400));
        p.setPen(Qt::NoPen);
        p.setBrush(kBody);
        p.drawRect(QRectF(160, 95, 80, 160));
        p.setBrush(kHead);
        p.drawEllipse(QPointF(200, 55), 32, 36);
        p.drawRect(QRectF(192, 85, 16, 14)); // neck
    }
    const QList<QPointF> j = findTPoseJoints(img);
    ASSERT_EQ(j.size(), kRigJointCount);
    auto px = [&](int k) { return QPointF(j[k].x() * 400, j[k].y() * 420); };
    EXPECT_NEAR(px(kNeck).x(), 200, 8);
    EXPECT_NEAR(px(kNeck).y(), 92, 12);
    EXPECT_NEAR(px(kLeftHand).x(), 35, 15);
    EXPECT_NEAR(px(kLeftHand).y(), 110, 6);
    EXPECT_NEAR(px(kRightHand).x(), 365, 15);
    EXPECT_LT(px(kLeftShoulder).x(), 200);
    EXPECT_GT(px(kLeftShoulder).x(), 155);
    EXPECT_LT(px(kLeftElbow).x(), px(kLeftShoulder).x() - 40);
    EXPECT_NEAR(px(kLeftFoot).y(), 385, 15);
    EXPECT_NEAR(px(kLeftFoot).x(), 171, 10);
    EXPECT_NEAR(px(kRightFoot).x(), 229, 10);
    EXPECT_GT(px(kLeftHip).y(), 230);
    EXPECT_LT(px(kLeftKnee).y(), px(kLeftFoot).y());
    EXPECT_GT(px(kLeftKnee).y(), px(kLeftHip).y());

    // Standing, the arms hang down; held out at 90°, as drawn.
    QList<QPointF> jp;
    for (int k = 0; k < kRigJointCount; ++k)
        jp << px(k);
    auto t = boneTransforms(jp, 0, Pose{}, {});
    const QPointF hand = t[int(Bone::LeftForearm)].map(px(kLeftHand));
    EXPECT_GT(hand.y(), px(kLeftShoulder).y() + 80); // below the shoulder
    Pose out;
    out.leftShoulder = 80;
    t = boneTransforms(jp, 0, out, {});
    EXPECT_NEAR(t[int(Bone::LeftForearm)].map(px(kLeftHand)).y(), px(kLeftHand).y(), 12);

    // Not a T-pose: nothing found.
    EXPECT_TRUE(findTPoseJoints(figure()).isEmpty());
    EXPECT_TRUE(findTPoseJoints(QImage()).isEmpty());
}
