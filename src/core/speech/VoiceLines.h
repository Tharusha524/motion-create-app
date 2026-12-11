#pragma once

#include "core/scene/Scene.h"
#include "core/speech/Speech.h"
#include "core/story/Story.h"

#include <QObject>

#include <functional>
#include <memory>
#include <mutex>

namespace cf {
class Project;
}

namespace cf::speech {

/// A line of a scene that a voice can speak.
struct VoiceLine {
    QString sceneId;
    QString clipId;
    QString speaker; ///< Empty = the narrator
    QString text;
    QString voiceId;

    friend bool operator==(const VoiceLine&, const VoiceLine&) = default;
};

/// A line after speaking: a WAV file, or why it failed.
struct SpokenLine {
    VoiceLine line;
    QString wavPath;
    qint64 durationMs = 0;
    QString error;

    bool ok() const { return error.isEmpty() && !wavPath.isEmpty(); }
};

/// Lines of the scenes, in timeline order. Placeholders are always listed;
/// sounds a voice made earlier only with redo (to try other voices).
/// Recordings are never listed. voiceFor gives the voice of a speaker.
QList<VoiceLine> voiceLines(const QList<scene::Scene>& scenes, bool redo,
                            const std::function<QString(const QString& speaker)>& voiceFor);

/// Who speaks with which voice in a story: the cast's choices, then
/// autoVoices() for everyone else (also the speakers of extraSpeakers).
/// The narrator is "".
QMap<QString, QString> storyVoices(const story::StoryDocument& story, const QList<Voice>& voices,
                                   const QString& defaultVoice, const QStringList& extraSpeakers = {});

/// Speaks one line into a WAV file in outputDir.
SpokenLine speakLine(SpeechRegistry& registry, const VoiceLine& line, const QString& outputDir,
                     const SpeechOptions& options = {}, const std::atomic_bool* cancel = nullptr);

/// Puts a spoken sound in place of a line's clip. Later lines on the same
/// track that the (longer) sound would talk over move later, and the scene
/// grows if the sound runs past its end. longer tells whether it did.
scene::Scene placeSpokenLine(scene::Scene scene, const QString& clipId, const QString& assetId, qint64 durationMs,
                             const QString& voiceId, double fps, bool* longer = nullptr);

struct VoiceApplyResult {
    int made = 0;
    int longer = 0; ///< Lines that needed more time than planned
    QStringList errors;
};

/// Imports the spoken lines as sounds and puts them in their scenes (one
/// undo step). The WAV files are removed afterwards.
VoiceApplyResult applySpokenLines(Project& project, const QList<SpokenLine>& lines, const QString& undoText);

/// Speaks lines on a worker thread, one after another.
class SpeechJob : public QObject {
    Q_OBJECT

public:
    SpeechJob(SpeechRegistry& registry, QList<VoiceLine> lines, QString outputDir, SpeechOptions options = {},
              QObject* parent = nullptr);
    ~SpeechJob() override; ///< Cancels and waits

    void start();
    void cancel();
    bool isRunning() const;
    bool wasCancelled() const { return m_cancel.load(); }
    QList<SpokenLine> results() const;

signals:
    void progress(int done, int total, const QString& text);
    void finished();

private:
    void run();

    SpeechRegistry& m_registry;
    const QList<VoiceLine> m_lines;
    const QString m_dir;
    const SpeechOptions m_options;
    std::unique_ptr<QThread> m_thread;
    std::atomic_bool m_cancel{false};
    mutable std::mutex m_mutex;
    QList<SpokenLine> m_results;
};

} // namespace cf::speech
