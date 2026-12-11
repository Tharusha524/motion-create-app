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

} // namespace cf::scene
