// Phase 8: parallax — object depth and camera moves (TD-029).

#include "core/scene/AnimationPresets.h"
#include "core/scene/Scene.h"
#include "core/scene/SceneAnimation.h"
#include "core/scene/SceneRenderer.h"
#include "core/scene/SceneTemplates.h"

#include <QDir>
#include <QPainter>

#include <gtest/gtest.h>

#include <cmath>

using namespace cf;
using namespace cf::scene;

namespace {

QString s(const char* text) { return QString::fromUtf8(text); }

const QSizeF kVideo(1280, 720);

/// Where a scene point is on the screen for a camera (pixels from the
/// top-left of the picture).
QPointF onScreen(const QPointF& p, const Camera& camera)
{
    return (p - camera.center) * camera.zoom + QPointF(kVideo.width() / 2, kVideo.height() / 2);
}

SceneObject box(double depth, const QPointF& at)
{
    SceneObject o = makeShapeObject(ShapeType::Rectangle, s("Box"), QRectF(at - QPointF(50, 50), QSizeF(100, 100)),
                                    Qt::red);
    o.depth = depth;
    return o;
}

int countColour(const QImage& img, QColor colour)
{
    int n = 0;
    const QRgb want = colour.rgba();
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x)
            n += img.pixel(x, y) == want ? 1 : 0;
    return n;
}

} // namespace

TEST(Parallax, DepthIsSavedAndChecked)
{
    Scene sc = makeScene(s("Depth"), kVideo);
    sc.objects << box(1.0, {100, 100}) << box(0.35, {200, 200});
    const QJsonObject json = sc.toJson();
    const QJsonArray objects = json.value(s("objects")).toArray();
    EXPECT_FALSE(objects.at(0).toObject().contains(s("depth"))); // default not written
    EXPECT_DOUBLE_EQ(objects.at(1).toObject().value(s("depth")).toDouble(), 0.35);
    auto back = Scene::fromJson(json);
    ASSERT_TRUE(back.ok());
    EXPECT_EQ(back.value(), sc);

    QJsonObject bad = json;
    QJsonArray list = objects;
    QJsonObject o = list.at(0).toObject();
    o[s("depth")] = 9.0;
    list[0] = o;
    o = list.at(1).toObject();
    o[s("depth")] = -2.0;
    list[1] = o;
    bad[s("objects")] = list;
    auto fixed = Scene::fromJson(bad);
    ASSERT_TRUE(fixed.ok());
    EXPECT_DOUBLE_EQ(fixed.value().objects.at(0).depth, kMaxDepth);
    EXPECT_DOUBLE_EQ(fixed.value().objects.at(1).depth, kMinDepth);
}

TEST(Parallax, FarLayersMoveAndZoomLess)
{
    Camera rest{{640, 360}, 1.0};
    Camera moved{{740, 360}, 1.0};
    Scene sc = makeScene(s("P"), kVideo);
    sc.camera = moved;
    sc.objects << box(1.0, {300, 400}) << box(0.0, {300, 400}) << box(0.5, {300, 400}) << box(2.0, {300, 400});
    const Scene drawn = withParallax(sc, rest);
    // Depth 1: where it was placed. Depth 0: same place on the screen.
    // Depth 0.5: half the camera move. Depth 2: twice.
    EXPECT_EQ(drawn.objects.at(0).position, QPointF(300, 400));
    EXPECT_EQ(onScreen(drawn.objects.at(1).position, moved), onScreen({300, 400}, rest));
    EXPECT_NEAR(drawn.objects.at(2).position.x(), 350, 1e-9);
    EXPECT_NEAR(drawn.objects.at(3).position.x(), 200, 1e-9);
    for (const SceneObject& o : drawn.objects)
        EXPECT_DOUBLE_EQ(o.scale, 1.0);

    // Zooming in 2×: depth 0 keeps its size and place on the screen, depth
    // 1 doubles, depth 0.5 grows by √2.
    Camera zoomed{{640, 360}, 2.0};
    sc.camera = zoomed;
    const Scene z = withParallax(sc, rest);
    EXPECT_DOUBLE_EQ(z.objects.at(0).scale, 1.0);
    EXPECT_NEAR(z.objects.at(1).scale * zoomed.zoom, 1.0, 1e-12);
    const QPointF a = onScreen(z.objects.at(1).position, zoomed);
    const QPointF b = onScreen({300, 400}, rest);
    EXPECT_NEAR(a.x(), b.x(), 1e-9);
    EXPECT_NEAR(a.y(), b.y(), 1e-9);
    EXPECT_NEAR(z.objects.at(2).scale * zoomed.zoom, std::sqrt(2.0), 1e-12);

    // The transform agrees with the moved objects, and undoing gives back
    // the real values.
    sc.camera = Camera{{900, 200}, 1.7};
    const Scene both = withParallax(sc, rest);
    for (int i = 0; i < sc.objects.size(); ++i) {
        const SceneObject& real = sc.objects.at(i);
        const QPointF mapped = parallaxTransform(real.depth, sc.camera, rest).map(real.position);
        EXPECT_NEAR(mapped.x(), both.objects.at(i).position.x(), 1e-9);
        EXPECT_NEAR(mapped.y(), both.objects.at(i).position.y(), 1e-9);
        const SceneObject back = withoutParallax(both.objects.at(i), sc.camera, rest);
        EXPECT_NEAR(back.position.x(), real.position.x(), 1e-9);
        EXPECT_NEAR(back.position.y(), real.position.y(), 1e-9);
        EXPECT_NEAR(back.scale, real.scale, 1e-12);
    }
    // At the rest camera nothing moves.
    sc.camera = rest;
    EXPECT_EQ(withParallax(sc, rest), sc);
}

TEST(Parallax, RestCameraIsTheFirstFrame)
{
    Scene sc = makeSceneFromTemplate(s("park"), s("Park"), kVideo);
    EXPECT_EQ(restCamera(sc), sc.camera);
    EXPECT_EQ(sceneToDraw(sc, 0), sc); // still scene: drawn as placed

    auto moved = applyCameraMove(sc, s("camera-pan-right"), 24, 48, kVideo);
    ASSERT_TRUE(moved.ok()) << moved.error().toStdString();
    const Scene& m = moved.value();
    EXPECT_EQ(restCamera(m), sc.camera);
    EXPECT_EQ(sceneToDraw(m, 0), sceneAtFrame(m, 0));
    EXPECT_EQ(sceneToDraw(m, 24), sceneAtFrame(m, 24)); // the move has not started yet
    const Scene end = sceneToDraw(m, 72);
    // The sky stays put on the screen; the bench (depth 1) does not move.
    for (const SceneObject& o : end.objects) {
        const SceneObject* placed = sc.object(o.id);
        if (o.name == s("Sky"))
            EXPECT_EQ(onScreen(o.position, end.camera), onScreen(placed->position, sc.camera));
        if (o.name == s("Bench"))
            EXPECT_EQ(o.position, placed->position);
    }
}

TEST(Parallax, CameraMoves)
{
    const Scene sc = makeScene(s("C"), kVideo);
    const QList<AnimationPreset> moves = cameraMoves();
    EXPECT_EQ(moves.size(), 5);
    for (const AnimationPreset& p : moves) {
        EXPECT_TRUE(isCameraMove(p.id));
        auto r = applyCameraMove(sc, p.id, 0, 48, kVideo);
        ASSERT_TRUE(r.ok()) << p.id.toStdString();
        EXPECT_NE(sceneAtFrame(r.value(), 48).camera, sc.camera) << p.id.toStdString();
        EXPECT_EQ(sceneAtFrame(r.value(), 0).camera, sc.camera) << p.id.toStdString();
        EXPECT_TRUE(validateScene(r.value()).ok());
    }
    EXPECT_FALSE(isCameraMove(s("walk")));

    auto pan = applyCameraMove(sc, s("camera-pan-left"), 12, 24, kVideo);
    ASSERT_TRUE(pan.ok());
    EXPECT_DOUBLE_EQ(sceneAtFrame(pan.value(), 36).camera.center.x(), sc.camera.center.x() - 320);
    EXPECT_DOUBLE_EQ(sceneAtFrame(pan.value(), 6).camera.center.x(), sc.camera.center.x()); // held until 12
    EXPECT_EQ(pan.value().animation.track(anim::kCameraTarget, anim::Property::CameraY), nullptr); // not moved
    EXPECT_EQ(pan.value().animation.track(anim::kCameraTarget, anim::Property::CameraZoom), nullptr);

    // Moves chain: zoom in after the pan starts from where the pan ended.
    auto zoom = applyCameraMove(pan.value(), s("camera-zoom-in"), 36, 24, kVideo);
    ASSERT_TRUE(zoom.ok());
    const Camera end = sceneAtFrame(zoom.value(), 60).camera;
    EXPECT_DOUBLE_EQ(end.zoom, 1.4);
    EXPECT_DOUBLE_EQ(end.center.x(), sc.camera.center.x() - 320);
    EXPECT_GE(zoom.value().animation.durationFrames, 61);

    EXPECT_FALSE(applyCameraMove(sc, s("camera-spin"), 0, 10, kVideo).ok());
    EXPECT_FALSE(applyCameraMove(sc, s("camera-pan-left"), 0, 0, kVideo).ok());
    EXPECT_FALSE(applyCameraMove(sc, s("camera-pan-left"), anim::kMaxDurationFrames, 10, kVideo).ok());
}

TEST(Parallax, TemplatesStayCoveredWhenTheCameraMoves)
{
    QImage strip;
    int column = 0;
    const QStringList ids{s("park"), s("night"), s("room"), s("beach")};
    for (const QString& id : ids) {
        const Scene sc = makeSceneFromTemplate(id, id, kVideo);
        bool hasFar = false;
        for (const SceneObject& o : sc.objects)
            hasFar = hasFar || o.depth < 1.0;
        EXPECT_TRUE(hasFar) << id.toStdString();

        // Half a picture to the right, then zoom out.
        auto a = applyCameraMove(sc, s("camera-pan-right"), 0, 24, kVideo);
        ASSERT_TRUE(a.ok());
        auto b = applyCameraMove(a.value(), s("camera-pan-right"), 24, 24, kVideo);
        ASSERT_TRUE(b.ok());
        auto c = applyCameraMove(b.value(), s("camera-zoom-out"), 48, 24, kVideo);
        ASSERT_TRUE(c.ok());
        SceneContext ctx;
        ctx.videoSize = kVideo;
        for (int frame : {48, 72}) {
            const QImage img = renderCameraFrame(sceneToDraw(c.value(), frame), ctx, QSize(160, 90));
            // No gaps: the empty scene colour never shows.
            EXPECT_EQ(countColour(img, sc.background), 0) << id.toStdString() << " frame " << frame;
            if (strip.isNull()) {
                strip = QImage(160 * 3, 90 * int(ids.size()), QImage::Format_ARGB32);
                strip.fill(Qt::white);
            }
        }
        QPainter p(&strip);
        p.drawImage(0, column * 90, renderCameraFrame(sceneToDraw(c.value(), 0), ctx, QSize(160, 90)));
        p.drawImage(160, column * 90, renderCameraFrame(sceneToDraw(c.value(), 48), ctx, QSize(160, 90)));
        p.drawImage(320, column * 90, renderCameraFrame(sceneToDraw(c.value(), 72), ctx, QSize(160, 90)));
        ++column;
    }
    const QString dir = qEnvironmentVariable("CF_SCREENSHOT_DIR");
    if (!dir.isEmpty()) {
        QDir().mkpath(dir);
        strip.save(QDir(dir).filePath(s("parallax-templates.png")));
    }
}
