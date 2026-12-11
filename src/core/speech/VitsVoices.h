#pragma once

#include "core/speech/Speech.h"

#include <QHash>
#include <QJsonObject>
#include <QPair>

#include <cstdint>
#include <memory>
#include <mutex>

namespace cf::speech {

/// Turns text into the symbol ids of a VITS voice model, as described by
/// the model's voice.json: characters in "drop" are removed, each table in
/// "romanize" is applied (longest match first), every character found in
/// "letters" becomes its id, and with "add_blank" the "blank" id goes
/// between and around them.
class VitsTokenizer {
public:
    static Result<VitsTokenizer> fromJson(const QJsonObject& voiceJson);

    QString romanize(const QString& text) const;
    std::vector<int64_t> tokens(const QString& text) const;

private:
    QStringList m_drop;
    QList<QList<QPair<QString, QString>>> m_tables; ///< Each sorted longest key first
    QHash<QChar, int64_t> m_letters;
    bool m_addBlank = false;
    int64_t m_blank = 0;
};

/// Optional voice models (TD-024): VITS models exported to ONNX, each in
/// its own folder with model.onnx and voice.json, run with ONNX Runtime
/// (MIT). onnxruntime.dll is loaded only when a model voice first speaks.
class VitsVoices final : public SpeechEngine {
public:
    VitsVoices(QString modelsDir, QString runtimePath);
    ~VitsVoices() override;

    QString id() const override { return QStringLiteral("vits"); }
    QString name() const override { return QStringLiteral("Voice models"); }
    QString unavailableReason() const override;
    void refresh() override;
    QList<Voice> voices() const override;
    Result<Speech> speak(const Voice& voice, const QString& text, const SpeechOptions& options,
                         const std::atomic_bool* cancel) override;
    void unload() override;

    QString modelsDirectory() const;
    /// Folder with one sub-folder per voice. Call SpeechRegistry::refresh() after.
    void setModelsDirectory(const QString& dir);
    /// onnxruntime.dll chosen by the user (empty = look next to the application).
    void setRuntimePath(const QString& path);
    /// The onnxruntime.dll that will be used (empty if none was found).
    QString runtimeFile() const;

private:
    struct Model;
    struct Runtime;
    QString findRuntime() const;

    mutable std::mutex m_mutex;
    QString m_dir;
    QString m_runtimePath;
    QList<std::shared_ptr<Model>> m_models;
    std::unique_ptr<Runtime> m_runtime;
};

} // namespace cf::speech
