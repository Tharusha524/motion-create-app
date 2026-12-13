#pragma once

#include "core/character/CharacterRenderer.h"
#include "core/scene/Scene.h"
#include "model3d/Model.h"

#include <QImage>
#include <QPolygonF>
#include <QTransform>

#include <functional>

class QPainter;

namespace cf::scene {

/// What a scene needs from the project to draw itself.
struct SceneContext {
    QSizeF videoSize{1920, 1080};
    /// Character by id, or nullptr if it no longer exists.
    std::function<const character::Character*(const QString&)> characters;
    character::ImageResolver images;
    /// Optional: speeds up repeated drawing of characters (editing canvas).
    class CharacterSpriteCache* sprites = nullptr;
    /// 3D model by asset id, or nullptr if it is missing or unreadable (TD-033).
    std::function<std::shared_ptr<const model3d::Model>(const QString&)> models;
    /// Optional: keeps recent pictures of 3D models (editing canvas).
    class ModelSpriteCache* modelSprites = nullptr;
    /// Frames per second: how fast 3D model motions play.
    double fps = 24.0;
    /// Seconds into the scene: moves the weather (TD-047).
    double time = 0.0;
};

/// Object coordinates -> scene coordinates.
QTransform objectTransform(const SceneObject& object);
/// The object's area before its transform (anchor at 0,0).
QRectF objectLocalRect(const SceneObject& object, const SceneContext& context);
/// Outline of the object in scene coordinates.
QPolygonF objectOutline(const SceneObject& object, const SceneContext& context);
/// Axis-aligned bounds in scene coordinates.
QRectF objectBounds(const SceneObject& object, const SceneContext& context);

/// Topmost visible object under point (scene coordinates). Locked objects
/// are skipped unless includeLocked. Returns its index or -1.
int objectAt(const Scene& scene, const SceneContext& context, const QPointF& point, bool includeLocked = false);

/// True if the object's character, image or 3D model no longer exists.
bool isObjectMissing(const SceneObject& object, const SceneContext& context);

/// Draws one object at the painter's current transform (scene coordinates).
void paintObject(QPainter& painter, const SceneObject& object, const SceneContext& context);

/// Scene → scene transform that lays an object's outline on the ground as
/// its shadow (TD-030): the object's ground point stays, its height falls
/// back at the light's angle, flattened.
QTransform shadowTransform(const SceneObject& object, const SceneContext& context, const Lighting& lighting);

/// The scene with held things in their holders' hands (TD-044): each thing
/// whose heldBy names a character in the scene is moved to that hand (the
/// hand at its top, the thing hanging a little below) and drawn right after
/// the character. A holder that is missing leaves the thing where it is.
Scene withHeldThings(const Scene& scene, const SceneContext& context);

/// The hand a heldBy text names: {character object id, right hand}.
std::pair<QString, bool> parseHeldBy(const QString& heldBy);
QString heldByText(const QString& characterObjectId, bool right = true);

/// Draws the background colour over area and every visible object, with
/// the scene's lighting: shadows, the colour of the light and glows.
void paintScene(QPainter& painter, const Scene& scene, const SceneContext& context, const QRectF& area);

/// The scene for a see-through video (TD-051): only characters, 3D models
/// and things a character holds at some time in the scene; no background
/// colour, scenery shapes or background pictures.
Scene withoutBackground(const Scene& scene);

/// Renders what the camera sees into an image of the given size. This is
/// the frame that will be written to video (Phase 5). With transparent,
/// the background is see-through (withoutBackground): the light's colour
/// falls only on what is drawn, and the weather is drawn over everything.
QImage renderCameraFrame(const Scene& scene, const SceneContext& context, const QSize& size,
                         bool transparent = false);

} // namespace cf::scene
