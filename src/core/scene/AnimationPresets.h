#pragma once

#include "core/scene/Scene.h"

namespace cf::scene {

/// Ready-made character motions that write ordinary keyframes, so the
/// result can be edited like hand-made animation.
struct AnimationPreset {
    QString id;
    QString name;
    QString description;
    double defaultSeconds = 2.0;
};

QList<AnimationPreset> animationPresets();

/// Writes the preset's keys for one character object from startFrame for
/// `frames` frames (at fps). Motions start and end relative to the
/// character's pose at startFrame, so presets can follow each other.
/// Existing keys of the affected tracks inside that range are replaced.
/// character is used to keep feet on the ground (may be null).
Result<Scene> applyAnimationPreset(const Scene& scene, const QString& objectId, const QString& presetId,
                                   int startFrame, int frames, double fps, const character::Character* character);

/// Ready-made camera moves (TD-029): ids start with "camera-". They show
/// off parallax: far layers drift slower than near ones.
QList<AnimationPreset> cameraMoves();
bool isCameraMove(const QString& id);
/// Writes camera keys from startFrame for `frames` frames, starting from
/// the camera at startFrame. Camera keys in that range are replaced.
Result<Scene> applyCameraMove(const Scene& scene, const QString& moveId, int startFrame, int frames,
                              const QSizeF& videoSize);

/// Ready-made light changes (TD-035): ids start with "light-". Sunrise,
/// full daylight, sunset, night falls, lights off, lights on, back to plain.
QList<AnimationPreset> lightChanges();
bool isLightChange(const QString& id);
/// The light a light change ends with.
Lighting lightChangeTarget(const QString& changeId);
/// Writes light keys from startFrame for `frames` frames: from the light at
/// startFrame to the change's light (smoothly; `frames` = 1 switches at
/// once). The shadow direction is kept. Light keys in that range are
/// replaced; before startFrame the light does not change.
Result<Scene> applyLightChange(const Scene& scene, const QString& changeId, int startFrame, int frames);

/// Natural blinks for a character from `from` to `to` (TD-028): one every
/// 2.5–5 s (varied by seed), each closing the eyes for about 0.15 s.
/// Blink keys already in that time are replaced.
Scene addBlinks(Scene scene, const QString& objectId, int from, int to, double fps, quint32 seed);

/// The object faces the other way (or stays, if it already faces that
/// way) from `frame` on: a Flipped step key (TD-032).
Scene keyFacing(Scene scene, const QString& objectId, int frame, bool flipped);
/// Whether the object faces left (is mirrored) at a frame.
bool flippedAt(const Scene& scene, const QString& objectId, int frame);

/// The eyes look in a direction from `frame` on (lookX, lookY: -1..1),
/// with a quick move over two frames.
Scene keyLook(Scene scene, const QString& objectId, int frame, double lookX, double lookY);

} // namespace cf::scene
