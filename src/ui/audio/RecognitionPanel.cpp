#include "ui/audio/RecognitionPanel.h"

#include "core/settings/AppSettings.h"
#include "core/speech/Recognizer.h"
#include "core/speech/Speech.h"
#include "ui/Icons.h"
#include "ui/audio/VoiceService.h"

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

#include <functional>

namespace cf::ui {

namespace {

enum Column { Name, Language, Size, Memory, Licence, ColumnCount };

/// Folder row: a path box with Browse… and a second button.
QHBoxLayout* folderRow(QWidget* parent, QLineEdit* edit, const QString& title,
                       const std::function<void(const QString&)>& apply, QPushButton* extra)
{
    auto* row = new QHBoxLayout;
    QObject::connect(edit, &QLineEdit::editingFinished, parent, [edit, apply] { apply(edit->text()); });
    auto* browse = new QPushButton(QObject::tr("Browse…"), parent);
    QObject::connect(browse, &QPushButton::clicked, parent, [parent, edit, title, apply] {
        const QString dir = QFileDialog::getExistingDirectory(parent, title, edit->text());
        if (!dir.isEmpty()) {
            edit->setText(QDir::toNativeSeparators(dir));
            apply(dir);
        }
    });
    row->addWidget(edit, 1);
    row->addWidget(browse);
    row->addWidget(extra);
    return row;
}

} // namespace

RecognitionPanel::RecognitionPanel(VoiceService& voices, QWidget* parent)
    : QGroupBox(tr("Speech recognition"), parent), m_voices(voices)
{
    setObjectName(QStringLiteral("RecognitionPanel"));
    AppSettings& settings = m_voices.settings();
    auto* l = new QVBoxLayout(this);

    auto* intro = new QLabel(tr("Speech recognition writes down what is said in a sound clip (Audio Studio → "
                                "Transcribe), so recorded or imported lines get subtitles. It uses whisper.cpp "
                                "and runs on this computer; the sound never leaves it."),
                             this);
    intro->setWordWrap(true);
    intro->setObjectName(QStringLiteral("Muted"));
    l->addWidget(intro);

    m_table = new QTableWidget(0, ColumnCount, this);
    m_table->setObjectName(QStringLiteral("RecognitionTable"));
    m_table->setHorizontalHeaderLabels({tr("Model"), tr("Language"), tr("Size"), tr("Memory"), tr("Licence")});
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(Licence, QHeaderView::Stretch);
    m_table->verticalHeader()->hide();
    m_table->setSelectionMode(QAbstractItemView::NoSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setMinimumHeight(110);
    l->addWidget(m_table);

    auto* form = new QFormLayout;
    l->addLayout(form);

    m_model = new QComboBox(this);
    m_model->setObjectName(QStringLiteral("RecognitionModel"));
    m_model->setToolTip(tr("Bigger models hear better but are slower."));
    connect(m_model, &QComboBox::currentIndexChanged, this,
            [this] { m_voices.settings().setRecognitionModel(m_model->currentData().toString()); });
    form->addRow(tr("Model"), m_model);

    m_language = new QComboBox(this);
    m_language->setObjectName(QStringLiteral("RecognitionLanguage"));
    m_language->setToolTip(tr("The language that is spoken. Choosing it is faster and more accurate than "
                              "letting the model guess."));
    const QList<std::pair<QString, QString>> languages = {
        {QString(), tr("Detect")},     {QStringLiteral("en"), tr("English")}, {QStringLiteral("si"), tr("Sinhala")},
        {QStringLiteral("ta"), tr("Tamil")},  {QStringLiteral("hi"), tr("Hindi")},
        {QStringLiteral("es"), tr("Spanish")}, {QStringLiteral("fr"), tr("French")},
        {QStringLiteral("de"), tr("German")}, {QStringLiteral("ja"), tr("Japanese")},
        {QStringLiteral("zh"), tr("Chinese")}};
    for (const auto& [code, name] : languages)
        m_language->addItem(code.isEmpty() ? name : QStringLiteral("%1 (%2)").arg(name, code), code);
    const QString chosen = settings.recognitionLanguage();
    int index = m_language->findData(chosen);
    if (index < 0 && !chosen.isEmpty()) {
        m_language->addItem(chosen, chosen);
        index = m_language->count() - 1;
    }
    m_language->setCurrentIndex(std::max(0, index));
    connect(m_language, &QComboBox::currentIndexChanged, this,
            [this] { m_voices.settings().setRecognitionLanguage(m_language->currentData().toString()); });
    form->addRow(tr("Language"), m_language);

    m_modelsDir = new QLineEdit(QDir::toNativeSeparators(settings.recognitionModelsDirectory()), this);
    m_modelsDir->setObjectName(QStringLiteral("RecognitionModelsDir"));
    m_modelsDir->setToolTip(tr("Whisper models (ggml .bin files), or folders that each hold a model.bin."));
    auto* open = new QPushButton(loadIcon(QStringLiteral("folder")), tr("Open"), this);
    connect(open, &QPushButton::clicked, this, [this] {
        const QString dir = m_voices.settings().recognitionModelsDirectory();
        QDir().mkpath(dir);
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
    });
    form->addRow(tr("Models"),
                 folderRow(this, m_modelsDir, tr("Speech recognition models folder"),
                           [this](const QString& d) { m_voices.settings().setRecognitionModelsDirectory(d); }, open));

    m_runtimeDir = new QLineEdit(QDir::toNativeSeparators(settings.whisperDirectory()), this);
    m_runtimeDir->setObjectName(QStringLiteral("WhisperDir"));
    m_runtimeDir->setPlaceholderText(tr("Automatic (next to the application)"));
    m_runtimeDir->setToolTip(tr("The folder with whisper.dll and the ggml DLLs (whisper.cpp 1.9, MIT licence)."));
    auto* automatic = new QPushButton(tr("Automatic"), this);
    connect(automatic, &QPushButton::clicked, this, [this] {
        m_runtimeDir->clear();
        m_voices.settings().setWhisperDirectory(QString());
    });
    form->addRow(tr("whisper.cpp"),
                 folderRow(this, m_runtimeDir, tr("whisper.cpp folder"),
                           [this](const QString& d) { m_voices.settings().setWhisperDirectory(d); }, automatic));

    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("RecognitionStatus"));
    m_status->setWordWrap(true);
    m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    l->addWidget(m_status);

    connect(&m_voices, &VoiceService::voicesChanged, this, &RecognitionPanel::refresh);
    refresh();
}

void RecognitionPanel::refresh()
{
    const QList<speech::RecognitionModel> models = m_voices.recognitionModels();
    m_table->setRowCount(int(models.size()));
    for (int row = 0; row < models.size(); ++row) {
        const speech::RecognitionModel& m = models.at(row);
        auto set = [this, row](int column, const QString& text, const QString& tip = {}) {
            auto* item = new QTableWidgetItem(text);
            item->setToolTip(tip.isEmpty() ? text : tip);
            m_table->setItem(row, column, item);
        };
        set(Name, m.name, QDir::toNativeSeparators(m.file));
        set(Language, m.language.isEmpty() ? tr("Many") : m.language);
        set(Size, speech::sizeText(m.sizeBytes));
        set(Memory, QStringLiteral("~%1").arg(speech::sizeText(m.memoryBytes)));
        set(Licence, m.licence);
    }

    {
        const QSignalBlocker block(m_model);
        m_model->clear();
        for (const speech::RecognitionModel& m : models)
            m_model->addItem(m.name, m.id);
        m_model->setCurrentIndex(std::max(0, m_model->findData(m_voices.recognitionModel())));
        m_model->setEnabled(!models.isEmpty());
    }

    QStringList lines;
    lines << tr("%n model(s) found.", nullptr, int(models.size()));
    if (models.isEmpty())
        lines << tr("Put whisper models (for example ggml-small.bin) in the models folder.");
    const QString why = m_voices.recognitionUnavailable();
    if (models.isEmpty()) {
        // the hint above says it all
    } else if (!why.isEmpty())
        lines << why;
    else if (auto* whisper = dynamic_cast<speech::WhisperRecognizer*>(m_voices.recognizer()))
        lines << tr("whisper.cpp: %1").arg(QDir::toNativeSeparators(whisper->runtimeFile()));
    m_status->setText(lines.join(QLatin1Char('\n')));
}

} // namespace cf::ui
