#include "ui/dialogs/ProjectPropertiesDialog.h"

#include "core/project/Project.h"

#include <QDialogButtonBox>
#include <QDir>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace cf::ui {

ProjectPropertiesDialog::ProjectPropertiesDialog(Project& project, QWidget* parent)
    : QDialog(parent)
    , m_project(project)
{
    setWindowTitle(tr("Project Properties"));
    setMinimumWidth(520);
    const ProjectManifest& m = project.manifest();

    auto* layout = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    m_name = new QLineEdit(m.name, this);
    m_name->setMaxLength(100);
    form->addRow(tr("Name"), m_name);

    auto* folder = new QLabel(QDir::toNativeSeparators(project.rootPath()), this);
    folder->setObjectName(QStringLiteral("Muted"));
    folder->setTextInteractionFlags(Qt::TextSelectableByMouse);
    folder->setToolTip(tr("Renaming a project does not rename its folder. Use Save As to create a copy in a new "
                          "folder."));
    form->addRow(tr("Folder"), folder);

    m_description = new QPlainTextEdit(m.description, this);
    m_description->setMaximumHeight(90);
    form->addRow(tr("Description"), m_description);

    auto* sizeRow = new QHBoxLayout();
    m_width = new QSpinBox(this);
    m_width->setRange(kMinVideoDimension, kMaxVideoDimension);
    m_width->setSingleStep(2);
    m_width->setValue(m.video.width);
    m_height = new QSpinBox(this);
    m_height->setRange(kMinVideoDimension, kMaxVideoDimension);
    m_height->setSingleStep(2);
    m_height->setValue(m.video.height);
    m_fps = new QSpinBox(this);
    m_fps->setRange(kMinFps, kMaxFps);
    m_fps->setSuffix(tr(" fps"));
    m_fps->setValue(m.video.fps);
    sizeRow->addWidget(m_width);
    sizeRow->addWidget(new QLabel(QStringLiteral("×"), this));
    sizeRow->addWidget(m_height);
    sizeRow->addSpacing(10);
    sizeRow->addWidget(m_fps);
    sizeRow->addStretch();
    form->addRow(tr("Video"), sizeRow);
    layout->addLayout(form);

    m_error = new QLabel(this);
    m_error->setObjectName(QStringLiteral("ErrorText"));
    m_error->setWordWrap(true);
    m_error->hide();
    layout->addWidget(m_error);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setProperty("accent", true);
    connect(buttons, &QDialogButtonBox::accepted, this, &ProjectPropertiesDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &ProjectPropertiesDialog::reject);
    layout->addWidget(buttons);
}

void ProjectPropertiesDialog::accept()
{
    if (m_name->text().trimmed().isEmpty()) {
        m_error->setText(tr("The project name cannot be empty."));
        m_error->show();
        return;
    }
    ProjectMetadata metadata = m_project.metadata(); // keeps fields this dialog does not show
    metadata.name = m_name->text();
    metadata.description = m_description->toPlainText().trimmed();
    metadata.video = VideoSettings{m_width->value(), m_height->value(), m_fps->value()};
    if (auto st = m_project.setMetadata(metadata, tr("Edit project properties")); !st.ok()) {
        m_error->setText(st.error());
        m_error->show();
        return;
    }
    QDialog::accept();
}

} // namespace cf::ui
