#include "core/speech/LipSync.h"

#include "core/animation/Animation.h"

#include <algorithm>
#include <cmath>

namespace cf::speech {

std::vector<float> loudness(const audio::AudioBuffer& sound)
{
    const qint64 window = audio::kSampleRate / kLoudnessPerSecond;
    const qint64 frames = sound.frameCount();
    std::vector<float> out;
    out.reserve(size_t(frames / window + 1));
    for (qint64 start = 0; start < frames; start += window) {
        const qint64 end = std::min(frames, start + window);
        double sum = 0;
        for (qint64 f = start; f < end; ++f) {
            const double l = sound.samples[size_t(f) * 2];
            const double r = sound.samples[size_t(f) * 2 + 1];
            sum += (l * l + r * r) / 2;
        }
        out.push_back(float(std::sqrt(sum / double(end - start))));
    }
    return out;
}

std::vector<double> mouthShapes(const std::vector<float>& level, qint64 inMs, qint64 lengthMs, double fps)
{
    std::vector<double> shapes;
    if (fps <= 0 || lengthMs <= 0 || level.empty())
        return shapes;
    const int frames = std::max(1, int(std::ceil(double(lengthMs) * fps / 1000.0)));
    const auto bin = [&level](double ms) {
        return std::clamp<qint64>(qint64(ms * kLoudnessPerSecond / 1000.0), 0, qint64(level.size()));
    };

    // Loudest part of each frame.
    std::vector<float> perFrame(size_t(frames), 0.0f);
    for (int f = 0; f < frames; ++f) {
        const double from = double(inMs) + f * 1000.0 / fps;
        const qint64 a = bin(from);
        const qint64 b = std::max(a + 1, bin(from + 1000.0 / fps));
        for (qint64 i = a; i < b && i < qint64(level.size()); ++i)
            perFrame[size_t(f)] = std::max(perFrame[size_t(f)], level[size_t(i)]);
    }
    // Relative to the loud parts of this line (not the very loudest frame,
    // so one shout does not make the rest look closed).
    std::vector<float> sorted = perFrame;
    std::sort(sorted.begin(), sorted.end());
    const float reference = std::max(sorted[size_t(double(sorted.size() - 1) * 0.9)], 1e-4f);
    const float silence = 0.003f; // about -50 dB: a pause, whatever the line's volume

    shapes.resize(size_t(frames));
    for (int f = 0; f < frames; ++f) {
        const float v = perFrame[size_t(f)];
        const double r = v / reference;
        shapes[size_t(f)] = v < silence || r < 0.12 ? kMouthClosed
                            : r < 0.35             ? kMouthSmall
                            : r < 0.7              ? kMouthHalf
                                                   : kMouthWide;
    }
    // A shape held for a single frame between two equal ones is a flicker.
    for (size_t f = 1; f + 1 < shapes.size(); ++f) {
        if (shapes[f - 1] == shapes[f + 1] && shapes[f] != shapes[f - 1])
            shapes[f] = shapes[f - 1];
    }
    shapes.back() = kMouthClosed;
    return shapes;
}

QString speakerObject(const scene::Scene& scene, const QString& speaker)
{
    const QString who = speaker.trimmed();
    if (who.isEmpty())
        return {};
    for (const scene::SceneObject& o : scene.objects) {
        if (o.kind == scene::SceneObjectKind::Character && o.name.trimmed().compare(who, Qt::CaseInsensitive) == 0)
            return o.id;
    }
    return {};
}

scene::Scene applyMouth(scene::Scene s, const QString& objectId, int startFrame, const std::vector<double>& shapes,
                        int clearUntil)
{
    if (shapes.empty() || !s.object(objectId) || startFrame < 0)
        return s;
    const int end = startFrame + int(shapes.size());
    if (end > anim::kMaxDurationFrames)
        return s;
    const bool isNew = s.animation.track(objectId, anim::Property::MouthOpen) == nullptr;
    anim::Track& track = s.animation.ensureTrack(objectId, anim::Property::MouthOpen);
    if (isNew && startFrame > 0) {
        anim::Keyframe hold;
        hold.frame = 0;
        hold.value = kMouthClosed;
        hold.interpolation = anim::Interpolation::Step;
        track.setKey(hold);
    }
    clearUntil = std::max(clearUntil, end - 1);
    track.keys.removeIf([&](const anim::Keyframe& k) { return k.frame >= startFrame && k.frame <= clearUntil; });
    double previous = -1;
    for (size_t i = 0; i < shapes.size(); ++i) {
        if (shapes[i] == previous)
            continue;
        anim::Keyframe k;
        k.frame = startFrame + int(i);
        k.value = shapes[i];
        k.interpolation = anim::Interpolation::Step;
        track.setKey(k);
        previous = shapes[i];
    }
    if (!track.keyAt(end)) {
        // Closed after the line, unless something else starts right there.
        anim::Keyframe close;
        close.frame = end;
        close.value = kMouthClosed;
        close.interpolation = anim::Interpolation::Step;
        track.setKey(close);
    }
    s.animation.durationFrames = std::max(s.animation.durationFrames, end + 1);
    return s;
}

scene::Scene insertTime(scene::Scene s, int frame, int frames, const QString& exceptClipId)
{
    if (frames <= 0 || frame < 0 || s.animation.durationFrames + frames > anim::kMaxDurationFrames)
        return s;
    for (anim::Track& t : s.animation.tracks) {
        for (anim::Keyframe& k : t.keys) {
            if (k.frame >= frame)
                k.frame += frames;
        }
    }
    for (audio::AudioTrack& t : s.audio.tracks) {
        for (audio::AudioClip& c : t.clips) {
            if (c.startFrame >= frame && c.id != exceptClipId)
                c.startFrame += frames;
        }
    }
    s.animation.durationFrames += frames;
    return s;
}

scene::Scene lipSyncClip(scene::Scene s, const QString& clipId, const audio::AudioBuffer& sound, double fps,
                         const QString& objectId, bool* ok)
{
    if (ok)
        *ok = false;
    const audio::AudioClip* c = s.audio.clip(clipId);
    if (!c)
        return s;
    const QString object = objectId.isEmpty() ? speakerObject(s, c->speaker) : objectId;
    if (object.isEmpty() || !s.object(object))
        return s;
    const std::vector<double> shapes = mouthShapes(loudness(sound), c->inMs, c->lengthMs, fps);
    if (shapes.empty())
        return s;
    if (ok)
        *ok = true;
    return applyMouth(std::move(s), object, c->startFrame, shapes, c->startFrame + int(shapes.size()) - 1);
}

} // namespace cf::speech
