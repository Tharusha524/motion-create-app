#include "core/scene/SceneTemplates.h"

namespace cf::scene {

namespace {

/// Helper that works in fractions of the camera frame so templates fit any
/// video size and aspect ratio.
class Builder {
public:
    Builder(Scene& scene, const QSizeF& videoSize)
        : m_scene(scene)
        , m_frame(cameraRect(scene.camera, videoSize))
    {
    }

    /// x, y, w, h are fractions of the frame (0..1, may go outside).
    SceneObject& add(ShapeType shape, const QString& name, double x, double y, double w, double h, QColor fill,
                     QColor fill2 = {})
    {
        const QRectF r(m_frame.left() + x * m_frame.width(), m_frame.top() + y * m_frame.height(),
                       w * m_frame.width(), h * m_frame.height());
        m_scene.objects << makeShapeObject(shape, name, r, fill, fill2);
        return m_scene.objects.last();
    }

    /// Square-ish shape sized by frame height, centred at (cx, cy).
    SceneObject& addRound(ShapeType shape, const QString& name, double cx, double cy, double sizeH, QColor fill,
                          QColor fill2 = {})
    {
        const double s = sizeH * m_frame.height();
        const QRectF r(m_frame.left() + cx * m_frame.width() - s / 2, m_frame.top() + cy * m_frame.height() - s / 2,
                       s, s);
        m_scene.objects << makeShapeObject(shape, name, r, fill, fill2);
        return m_scene.objects.last();
    }

    SceneObject& last() { return m_scene.objects.last(); }

private:
    Scene& m_scene;
    QRectF m_frame;
};

void buildPark(Builder& b, Lighting& light)
{
    light = lightingPreset(QStringLiteral("day"));
    light.shadowAngle = -35; // the sun is on the right
    b.add(ShapeType::Rectangle, QStringLiteral("Sky"), -0.1, -0.1, 1.2, 0.8, QColor(0x7E, 0xC8, 0xF8),
          QColor(0xD6, 0xF0, 0xFF)).depth = 0.0;
    b.addRound(ShapeType::Ellipse, QStringLiteral("Sun"), 0.85, 0.16, 0.16, QColor(0xFF, 0xD5, 0x4F)).depth = 0.05;
    b.last().glow = 0.5;
    b.add(ShapeType::Ellipse, QStringLiteral("Cloud"), 0.12, 0.1, 0.18, 0.08, QColor(0xFF, 0xFF, 0xFF)).depth = 0.15;
    b.add(ShapeType::Ellipse, QStringLiteral("Cloud 2"), 0.5, 0.06, 0.14, 0.06, QColor(0xFF, 0xFF, 0xFF)).depth = 0.2;
    b.add(ShapeType::Ellipse, QStringLiteral("Hill"), -0.2, 0.5, 0.8, 0.4, QColor(0x8B, 0xD1, 0x6A)).depth = 0.4;
    b.add(ShapeType::Ellipse, QStringLiteral("Hill 2"), 0.45, 0.52, 0.8, 0.36, QColor(0x7C, 0xC4, 0x5C)).depth = 0.5;
    b.add(ShapeType::Rectangle, QStringLiteral("Grass"), -1.0, 0.68, 3.0, 1.0, QColor(0x6C, 0xBF, 0x4B),
          QColor(0x4E, 0x9A, 0x34));
    b.add(ShapeType::Rectangle, QStringLiteral("Path"), 0.42, 0.68, 0.16, 1.0, QColor(0xE8, 0xD3, 0xA2));
    b.add(ShapeType::Rectangle, QStringLiteral("Tree trunk"), 0.13, 0.42, 0.035, 0.3, QColor(0x8D, 0x5A, 0x34)).depth = 0.8;
    b.addRound(ShapeType::Ellipse, QStringLiteral("Tree top"), 0.147, 0.38, 0.26, QColor(0x3F, 0xA3, 0x4D)).depth = 0.8;
    b.add(ShapeType::Rectangle, QStringLiteral("Tree trunk 2"), 0.79, 0.46, 0.03, 0.25, QColor(0x8D, 0x5A, 0x34)).depth = 0.8;
    b.addRound(ShapeType::Ellipse, QStringLiteral("Tree top 2"), 0.805, 0.42, 0.2, QColor(0x4C, 0xB0, 0x58)).depth = 0.8;
    b.add(ShapeType::RoundedRect, QStringLiteral("Bench"), 0.64, 0.74, 0.12, 0.035, QColor(0xA8, 0x6B, 0x3C));
    b.last().castShadow = true;
}

void buildNight(Builder& b, Lighting& light)
{
    light = lightingPreset(QStringLiteral("night"));
    light.shadowAngle = -25; // moonlight from the right
    b.add(ShapeType::Rectangle, QStringLiteral("Night sky"), -0.1, -0.1, 1.2, 0.85, QColor(0x0E, 0x16, 0x3A),
          QColor(0x2C, 0x3B, 0x78)).depth = 0.0;
    b.addRound(ShapeType::Ellipse, QStringLiteral("Moon"), 0.8, 0.18, 0.16, QColor(0xFB, 0xF3, 0xC8)).depth = 0.05;
    b.last().glow = 0.5;
    const double stars[][2] = {{0.1, 0.1}, {0.25, 0.22}, {0.4, 0.08}, {0.55, 0.2}, {0.65, 0.1}, {0.92, 0.36},
                               {0.18, 0.38}, {0.48, 0.34}, {0.32, 0.05}, {0.7, 0.32}};
    int n = 1;
    for (const auto& s : stars)
        b.addRound(ShapeType::Ellipse, QStringLiteral("Star %1").arg(n++), s[0], s[1], 0.012, QColor(0xFF, 0xFF, 0xE8)).depth = 0.05;
    b.add(ShapeType::Triangle, QStringLiteral("Mountain"), -0.1, 0.38, 0.6, 0.4, QColor(0x23, 0x2B, 0x4F)).depth = 0.3;
    b.add(ShapeType::Triangle, QStringLiteral("Mountain 2"), 0.35, 0.44, 0.75, 0.34, QColor(0x1C, 0x23, 0x45)).depth = 0.45;
    b.add(ShapeType::Rectangle, QStringLiteral("Ground"), -1.0, 0.72, 3.0, 1.0, QColor(0x1F, 0x3A, 0x2C),
          QColor(0x12, 0x24, 0x1B));
    b.add(ShapeType::Rectangle, QStringLiteral("Lamp post"), 0.62, 0.42, 0.012, 0.32, QColor(0x3A, 0x3F, 0x4A));
    b.last().castShadow = true;
    b.addRound(ShapeType::Ellipse, QStringLiteral("Lamp light"), 0.626, 0.42, 0.05, QColor(0xFF, 0xE0, 0x8A));
    b.last().glow = 1.0;
}

void buildRoom(Builder& b, Lighting& light)
{
    light = lightingPreset(QStringLiteral("indoor"));
    light.shadowAngle = 20; // the window is on the left
    b.add(ShapeType::Rectangle, QStringLiteral("Wall"), -1.0, -1.0, 3.0, 1.75, QColor(0xF6, 0xE7, 0xCF),
          QColor(0xEC, 0xD6, 0xB4)).depth = 0.9;
    b.add(ShapeType::Rectangle, QStringLiteral("Floor"), -1.0, 0.72, 3.0, 1.0, QColor(0xB9, 0x84, 0x56),
          QColor(0x94, 0x63, 0x3B));
    b.add(ShapeType::Rectangle, QStringLiteral("Skirting"), -1.0, 0.71, 3.0, 0.02, QColor(0xFF, 0xFF, 0xFF)).depth = 0.9;
    b.add(ShapeType::RoundedRect, QStringLiteral("Window frame"), 0.1, 0.14, 0.26, 0.34, QColor(0xFF, 0xFF, 0xFF)).depth = 0.9;
    b.add(ShapeType::Rectangle, QStringLiteral("Window glass"), 0.115, 0.165, 0.23, 0.29, QColor(0x9F, 0xD8, 0xFF),
          QColor(0xD8, 0xF0, 0xFF)).depth = 0.9;
    b.add(ShapeType::RoundedRect, QStringLiteral("Picture"), 0.6, 0.18, 0.16, 0.16, QColor(0x5A, 0x7D, 0xB5)).depth = 0.9;
    b.add(ShapeType::RoundedRect, QStringLiteral("Sofa back"), 0.52, 0.5, 0.36, 0.14, QColor(0xD9, 0x5D, 0x5D));
    b.add(ShapeType::RoundedRect, QStringLiteral("Sofa seat"), 0.5, 0.6, 0.4, 0.12, QColor(0xC4, 0x4B, 0x4B));
    b.last().castShadow = true;
    b.add(ShapeType::RoundedRect, QStringLiteral("Rug"), 0.2, 0.82, 0.6, 0.08, QColor(0x6E, 0x9E, 0x7E));
}

void buildBeach(Builder& b, Lighting& light)
{
    light = lightingPreset(QStringLiteral("day"));
    light.shadowAngle = 40; // the sun is on the left
    b.add(ShapeType::Rectangle, QStringLiteral("Sky"), -0.1, -0.1, 1.2, 0.65, QColor(0x5B, 0xC0, 0xF2),
          QColor(0xC9, 0xEE, 0xFF)).depth = 0.0;
    b.addRound(ShapeType::Ellipse, QStringLiteral("Sun"), 0.18, 0.18, 0.18, QColor(0xFF, 0xC8, 0x3D)).depth = 0.05;
    b.last().glow = 0.5;
    b.add(ShapeType::Ellipse, QStringLiteral("Cloud"), 0.6, 0.1, 0.2, 0.07, QColor(0xFF, 0xFF, 0xFF)).depth = 0.15;
    b.add(ShapeType::Rectangle, QStringLiteral("Sea"), -1.0, 0.48, 3.0, 0.24, QColor(0x2E, 0x9C, 0xD6),
          QColor(0x1D, 0x74, 0xAE)).depth = 0.6;
    b.add(ShapeType::Rectangle, QStringLiteral("Sand"), -1.0, 0.68, 3.0, 1.0, QColor(0xF4, 0xDC, 0x9C),
          QColor(0xE5, 0xC2, 0x76));
    b.add(ShapeType::Rectangle, QStringLiteral("Umbrella pole"), 0.74, 0.5, 0.01, 0.3, QColor(0xFF, 0xFF, 0xFF));
    b.last().castShadow = true;
    b.add(ShapeType::Triangle, QStringLiteral("Umbrella"), 0.65, 0.44, 0.19, 0.1, QColor(0xFF, 0x6B, 0x6B));
    b.add(ShapeType::Ellipse, QStringLiteral("Ball"), 0.3, 0.8, 0.045, 0.08, QColor(0xFF, 0xD9, 0x3D));
    b.last().castShadow = true;
}

} // namespace

QList<SceneTemplate> sceneTemplates()
{
    return {
        {QStringLiteral("blank"), QStringLiteral("Blank"), QStringLiteral("An empty scene.")},
        {QStringLiteral("park"), QStringLiteral("Sunny park"), QStringLiteral("Sky, hills, trees and a bench.")},
        {QStringLiteral("night"), QStringLiteral("Night"), QStringLiteral("Moon, stars, mountains and a lamp.")},
        {QStringLiteral("room"), QStringLiteral("Room"), QStringLiteral("Wall, window, sofa and rug.")},
        {QStringLiteral("beach"), QStringLiteral("Beach"), QStringLiteral("Sun, sea, sand and an umbrella.")},
    };
}

Scene makeSceneFromTemplate(const QString& templateId, const QString& sceneName, const QSizeF& videoSize)
{
    Scene scene = makeScene(sceneName, videoSize);
    Builder b(scene, videoSize);
    if (templateId == QLatin1String("park"))
        buildPark(b, scene.lighting);
    else if (templateId == QLatin1String("night"))
        buildNight(b, scene.lighting);
    else if (templateId == QLatin1String("room"))
        buildRoom(b, scene.lighting);
    else if (templateId == QLatin1String("beach"))
        buildBeach(b, scene.lighting);
    // Background objects are locked so clicks reach the characters on top.
    for (SceneObject& o : scene.objects)
        o.locked = true;
    return scene;
}

} // namespace cf::scene
