#pragma once

#include "core/util/Result.h"

#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringDecoder>
#include <QStringList>

/// The AI story writer (TD-027): a local language model (GGUF, run by the
/// cf_llm helper program) writes a story script in the form the rule-based
/// parser reads. The parser then makes the storyboard as usual, so the AI
/// never changes the project directly and the app works the same without it.
namespace cf::story {

inline constexpr int kMaxWriterInput = 12000; ///< Characters of story or idea
inline constexpr int kWriterContext = 8192;   ///< Tokens the model keeps in mind

/// One language model file, with what the manager shows about it.
struct LanguageModel {
    QString id;   ///< "gguf:<path relative to the models folder>"
    QString name; ///< From model.json, else the file name
    QString file;
    QString licence;
    qint64 sizeBytes = 0;
    qint64 memoryBytes = 0; ///< Rough need while writing

    friend bool operator==(const LanguageModel&, const LanguageModel&) = default;
};

/// GGUF models in a folder: `*.gguf` files there and in its sub-folders
/// (one level). A `model.json` next to a file can give "name" and
/// "licence"; otherwise the licence is read from a LICENSE file beside it.
/// Vision add-ons (`mmproj*`) and files that are not GGUF are left out.
QList<LanguageModel> findLanguageModels(const QString& dir);

enum class WriterMode {
    Script, ///< Turn the user's story into a script
    Idea    ///< Write a new story from a short idea
};

struct WriterRequest {
    QString system;
    QString user;
    int maxTokens = 2000;
    double temperature = 0.3;
    quint32 seed = 1234;
};

/// Why the text cannot be sent ("" = fine): empty, or too long.
QString writerInputProblem(WriterMode mode, const QString& text);

/// The instructions for the model. knownCharacters (the project's
/// characters) may be used by a new story.
WriterRequest writerRequest(WriterMode mode, const QString& text, const QStringList& knownCharacters = {},
                            quint32 seed = 1234);

/// Tidies what a model wrote into script lines: removes thinking blocks,
/// code fences, markdown stars and bullets and a "Here is…" opening, turns
/// "Narration:" into "Narrator:" and squeezes blank lines.
QString cleanScript(const QString& output);

/// The cf_llm helper next to the application ("" when missing).
QString findStoryWriterHelper();

enum class WriterStage { Starting, Loading, Reading, Writing };

/// Runs the helper once. Text arrives while it is written; the job can be
/// stopped at any time (the helper is a separate process).
class StoryWriterJob : public QObject {
    Q_OBJECT

public:
    StoryWriterJob(QString helper, QString modelFile, WriterRequest request, QObject* parent = nullptr);
    ~StoryWriterJob() override;

    void start();
    void cancel();
    bool isRunning() const;
    bool wasCancelled() const { return m_cancelled; }

    /// Everything written so far, as the model wrote it.
    QString text() const { return m_text; }
    /// Words per second of the last run (0 until it ends).
    double tokensPerSecond() const { return m_speed; }

signals:
    void stageChanged(cf::story::WriterStage stage, int percent);
    void textChanged(const QString& text);
    /// The cleaned script, or why there is none.
    void finished(const cf::Result<QString>& script);

private:
    void readOutput();
    void readErrors();
    void done(int exitCode, QProcess::ExitStatus status);

    QString m_helper;
    QString m_model;
    WriterRequest m_request;
    QProcess* m_process = nullptr;
    QStringDecoder m_decoder{QStringDecoder::Utf8};
    QByteArray m_errorBuffer;
    QString m_text;
    QString m_lastError;
    double m_speed = 0;
    bool m_cancelled = false;
    bool m_finished = false;
};

} // namespace cf::story
