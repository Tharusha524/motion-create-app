#pragma once

#include "core/scene/Scene.h"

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

/// Properties that make sense for this object (pose only for characters).
QList<anim::Property> animatableProperties(const SceneObject& object);

/// The scene as it looks at a frame: every track applied to a copy.
/// Values without a track keep the scene's own (base) value.
Scene sceneAtFrame(const Scene& scene, double frame);

/// Turns an edit made while looking at `frame` into a new base scene.
///
/// For each animatable value that changed: if it already has a track, the
/// key at `frame` is set; otherwise with autoKey a track is created (with a
/// key at frame 0 holding the old value, so earlier frames do not change);
/// otherwise the base value changes. Non-animatable fields (name, size,
/// colour, lock, …) always change the base object.
Scene applyObjectEdit(const Scene& base, const SceneObject& editedAtFrame, int frame, bool autoKey);
Scene applyCameraEdit(const Scene& base, const Camera& editedAtFrame, int frame, bool autoKey);

/// Removes an object and its tracks.
Scene removeObjectAndTracks(const Scene& scene, const QString& objectId);
/// Inserts copy right above the original and copies the original's tracks.
Scene insertDuplicate(const Scene& scene, const QString& originalId, const SceneObject& copy);

} // namespace cf::scene
