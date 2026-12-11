#pragma once

#include "core/audio/AudioBuffer.h"
#include "core/scene/Scene.h"

#include <vector>

/// Lip sync and timing for spoken lines (TD-025).
///
/// The mouth follows the loudness of the line: closed in pauses, a little,
/// half or wide open. That is what a cartoon mouth needs to read as
/// talking, and it works for any language, voice or recording.
namespace cf::speech {

inline constexpr int kLoudnessPerSecond = 100; ///< One value per 10 ms

/// Mouth openness values written as keys.
inline constexpr double kMouthClosed = 0.0;
inline constexpr double kMouthSmall = 0.35;
inline constexpr double kMouthHalf = 0.65;
inline constexpr double kMouthWide = 1.0;

/// Loudness (RMS of both channels) of every 10 ms of a sound.
std::vector<float> loudness(const audio::AudioBuffer& sound);

/// The mouth for each frame of the part of a sound that a clip plays
/// (inMs, lengthMs): one of the four openness values. Quiet parts close the
/// mouth; single-frame flickers are smoothed out; the last frame is closed.
std::vector<double> mouthShapes(const std::vector<float>& loudness, qint64 inMs, qint64 lengthMs, double fps);

/// The character object that says a speaker's lines: the character whose
/// name in the scene is the speaker's (ignoring case). Empty if none.
QString speakerObject(const scene::Scene& scene, const QString& speaker);

/// Writes the mouth keys of a character for a line starting at startFrame.
/// Earlier mouth keys from startFrame to clearUntil (a talk motion) are
/// replaced; the mouth is closed after the line.
scene::Scene applyMouth(scene::Scene scene, const QString& objectId, int startFrame,
                        const std::vector<double>& shapes, int clearUntil);

/// Makes room in a scene: every key and every sound clip at or after frame
/// (except exceptClipId) moves frames later and the scene grows. Does
/// nothing if the scene would get longer than the timeline allows.
scene::Scene insertTime(scene::Scene scene, int frame, int frames, const QString& exceptClipId = {});

/// Lip sync for one clip from its sound: the speaker's character (or
/// objectId if given) moves its mouth with the clip. ok = false if there is
/// no character to move.
scene::Scene lipSyncClip(scene::Scene scene, const QString& clipId, const audio::AudioBuffer& sound, double fps,
                         const QString& objectId = {}, bool* ok = nullptr);

} // namespace cf::speech
