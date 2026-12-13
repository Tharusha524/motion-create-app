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

namespace {

bool isVowel(QChar c) { return QStringLiteral("aeiouy").contains(c); }

/// Adds a shape, merging it with the one before when they are the same.
void addShape(QList<std::pair<QString, int>>& out, const QString& shape, int weight)
{
    if (!out.isEmpty() && out.last().first == shape)
        out.last().second += weight;
    else
        out.append({shape, weight});
}

QList<std::pair<QString, int>> weightedShapes(const QString& text)
{
    QList<std::pair<QString, int>> out;
    QString word;
    auto flush = [&] {
        const QString w = word;
        word.clear();
        const int n = int(w.size());
        for (int i = 0; i < n; ++i) {
            const QChar c = w.at(i);
            const QChar next = i + 1 < n ? w.at(i + 1) : QChar();
            const QString two = w.mid(i, 2);
            if (two == QLatin1String("oo") || two == QLatin1String("wh") || two == QLatin1String("qu")) {
                addShape(out, QStringLiteral("u"), two == QLatin1String("oo") ? 2 : 1);
                ++i;
            } else if (two == QLatin1String("ou") || two == QLatin1String("ow") || two == QLatin1String("oa")) {
                addShape(out, QStringLiteral("o"), 2);
                ++i;
            } else if (two == QLatin1String("ee") || two == QLatin1String("ea") || two == QLatin1String("ie") ||
                       two == QLatin1String("ey") || two == QLatin1String("ai") || two == QLatin1String("ay")) {
                addShape(out, QStringLiteral("e"), 2);
                ++i;
            } else if (two == QLatin1String("ph")) {
                addShape(out, QStringLiteral("f"), 1);
                ++i;
            } else if (two == QLatin1String("th") || two == QLatin1String("sh") || two == QLatin1String("ch")) {
                ++i; // tongue and teeth: the vowels around it carry the shape
            } else if (c == QLatin1Char('a') || c == QLatin1Char('i')) {
                addShape(out, QStringLiteral("a"), 2);
            } else if (c == QLatin1Char('e')) {
                if (!(i == n - 1 && n > 2 && !isVowel(w.at(i - 1)))) // silent final e
                    addShape(out, QStringLiteral("e"), 2);
            } else if (c == QLatin1Char('o')) {
                addShape(out, QStringLiteral("o"), 2);
            } else if (c == QLatin1Char('u')) {
                // "but", "run" sound like A; "blue", "flu" like U.
                addShape(out, next.isNull() || isVowel(next) ? QStringLiteral("u") : QStringLiteral("a"), 2);
            } else if (c == QLatin1Char('y')) {
                if (i > 0 && !isVowel(w.at(i - 1)))
                    addShape(out, i == n - 1 ? QStringLiteral("e") : QStringLiteral("a"), 2); // happy, my
            } else if (c == QLatin1Char('m') || c == QLatin1Char('b') || c == QLatin1Char('p')) {
                addShape(out, QStringLiteral("m"), 1);
            } else if (c == QLatin1Char('f') || c == QLatin1Char('v')) {
                addShape(out, QStringLiteral("f"), 1);
            } else if (c == QLatin1Char('w')) {
                addShape(out, QStringLiteral("u"), 1);
            }
        }
    };
    for (const QChar ch : text.toLower()) {
        if (ch >= QLatin1Char('a') && ch <= QLatin1Char('z'))
            word += ch;
        else if (!word.isEmpty())
            flush();
    }
    if (!word.isEmpty())
        flush();
    return out;
}

} // namespace

QStringList mouthShapesForText(const QString& text)
{
    QStringList out;
    for (const auto& [shape, weight] : weightedShapes(text)) {
        for (int i = 0; i < weight; ++i)
            out << shape;
    }
    return out;
}

QStringList frameMouthShapes(const std::vector<double>& openness, const QString& text)
{
    const QStringList units = mouthShapesForText(text);
    int voiced = 0;
    for (double v : openness)
        voiced += v > kMouthClosed ? 1 : 0;
    if (units.isEmpty() || voiced == 0)
        return {};
    QStringList out;
    out.reserve(qsizetype(openness.size()));
    int j = 0;
    for (double v : openness) {
        if (v <= kMouthClosed) {
            out << QString();
            continue;
        }
        const auto index = qsizetype((j + 0.5) * double(units.size()) / voiced);
        out << units.at(std::clamp<qsizetype>(index, 0, units.size() - 1));
        ++j;
    }
    return out;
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
                        int clearUntil, const QStringList& frameShapes)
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

    // Mouth shapes: written with the line, or cleared over it.
    const bool withShapes = frameShapes.size() == qsizetype(shapes.size());
    if (withShapes || s.animation.track(objectId, anim::Property::MouthShape)) {
        const bool isNewShape = s.animation.track(objectId, anim::Property::MouthShape) == nullptr;
        anim::Track& shapeTrack = s.animation.ensureTrack(objectId, anim::Property::MouthShape);
        auto textKey = [](int frame, const QString& text) {
            anim::Keyframe k;
            k.frame = frame;
            k.text = text;
            k.interpolation = anim::Interpolation::Step;
            return k;
        };
        if (isNewShape && startFrame > 0)
            shapeTrack.setKey(textKey(0, QString()));
        shapeTrack.keys.removeIf(
            [&](const anim::Keyframe& k) { return k.frame >= startFrame && k.frame <= clearUntil; });
        QString previousShape = QStringLiteral("?");
        for (int i = 0; i < int(shapes.size()); ++i) {
            const QString shape = withShapes ? frameShapes.at(i) : QString();
            if (shape == previousShape)
                continue;
            shapeTrack.setKey(textKey(startFrame + i, shape));
            previousShape = shape;
        }
        if (!shapeTrack.keyAt(end))
            shapeTrack.setKey(textKey(end, QString()));
        if (!withShapes && std::all_of(shapeTrack.keys.cbegin(), shapeTrack.keys.cend(),
                                       [](const anim::Keyframe& k) { return k.text.isEmpty(); }))
            s.animation.tracks.removeIf([&](const anim::Track& t) {
                return t.targetId == objectId && t.property == anim::Property::MouthShape;
            });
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
    // Shapes from the voice itself (TD-041), else from the words.
    QStringList frameShapes = frameMouthShapes(shapes, voiceShapes(sound), c->inMs, fps);
    if (frameShapes.isEmpty())
        frameShapes = frameMouthShapes(shapes, c->line);
    return applyMouth(std::move(s), object, c->startFrame, shapes, c->startFrame + int(shapes.size()) - 1,
                      frameShapes);
}

} // namespace cf::speech
