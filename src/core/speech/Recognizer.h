#pragma once

#include "core/audio/AudioBuffer.h"
#include "core/util/Result.h"

#include <QList>
#include <QString>

#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

/// Speech recognition (TD-026): turns the sound of a clip into text, for
/// subtitles. Runs on this computer only.
namespace cf::speech {

/// One recognition model, with what the manager shows about it.
struct RecognitionModel {
    QString id;   ///< "whisper:<file or folder name>"
    QString name; ///< "whisper-small"
    QString file;
    QString language; ///< Empty = many languages
    QString licence;
    qint64 sizeBytes = 0;
    qint64 memoryBytes = 0;

    friend bool operator==(const RecognitionModel&, const RecognitionModel&) = default;
};

struct TranscriptSegment {
    qint64 startMs = 0; ///< From the start of the transcribed part
    qint64 endMs = 0;
    QString text;

    friend bool operator==(const TranscriptSegment&, const TranscriptSegment&) = default;
};

struct Transcript {
    QList<TranscriptSegment> segments;
    QString language; ///< Detected or chosen ("en", "si")

    /// The segments' text as one line.
    QString text() const;
};

/// A recognizer plugin. Calls may come from a worker thread, one at a time.
class SpeechRecognizer {
public:
    virtual ~SpeechRecognizer() = default;
    virtual QString name() const = 0;
    virtual QString unavailableReason() const { return {}; }
    virtual void refresh() {}
    virtual QList<RecognitionModel> models() const = 0;
    /// language: "" = detect. cancel may be null.
    virtual Result<Transcript> transcribe(const QString& modelId, const std::vector<float>& mono16k,
                                          const QString& language, const std::atomic_bool* cancel) = 0;
    virtual void unload() {}
};

/// The part of a sound a clip plays (inMs, lengthMs), as 16 kHz mono, which
/// is what recognizers expect. lengthMs <= 0 = to the end.
std::vector<float> toMono16k(const audio::AudioBuffer& sound, qint64 inMs = 0, qint64 lengthMs = 0);

/// whisper.cpp (MIT), loaded from whisper.dll at run time. Models are
/// ggml files (`*.bin`, or `model.bin` in a folder of its own, optionally
/// with `model.json` giving name, language and licence). Files whose header
/// does not look like a whisper model are not listed.
class WhisperRecognizer final : public SpeechRecognizer {
public:
    WhisperRecognizer(QString modelsDir, QString runtimeDir);
    ~WhisperRecognizer() override;

    QString name() const override { return QStringLiteral("whisper.cpp"); }
    QString unavailableReason() const override;
    void refresh() override;
    QList<RecognitionModel> models() const override;
    Result<Transcript> transcribe(const QString& modelId, const std::vector<float>& mono16k, const QString& language,
                                  const std::atomic_bool* cancel) override;
    void unload() override;

    QString modelsDirectory() const;
    void setModelsDirectory(const QString& dir);
    /// Folder with whisper.dll and its ggml DLLs (empty = next to the application).
    void setRuntimeDirectory(const QString& dir);
    /// The whisper.dll that will be used (empty if none was found).
    QString runtimeFile() const;

private:
    struct Runtime;
    QString findRuntime() const;

    mutable std::mutex m_mutex;
    QString m_dir;
    QString m_runtimeDir;
    QList<RecognitionModel> m_models;
    std::unique_ptr<Runtime> m_runtime;
};

} // namespace cf::speech
