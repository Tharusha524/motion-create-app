#include "ui/story/StoryWriterService.h"

#include "core/settings/AppSettings.h"

#include <QFileInfo>
#include <QRandomGenerator>

#include <algorithm>

namespace cf::ui {

StoryWriterService::StoryWriterService(AppSettings& settings, QString helper, QObject* parent)
    : QObject(parent), m_settings(settings), m_helper(helper.isEmpty() ? story::findStoryWriterHelper() : helper)
{
    connect(&m_settings, &AppSettings::storyWriterSettingsChanged, this, &StoryWriterService::refresh);
    refresh();
}

void StoryWriterService::refresh()
{
    const QList<story::LanguageModel> found = story::findLanguageModels(m_settings.storyModelsDirectory());
    if (found == m_models)
        return;
    // Without a choice the first model is used: keep using it when another
    // model that sorts before it is added.
    const auto before = model();
    m_models = found;
    if (m_settings.storyModel().isEmpty() && before &&
        std::any_of(found.cbegin(), found.cend(), [&](const story::LanguageModel& m) { return m.id == before->id; }))
        m_settings.setStoryModel(before->id); // refreshes again, with no change
    emit modelsChanged();
}

std::optional<story::LanguageModel> StoryWriterService::model() const
{
    const QString chosen = m_settings.storyModel();
    for (const story::LanguageModel& m : m_models) {
        if (m.id == chosen)
            return m;
    }
    if (m_models.isEmpty())
        return std::nullopt;
    return m_models.first();
}

QString StoryWriterService::unavailableReason() const
{
    if (m_helper.isEmpty() || !QFileInfo(m_helper).isFile())
        return tr("The AI writer program (cf_llm.exe) is not installed next to the application.");
    if (m_models.isEmpty())
        return tr("No language models found. Put a GGUF model (for example Qwen3.5-4B-Q4_K_M.gguf) in the story "
                  "models folder: Settings → AI story writer.");
    return {};
}

std::unique_ptr<story::StoryWriterJob> StoryWriterService::makeJob(story::WriterMode mode, const QString& text,
                                                                  const QStringList& knownCharacters) const
{
    const auto chosen = model();
    if (!unavailableReason().isEmpty() || !chosen)
        return nullptr;
    // A new story differs each time; a script of the same story stays the same.
    const quint32 seed = mode == story::WriterMode::Idea ? QRandomGenerator::global()->generate() : 1234u;
    return std::make_unique<story::StoryWriterJob>(m_helper, chosen->file,
                                                   story::writerRequest(mode, text, knownCharacters, seed));
}

} // namespace cf::ui
