#pragma once

#include "core/scene/Effects.h"

#include "core/animation/Animation.h"
#include "core/audio/SceneAudio.h"
#include "core/character/Character.h"
#include "core/scene/Lighting.h"
#include "core/util/Result.h"

#include <QColor>
#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>

namespace cf::scene {

inline const QString kSceneFormatId = QStringLiteral("cartoonforge-scene");
/// 1 = Phase 3 (no animation), 2 = adds "animation" (Phase 4),
/// 3 = adds "audio" (Phase 5), 4 = audio clips may be placeholders without
/// a sound (Phase 6), 5 = 3D model objects (Phase 8, TD-033). A scene
/// without 3D models is still written as 4, so older builds open it.
inline constexpr int kSceneFormatVersion = 5;
inline constexpr int kMaxSceneNameLength = 100;
inline constexpr int kMaxObjectsPerScene = 2000;
inline constexpr double kMinObjectScale = 0.01;
inline constexpr double kMaxObjectScale = 20.0;
inline constexpr double kMaxCoordinate = 100000.0;
inline constexpr double kMaxObjectSize = 20000.0;
inline constexpr double kMinCameraZoom = 0.1;
inline constexpr double kMaxCameraZoom = 10.0;
inline constexpr double kMinDepth = 0.0; ///< Parallax: fixed to the camera (sky)
inline constexpr double kMaxDepth = 3.0; ///< Parallax: close to the camera
inline constexpr double kMaxModelPitch = 80.0; ///< 3D models: steepest view from above / below
/// 3D models are drawn with this much room around their box (a fraction of
/// its size) so arms and legs that move out of it still show.
inline constexpr double kModelMargin = 0.25;

enum class SceneObjectKind { Character, Image, Shape, Model };
enum class ShapeType { Rectangle, RoundedRect, Ellipse, Triangle };

QString toString(SceneObjectKind kind);
QString toString(ShapeType shape);
QString displayName(ShapeType shape);
QList<ShapeType> allShapeTypes();

/// One thing placed in a scene. Every object is also a layer: the order of
/// Scene::objects is the drawing order (first = back).
///
/// Coordinates are scene units = pixels of the output video when the
/// camera zoom is 1. The anchor (position) is the feet of a character and
/// the centre of images and shapes.
struct SceneObject {
    QString id; ///< UUID without braces, unique within the scene
    QString name;
    SceneObjectKind kind = SceneObjectKind::Shape;
    QString refId; ///< Character id or asset id (empty for shapes)

    QPointF position;
    double rotation = 0.0; ///< Degrees, clockwise
    double scale = 1.0;
    bool flipped = false; ///< Mirrored horizontally
    double opacity = 1.0;
    bool visible = true;
    bool locked = false;
    /// Parallax (TD-029): how much the object follows a camera move.
    /// 1 = normal; 0 = stays where it is in the picture (sky); between =
    /// far away (moves and zooms less); above 1 = in front (moves more).
    double depth = 1.0;
    /// Draws a shadow on the ground when the scene's light has shadows
    /// (TD-030). New characters cast one; shapes and images do not.
    bool castShadow = false;
    /// 0 … 1: the object is a light (lamp, moon, sun) and glows (TD-030).
    double glow = 0.0;

    // Character
    QString expressionId; ///< Empty = the character's default expression
    character::Pose pose;

    // Image and shape: size before scaling
    QSizeF size;

    // Shape
    ShapeType shape = ShapeType::Rectangle;
    QColor fill{0x4F, 0x8C, 0xFF};
    QColor fill2; ///< Bottom colour of a vertical gradient; invalid = solid

    // 3D model (TD-033): the box (size) holds the model standing upright.
    double modelYaw = 0.0;   ///< Degrees: turns the model round (0 = its front)
    double modelPitch = 0.0; ///< Degrees: seen from above (+) / below (−)
    QString modelClip;       ///< The model's motion by name; empty = standing still
    QString modelStyle;      ///< "toon" (empty = toon), "soft" or "flat"
    bool modelOutline = true;
    /// Frames since the current motion started. Worked out by sceneAtFrame,
    /// not saved.
    double modelFrame = 0.0;

    /// Not a character: the character holding it, "<object id>|r" (right
    /// hand) or "|l"; "" = it stands where it is (TD-044). While held it
    /// is drawn in that hand.
    QString heldBy;

    QJsonObject unknownFields;

    friend bool operator==(const SceneObject&, const SceneObject&) = default;
};

/// What the finished video shows: a frame of the project's video size,
/// centred on center, magnified by zoom.
struct Camera {
    QPointF center;
    double zoom = 1.0;

    friend bool operator==(const Camera&, const Camera&) = default;
};

struct Scene {
    QString id;
    QString name;
    QColor background{0xEE, 0xF3, 0xFA};
    Camera camera;
    Lighting lighting;          ///< Colour of the light and shadows (TD-030)
    Weather weather;            ///< Rain, snow, fog … over the scene (TD-047)
    PictureEffects effects;     ///< Glow and blur of the picture (TD-047)
    Transition transitionIn;    ///< How it starts after the scene before (TD-047)
    QList<SceneObject> objects; ///< Back to front
    anim::Animation animation;  ///< Timeline (empty = still scene)
    audio::SceneAudio audio;    ///< Sound tracks (empty = silent)
    QDateTime createdUtc;
    QDateTime modifiedUtc;
    QJsonObject unknownFields;

    int indexOf(const QString& objectId) const;
    const SceneObject* object(const QString& objectId) const;
    SceneObject* object(const QString& objectId);

    QJsonObject toJson() const;
    QByteArray toJsonBytes() const;
    static Result<Scene> fromJson(const QJsonObject& json);
    static Result<Scene> fromJsonBytes(const QByteArray& bytes);

    friend bool operator==(const Scene&, const Scene&) = default;
};

/// New empty scene with the camera framing a video of videoSize.
Scene makeScene(const QString& name, const QSizeF& videoSize);

/// Camera frame in scene units.
QRectF cameraRect(const Camera& camera, const QSizeF& videoSize);

SceneObject makeCharacterObject(const character::Character& character, const QPointF& feet, double videoHeight);
SceneObject makeImageObject(const QString& assetId, const QString& name, const QSizeF& imagePixels,
                            const QPointF& center, const QSizeF& videoSize);
/// A 3D model standing at bottomCenter, 45 % of the frame tall; aspect is
/// the model's width / height (Model::aspectRatio).
SceneObject makeModelObject(const QString& assetId, const QString& name, double aspect, const QPointF& bottomCenter,
                            const QSizeF& videoSize);
SceneObject makeShapeObject(ShapeType shape, const QString& name, const QRectF& rect, const QColor& fill,
                            const QColor& fill2 = {});
/// Copy with a new id, a "copy" name and a small offset.
SceneObject duplicateObject(const SceneObject& object);

Status validateScene(const Scene& scene);

} // namespace cf::scene
