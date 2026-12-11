#include "ui/dialogs/StoryWriterDialog.h"

#include "core/settings/AppSettings.h"
#include "core/speech/Speech.h"
#include "ui/story/StoryWriterService.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTimer>
#include <QVBoxLayout>

namespace cf::ui {

namespace {

int wordCount(const QString& text)
{
    static const QRegularExpression space(QStringLiteral("\\s+"));
    return int(text.split(space, Qt::SkipEmptyParts).size());
}

QString clockText(qint64 ms)
{
    const qint64 s = ms / 1000;
    return QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0'));
}

} // namespace

StoryWriterDialog::StoryWriterDialog(StoryWriterService& writer, const QString& story,
                                     const QStringList& knownCharacters, QWidget* parent)
    : QDialog(parent), m_writer(writer), m_story(story), m_known(knownCharacters)
{
    setObjectName(QStringLiteral("StoryWriterDialog"));
    setWindowTitle(tr("AI Writer"));
    resize(760, 640);
    auto* l = new QVBoxLayout(this);

    auto* intro = new QLabel(tr("A language model on this computer writes a script in the form the Story Studio "
                                "reads. Nothing is sent online. Check the result: you can edit it before you use "
                                "it."),
                             this);
    intro->setObjectName(QStringLiteral("Muted"));
    intro->setWordWrap(true);
    l->addWidget(intro);

    auto* modes = new QButtonGroup(this);
    m_scriptMode = new QRadioButton(tr("Turn my story into a script"), this);
    m_scriptMode->setObjectName(QStringLiteral("WriterScript"));
    m_ideaMode = new QRadioButton(tr("Write a new story from an idea"), this);
    m_ideaMode->setObjectName(QStringLiteral("WriterIdea"));
    modes->addButton(m_scriptMode);
    modes->addButton(m_ideaMode);
    auto* modeRow = new QHBoxLayout;
    modeRow->addWidget(m_scriptMode);
    modeRow->addWidget(m_ideaMode);
    modeRow->addStretch();
    l->addLayout(modeRow);

    m_storyInfo = new QLabel(this);
    m_storyInfo->setObjectName(QStringLiteral("WriterStoryInfo"));
    m_storyInfo->setWordWrap(true);
    l->addWidget(m_storyInfo);
    m_idea = new QPlainTextEdit(this);
    m_idea->setObjectName(QStringLiteral("WriterIdeaText"));
    m_idea->setPlaceholderText(tr("For example: a shy robot who wants to join the school band"));
    m_idea->setMaximumHeight(80);
    l->addWidget(m_idea);

    auto* form = new QFormLayout;
    auto* modelRow = new QHBoxLayout;
    m_model = new QComboBox(this);
    m_model->setObjectName(QStringLiteral("WriterModel"));
    connect(m_model, &QComboBox::currentIndexChanged, this,
            [this] { m_writer.settings().setStoryModel(m_model->currentData().toString()); });
    m_write = new QPushButton(tr("Write"), this);
    m_write->setObjectName(QStringLiteral("WriterWrite"));
    m_write->setProperty("primary", true);
    connect(m_write, &QPushButton::clicked, this, [this] { write(); });
    m_stop = new QPushButton(tr("Stop"), this);
    m_stop->setObjectName(QStringLiteral("WriterStop"));
    connect(m_stop, &QPushButton::clicked, this, &StoryWriterDialog::stop);
    modelRow->addWidget(m_model, 1);
    modelRow->addWidget(m_write);
    modelRow->addWidget(m_stop);
    form->addRow(tr("Model"), modelRow);
    l->addLayout(form);

    m_output = new QPlainTextEdit(this);
    m_output->setObjectName(QStringLiteral("WriterOutput"));
    m_output->setPlaceholderText(tr("The script appears here while it is written."));
    connect(m_output, &QPlainTextEdit::textChanged, this, [this] { refreshState(); });
    l->addWidget(m_output, 1);

    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("WriterStatus"));
    m_status->setWordWrap(true);
    l->addWidget(m_status);

    m_makeBoard = new QCheckBox(tr("Make the storyboard right away"), this);
    m_makeBoard->setObjectName(QStringLiteral("WriterMakeBoard"));
    m_makeBoard->setChecked(true);
    l->addWidget(m_makeBoard);

    auto* buttons = new QDialogButtonBox(this);
    m_use = buttons->addButton(tr("Use This Script"), QDialogButtonBox::AcceptRole);
    m_use->setObjectName(QStringLiteral("WriterUse"));
    m_use->setToolTip(tr("Replace the story text with this script (Undo brings your text back)."));
    buttons->addButton(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &StoryWriterDialog::reject);
    l->addWidget(buttons);

    m_tick = new QTimer(this);
    m_tick->setInterval(1000);
    connect(m_tick, &QTimer::timeout, this, [this] { setStatus(m_stageText); });

    connect(m_scriptMode, &QRadioButton::toggled, this, [this] { refreshState(); });
    connect(m_idea, &QPlainTextEdit::textChanged, this, [this] { refreshState(); });
    connect(&m_writer, &StoryWriterService::modelsChanged, this, &StoryWriterDialog::refreshModels);

    const int words = wordCount(m_story);
    m_storyInfo->setText(words == 0 ? tr("The story on the left is empty: write one, or write from an idea.")
                                    : tr("Uses the story on the left (%n word(s)).", nullptr, words));
    setMode(words > 0 ? story::WriterMode::Script : story::WriterMode::Idea);
    refreshModels();
    setStatus(m_writer.unavailableReason());
}

StoryWriterDialog::~StoryWriterDialog() = default;

void StoryWriterDialog::refreshModels()
{
    const QSignalBlocker block(m_model);
    m_model->clear();
    for (const story::LanguageModel& m : m_writer.models()) {
        m_model->addItem(QStringLiteral("%1 (%2, needs ~%3)")
                             .arg(m.name, speech::sizeText(m.sizeBytes), speech::sizeText(m.memoryBytes)),
                         m.id);
        m_model->setItemData(m_model->count() - 1, tr("Licence: %1").arg(m.licence), Qt::ToolTipRole);
    }
    if (const auto chosen = m_writer.model())
        m_model->setCurrentIndex(std::max(0, m_model->findData(chosen->id)));
    refreshState();
}

void StoryWriterDialog::setMode(story::WriterMode mode)
{
    (mode == story::WriterMode::Script ? m_scriptMode : m_ideaMode)->setChecked(true);
    refreshState();
}

story::WriterMode StoryWriterDialog::mode() const
{
    return m_ideaMode->isChecked() ? story::WriterMode::Idea : story::WriterMode::Script;
}

void StoryWriterDialog::setIdea(const QString& idea) { m_idea->setPlainText(idea); }

void StoryWriterDialog::refreshState()
{
    const bool writing = isWriting();
    const bool idea = mode() == story::WriterMode::Idea;
    m_storyInfo->setVisible(!idea);
    m_idea->setVisible(idea);
    m_scriptMode->setEnabled(!writing);
    m_ideaMode->setEnabled(!writing);
    m_idea->setReadOnly(writing);
    m_model->setEnabled(!writing && m_model->count() > 0);
    m_write->setVisible(!writing);
    m_write->setEnabled(m_writer.unavailableReason().isEmpty());
    m_write->setText(m_output->toPlainText().trimmed().isEmpty() ? tr("Write") : tr("Write Again"));
    m_stop->setVisible(writing);
    m_output->setReadOnly(writing);
    m_use->setEnabled(!writing && !m_output->toPlainText().trimmed().isEmpty());
}

void StoryWriterDialog::setStatus(const QString& text)
{
    m_stageText = text;
    if (isWriting() && m_clock.isValid())
        m_status->setText(QStringLiteral("%1 · %2").arg(text, clockText(m_clock.elapsed())));
    else
        m_status->setText(text);
}

QString StoryWriterDialog::status() const { return m_status->text(); }

bool StoryWriterDialog::write()
{
    if (isWriting())
        return false;
    const story::WriterMode m = mode();
    const QString input = m == story::WriterMode::Script ? m_story : m_idea->toPlainText();
    if (const QString why = m_writer.unavailableReason(); !why.isEmpty()) {
        setStatus(why);
        return false;
    }
    if (const QString why = story::writerInputProblem(m, input); !why.isEmpty()) {
        setStatus(why);
        return false;
    }
    m_job = m_writer.makeJob(m, input, m_known);
    if (!m_job)
        return false;
    connect(m_job.get(), &story::StoryWriterJob::stageChanged, this, &StoryWriterDialog::onStage);
    connect(m_job.get(), &story::StoryWriterJob::textChanged, this, &StoryWriterDialog::onText);
    connect(m_job.get(), &story::StoryWriterJob::finished, this, &StoryWriterDialog::onFinished);
    m_output->clear();
    m_clock.start();
    m_tick->start();
    m_job->start();
    refreshState();
    return true;
}

void StoryWriterDialog::stop()
{
    if (m_job)
        m_job->cancel();
}

bool StoryWriterDialog::isWriting() const { return m_job != nullptr; }

void StoryWriterDialog::onStage(story::WriterStage stage, int percent)
{
    switch (stage) {
    case story::WriterStage::Starting:
        setStatus(tr("Starting…"));
        break;
    case story::WriterStage::Loading:
        setStatus(tr("Loading the model… %1 % (the first time can take a minute)").arg(percent));
        break;
    case story::WriterStage::Reading:
        setStatus(mode() == story::WriterMode::Script ? tr("Reading the story…") : tr("Thinking about the idea…"));
        break;
    case story::WriterStage::Writing:
        setStatus(tr("Writing…"));
        break;
    }
}

void StoryWriterDialog::onText(const QString& text)
{
    QScrollBar* bar = m_output->verticalScrollBar();
    const bool atEnd = bar->value() >= bar->maximum() - 4;
    {
        const QSignalBlocker block(m_output);
        m_output->setPlainText(text);
    }
    if (atEnd)
        bar->setValue(bar->maximum());
    setStatus(tr("Writing… %n word(s)", nullptr, wordCount(text)));
}

void StoryWriterDialog::onFinished(const Result<QString>& script)
{
    const qint64 ms = m_clock.elapsed();
    m_tick->stop();
    const bool cancelled = m_job->wasCancelled();
    const QString partial = story::cleanScript(m_job->text());
    const double speed = m_job->tokensPerSecond();
    m_job.release()->deleteLater(); // we are inside its signal
    {
        const QSignalBlocker block(m_output);
        m_output->setPlainText(script.ok() ? script.value() : partial);
    }
    if (script.ok())
        setStatus(tr("Done in %1 (%2 tokens/s). Check the script, then click Use This Script.")
                      .arg(clockText(ms))
                      .arg(speed, 0, 'f', 1));
    else if (cancelled)
        setStatus(partial.isEmpty() ? tr("Stopped.") : tr("Stopped. What was written so far is kept."));
    else
        setStatus(script.error());
    refreshState();
}

QString StoryWriterDialog::script() const { return story::cleanScript(m_output->toPlainText()); }

bool StoryWriterDialog::makeStoryboard() const { return m_makeBoard->isChecked(); }

void StoryWriterDialog::reject()
{
    if (m_job) {
        m_job->disconnect(this);
        m_job->cancel();
        m_job.reset();
        m_tick->stop();
    }
    QDialog::reject();
}

} // namespace cf::ui
