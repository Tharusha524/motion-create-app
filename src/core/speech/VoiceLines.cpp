#include "core/speech/VoiceLines.h"

#include "core/animation/Animation.h"
#include "core/assets/AssetManager.h"
#include "core/project/Project.h"
#include "core/scene/SceneLibrary.h"
#include "core/speech/LipSync.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QRegularExpression>
#include <QThread>
#include <QUndoStack>
#include <QUuid>

#include <algorithm>
#include <cmath>

namespace cf::speech {

QList<VoiceLine> voiceLines(const QList<scene::Scene>& scenes, bool redo,
                            const std::function<QString(const QString& speaker)>& voiceFor)
{
    QList<VoiceLine> out;
    for (const scene::Scene& s : scenes) {
        for (const audio::AudioTrack& t : s.audio.tracks) {
            for (const audio::AudioClip& c : t.clips) {
                if (c.line.trimmed().isEmpty())
                    continue;
                const bool spoken = !c.isPlaceholder();
                if (spoken && (!redo || c.voiceId.isEmpty()))
                    continue; // a recording, or already voiced
                out << VoiceLine{s.id, c.id, c.speaker, c.line, voiceFor ? voiceFor(c.speaker) : QString(), true};
            }
        }
    }
    return out;
}

QMap<QString, QString> storyVoices(const story::StoryDocument& story, const QList<Voice>& voices,
                                   const QString& defaultVoice, const QStringList& extraSpeakers)
{
    QStringList names;
    QMap<QString, QString> chosen;
    if (!story.narratorVoice.isEmpty())
        chosen.insert(QString(), story.narratorVoice);
    for (const story::CastMember& m : story.board.cast) {
        names << m.name;
        if (!m.voiceId.isEmpty())
            chosen.insert(m.name, m.voiceId);
    }
    for (const QString& s : extraSpeakers) {
        const bool known = std::any_of(names.begin(), names.end(), [&s](const QString& n) { return story::sameName(n, s); });
        if (!known && !s.isEmpty())
            names << s;
    }
    QMap<QString, QString> out = autoVoices(names, chosen, voices, defaultVoice);
    // Speakers are matched to the cast regardless of case.
    for (const story::CastMember& m : story.board.cast) {
        for (const QString& s : extraSpeakers) {
            if (s != m.name && story::sameName(s, m.name))
                out.insert(s, out.value(m.name));
        }
    }
    return out;
}

SpokenLine speakLine(SpeechRegistry& registry, const VoiceLine& line, const QString& outputDir,
                     const SpeechOptions& options, const std::atomic_bool* cancel)
{
    SpokenLine out;
    out.line = line;
    auto speech = registry.speak(line.voiceId, line.text, options, cancel);
    if (!speech.ok()) {
        out.error = speech.error();
        return out;
    }
    const audio::AudioBuffer buffer = toAudioBuffer(speech.value());
    // The file name becomes the sound's name in the Asset Library.
    static const QRegularExpression unsafe(QStringLiteral("[\\\\/:*?\"<>|\\x00-\\x1f]"));
    QString words = cleanSpeechText(line.text).section(QLatin1Char(' '), 0, 5);
    words.remove(unsafe);
    const QString who = line.speaker.isEmpty() ? QStringLiteral("Narrator") : line.speaker;
    QString base = QStringLiteral("%1 - %2").arg(who, words).left(70).trimmed();
    base.remove(unsafe);
    while (base.endsWith(QLatin1Char('.')))
        base.chop(1);
    if (!QDir().mkpath(outputDir)) {
        out.error = QStringLiteral("Could not create %1.").arg(outputDir);
        return out;
    }
    const QString tag = QUuid::createUuid().toString(QUuid::Id128).left(6);
    const QString path = QDir(outputDir).filePath(QStringLiteral("%1 (%2).wav").arg(base, tag));
    if (auto st = audio::writeWavFile(path, buffer); !st.ok()) {
        out.error = st.error();
        return out;
    }
    out.wavPath = path;
    out.durationMs = std::max<qint64>(1, buffer.durationMs());
    out.loudness = loudness(buffer);
    out.voice = voiceShapes(buffer);
    return out;
}

scene::Scene placeSpokenLine(scene::Scene s, const QString& clipId, const LineSound& sound, double fps,
                             bool* longer)
{
    if (longer)
        *longer = false;
    audio::AudioClip* c = s.audio.clip(clipId);
    if (!c || fps <= 0)
        return s;
    const int plannedEnd = c->endFrame(fps);
    c->assetId = sound.assetId;
    c->inMs = 0;
    c->lengthMs = std::clamp<qint64>(sound.durationMs, 1, audio::kMaxClipMs);
    c->fadeInMs = 0;
    c->fadeOutMs = 0;
    c->voiceId = sound.voiceId;
    const int start = c->startFrame;
    const QString speaker = c->speaker;
    const QString words = c->line;
    int end = c->endFrame(fps);
    if (longer)
        *longer = end > plannedEnd;
    if (sound.fitScene && end > plannedEnd)
        s = insertTime(std::move(s), plannedEnd, end - plannedEnd, clipId);

    int trackIndex = -1;
    s.audio.clip(clipId, &trackIndex);
    audio::AudioTrack& track = s.audio.tracks[trackIndex];
    std::stable_sort(track.clips.begin(), track.clips.end(),
                     [](const audio::AudioClip& a, const audio::AudioClip& b) { return a.startFrame < b.startFrame; });
    bool after = false;
    for (audio::AudioClip& other : track.clips) {
        if (other.id == clipId) {
            after = true;
            continue;
        }
        if (!after)
            continue;
        if (other.line.isEmpty() || other.startFrame >= end)
            break; // a gap, or not a spoken line: leave the rest alone
        other.startFrame = end;
        end = other.endFrame(fps);
    }

    if (!sound.loudness.empty()) {
        const QString object = speakerObject(s, speaker);
        const std::vector<double> shapes = mouthShapes(sound.loudness, 0, sound.durationMs, fps);
        if (!object.isEmpty() && !shapes.empty()) {
            // The talk motion's mouth covered the planned time; after a
            // shorter sound it would flap on its own, so that goes too.
            // Shapes from the voice itself (TD-041), else from the words.
            QStringList frameShapes = frameMouthShapes(shapes, sound.voice, 0, fps);
            if (frameShapes.isEmpty())
                frameShapes = frameMouthShapes(shapes, words);
            s = applyMouth(std::move(s), object, start, shapes, plannedEnd - 1, frameShapes);
        }
    }
    s.animation.durationFrames =
        std::clamp(std::max(s.animation.durationFrames, s.audio.endFrame(fps)), 1, anim::kMaxDurationFrames);
    return s;
}

VoiceApplyResult applySpokenLines(Project& project, const QList<SpokenLine>& lines, const QString& undoText)
{
    VoiceApplyResult result;
    const double fps = project.manifest().video.fps;
    QHash<QString, scene::Scene> changed;
    QStringList order;
    for (const SpokenLine& l : lines) {
        if (!l.ok()) {
            if (!l.error.isEmpty() && !result.errors.contains(l.error))
                result.errors << l.error;
            continue;
        }
        auto imported = project.assets().importFile(l.wavPath);
        QFile::remove(l.wavPath); // the Asset Library has its own copy
        if (!imported.ok()) {
            result.errors << imported.error();
            continue;
        }
        if (!changed.contains(l.line.sceneId)) {
            const scene::Scene* s = project.scenes().find(l.line.sceneId);
            if (!s)
                continue;
            changed.insert(l.line.sceneId, *s);
            order << l.line.sceneId;
        }
        scene::Scene& s = changed[l.line.sceneId];
        if (!s.audio.clip(l.line.clipId))
            continue; // removed in the meantime
        bool longer = false;
        s = placeSpokenLine(std::move(s), l.line.clipId,
                            LineSound{imported.value().record.id, l.durationMs, l.line.voiceId, l.loudness,
                                      l.line.fitScene, l.voice},
                            fps, &longer);
        ++result.made;
        if (longer)
            ++result.longer;
    }
    if (order.isEmpty())
        return result;
    QUndoStack* undo = project.undoStack();
    undo->beginMacro(undoText);
    for (const QString& id : order) {
        scene::Scene& s = changed[id];
        s.audio.sortClips();
        if (auto st = project.scenes().update(s, undoText); !st.ok())
            result.errors << st.error();
    }
    undo->endMacro();
    return result;
}

// --------------------------------------------------------------------------
// Job
// --------------------------------------------------------------------------

SpeechJob::SpeechJob(SpeechRegistry& registry, QList<VoiceLine> lines, QString outputDir, SpeechOptions options,
                     QObject* parent)
    : QObject(parent), m_registry(registry), m_lines(std::move(lines)), m_dir(std::move(outputDir)),
      m_options(options)
{
}

SpeechJob::~SpeechJob()
{
    cancel();
    if (m_thread)
        m_thread->wait();
}

void SpeechJob::start()
{
    if (m_thread)
        return;
    m_thread.reset(QThread::create([this] { run(); }));
    m_thread->start(QThread::LowPriority);
}

void SpeechJob::cancel() { m_cancel = true; }

bool SpeechJob::isRunning() const { return m_thread && m_thread->isRunning(); }

QList<SpokenLine> SpeechJob::results() const
{
    std::lock_guard lock(m_mutex);
    return m_results;
}

void SpeechJob::run()
{
    const int total = int(m_lines.size());
    for (int i = 0; i < total && !m_cancel.load(); ++i) {
        const VoiceLine& line = m_lines.at(i);
        QMetaObject::invokeMethod(this, [this, i, total, text = line.text] { emit progress(i, total, text); },
                                  Qt::QueuedConnection);
        SpokenLine spoken = speakLine(m_registry, line, m_dir, m_options, &m_cancel);
        std::lock_guard lock(m_mutex);
        m_results << spoken;
    }
    QMetaObject::invokeMethod(this, [this] { emit finished(); }, Qt::QueuedConnection);
}

} // namespace cf::speech
