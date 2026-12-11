#pragma once

#include "core/story/StoryWriter.h"

#include <QDialog>
#include <QElapsedTimer>

#include <memory>

class QCheckBox;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QRadioButton;
class QTimer;

namespace cf::ui {

class StoryWriterService;

/// The AI writer (Story Studio → AI Writer…): a local language model turns
/// the story into a script, or writes a new one from an idea. The text
/// appears while it is written; nothing changes until "Use This Script".
class StoryWriterDialog : public QDialog {
    Q_OBJECT

public:
    StoryWriterDialog(StoryWriterService& writer, const QString& story, const QStringList& knownCharacters,
                      QWidget* parent = nullptr);
    ~StoryWriterDialog() override;

    void setMode(story::WriterMode mode);
    story::WriterMode mode() const;
    void setIdea(const QString& idea);

    /// Starts writing; false (with the reason shown) when it cannot.
    bool write();
    void stop();
    bool isWriting() const;

    /// The script to use (as edited in the dialog).
    QString script() const;
    /// Make the storyboard from the script right away.
    bool makeStoryboard() const;
    /// The last message shown under the text.
    QString status() const;

    void reject() override;

private:
    void refreshModels();
    void refreshState();
    void setStatus(const QString& text);
    void onStage(story::WriterStage stage, int percent);
    void onText(const QString& text);
    void onFinished(const Result<QString>& script);

    StoryWriterService& m_writer;
    QString m_story;
    QStringList m_known;
    std::unique_ptr<story::StoryWriterJob> m_job;
    QElapsedTimer m_clock;
    QTimer* m_tick = nullptr;
    QString m_stageText;

    QRadioButton* m_scriptMode = nullptr;
    QRadioButton* m_ideaMode = nullptr;
    QLabel* m_storyInfo = nullptr;
    QPlainTextEdit* m_idea = nullptr;
    QComboBox* m_model = nullptr;
    QPushButton* m_write = nullptr;
    QPushButton* m_stop = nullptr;
    QPlainTextEdit* m_output = nullptr;
    QLabel* m_status = nullptr;
    QCheckBox* m_makeBoard = nullptr;
    QPushButton* m_use = nullptr;
};

} // namespace cf::ui
