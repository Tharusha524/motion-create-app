#pragma once

#include "core/audio/AudioBuffer.h"
#include "core/audio/SceneAudio.h"

#include <functional>

namespace cf::audio {

/// Decoded sound of an asset, or null if it is not (yet) available.
using BufferLookup = std::function<AudioBufferPtr(const QString& assetId)>;

/// Mixes a scene's audio into out (interleaved stereo at kSampleRate).
///
/// startFrame is the first output sample frame, counted from frame 0 of the
/// scene's timeline (scene frame f starts at sample f * kSampleRate / fps).
/// Clip volume, track volume, mute, trim and linear fades are applied; the
/// result is added to out, so callers clear it first. Clips whose sound is
/// missing are silent.
void mixScene(const SceneAudio& audio, double fps, const BufferLookup& lookup, qint64 startFrame, float* out,
              qint64 frames);

/// Sample frame where scene frame `frame` begins.
qint64 sampleForFrame(double frame, double fps);

/// Keeps a mix within -1..1 with a soft knee above 0.9, so loud passages
/// do not click when several clips play at once.
void limit(float* samples, qint64 count);

/// Gain of a clip at a time inside it (fades included), for drawing.
double clipGainAt(const AudioClip& clip, qint64 msIntoClip);

} // namespace cf::audio
