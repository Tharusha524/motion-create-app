#pragma once

#include "core/util/Result.h"

#include <QJsonObject>
#include <QList>
#include <QPointF>
#include <QString>

#include <optional>

/// Timeline data: tracks of keyframes that change scene values over time.
///
/// Time is an integer frame number at the project frame rate (frame 0 is
/// the first frame). This header knows nothing about scenes; see
/// scene/SceneAnimation.h for applying an animation to a scene.
namespace cf::anim {

inline constexpr int kDefaultDurationFrames = 120;
inline constexpr int kMaxDurationFrames = 100000; ///< About 70 minutes at 24 fps
inline constexpr int kMaxTracks = 5000;
inline constexpr int kMaxKeysPerTrack = 20000;

/// How a value travels from one keyframe to the next.
enum class Interpolation { Step, Linear, EaseIn, EaseOut, EaseInOut, Bezier };

QString toString(Interpolation interpolation);
QString displayName(Interpolation interpolation);
std::optional<Interpolation> interpolationFromString(const QString& id);
QList<Interpolation> allInterpolations();

/// Things that can be animated. Object properties apply to one scene object
/// (pose and expression only to characters); camera properties use the
/// target id kCameraTarget.
enum class Property {
    PositionX,
    PositionY,
    Rotation,
    Scale,
    Opacity,
    Flipped, ///< 1 = mirrored (facing the other way); always stepped (Phase 8, TD-032)
    HeadTilt,
    LeftShoulder,
    LeftElbow,
    RightShoulder,
    RightElbow,
    LeftHip,
    LeftKnee,
    RightHip,
    RightKnee,
    BodyX,
    BodyY,
    MouthOpen,
    Blink, ///< 0 = eyes open, 1 = closed (Phase 8)
    LookX, ///< Eyes look left (-1) … right (1), in the character's own direction
    LookY, ///< Eyes look up (-1) … down (1)
    Expression, ///< Text values (expression ids); always stepped
    MouthShape, ///< Text values (mouth shape ids "a", "e", …); always stepped
    ModelYaw,   ///< 3D models: turn round, degrees (Phase 8, TD-033)
    ModelPitch, ///< 3D models: seen from above (+) / below (−), degrees
    ModelClip,  ///< 3D models: the model's motion (text); always stepped
    /// A thing in a character's hand (TD-044): "<character object id>|r"
    /// (or "|l"), "" = not held. Text, always stepped.
    HeldBy,
    CameraX,
    CameraY,
    CameraZoom,
    // The scene's light (target kLightTarget, TD-035). The light colour is
    // keyed as three channels so it can fade from one colour to another.
    LightRed,        ///< 0 … 255
    LightGreen,      ///< 0 … 255
    LightBlue,       ///< 0 … 255
    LightAmount,     ///< 0 … 1: how strongly the light colours the picture
    LightBrightness, ///< kMinBrightness … kMaxBrightness
    ShadowAngle,     ///< degrees
    ShadowLength,    ///< compared with the object's height
    ShadowOpacity,   ///< 0 … 1; 0 = no shadows
};

inline const QString kCameraTarget = QStringLiteral("camera");
inline const QString kLightTarget = QStringLiteral("light");

QString toString(Property property);
QString displayName(Property property);
std::optional<Property> propertyFromString(const QString& id);
QList<Property> allProperties();
bool isCameraProperty(Property property);
bool isLightProperty(Property property); ///< LightRed … ShadowOpacity (target kLightTarget)
bool isPoseProperty(Property property); ///< Joints, body offset, mouth, eyes
bool isTextProperty(Property property); ///< Expression, MouthShape, ModelClip
bool isModelProperty(Property property); ///< ModelYaw, ModelPitch, ModelClip (3D models only)
/// Values that jump instead of moving smoothly: text values and Flipped.
bool isSteppedProperty(Property property);

struct Keyframe {
    int frame = 0;
    double value = 0.0;
    QString text; ///< Used by text properties (Expression)
    /// Curve from this key to the next one.
    Interpolation interpolation = Interpolation::EaseInOut;
    /// Bézier control points (CSS cubic-bezier style): x in 0..1 is time,
    /// y is progress (may overshoot). Used when interpolation == Bezier.
    QPointF bezierOut{0.25, 0.1};
    QPointF bezierIn{0.25, 1.0};

    friend bool operator==(const Keyframe&, const Keyframe&) = default;
};

struct Track {
    QString targetId; ///< Scene object id, or kCameraTarget
    Property property = Property::PositionX;
    QList<Keyframe> keys; ///< Sorted by frame, at most one key per frame

    int indexOfFrame(int frame) const;
    const Keyframe* keyAt(int frame) const;
    /// Inserts or replaces the key at key.frame (keeps sort order).
    void setKey(const Keyframe& key);
    bool removeKeyAt(int frame);

    /// Value at a frame (fractional frames allowed). Before the first key
    /// the first value holds, after the last key the last value holds.
    double valueAt(double frame) const;
    QString textAt(double frame) const;

    friend bool operator==(const Track&, const Track&) = default;
};

struct Animation {
    int durationFrames = kDefaultDurationFrames;
    QList<Track> tracks;

    bool isEmpty() const { return tracks.isEmpty(); }
    int indexOfTrack(const QString& targetId, Property property) const;
    const Track* track(const QString& targetId, Property property) const;
    Track* track(const QString& targetId, Property property);
    /// Returns the track, creating an empty one if needed.
    Track& ensureTrack(const QString& targetId, Property property);
    QList<const Track*> tracksFor(const QString& targetId) const;
    /// Every frame that has a key on any track of the target (sorted, unique).
    QList<int> keyFrames(const QString& targetId = {}) const;
    void removeTracksFor(const QString& targetId);
    void removeEmptyTracks();

    QJsonObject toJson() const;
    static Result<Animation> fromJson(const QJsonObject& json);

    friend bool operator==(const Animation&, const Animation&) = default;
};

/// Progress 0..1 (Bezier may overshoot) for t in 0..1 with this curve.
double ease(Interpolation interpolation, double t, const QPointF& bezierOut = {0.25, 0.1},
            const QPointF& bezierIn = {0.25, 1.0});

Status validateAnimation(const Animation& animation);

} // namespace cf::anim
