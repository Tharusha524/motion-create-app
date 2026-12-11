#include "ui/audio/VoicesPanel.h"

#include "core/settings/AppSettings.h"
#include "core/speech/VitsVoices.h"
#include "ui/Icons.h"
#include "ui/audio/VoiceService.h"

#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace cf::ui {

namespace {

enum Column { Name, Language, Kind, Size, Memory, Licence, ColumnCount };

} // namespace

VoicesPanel::VoicesPanel(VoiceService& voices, QWidget* parent) : QGroupBox(tr("Voices"), parent), m_voices(voices)
{
    setObjectName(QStringLiteral("VoicesPanel"));
    auto* l = new QVBoxLayout(this);

    auto* intro = new QLabel(tr("Voices read dialogue aloud (Story Studio → Make Voices, Audio Studio → Speak). "
                                "They run on this computer; your text never leaves it. Check a voice's licence "
                                "before you publish videos made with it."),
                             this);
    intro->setWordWrap(true);
    intro->setObjectName(QStringLiteral("Muted"));
    l->addWidget(intro);

    m_table = new QTableWidget(0, ColumnCount, this);
    m_table->setObjectName(QStringLiteral("VoiceTable"));
    m_table->setHorizontalHeaderLabels({tr("Voice"), tr("Language"), tr("Kind"), tr("Size"), tr("Memory"),
                                        tr("Licence")});
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(Licence, QHeaderView::Stretch);
    m_table->verticalHeader()->hide();
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setMinimumHeight(170);
    l->addWidget(m_table);

    auto* form = new QFormLayout;
    l->addLayout(form);

    auto* tryRow = new QHBoxLayout;
    m_tryText = new QLineEdit(tr("Hello! This is how I sound."), this);
    m_tryText->setObjectName(QStringLiteral("VoiceTryText"));
    auto* listenButton = new QPushButton(loadIcon(QStringLiteral("audio")), tr("Listen"), this);
    listenButton->setObjectName(QStringLiteral("VoiceListen"));
    listenButton->setToolTip(tr("Say the text with the selected voice."));
    connect(listenButton, &QPushButton::clicked, this, [this] { listen(); });
    connect(m_tryText, &QLineEdit::returnPressed, this, [this] { listen(); });
    tryRow->addWidget(m_tryText, 1);
    tryRow->addWidget(listenButton);
    form->addRow(tr("Try a voice"), tryRow);

    m_default = new QComboBox(this);
    m_default->setObjectName(QStringLiteral("DefaultVoice"));
    m_default->setToolTip(tr("Used for the narrator and new lines. Characters get the other voices of the same "
                             "language in turn, unless you choose one in the Story Studio."));
    connect(m_default, &QComboBox::currentIndexChanged, this,
            [this] { m_voices.settings().setDefaultVoice(m_default->currentData().toString()); });
    form->addRow(tr("Default voice"), m_default);

    m_speed = new QDoubleSpinBox(this);
    m_speed->setObjectName(QStringLiteral("VoiceSpeed"));
    m_speed->setRange(50, 200);
    m_speed->setSingleStep(10);
    m_speed->setDecimals(0);
    m_speed->setSuffix(QStringLiteral(" %"));
    m_speed->setValue(m_voices.settings().voiceSpeed() * 100);
    connect(m_speed, &QDoubleSpinBox::valueChanged, this,
            [this](double v) { m_voices.settings().setVoiceSpeed(v / 100.0); });
    form->addRow(tr("Speaking speed"), m_speed);

    // Voice models
    auto* modelsRow = new QHBoxLayout;
    m_modelsDir = new QLineEdit(QDir::toNativeSeparators(m_voices.settings().voiceModelsDirectory()), this);
    m_modelsDir->setObjectName(QStringLiteral("VoiceModelsDir"));
    m_modelsDir->setToolTip(tr("Each voice model is a folder with model.onnx and voice.json."));
    connect(m_modelsDir, &QLineEdit::editingFinished, this,
            [this] { m_voices.settings().setVoiceModelsDirectory(m_modelsDir->text()); });
    auto* browse = new QPushButton(tr("Browse…"), this);
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(this, tr("Voice models folder"), m_modelsDir->text());
        if (!dir.isEmpty()) {
            m_modelsDir->setText(QDir::toNativeSeparators(dir));
            m_voices.settings().setVoiceModelsDirectory(dir);
        }
    });
    auto* open = new QPushButton(loadIcon(QStringLiteral("folder")), tr("Open"), this);
    open->setToolTip(tr("Open the folder to add or remove voice models."));
    connect(open, &QPushButton::clicked, this, [this] {
        const QString dir = m_voices.settings().voiceModelsDirectory();
        QDir().mkpath(dir);
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
    });
    modelsRow->addWidget(m_modelsDir, 1);
    modelsRow->addWidget(browse);
    modelsRow->addWidget(open);
    form->addRow(tr("Voice models"), modelsRow);

    auto* runtimeRow = new QHBoxLayout;
    m_runtime = new QLineEdit(QDir::toNativeSeparators(m_voices.settings().onnxRuntimePath()), this);
    m_runtime->setObjectName(QStringLiteral("OnnxRuntimePath"));
    m_runtime->setPlaceholderText(tr("Automatic (next to the application)"));
    m_runtime->setToolTip(tr("Voice models run with ONNX Runtime (onnxruntime.dll, MIT licence)."));
    connect(m_runtime, &QLineEdit::editingFinished, this,
            [this] { m_voices.settings().setOnnxRuntimePath(m_runtime->text()); });
    auto* runtimeBrowse = new QPushButton(tr("Browse…"), this);
    connect(runtimeBrowse, &QPushButton::clicked, this, [this] {
        const QString file = QFileDialog::getOpenFileName(this, tr("Find onnxruntime.dll"), m_runtime->text(),
                                                          tr("ONNX Runtime (onnxruntime.dll)"));
        if (!file.isEmpty()) {
            m_runtime->setText(QDir::toNativeSeparators(file));
            m_voices.settings().setOnnxRuntimePath(file);
        }
    });
    auto* runtimeAuto = new QPushButton(tr("Automatic"), this);
    connect(runtimeAuto, &QPushButton::clicked, this, [this] {
        m_runtime->clear();
        m_voices.settings().setOnnxRuntimePath(QString());
    });
    runtimeRow->addWidget(m_runtime, 1);
    runtimeRow->addWidget(runtimeBrowse);
    runtimeRow->addWidget(runtimeAuto);
    form->addRow(tr("ONNX Runtime"), runtimeRow);

    auto* statusRow = new QHBoxLayout;
    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("VoiceStatus"));
    m_status->setWordWrap(true);
    m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto* again = new QPushButton(tr("Look Again"), this);
    again->setObjectName(QStringLiteral("VoiceRefresh"));
    again->setToolTip(tr("Look for new voices (after installing Windows voices or adding a model folder)."));
    connect(again, &QPushButton::clicked, &m_voices, &VoiceService::refresh);
    statusRow->addWidget(m_status, 1);
    statusRow->addWidget(again);
    l->addLayout(statusRow);

    connect(&m_voices, &VoiceService::voicesChanged, this, &VoicesPanel::refresh);
    refresh();
}

void VoicesPanel::refresh()
{
    const QList<speech::Voice> voices = m_voices.voices();
    const QString selected = m_table->currentRow() >= 0 && m_table->item(m_table->currentRow(), Name)
                                 ? m_table->item(m_table->currentRow(), Name)->data(Qt::UserRole).toString()
                                 : QString();
    m_table->setRowCount(int(voices.size()));
    for (int row = 0; row < voices.size(); ++row) {
        const speech::Voice& v = voices.at(row);
        auto set = [this, row](int column, const QString& text, const QString& tip = {}) {
            auto* item = new QTableWidgetItem(text);
            item->setToolTip(tip.isEmpty() ? text : tip);
            m_table->setItem(row, column, item);
            return item;
        };
        set(Name, v.gender.isEmpty() ? v.name : QStringLiteral("%1 · %2").arg(v.name, v.gender), v.location)
            ->setData(Qt::UserRole, v.id);
        set(Language, v.language);
        set(Kind, v.engineName + (v.version.isEmpty() ? QString() : QStringLiteral(" %1").arg(v.version)));
        set(Size, speech::sizeText(v.sizeBytes));
        set(Memory, QStringLiteral("~%1").arg(speech::sizeText(std::max<qint64>(1, v.memoryBytes))));
        set(Licence, v.licence);
        if (v.id == selected)
            m_table->selectRow(row);
    }
    fillVoiceCombo(m_default, voices, m_voices.defaultVoice());
    m_default->setEnabled(!voices.isEmpty());
    refreshStatus();
}

void VoicesPanel::refreshStatus()
{
    QStringList lines;
    const QList<speech::Voice> voices = m_voices.voices();
    int models = 0;
    for (const speech::Voice& v : voices)
        models += v.engine == QLatin1String("vits") ? 1 : 0;
    lines << tr("%n voice(s) installed, %1 of them voice models.", nullptr, int(voices.size())).arg(models);
    if (auto* vits = dynamic_cast<speech::VitsVoices*>(m_voices.registry().engine(QStringLiteral("vits")))) {
        const QString dll = vits->runtimeFile();
        if (models > 0)
            lines << (dll.isEmpty() ? tr("ONNX Runtime was not found, so the voice models cannot speak yet.")
                                    : tr("ONNX Runtime: %1").arg(QDir::toNativeSeparators(dll)));
    }
    if (voices.isEmpty())
        lines << tr("Add Windows voices in Windows Settings → Time & language → Speech.");
    m_status->setText(lines.join(QLatin1Char('\n')));
}

bool VoicesPanel::listen()
{
    QString id = m_voices.defaultVoice();
    if (const int row = m_table->currentRow(); row >= 0 && m_table->item(row, Name))
        id = m_table->item(row, Name)->data(Qt::UserRole).toString();
    if (id.isEmpty())
        return false;
    if (auto st = m_voices.preview(id, m_tryText->text()); !st.ok()) {
        m_status->setText(st.error());
        return false;
    }
    refreshStatus();
    return true;
}

} // namespace cf::ui
