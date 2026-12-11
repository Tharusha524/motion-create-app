#pragma once

#include "core/audio/AudioBuffer.h"
#include "core/util/Result.h"

#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

/// Text-to-speech (TD-024).
///
/// A SpeechEngine turns text into a voice recording. Engines are plugins:
/// the Windows voices that come with the system, and optional voice models
/// that the user adds to a folder. Everything runs on this computer; no
/// text is ever sent anywhere.
namespace cf::speech {

inline constexpr int kMaxSpeechText = 2000;
inline constexpr double kMinSpeed = 0.5;
inline constexpr double kMaxSpeed = 2.0;

/// One voice of one engine, with what the voice manager shows about it.
struct Voice {
    QString id;       ///< "<engine>:<key>", stable between runs
    QString name;     ///< "Microsoft Zira", "Roshan (Sinhala, male)"
    QString language; ///< BCP-47 tag ("en-US", "si"); may be empty
    QString gender;   ///< "Female", "Male" or empty
    QString engine;   ///< Engine id
    QString engineName;
    QString licence;
    QString version;
    qint64 sizeBytes = 0;   ///< On disk; 0 = part of Windows
    qint64 memoryBytes = 0; ///< Roughly how much memory it needs while speaking
    QString location;       ///< Folder or registry key it comes from

    friend bool operator==(const Voice&, const Voice&) = default;
};

struct SpeechOptions {
    double speed = 1.0; ///< kMinSpeed..kMaxSpeed
};

/// Mono samples (-1..1).
struct Speech {
    std::vector<float> samples;
    int sampleRate = 22050;

    double seconds() const { return sampleRate > 0 ? double(samples.size()) / sampleRate : 0.0; }
    bool isEmpty() const { return samples.empty(); }
};

/// A speech engine plugin. voices() and speak() may be called from any
/// thread, but never at the same time (SpeechRegistry makes sure of that).
class SpeechEngine {
public:
    virtual ~SpeechEngine() = default;

    virtual QString id() const = 0;
    virtual QString name() const = 0;
    /// Why the engine cannot be used right now (empty = it can).
    virtual QString unavailableReason() const { return {}; }
    /// Looks for voices again (a folder may have changed).
    virtual void refresh() {}
    virtual QList<Voice> voices() const = 0;
    /// Speaks text with one of this engine's voices. cancel may be null.
    virtual Result<Speech> speak(const Voice& voice, const QString& text, const SpeechOptions& options,
                                 const std::atomic_bool* cancel) = 0;
    /// Frees loaded models (they are loaded again when needed).
    virtual void unload() {}
};

/// All engines of the application. Thread-safe.
class SpeechRegistry {
public:
    SpeechRegistry();
    ~SpeechRegistry();
    SpeechRegistry(const SpeechRegistry&) = delete;
    SpeechRegistry& operator=(const SpeechRegistry&) = delete;

    /// The engines that come with the application (Windows voices, voice
    /// models in modelsDir with ONNX Runtime at runtimePath).
    static std::unique_ptr<SpeechRegistry> createDefault(const QString& modelsDir, const QString& runtimePath);

    void addEngine(std::unique_ptr<SpeechEngine> engine);
    QStringList engineIds() const;
    QString engineName(const QString& engineId) const;
    QString unavailableReason(const QString& engineId) const;
    SpeechEngine* engine(const QString& engineId) const;

    /// Voices of all engines (cached; refresh() looks again).
    QList<Voice> voices() const;
    std::optional<Voice> voice(const QString& voiceId) const;
    void refresh();

    Result<Speech> speak(const QString& voiceId, const QString& text, const SpeechOptions& options = {},
                         const std::atomic_bool* cancel = nullptr);
    void unload();

private:
    mutable std::recursive_mutex m_mutex; ///< Engine list and voice cache
    std::mutex m_work;                    ///< One engine call at a time
    std::vector<std::unique_ptr<SpeechEngine>> m_engines;
    mutable QList<Voice> m_voices;
    mutable bool m_voicesValid = false;
};

/// Text as it should be spoken: stage directions in brackets ("(whispers)")
/// and markup characters removed, spaces tidied.
QString cleanSpeechText(const QString& text);
/// Splits text into sentences of at most maxChars (long sentences are cut
/// at commas or spaces), for engines that speak one sentence at a time.
QStringList splitSentences(const QString& text, int maxChars = 300);
/// Removes silence at both ends, keeping padMs of it.
void trimSilence(Speech& speech, double threshold = 0.01, int padMs = 60);
/// Converts to the application's sound format (48 kHz stereo).
audio::AudioBuffer toAudioBuffer(const Speech& speech);

/// Picks a voice for each name: names keep the voice they have in chosen
/// (if it still exists); the narrator gets defaultVoice, the others get the
/// other voices of the same language in turn, so characters sound different.
/// Returns name → voice id; "" is the narrator.
QMap<QString, QString> autoVoices(const QStringList& names, const QMap<QString, QString>& chosen,
                                  const QList<Voice>& voices, const QString& defaultVoice);

/// Readable size ("114 MB", "Part of Windows").
QString sizeText(qint64 bytes);

} // namespace cf::speech
