#include "core/audio/SceneAudio.h"

#include <QJsonArray>
#include <QSet>
#include <QUuid>

#include <algorithm>
#include <cmath>

namespace cf::audio {

namespace {

QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }

double finiteOr(const QJsonValue& v, double fallback)
{
    const double d = v.toDouble(fallback);
    return std::isfinite(d) ? d : fallback;
}

qint64 msValue(const QJsonValue& v) { return qint64(std::llround(std::max(0.0, finiteOr(v, 0.0)))); }

QJsonObject clipToJson(const AudioClip& c)
{
    QJsonObject o{{QStringLiteral("id"), c.id},
                  {QStringLiteral("asset"), c.assetId},
                  {QStringLiteral("name"), c.name},
                  {QStringLiteral("start"), c.startFrame},
                  {QStringLiteral("in"), double(c.inMs)},
                  {QStringLiteral("length"), double(c.lengthMs)}};
    if (c.volume != 1.0)
        o[QStringLiteral("volume")] = c.volume;
    if (c.fadeInMs > 0)
        o[QStringLiteral("fadeIn")] = double(c.fadeInMs);
    if (c.fadeOutMs > 0)
        o[QStringLiteral("fadeOut")] = double(c.fadeOutMs);
    if (c.muted)
        o[QStringLiteral("muted")] = true;
    if (!c.speaker.isEmpty())
        o[QStringLiteral("speaker")] = c.speaker;
    if (!c.line.isEmpty())
        o[QStringLiteral("line")] = c.line;
    if (!c.voiceId.isEmpty())
        o[QStringLiteral("voice")] = c.voiceId;
    return o;
}

AudioClip clipFromJson(const QJsonObject& o)
{
    AudioClip c;
    c.id = o.value(QStringLiteral("id")).toString();
    c.assetId = o.value(QStringLiteral("asset")).toString();
    c.name = o.value(QStringLiteral("name")).toString();
    c.startFrame = o.value(QStringLiteral("start")).toInt();
    c.inMs = msValue(o.value(QStringLiteral("in")));
    c.lengthMs = msValue(o.value(QStringLiteral("length")));
    c.volume = finiteOr(o.value(QStringLiteral("volume")), 1.0);
    c.fadeInMs = msValue(o.value(QStringLiteral("fadeIn")));
    c.fadeOutMs = msValue(o.value(QStringLiteral("fadeOut")));
    c.muted = o.value(QStringLiteral("muted")).toBool();
    c.speaker = o.value(QStringLiteral("speaker")).toString();
    c.line = o.value(QStringLiteral("line")).toString();
    c.voiceId = o.value(QStringLiteral("voice")).toString();
    return c;
}

} // namespace

int AudioClip::endFrame(double fps) const
{
    return startFrame + int(std::ceil(double(lengthMs) * fps / 1000.0));
}

bool SceneAudio::isEmpty() const { return tracks.isEmpty(); }

int SceneAudio::clipCount() const
{
    int n = 0;
    for (const AudioTrack& t : tracks)
        n += int(t.clips.size());
    return n;
}

const AudioClip* SceneAudio::clip(const QString& clipId, int* trackIndex) const
{
    for (int t = 0; t < tracks.size(); ++t) {
        for (const AudioClip& c : tracks.at(t).clips) {
            if (c.id == clipId) {
                if (trackIndex)
                    *trackIndex = t;
                return &c;
            }
        }
    }
    return nullptr;
}

AudioClip* SceneAudio::clip(const QString& clipId, int* trackIndex)
{
    // Non-const access detaches the (implicitly shared) lists, so the edit
    // never reaches other copies of this scene.
    for (int t = 0; t < tracks.size(); ++t) {
        for (AudioClip& c : tracks[t].clips) {
            if (c.id == clipId) {
                if (trackIndex)
                    *trackIndex = t;
                return &c;
            }
        }
    }
    return nullptr;
}

bool SceneAudio::usesAsset(const QString& assetId) const
{
    for (const AudioTrack& t : tracks) {
        for (const AudioClip& c : t.clips) {
            if (c.assetId == assetId)
                return true;
        }
    }
    return false;
}

int SceneAudio::endFrame(double fps) const
{
    int end = 0;
    for (const AudioTrack& t : tracks) {
        for (const AudioClip& c : t.clips)
            end = std::max(end, c.endFrame(fps));
    }
    return end;
}

void SceneAudio::sortClips()
{
    for (AudioTrack& t : tracks) {
        std::stable_sort(t.clips.begin(), t.clips.end(),
                         [](const AudioClip& a, const AudioClip& b) { return a.startFrame < b.startFrame; });
    }
}

QJsonArray SceneAudio::toJson() const
{
    QJsonArray array;
    for (const AudioTrack& t : tracks) {
        QJsonArray clips;
        for (const AudioClip& c : t.clips)
            clips.append(clipToJson(c));
        QJsonObject o{{QStringLiteral("id"), t.id}, {QStringLiteral("name"), t.name}, {QStringLiteral("clips"), clips}};
        if (t.volume != 1.0)
            o[QStringLiteral("volume")] = t.volume;
        if (t.muted)
            o[QStringLiteral("muted")] = true;
        array.append(o);
    }
    return array;
}

Result<SceneAudio> SceneAudio::fromJson(const QJsonArray& json)
{
    SceneAudio audio;
    for (const QJsonValue& tv : json) {
        const QJsonObject to = tv.toObject();
        AudioTrack t;
        t.id = to.value(QStringLiteral("id")).toString();
        t.name = to.value(QStringLiteral("name")).toString();
        t.volume = finiteOr(to.value(QStringLiteral("volume")), 1.0);
        t.muted = to.value(QStringLiteral("muted")).toBool();
        for (const QJsonValue& cv : to.value(QStringLiteral("clips")).toArray())
            t.clips << clipFromJson(cv.toObject());
        audio.tracks << t;
    }
    audio.sortClips();
    if (auto st = validateSceneAudio(audio); !st.ok())
        return st;
    return audio;
}

AudioClip makeClip(const QString& assetId, const QString& name, qint64 fileDurationMs, int startFrame)
{
    AudioClip c;
    c.id = newId();
    c.assetId = assetId;
    c.name = name;
    c.startFrame = std::max(0, startFrame);
    c.lengthMs = std::clamp<qint64>(fileDurationMs, 1, kMaxClipMs);
    return c;
}

AudioTrack makeTrack(const QString& name)
{
    AudioTrack t;
    t.id = newId();
    t.name = name;
    return t;
}

Status validateSceneAudio(const SceneAudio& audio)
{
    if (audio.tracks.size() > kMaxTracks)
        return Status::failure(QStringLiteral("A scene can have at most %1 audio tracks.").arg(kMaxTracks));
    QSet<QString> ids;
    for (const AudioTrack& t : audio.tracks) {
        if (t.id.isEmpty() || ids.contains(t.id))
            return Status::failure(QStringLiteral("Audio track \"%1\" has a missing or duplicate id.").arg(t.name));
        ids.insert(t.id);
        if (t.volume < 0 || t.volume > kMaxVolume)
            return Status::failure(QStringLiteral("Audio track \"%1\" has an invalid volume.").arg(t.name));
        if (t.clips.size() > kMaxClipsPerTrack)
            return Status::failure(
                QStringLiteral("Audio track \"%1\" has more than %2 clips.").arg(t.name).arg(kMaxClipsPerTrack));
        for (const AudioClip& c : t.clips) {
            if (c.id.isEmpty() || ids.contains(c.id))
                return Status::failure(QStringLiteral("Audio clip \"%1\" has a missing or duplicate id.").arg(c.name));
            ids.insert(c.id);
            if (c.startFrame < 0 || c.startFrame > 100000)
                return Status::failure(QStringLiteral("Audio clip \"%1\" starts outside the timeline.").arg(c.name));
            if (c.lengthMs <= 0 || c.lengthMs > kMaxClipMs || c.inMs > kMaxClipMs)
                return Status::failure(QStringLiteral("Audio clip \"%1\" has an invalid length.").arg(c.name));
            if (c.volume < 0 || c.volume > kMaxVolume)
                return Status::failure(QStringLiteral("Audio clip \"%1\" has an invalid volume.").arg(c.name));
            if (c.line.size() > kMaxLineLength || c.speaker.size() > 200 || c.voiceId.size() > 1000)
                return Status::failure(QStringLiteral("Audio clip \"%1\" has a line that is too long.").arg(c.name));
            if (c.fadeInMs + c.fadeOutMs > c.lengthMs)
                return Status::failure(QStringLiteral("Audio clip \"%1\" has fades longer than the clip.").arg(c.name));
        }
    }
    return Status::success();
}

} // namespace cf::audio
