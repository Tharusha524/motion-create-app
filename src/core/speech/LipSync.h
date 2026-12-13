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

/// Mouth shapes (character::mouthShapeIds) for the words of a line, in
/// order, from English spelling (TD-028): "a", "e", "o", "u" for vowel
/// sounds (listed twice: they last longer), "m" for m/b/p, "f" for f/v,
/// "u" for w. Text without Latin letters gives none.
QStringList mouthShapesForText(const QString& text);

/// A shape for every frame: the frames where the mouth is open share out
/// the text's shapes in order; closed frames get "". Empty when the text
/// gives no shapes.
QStringList frameMouthShapes(const std::vector<double>& openness, const QString& text);

/// The mouth shape the voice makes in every 10 ms (TD-041), read from the
/// sound itself, so it works for any language and voice: 'a' (open jaw),
/// 'e' (spread lips, or teeth for s/sh), 'o' and 'u' (round lips), 'f'
/// (soft hiss: f, th), 'm' (a quiet hum: m, n), 0 = quiet. Vowels come from
/// the first two formants (linear prediction), scaled to the voice; hiss
/// and hum from how much high sound there is and whether it is voiced.
std::vector<char> voiceShapes(const audio::AudioBuffer& sound);

/// The vowel's mouth shape from its first two formants (Hz, for an adult
/// man's voice).
char vowelShape(double f1, double f2);

/// A shape for every frame of the part of a sound a clip plays (inMs):
/// the most common voice shape in that frame; closed frames get "". Empty
/// when the voice gives no shapes.
QStringList frameMouthShapes(const std::vector<double>& openness, const std::vector<char>& voice, qint64 inMs,
                             double fps);

/// The character object that says a speaker's lines: the character whose
/// name in the scene is the speaker's (ignoring case). Empty if none.
QString speakerObject(const scene::Scene& scene, const QString& speaker);

/// Writes the mouth keys of a character for a line starting at startFrame.
/// Earlier mouth keys from startFrame to clearUntil (a talk motion) are
/// replaced; the mouth is closed after the line. frameShapes (from
/// frameMouthShapes) also keys the mouth shape; without it, earlier shape
/// keys in that time are removed.
scene::Scene applyMouth(scene::Scene scene, const QString& objectId, int startFrame,
                        const std::vector<double>& shapes, int clearUntil, const QStringList& frameShapes = {});

/// Makes room in a scene: every key and every sound clip at or after frame
/// (except exceptClipId) moves frames later and the scene grows. Does
/// nothing if the scene would get longer than the timeline allows.
scene::Scene insertTime(scene::Scene scene, int frame, int frames, const QString& exceptClipId = {});

/// Lip sync for one clip from its sound: the speaker's character (or
/// objectId if given) moves its mouth with the clip, shaped by the clip's
/// words when it has them. ok = false if there is no character to move.
scene::Scene lipSyncClip(scene::Scene scene, const QString& clipId, const audio::AudioBuffer& sound, double fps,
                         const QString& objectId = {}, bool* ok = nullptr);

} // namespace cf::speech
