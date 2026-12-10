#include "ui/dialogs/NewProjectDialog.h"

#include "core/project/Project.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace cf::ui {

namespace {
struct Preset {
    const char* label;
    int width;
    int height;
};
constexpr Preset kPresets[] = {
    {"1280 × 720 (HD)", 1280, 720},
    {"1920 × 1080 (Full HD)", 1920, 1080},
    {"1080 × 1080 (Square)", 1080, 1080},
    {"1080 × 1920 (Vertical)", 1080, 1920},
};
} // namespace

NewProjectDialog::NewProjectDialog(Mode mode, const QString& defaultLocation, const VideoSettings& defaultVideo,
                                   const QString& defaultName, QWidget* parent)
    : QDialog(parent)
    , m_mode(mode)
{
    setWindowTitle(mode == Mode::Create ? tr("New Project") : tr("Save Project As"));
    setMinimumWidth(560);

    auto* layout = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    m_name = new QLineEdit(defaultName, this);
    m_name->setPlaceholderText(tr("e.g. Lost in the Jungle"));
    m_name->setMaxLength(100);
    form->addRow(tr("Project name"), m_name);

    auto* locationRow = new QHBoxLayout();
    m_location = new QLineEdit(QDir::toNativeSeparators(defaultLocation), this);
    auto* browse = new QPushButton(tr("Browse…"), this);
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(this, tr("Choose Location"), location());
        if (!dir.isEmpty())
            m_location->setText(QDir::toNativeSeparators(dir));
    });
    locationRow->addWidget(m_location, 1);
    locationRow->addWidget(browse);
    form->addRow(tr("Location"), locationRow);

    if (mode == Mode::Create) {
        m_preset = new QComboBox(this);
        for (const Preset& p : kPresets)
            m_preset->addItem(QString::fromUtf8(p.label), QSize(p.width, p.height));
        m_preset->addItem(tr("Custom"), QSize());
        form->addRow(tr("Video size"), m_preset);

        auto* sizeRow = new QHBoxLayout();
        m_width = new QSpinBox(this);
        m_width->setRange(kMinVideoDimension, kMaxVideoDimension);
        m_width->setSingleStep(2);
        m_width->setValue(defaultVideo.width);
        m_height = new QSpinBox(this);
        m_height->setRange(kMinVideoDimension, kMaxVideoDimension);
        m_height->setSingleStep(2);
        m_height->setValue(defaultVideo.height);
        m_fps = new QSpinBox(this);
        m_fps->setRange(kMinFps, kMaxFps);
        m_fps->setSuffix(tr(" fps"));
        m_fps->setValue(defaultVideo.fps);
        m_fps->setToolTip(tr("24 fps is the classic animation frame rate. 30 fps suits online video."));
        sizeRow->addWidget(m_width);
        sizeRow->addWidget(new QLabel(QStringLiteral("×"), this));
        sizeRow->addWidget(m_height);
        sizeRow->addSpacing(10);
        sizeRow->addWidget(m_fps);
        sizeRow->addStretch();
        form->addRow(QString(), sizeRow);

        int presetIndex = m_preset->count() - 1;
        for (int i = 0; i < m_preset->count(); ++i) {
            if (m_preset->itemData(i).toSize() == QSize(defaultVideo.width, defaultVideo.height))
                presetIndex = i;
        }
        m_preset->setCurrentIndex(presetIndex);
        connect(m_preset, &QComboBox::currentIndexChanged, this, &NewProjectDialog::applyPreset);
        auto syncPreset = [this] {
            const QSize size(m_width->value(), m_height->value());
            int match = m_preset->count() - 1;
            for (int i = 0; i < m_preset->count() - 1; ++i) {
                if (m_preset->itemData(i).toSize() == size)
                    match = i;
            }
            const QSignalBlocker block(m_preset);
            m_preset->setCurrentIndex(match);
        };
        connect(m_width, &QSpinBox::valueChanged, this, syncPreset);
        connect(m_height, &QSpinBox::valueChanged, this, syncPreset);

        m_description = new QPlainTextEdit(this);
        m_description->setPlaceholderText(tr("Optional: what is this cartoon about?"));
        m_description->setMaximumHeight(80);
        form->addRow(tr("Description"), m_description);
    }
    layout->addLayout(form);

    m_preview = new QLabel(this);
    m_preview->setObjectName(QStringLiteral("Muted"));
    m_preview->setWordWrap(true);
    layout->addWidget(m_preview);

    m_error = new QLabel(this);
    m_error->setObjectName(QStringLiteral("ErrorText"));
    m_error->setWordWrap(true);
    m_error->hide();
    layout->addWidget(m_error);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(mode == Mode::Create ? tr("Create Project") : tr("Save Copy"));
    buttons->button(QDialogButtonBox::Ok)->setProperty("accent", true);
    connect(buttons, &QDialogButtonBox::accepted, this, &NewProjectDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &NewProjectDialog::reject);
    layout->addWidget(buttons);

    connect(m_name, &QLineEdit::textChanged, this, &NewProjectDialog::updatePreview);
    connect(m_location, &QLineEdit::textChanged, this, &NewProjectDialog::updatePreview);
    updatePreview();
    m_name->setFocus();
    m_name->selectAll();
}

void NewProjectDialog::applyPreset()
{
    const QSize size = m_preset->currentData().toSize();
    if (!size.isValid())
        return;
    const QSignalBlocker bw(m_width);
    const QSignalBlocker bh(m_height);
    m_width->setValue(size.width());
    m_height->setValue(size.height());
}

QString NewProjectDialog::projectName() const { return m_name->text().trimmed(); }
QString NewProjectDialog::location() const { return QDir::fromNativeSeparators(m_location->text().trimmed()); }

VideoSettings NewProjectDialog::video() const
{
    if (!m_width)
        return {};
    return {m_width->value(), m_height->value(), m_fps->value()};
}

QString NewProjectDialog::description() const { return m_description ? m_description->toPlainText().trimmed() : QString(); }

QString NewProjectDialog::targetFolder() const
{
    const QString folder = Project::folderNameFor(projectName());
    if (folder.isEmpty() || location().isEmpty())
        return {};
    return QDir::cleanPath(QDir(location()).filePath(folder));
}

void NewProjectDialog::updatePreview()
{
    const QString target = targetFolder();
    if (target.isEmpty()) {
        m_preview->setText(tr("Enter a name and a location."));
        return;
    }
    const QDir dir(target);
    if (dir.exists() && !dir.isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden))
        m_preview->setText(tr("⚠ A folder with this name already exists: %1").arg(QDir::toNativeSeparators(target)));
    else
        m_preview->setText(tr("The project folder will be: %1").arg(QDir::toNativeSeparators(target)));
}

void NewProjectDialog::accept()
{
    QString error;
    if (projectName().isEmpty())
        error = tr("Please enter a project name.");
    else if (Project::folderNameFor(projectName()).isEmpty())
        error = tr("The project name must contain letters or numbers.");
    else if (location().isEmpty())
        error = tr("Please choose a location.");
    else if (m_mode == Mode::Create) {
        if (auto st = validateVideoSettings(video()); !st.ok())
            error = st.error();
    }

    if (!error.isEmpty()) {
        m_error->setText(error);
        m_error->show();
        return;
    }
    QDialog::accept();
}

} // namespace cf::ui
