#include "core/audio/AudioMixer.h"

#include <algorithm>
#include <cmath>

namespace cf::audio {

qint64 sampleForFrame(double frame, double fps)
{
    return fps > 0 ? qint64(std::llround(frame * kSampleRate / fps)) : 0;
}

double clipGainAt(const AudioClip& clip, qint64 msIntoClip)
{
    if (clip.muted || msIntoClip < 0 || msIntoClip >= clip.lengthMs)
        return 0.0;
    double g = clip.volume;
    if (clip.fadeInMs > 0 && msIntoClip < clip.fadeInMs)
        g *= double(msIntoClip) / double(clip.fadeInMs);
    const qint64 left = clip.lengthMs - msIntoClip;
    if (clip.fadeOutMs > 0 && left < clip.fadeOutMs)
        g *= double(left) / double(clip.fadeOutMs);
    return g;
}

void mixScene(const SceneAudio& audio, double fps, const BufferLookup& lookup, qint64 startFrame, float* out,
              qint64 frames)
{
    if (frames <= 0 || !lookup)
        return;
    const qint64 endFrame = startFrame + frames;
    for (const AudioTrack& track : audio.tracks) {
        if (track.muted || track.volume <= 0)
            continue;
        for (const AudioClip& clip : track.clips) {
            if (clip.muted || clip.volume <= 0 || clip.isPlaceholder())
                continue;
            const qint64 clipStart = sampleForFrame(clip.startFrame, fps);
            const qint64 clipLength = clip.lengthMs * kSampleRate / 1000;
            const qint64 from = std::max(startFrame, clipStart);
            const qint64 to = std::min(endFrame, clipStart + clipLength);
            if (from >= to)
                continue;
            const AudioBufferPtr buffer = lookup(clip.assetId);
            if (!buffer || buffer->isEmpty())
                continue;
            const qint64 sourceOffset = clip.inMs * kSampleRate / 1000;
            const qint64 sourceFrames = buffer->frameCount();
            const float* src = buffer->samples.data();
            const qint64 fadeIn = clip.fadeInMs * kSampleRate / 1000;
            const qint64 fadeOut = clip.fadeOutMs * kSampleRate / 1000;
            const double base = clip.volume * track.volume;
            for (qint64 s = from; s < to; ++s) {
                const qint64 inClip = s - clipStart;
                const qint64 source = sourceOffset + inClip;
                if (source >= sourceFrames)
                    break; // the file is shorter than the clip: silence
                double g = base;
                if (fadeIn > 0 && inClip < fadeIn)
                    g *= double(inClip) / double(fadeIn);
                const qint64 left = clipLength - inClip;
                if (fadeOut > 0 && left < fadeOut)
                    g *= double(left) / double(fadeOut);
                float* o = out + (s - startFrame) * kChannels;
                const float* i = src + source * kChannels;
                o[0] += float(i[0] * g);
                o[1] += float(i[1] * g);
            }
        }
    }
}

void limit(float* samples, qint64 count)
{
    constexpr float knee = 0.9f;
    for (qint64 i = 0; i < count; ++i) {
        const float v = samples[i];
        const float a = std::abs(v);
        if (a <= knee)
            continue;
        // Smoothly approaches 1.0 above the knee.
        const float over = a - knee;
        const float squeezed = knee + (1.0f - knee) * std::tanh(over / (1.0f - knee));
        samples[i] = std::copysign(squeezed, v);
    }
}

} // namespace cf::audio
