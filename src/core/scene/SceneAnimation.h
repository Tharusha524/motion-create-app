#pragma once

#include "core/scene/Scene.h"

#include <QTransform>

namespace cf::scene {

/// Reads / writes one animatable value of an object. Pose values of
/// non-character objects read as 0 and are ignored when written.
double propertyValue(const SceneObject& object, anim::Property property);
void setPropertyValue(SceneObject& object, anim::Property property, double value);
/// Text properties (Expression, MouthShape); "" for others.
QString propertyText(const SceneObject& object, anim::Property property);
void setPropertyText(SceneObject& object, anim::Property property, const QString& text);
double cameraValue(const Camera& camera, anim::Property property);
void setCameraValue(Camera& camera, anim::Property property, double value);
/// The scene light's animatable values (TD-035). With no light colour the
/// colour reads as white; setting a channel then starts from white.
double lightingValue(const Lighting& lighting, anim::Property property);
void setLightingValue(Lighting& lighting, anim::Property property, double value);
/// LightRed … ShadowOpacity, in order.
QList<anim::Property> lightingProperties();
/// Camera or light: targets that are not scene objects.
bool isSceneTarget(const QString& targetId);
/// Sets the base (un-animated) value of any target from a key; used when
/// the last key of a track is deleted, so nothing jumps.
void setBaseValue(Scene& scene, const QString& targetId, anim::Property property, const anim::Keyframe& key);

/// Properties that make sense for this object (pose only for characters).
QList<anim::Property> animatableProperties(const SceneObject& object);

/// The scene as it looks at a frame: every track applied to a copy.
/// Values without a track keep the scene's own (base) value.
Scene sceneAtFrame(const Scene& scene, double frame);

/// Parallax (TD-029). The rest camera is the camera at frame 0: there every
/// object is drawn where it was placed. When the camera moves away from it,
/// an object of depth d is drawn as if seen by a camera that moved d times
/// as far (and zoomed by the d-th power), so far layers drift slowly.
Camera restCamera(const Scene& base);
/// Where an object of this depth is drawn: scene → drawn scene coordinates.
QTransform parallaxTransform(double depth, const Camera& camera, const Camera& rest);
/// The scene as drawn: objects moved and scaled for their depth.
Scene withParallax(Scene shown, const Camera& rest);
/// The opposite of withParallax for one object (an object dragged on the
/// canvas back to its real position and scale).
SceneObject withoutParallax(SceneObject drawn, const Camera& camera, const Camera& rest);
/// What the camera shows at a frame: sceneAtFrame + withParallax.
Scene sceneToDraw(const Scene& base, double frame);

/// Turns an edit made while looking at `frame` into a new base scene.
///
/// For each animatable value that changed: if it already has a track, the
/// key at `frame` is set; otherwise with autoKey a track is created (with a
/// key at frame 0 holding the old value, so earlier frames do not change);
/// otherwise the base value changes. Non-animatable fields (name, size,
/// colour, lock, …) always change the base object.
Scene applyObjectEdit(const Scene& base, const SceneObject& editedAtFrame, int frame, bool autoKey);
Scene applyCameraEdit(const Scene& base, const Camera& editedAtFrame, int frame, bool autoKey);
/// The light as changed while looking at `frame`. Values that have a track
/// are keyed at `frame` (with autoKey a track is made); the rest change the
/// base light. Shadows on/off is never animated (the darkness is).
Scene applyLightingEdit(const Scene& base, const Lighting& editedAtFrame, int frame, bool autoKey);

/// Removes an object and its tracks.
Scene removeObjectAndTracks(const Scene& scene, const QString& objectId);
/// Inserts copy right above the original and copies the original's tracks.
Scene insertDuplicate(const Scene& scene, const QString& originalId, const SceneObject& copy);

} // namespace cf::scene
