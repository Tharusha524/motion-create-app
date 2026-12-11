#include "core/character/Character.h"
#include "core/scene/Scene.h"
#include "core/scene/SceneTemplates.h"

#include <QJsonArray>
#include <QJsonDocument>

#include <gtest/gtest.h>

using namespace cf;
using namespace cf::scene;

namespace {

const QSizeF kVideo(1280, 720);

Scene sampleScene()
{
    Scene s = makeScene(QStringLiteral("Morning"), kVideo);
    s.background = QColor(0x11, 0x22, 0x33);
    s.camera.center = QPointF(700, 400);
    s.camera.zoom = 1.5;

    character::Character c = character::makeCharacter(QStringLiteral("Bo"));
    SceneObject ch = makeCharacterObject(c, QPointF(300, 650), kVideo.height());
    ch.rotation = 12.5;
    ch.flipped = true;
    ch.expressionId = QStringLiteral("happy");
    ch.pose.headTilt = 8;
    ch.pose.leftShoulder = 45;
    s.objects << ch;

    SceneObject img = makeImageObject(QStringLiteral("asset-1"), QStringLiteral("Tree"), QSizeF(300, 500),
                                      QPointF(900, 360), kVideo);
    img.opacity = 0.5;
    img.locked = true;
    s.objects << img;

    SceneObject shape = makeShapeObject(ShapeType::Ellipse, QStringLiteral("Sun"), QRectF(10, 10, 100, 80),
                                        QColor(255, 200, 0, 200), QColor(255, 120, 0));
    shape.visible = false;
    s.objects << shape;
    return s;
}

} // namespace

TEST(SceneModel, JsonRoundTripKeepsEverything)
{
    const Scene s = sampleScene();
    auto loaded = Scene::fromJsonBytes(s.toJsonBytes());
    ASSERT_TRUE(loaded.ok()) << loaded.error().toStdString();
    EXPECT_EQ(loaded.value(), s);
    EXPECT_EQ(loaded.value().objects.size(), 3);
    EXPECT_EQ(loaded.value().objects.at(0).pose.leftShoulder, 45);
    EXPECT_EQ(loaded.value().objects.at(2).fill.alpha(), 200);
}

TEST(SceneModel, UnknownFieldsArePreserved)
{
    QJsonObject json = sampleScene().toJson();
    json[QStringLiteral("futureSetting")] = 42;
    QJsonArray objects = json.value(QStringLiteral("objects")).toArray();
    QJsonObject first = objects.at(0).toObject();
    first[QStringLiteral("futureObjectField")] = QStringLiteral("x");
    objects[0] = first;
    json[QStringLiteral("objects")] = objects;

    auto loaded = Scene::fromJson(json);
    ASSERT_TRUE(loaded.ok()) << loaded.error().toStdString();
    const QJsonObject again = loaded.value().toJson();
    EXPECT_EQ(again.value(QStringLiteral("futureSetting")).toInt(), 42);
    EXPECT_EQ(again.value(QStringLiteral("objects")).toArray().at(0).toObject().value(
                  QStringLiteral("futureObjectField")).toString(),
              QStringLiteral("x"));
}

TEST(SceneModel, RejectsDamagedAndInvalidFiles)
{
    EXPECT_FALSE(Scene::fromJsonBytes("{ not json").ok());
    EXPECT_FALSE(Scene::fromJsonBytes("[]").ok());
    EXPECT_FALSE(Scene::fromJsonBytes(R"({"format":"something-else","formatVersion":1})").ok());

    QJsonObject newer = sampleScene().toJson();
    newer[QStringLiteral("formatVersion")] = kSceneFormatVersion + 1;
    auto r = Scene::fromJson(newer);
    ASSERT_FALSE(r.ok());
    EXPECT_TRUE(r.error().contains(QStringLiteral("newer version")));

    QJsonObject badKind = sampleScene().toJson();
    QJsonArray objects = badKind.value(QStringLiteral("objects")).toArray();
    QJsonObject o = objects.at(0).toObject();
    o[QStringLiteral("kind")] = QStringLiteral("spaceship");
    objects[0] = o;
    badKind[QStringLiteral("objects")] = objects;
    EXPECT_FALSE(Scene::fromJson(badKind).ok());
}

TEST(SceneModel, ValidationLimits)
{
    Scene s = sampleScene();
    EXPECT_TRUE(validateScene(s).ok());

    Scene noName = s;
    noName.name.clear();
    EXPECT_FALSE(validateScene(noName).ok());

    Scene longName = s;
    longName.name = QString(kMaxSceneNameLength + 1, QLatin1Char('a'));
    EXPECT_FALSE(validateScene(longName).ok());

    Scene badScale = s;
    badScale.objects[0].scale = 0;
    EXPECT_FALSE(validateScene(badScale).ok());

    Scene far = s;
    far.objects[1].position = QPointF(kMaxCoordinate * 2, 0);
    EXPECT_FALSE(validateScene(far).ok());

    Scene dupIds = s;
    dupIds.objects[1].id = dupIds.objects[0].id;
    EXPECT_FALSE(validateScene(dupIds).ok());

    Scene tooMany = makeScene(QStringLiteral("Many"), kVideo);
    for (int i = 0; i <= kMaxObjectsPerScene; ++i)
        tooMany.objects << makeShapeObject(ShapeType::Rectangle, QStringLiteral("R"), QRectF(0, 0, 10, 10), Qt::red);
    EXPECT_FALSE(validateScene(tooMany).ok());
}

TEST(SceneModel, FactoriesAndCamera)
{
    const Scene s = makeScene(QStringLiteral("  Blank  "), kVideo);
    EXPECT_EQ(s.name, QStringLiteral("Blank"));
    EXPECT_EQ(cameraRect(s.camera, kVideo), QRectF(0, 0, 1280, 720));

    Camera zoomed{QPointF(640, 360), 2.0};
    EXPECT_EQ(cameraRect(zoomed, kVideo), QRectF(320, 180, 640, 360));

    // Large images are fitted inside the frame, keeping their shape.
    const SceneObject big =
        makeImageObject(QStringLiteral("a"), QStringLiteral("Big"), QSizeF(4000, 1000), QPointF(), kVideo);
    EXPECT_DOUBLE_EQ(big.size.width(), 1280);
    EXPECT_DOUBLE_EQ(big.size.height(), 320);

    const SceneObject copy = duplicateObject(big);
    EXPECT_NE(copy.id, big.id);
    EXPECT_EQ(copy.name, QStringLiteral("Big copy"));
    EXPECT_EQ(copy.position, big.position + QPointF(30, 30));
}

TEST(SceneModel, TemplatesAreValidAndEditable)
{
    const auto templates = sceneTemplates();
    ASSERT_GE(templates.size(), 5);
    for (const SceneTemplate& t : templates) {
        for (const QSizeF& video : {QSizeF(1920, 1080), QSizeF(1080, 1920), QSizeF(640, 480)}) {
            const Scene s = makeSceneFromTemplate(t.id, t.name, video);
            EXPECT_TRUE(validateScene(s).ok()) << t.id.toStdString();
            EXPECT_EQ(s.name, t.name);
            for (const SceneObject& o : s.objects)
                EXPECT_EQ(o.kind, SceneObjectKind::Shape) << "templates must not use files";
            auto loaded = Scene::fromJsonBytes(s.toJsonBytes());
            ASSERT_TRUE(loaded.ok()) << t.id.toStdString();
        }
    }
    EXPECT_TRUE(makeSceneFromTemplate(QStringLiteral("blank"), QStringLiteral("B"), kVideo).objects.isEmpty());
    EXPECT_GT(makeSceneFromTemplate(QStringLiteral("park"), QStringLiteral("P"), kVideo).objects.size(), 5);
    EXPECT_TRUE(makeSceneFromTemplate(QStringLiteral("unknown"), QStringLiteral("U"), kVideo).objects.isEmpty());
}
