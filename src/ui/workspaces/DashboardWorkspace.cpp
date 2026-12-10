#include "ui/workspaces/DashboardWorkspace.h"

#include "core/Version.h"
#include "core/assets/AssetManager.h"
#include "core/project/Project.h"
#include "core/project/ProjectFormat.h"
#include "core/settings/AppSettings.h"
#include "ui/Icons.h"

#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QScrollArea>
#include <QUrl>
#include <QVBoxLayout>

namespace cf::ui {

namespace {

constexpr int kPathRole = Qt::UserRole + 1;

QFrame* makeCard(QWidget* parent)
{
    auto* card = new QFrame(parent);
    card->setObjectName(QStringLiteral("Card"));
    return card;
}

QLabel* makeLabel(const QString& text, const QString& objectName, QWidget* parent)
{
    auto* label = new QLabel(text, parent);
    label->setObjectName(objectName);
    label->setWordWrap(true);
    return label;
}

void revealInExplorer(const QString& path)
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

} // namespace

DashboardWorkspace::DashboardWorkspace(AppSettings& settings, QWidget* parent)
    : Workspace(QStringLiteral("dashboard"), tr("Dashboard"), loadIcon(QStringLiteral("dashboard")), parent)
    , m_settings(settings)
{
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto* content = new QWidget(scroll);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(40, 32, 40, 32);
    layout->setSpacing(18);

    auto* header = new QHBoxLayout();
    auto* logo = new QLabel(content);
    logo->setPixmap(loadIcon(QStringLiteral("app")).pixmap(56, 56));
    header->addWidget(logo);
    auto* titles = new QVBoxLayout();
    titles->addWidget(makeLabel(tr("Welcome to CartoonForge Studio"), QStringLiteral("Heading"), content));
    titles->addWidget(makeLabel(tr("Create 2D cartoons on your own computer. Version %1 · works offline.")
                                    .arg(app::version()),
                                QStringLiteral("Muted"), content));
    header->addLayout(titles, 1);
    layout->addLayout(header);

    layout->addWidget(buildActionsCard());

    auto* columns = new QHBoxLayout();
    columns->setSpacing(18);
    auto* left = new QVBoxLayout();
    m_projectCard = buildProjectCard();
    left->addWidget(m_projectCard);
    m_noProjectCard = makeCard(content);
    {
        auto* l = new QVBoxLayout(m_noProjectCard);
        l->setContentsMargins(20, 16, 20, 16);
        l->addWidget(makeLabel(tr("No project open"), QStringLiteral("SubHeading"), m_noProjectCard));
        l->addWidget(makeLabel(tr("Create a new project or open an existing one. Each project is a folder that "
                                  "holds its characters, scenes, audio and imported files."),
                               QStringLiteral("Muted"), m_noProjectCard));
    }
    left->addWidget(m_noProjectCard);
    left->addStretch();
    columns->addLayout(left, 1);
    columns->addWidget(buildRecentCard(), 1);
    layout->addLayout(columns);

    auto* statusCard = makeCard(content);
    {
        auto* l = new QVBoxLayout(statusCard);
        l->setContentsMargins(20, 16, 20, 16);
        l->addWidget(makeLabel(tr("About this early version"), QStringLiteral("SubHeading"), statusCard));
        l->addWidget(makeLabel(
            tr("This build contains the foundation: projects (create, open, save, save as, autosave and crash "
               "recovery), the asset library and settings. The Character, Scene, Animation, Story, Audio and "
               "Production studios are being built in later phases. Their pages in the sidebar describe what "
               "each one will do."),
            QStringLiteral("Muted"), statusCard));
    }
    layout->addWidget(statusCard);
    layout->addStretch();

    scroll->setWidget(content);
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(scroll);

    connect(&m_settings, &AppSettings::recentProjectsChanged, this, &DashboardWorkspace::refreshRecent);
    refreshRecent();
    refreshProjectCard();
}

QFrame* DashboardWorkspace::buildActionsCard()
{
    auto* card = makeCard(this);
    auto* l = new QHBoxLayout(card);
    l->setContentsMargins(20, 16, 20, 16);
    l->setSpacing(12);

    auto* newButton = new QPushButton(loadIcon(QStringLiteral("plus")), tr("New Project…"), card);
    newButton->setProperty("accent", true);
    newButton->setToolTip(tr("Create a new cartoon project (Ctrl+N)"));
    newButton->setObjectName(QStringLiteral("NewProjectButton"));
    connect(newButton, &QPushButton::clicked, this, &DashboardWorkspace::newProjectRequested);

    auto* openButton = new QPushButton(loadIcon(QStringLiteral("folder")), tr("Open Project…"), card);
    openButton->setToolTip(tr("Open an existing project (Ctrl+O)"));
    connect(openButton, &QPushButton::clicked, this, &DashboardWorkspace::openProjectRequested);

    l->addWidget(newButton);
    l->addWidget(openButton);
    l->addSpacing(12);
    auto* hint = makeLabel(QString(), QStringLiteral("Muted"), card);
    auto updateHint = [this, hint] {
        hint->setText(tr("New projects are saved in %1 by default. You can change this in Settings.")
                          .arg(QDir::toNativeSeparators(m_settings.defaultProjectsDirectory())));
    };
    updateHint();
    connect(&m_settings, &AppSettings::defaultsChanged, hint, updateHint);
    l->addWidget(hint, 1);
    return card;
}

QFrame* DashboardWorkspace::buildProjectCard()
{
    auto* card = makeCard(this);
    auto* l = new QVBoxLayout(card);
    l->setContentsMargins(20, 16, 20, 16);
    l->setSpacing(8);

    l->addWidget(makeLabel(tr("Current project"), QStringLiteral("Muted"), card));
    m_projectName = makeLabel(QString(), QStringLiteral("SubHeading"), card);
    l->addWidget(m_projectName);
    m_projectDetails = makeLabel(QString(), QString(), card);
    m_projectDetails->setTextFormat(Qt::RichText);
    m_projectDetails->setTextInteractionFlags(Qt::TextSelectableByMouse);
    l->addWidget(m_projectDetails);
    m_projectStatus = makeLabel(QString(), QStringLiteral("Muted"), card);
    l->addWidget(m_projectStatus);

    auto* buttons = new QHBoxLayout();
    auto* properties = new QPushButton(tr("Project Properties…"), card);
    connect(properties, &QPushButton::clicked, this, &DashboardWorkspace::projectPropertiesRequested);
    auto* assets = new QPushButton(loadIcon(QStringLiteral("assets")), tr("Asset Library"), card);
    connect(assets, &QPushButton::clicked, this, [this] { emit workspaceRequested(QStringLiteral("assets")); });
    auto* reveal = new QPushButton(loadIcon(QStringLiteral("folder")), tr("Show Folder"), card);
    reveal->setToolTip(tr("Open the project folder in File Explorer"));
    connect(reveal, &QPushButton::clicked, this, [this] {
        if (m_project)
            revealInExplorer(m_project->rootPath());
    });
    buttons->addWidget(properties);
    buttons->addWidget(assets);
    buttons->addWidget(reveal);
    buttons->addStretch();
    l->addLayout(buttons);
    return card;
}

QFrame* DashboardWorkspace::buildRecentCard()
{
    auto* card = makeCard(this);
    auto* l = new QVBoxLayout(card);
    l->setContentsMargins(20, 16, 20, 16);

    auto* header = new QHBoxLayout();
    header->addWidget(makeLabel(tr("Recent projects"), QStringLiteral("SubHeading"), card), 1);
    m_clearRecent = new QPushButton(tr("Clear List"), card);
    m_clearRecent->setToolTip(tr("Forget the recent projects list (project files are not deleted)"));
    connect(m_clearRecent, &QPushButton::clicked, &m_settings, &AppSettings::clearRecentProjects);
    header->addWidget(m_clearRecent);
    l->addLayout(header);

    m_recentList = new QListWidget(card);
    m_recentList->setObjectName(QStringLiteral("RecentProjectsList"));
    m_recentList->setMinimumHeight(220);
    m_recentList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_recentList->setTextElideMode(Qt::ElideMiddle);
    m_recentList->setIconSize(QSize(20, 20));
    m_recentList->setSpacing(2);
    m_recentList->setContextMenuPolicy(Qt::CustomContextMenu);
    m_recentList->setToolTip(tr("Double-click to open. Right-click for more options."));
    connect(m_recentList, &QListWidget::itemActivated, this, [this](QListWidgetItem* item) {
        emit openRecentRequested(item->data(kPathRole).toString());
    });
    connect(m_recentList, &QListWidget::customContextMenuRequested, this, &DashboardWorkspace::showRecentContextMenu);
    l->addWidget(m_recentList);

    m_recentEmpty = makeLabel(tr("Projects you create or open will appear here."), QStringLiteral("Muted"), card);
    l->addWidget(m_recentEmpty);
    return card;
}

void DashboardWorkspace::showRecentContextMenu(const QPoint& pos)
{
    QListWidgetItem* item = m_recentList->itemAt(pos);
    if (!item)
        return;
    const QString path = item->data(kPathRole).toString();
    const bool exists = QFileInfo(QDir(path).filePath(format::kManifestFile)).exists();

    QMenu menu(this);
    QAction* open = menu.addAction(tr("Open"));
    open->setEnabled(exists);
    QAction* reveal = menu.addAction(tr("Show Folder"));
    reveal->setEnabled(QFileInfo(path).isDir());
    menu.addSeparator();
    QAction* remove = menu.addAction(tr("Remove from List"));

    QAction* chosen = menu.exec(m_recentList->viewport()->mapToGlobal(pos));
    if (chosen == open)
        emit openRecentRequested(path);
    else if (chosen == reveal)
        revealInExplorer(path);
    else if (chosen == remove)
        m_settings.removeRecentProject(path);
}

void DashboardWorkspace::refreshRecent()
{
    m_recentList->clear();
    const QStringList recent = m_settings.recentProjects();
    for (const QString& path : recent) {
        const QString manifest = QDir(path).filePath(format::kManifestFile);
        const bool exists = QFileInfo::exists(manifest);
        const QString name = QFileInfo(path).fileName();

        auto* item = new QListWidgetItem(m_recentList);
        item->setData(kPathRole, path);
        item->setIcon(exists ? loadIcon(QStringLiteral("folder")) : loadIcon(QStringLiteral("warning")));
        if (exists) {
            item->setText(QStringLiteral("%1\n%2").arg(name, QDir::toNativeSeparators(path)));
            item->setToolTip(QDir::toNativeSeparators(path));
        } else {
            item->setText(tr("%1 (not found)\n%2").arg(name, QDir::toNativeSeparators(path)));
            item->setToolTip(tr("This project was moved or deleted. Right-click to remove it from the list."));
            item->setForeground(palette().color(QPalette::Disabled, QPalette::Text));
        }
    }
    m_recentList->setVisible(!recent.isEmpty());
    m_recentEmpty->setVisible(recent.isEmpty());
    m_clearRecent->setEnabled(!recent.isEmpty());
}

void DashboardWorkspace::setProject(Project* project)
{
    if (m_project)
        disconnect(m_project, nullptr, this, nullptr);
    m_project = project;
    if (m_project) {
        connect(m_project, &Project::metadataChanged, this, &DashboardWorkspace::refreshProjectCard);
        connect(m_project, &Project::dirtyChanged, this, &DashboardWorkspace::refreshProjectCard);
    }
    refreshProjectCard();
}

void DashboardWorkspace::activated()
{
    refreshRecent();
    refreshProjectCard();
}

void DashboardWorkspace::refreshProjectCard()
{
    const bool hasProject = m_project != nullptr;
    m_projectCard->setVisible(hasProject);
    m_noProjectCard->setVisible(!hasProject);
    if (!hasProject)
        return;

    const ProjectManifest& m = m_project->manifest();
    m_projectName->setText(m.name);

    const auto count = m_project->assets().count();
    const QString assetText = count.ok() ? QString::number(count.value()) : tr("unavailable");
    const QLocale locale;
    auto row = [](const QString& label, const QString& value) {
        return QStringLiteral("<tr><td style='padding-right:14px;color:gray'>%1</td><td>%2</td></tr>")
            .arg(label.toHtmlEscaped(), value.toHtmlEscaped());
    };
    QString html = QStringLiteral("<table>");
    html += row(tr("Location"), QDir::toNativeSeparators(m_project->rootPath()));
    html += row(tr("Video"), tr("%1 × %2 at %3 fps").arg(m.video.width).arg(m.video.height).arg(m.video.fps));
    html += row(tr("Assets"), assetText);
    html += row(tr("Created"), locale.toString(m.createdUtc.toLocalTime(), QLocale::ShortFormat));
    html += row(tr("Last saved"), locale.toString(m.modifiedUtc.toLocalTime(), QLocale::ShortFormat));
    if (!m.description.isEmpty())
        html += row(tr("Description"), m.description);
    html += QStringLiteral("</table>");
    m_projectDetails->setText(html);

    m_projectStatus->setText(m_project->isDirty() ? tr("● Unsaved changes (Ctrl+S to save)")
                                                  : tr("All changes saved"));
}

int DashboardWorkspace::recentCount() const { return m_recentList->count(); }

bool DashboardWorkspace::isProjectCardVisible() const { return !m_projectCard->isHidden(); }

} // namespace cf::ui
