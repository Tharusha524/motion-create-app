#include "ui/story/StoryWriterPanel.h"

#include "core/settings/AppSettings.h"
#include "core/speech/Speech.h"
#include "ui/Icons.h"
#include "ui/story/StoryWriterService.h"

#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace cf::ui {

namespace {

enum Column { Name, Size, Memory, Licence, ColumnCount };

} // namespace

StoryWriterPanel::StoryWriterPanel(StoryWriterService& writer, QWidget* parent)
    : QGroupBox(tr("AI story writer"), parent), m_writer(writer)
{
    setObjectName(QStringLiteral("StoryWriterPanel"));
    auto* l = new QVBoxLayout(this);

    auto* intro = new QLabel(tr("A language model can turn a story into a script for the Story Studio, or write a "
                                "new one from an idea (Story Studio → AI Writer…). It runs on this computer with "
                                "llama.cpp; your story never leaves it. Models need about 4–6 GB of free memory and "
                                "write a short story in about a minute."),
                             this);
    intro->setWordWrap(true);
    intro->setObjectName(QStringLiteral("Muted"));
    l->addWidget(intro);

    m_table = new QTableWidget(0, ColumnCount, this);
    m_table->setObjectName(QStringLiteral("StoryModelTable"));
    m_table->setHorizontalHeaderLabels({tr("Model"), tr("Size"), tr("Memory"), tr("Licence")});
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(Licence, QHeaderView::Stretch);
    m_table->verticalHeader()->hide();
    m_table->setSelectionMode(QAbstractItemView::NoSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setMinimumHeight(90);
    l->addWidget(m_table);

    auto* form = new QFormLayout;
    l->addLayout(form);
    m_model = new QComboBox(this);
    m_model->setObjectName(QStringLiteral("StoryModel"));
    connect(m_model, &QComboBox::currentIndexChanged, this,
            [this] { m_writer.settings().setStoryModel(m_model->currentData().toString()); });
    form->addRow(tr("Model"), m_model);

    auto* dirRow = new QHBoxLayout;
    m_dir = new QLineEdit(QDir::toNativeSeparators(m_writer.settings().storyModelsDirectory()), this);
    m_dir->setObjectName(QStringLiteral("StoryModelsDir"));
    m_dir->setToolTip(tr("GGUF language models, in this folder or in one sub-folder each."));
    connect(m_dir, &QLineEdit::editingFinished, this,
            [this] { m_writer.settings().setStoryModelsDirectory(m_dir->text()); });
    auto* browse = new QPushButton(tr("Browse…"), this);
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(this, tr("Story models folder"), m_dir->text());
        if (!dir.isEmpty()) {
            m_dir->setText(QDir::toNativeSeparators(dir));
            m_writer.settings().setStoryModelsDirectory(dir);
        }
    });
    auto* open = new QPushButton(loadIcon(QStringLiteral("folder")), tr("Open"), this);
    connect(open, &QPushButton::clicked, this, [this] {
        const QString dir = m_writer.settings().storyModelsDirectory();
        QDir().mkpath(dir);
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
    });
    auto* again = new QPushButton(tr("Look Again"), this);
    again->setObjectName(QStringLiteral("StoryModelsRefresh"));
    connect(again, &QPushButton::clicked, &m_writer, &StoryWriterService::refresh);
    dirRow->addWidget(m_dir, 1);
    dirRow->addWidget(browse);
    dirRow->addWidget(open);
    dirRow->addWidget(again);
    form->addRow(tr("Models"), dirRow);

    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("StoryWriterStatus"));
    m_status->setWordWrap(true);
    m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    l->addWidget(m_status);

    connect(&m_writer, &StoryWriterService::modelsChanged, this, &StoryWriterPanel::refresh);
    connect(&m_writer.settings(), &AppSettings::storyWriterSettingsChanged, this, &StoryWriterPanel::refresh);
    refresh();
}

void StoryWriterPanel::refresh()
{
    const QList<story::LanguageModel> models = m_writer.models();
    m_table->setRowCount(int(models.size()));
    for (int row = 0; row < models.size(); ++row) {
        const story::LanguageModel& m = models.at(row);
        auto set = [this, row](int column, const QString& text, const QString& tip = {}) {
            auto* item = new QTableWidgetItem(text);
            item->setToolTip(tip.isEmpty() ? text : tip);
            m_table->setItem(row, column, item);
        };
        set(Name, m.name, QDir::toNativeSeparators(m.file));
        set(Size, speech::sizeText(m.sizeBytes));
        set(Memory, QStringLiteral("~%1").arg(speech::sizeText(m.memoryBytes)));
        set(Licence, m.licence);
    }
    {
        const QSignalBlocker block(m_model);
        m_model->clear();
        for (const story::LanguageModel& m : models)
            m_model->addItem(m.name, m.id);
        if (const auto chosen = m_writer.model())
            m_model->setCurrentIndex(std::max(0, m_model->findData(chosen->id)));
        m_model->setEnabled(!models.isEmpty());
    }
    QStringList lines;
    lines << tr("%n model(s) found.", nullptr, int(models.size()));
    if (const QString why = m_writer.unavailableReason(); !why.isEmpty())
        lines << why;
    else
        lines << tr("Helper: %1").arg(QDir::toNativeSeparators(m_writer.helper()));
    m_status->setText(lines.join(QLatin1Char('\n')));
}

} // namespace cf::ui
