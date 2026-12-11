#pragma once

#include "core/story/StoryWriter.h"

#include <QObject>

#include <memory>
#include <optional>

namespace cf {
class AppSettings;
}

namespace cf::ui {

/// The AI story writer for the UI (TD-027): the language models found, the
/// chosen one and the cf_llm helper. Owned by the main window.
class StoryWriterService : public QObject {
    Q_OBJECT

public:
    /// helper: path of cf_llm.exe ("" = look next to the application).
    explicit StoryWriterService(AppSettings& settings, QString helper = {}, QObject* parent = nullptr);

    AppSettings& settings() const { return m_settings; }
    QString helper() const { return m_helper; }
    QList<story::LanguageModel> models() const { return m_models; }
    /// The chosen model, or the first one; nothing when there are none.
    std::optional<story::LanguageModel> model() const;
    /// Why nothing can be written ("" = ready).
    QString unavailableReason() const;

    /// A job for the chosen model (not started). Null when unavailable.
    std::unique_ptr<story::StoryWriterJob> makeJob(story::WriterMode mode, const QString& text,
                                                   const QStringList& knownCharacters) const;

public slots:
    void refresh();

signals:
    void modelsChanged();

private:
    AppSettings& m_settings;
    QString m_helper;
    QList<story::LanguageModel> m_models;
};

} // namespace cf::ui
