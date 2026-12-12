// Phase 8: lighting and shadows (TD-030).

#include "core/character/Character.h"
#include "core/scene/Lighting.h"
#include "core/scene/Scene.h"
#include "core/scene/SceneAnimation.h"
#include "core/scene/SceneRenderer.h"
#include "core/scene/SceneTemplates.h"
#include "support/TestSupport.h"

#include <QDir>
#include <QElapsedTimer>
#include <QPainter>

#include <gtest/gtest.h>

#include <iostream>

using namespace cf;
using namespace cf::scene;

namespace {

QString s(const char* text) { return QString::fromUtf8(text); }

const QSizeF kVideo(1280, 720);

struct World {
    character::Character mia = character::makeCharacter(s("Mia"));
    SceneContext ctx;

    World()
    {
        ctx.videoSize = kVideo;
        ctx.characters = [this](const QString& id) { return id == mia.id ? &mia : nullptr; };
    }
    Scene withMia(const QString& templateId, double x = 520)
    {
        Scene sc = makeSceneFromTemplate(templateId, templateId, kVideo);
        sc.objects << makeCharacterObject(mia, QPointF(x, 650), kVideo.height());
        return sc;
    }
    QImage render(const Scene& sc, QSize size = QSize(640, 360)) const { return renderCameraFrame(sc, ctx, size); }
};

double brightnessOf(const QImage& img, const QRect& r)
{
    double sum = 0;
    int n = 0;
    for (int y = r.top(); y <= r.bottom(); ++y)
        for (int x = r.left(); x <= r.right(); ++x) {
            const QColor c = img.pixelColor(x, y);
            sum += 0.299 * c.red() + 0.587 * c.green() + 0.114 * c.blue();
            ++n;
        }
    return n ? sum / n : 0;
}

int differingPixels(const QImage& a, const QImage& b, const QRect& r)
{
    int n = 0;
    for (int y = r.top(); y <= r.bottom(); ++y)
        for (int x = r.left(); x <= r.right(); ++x)
            n += a.pixel(x, y) != b.pixel(x, y) ? 1 : 0;
    return n;
}

} // namespace

TEST(Lighting, PresetsAndJson)
{
    const QList<LightingPreset> presets = lightingPresets();
    ASSERT_EQ(presets.size(), 6);
    EXPECT_EQ(presets.first().id, s("none"));
    EXPECT_TRUE(presets.first().lighting.isNeutral());
    for (const LightingPreset& p : presets) {
        EXPECT_FALSE(p.name.isEmpty());
        EXPECT_EQ(lightingPreset(p.id), p.lighting);
        EXPECT_EQ(matchingLightingPreset(p.lighting), p.id);
        Lighting turned = p.lighting;
        turned.shadowAngle = -60; // the direction does not change the preset
        EXPECT_EQ(matchingLightingPreset(turned), p.id);
        EXPECT_EQ(lightingFromJson(lightingToJson(p.lighting)), p.lighting) << p.id.toStdString();
        if (p.id != s("none"))
            EXPECT_FALSE(p.lighting.isNeutral()) << p.id.toStdString();
    }
    Lighting custom = lightingPreset(s("night"));
    custom.brightness = 0.5;
    EXPECT_TRUE(matchingLightingPreset(custom).isEmpty());

    QJsonObject bad = lightingToJson(custom);
    bad[s("brightness")] = 99.0;
    bad[s("shadowAngle")] = -500.0;
    bad[s("tintAmount")] = s("lots");
    bad[s("tint")] = s("not a colour");
    const Lighting fixed = lightingFromJson(bad);
    EXPECT_DOUBLE_EQ(fixed.brightness, kMaxBrightness);
    EXPECT_DOUBLE_EQ(fixed.shadowAngle, -kMaxShadowAngle);
    EXPECT_DOUBLE_EQ(fixed.tintAmount, 0.0);
    EXPECT_FALSE(fixed.tint.isValid());
}

TEST(Lighting, SceneAndObjectsSaveTheirLight)
{
    World w;
    Scene sc = w.withMia(s("night"));
    EXPECT_EQ(matchingLightingPreset(sc.lighting), s("night"));
    const SceneObject& mia = sc.objects.last();
    EXPECT_TRUE(mia.castShadow); // characters cast shadows by default
    bool lamp = false;
    for (const SceneObject& o : sc.objects)
        lamp = lamp || (o.name == s("Lamp light") && o.glow > 0.9);
    EXPECT_TRUE(lamp);

    auto back = Scene::fromJson(sc.toJson());
    ASSERT_TRUE(back.ok());
    EXPECT_EQ(back.value(), sc);

    // Defaults are not written; old files get the kind's default.
    const QJsonObject json = sc.toJson();
    const QJsonArray objects = json.value(s("objects")).toArray();
    EXPECT_FALSE(objects.last().toObject().contains(s("shadow")));
    EXPECT_FALSE(objects.first().toObject().contains(s("glow")));
    Scene plain = makeScene(s("Plain"), kVideo);
    EXPECT_FALSE(plain.toJson().contains(s("lighting")));
    QJsonObject turnedOff = json;
    QJsonArray list = objects;
    QJsonObject o = list.last().toObject();
    o[s("shadow")] = false;
    o[s("glow")] = 4.0;
    list[list.size() - 1] = o;
    turnedOff[s("objects")] = list;
    auto off = Scene::fromJson(turnedOff);
    ASSERT_TRUE(off.ok());
    EXPECT_FALSE(off.value().objects.last().castShadow);
    EXPECT_DOUBLE_EQ(off.value().objects.last().glow, 1.0);
}

TEST(Lighting, ShadowsFallOnTheGroundAtTheLightsAngle)
{
    World w;
    Scene sc = w.withMia(s("blank"));
    const SceneObject mia = sc.objects.last();
    Lighting light = lightingPreset(s("day"));

    // Straight back: the feet stay, the head lands above the feet, flat.
    light.shadowAngle = 0;
    light.shadowLength = 1.0;
    const QTransform back = shadowTransform(mia, w.ctx, light);
    EXPECT_EQ(back.map(mia.position), mia.position);
    const QPointF head = back.map(mia.position - QPointF(0, 400));
    EXPECT_NEAR(head.x(), mia.position.x(), 1e-9);
    EXPECT_NEAR(head.y(), mia.position.y() - 400 * 0.45, 1e-9);
    // To the right and to the left.
    light.shadowAngle = 45;
    EXPECT_GT(shadowTransform(mia, w.ctx, light).map(mia.position - QPointF(0, 400)).x(), mia.position.x() + 100);
    light.shadowAngle = -45;
    EXPECT_LT(shadowTransform(mia, w.ctx, light).map(mia.position - QPointF(0, 400)).x(), mia.position.x() - 100);

    // Drawn: a darker patch beside the feet only when shadows are on and
    // the object casts one.
    light.shadowAngle = 60;
    light.shadowOpacity = 0.5;
    light.tintAmount = 0;
    sc.lighting = light;
    const QImage lit = w.render(sc);
    Scene none = sc;
    none.lighting.shadows = false;
    const QImage flat = w.render(none);
    // Mia stands at x 520 of 1280 → 260 in the 640-wide picture, feet at y 325.
    const QRect besideFeet(300, 300, 60, 22);
    EXPECT_LT(brightnessOf(lit, besideFeet), brightnessOf(flat, besideFeet) - 10);
    Scene noCast = sc;
    noCast.objects.last().castShadow = false;
    EXPECT_EQ(differingPixels(w.render(noCast), flat, QRect(0, 0, 640, 360)), 0);
    // Shapes can cast shadows too.
    Scene box = makeScene(s("Box"), kVideo);
    box.objects << makeShapeObject(ShapeType::Rectangle, s("Box"), QRectF(500, 400, 200, 250), Qt::red);
    box.lighting = light;
    const QImage boxFlat = w.render(box);
    box.objects.last().castShadow = true;
    EXPECT_GT(differingPixels(w.render(box), boxFlat, QRect(0, 0, 640, 360)), 200);
}

TEST(Lighting, TintBrightnessAndGlows)
{
    World w;
    Scene sc = makeSceneFromTemplate(s("park"), s("Park"), kVideo);
    Scene neutral = sc;
    neutral.lighting = {};
    const QRect whole(0, 0, 640, 360);
    const double plain = brightnessOf(w.render(neutral), whole);

    Scene night = sc;
    night.lighting = lightingPreset(s("night"));
    EXPECT_LT(brightnessOf(w.render(night), whole), plain * 0.7);
    // Night is blue: blue is reduced least.
    const QColor sky = w.render(night).pixelColor(20, 20);
    const QColor daySky = w.render(neutral).pixelColor(20, 20);
    EXPECT_GT(double(sky.blue()) / daySky.blue(), double(sky.red()) / daySky.red());

    Scene bright = neutral;
    bright.lighting.brightness = 1.4;
    EXPECT_GT(brightnessOf(w.render(bright), whole), plain + 5);

    // A glowing object lights up its surroundings, more at night.
    Scene dark = makeScene(s("Dark"), kVideo);
    dark.background = QColor(30, 30, 50);
    dark.lighting = lightingPreset(s("night"));
    dark.objects << makeShapeObject(ShapeType::Ellipse, s("Lamp"), QRectF(600, 300, 60, 60), QColor(255, 220, 140));
    const QRect around(270, 130, 100, 100); // the lamp is at 315,165 in the small picture
    const double unlit = brightnessOf(w.render(dark), around);
    dark.objects.last().glow = 1.0;
    EXPECT_GT(brightnessOf(w.render(dark), around), unlit + 20);
    // Neutral light and no glows: exactly as before this feature.
    Scene old = makeScene(s("Old"), kVideo);
    old.objects << makeShapeObject(ShapeType::Rectangle, s("Box"), QRectF(100, 100, 300, 200), Qt::blue);
    QImage expected(640, 360, QImage::Format_ARGB32_Premultiplied);
    expected.fill(old.background);
    {
        QPainter p(&expected);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.scale(0.5, 0.5);
        for (const SceneObject& o : old.objects)
            paintObject(p, o, w.ctx);
    }
    EXPECT_EQ(differingPixels(w.render(old), expected, whole), 0);
}

TEST(Lighting, TemplatesAreLitAndFast)
{
    World w;
    QImage sheet(640 * 2, 360 * 3, QImage::Format_ARGB32);
    sheet.fill(Qt::white);
    QPainter sp(&sheet);
    int i = 0;
    for (const QString& id : {s("park"), s("night"), s("room"), s("beach")}) {
        Scene sc = w.withMia(id);
        EXPECT_FALSE(sc.lighting.isNeutral()) << id.toStdString();
        EXPECT_TRUE(sc.lighting.shadows) << id.toStdString();
        sp.drawImage((i % 2) * 640, (i / 2) * 360, w.render(sc));
        ++i;
    }
    // Evening and morning in the park.
    for (const QString& id : {s("evening"), s("morning")}) {
        Scene sc = w.withMia(s("park"));
        const double angle = sc.lighting.shadowAngle;
        sc.lighting = lightingPreset(id);
        sc.lighting.shadowAngle = angle;
        sp.drawImage((i % 2) * 640, (i / 2) * 360, w.render(sc));
        ++i;
    }
    sp.end();
    const QString dir = qEnvironmentVariable("CF_SCREENSHOT_DIR");
    if (!dir.isEmpty()) {
        QDir().mkpath(dir);
        sheet.save(QDir(dir).filePath(s("lighting-templates.png")));
    }

    // A lit full-HD frame with three characters stays quick.
    Scene busy = w.withMia(s("night"), 300);
    busy.objects << makeCharacterObject(w.mia, QPointF(640, 650), 720) << makeCharacterObject(w.mia, {980, 650}, 720);
    QElapsedTimer t;
    t.start();
    for (int k = 0; k < 5; ++k)
        w.render(busy, QSize(1920, 1080));
    const double ms = t.elapsed() / 5.0;
    std::cout << "[ perf ] lit night frame, 3 characters, 1920x1080: " << ms << " ms\n";
    CF_EXPECT_FASTER_THAN(ms, 400);
}
