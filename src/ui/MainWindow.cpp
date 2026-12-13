#include "ui/MainWindow.h"

#include "ui/tour/BuildTour.h"

#include "core/Version.h"
#include "core/audio/AudioCache.h"
#include "core/render/Ffmpeg.h"
#include "core/project/Project.h"
#include "core/project/ProjectManager.h"
#include "core/settings/AppSettings.h"
#include "core/system/MemoryMonitor.h"
#include "core/util/FileUtils.h"
#include "core/util/Logging.h"
#include "ui/Icons.h"
#include "ui/audio/VoiceService.h"
#include "ui/story/StoryWriterService.h"
#include "ui/dialogs/NewProjectDialog.h"
#include "ui/dialogs/ProjectPropertiesDialog.h"
#include "ui/theme/ThemeManager.h"
#include "ui/workspaces/AnimationStudioWorkspace.h"
#include "ui/workspaces/AudioStudioWorkspace.h"
#include "ui/workspaces/AssetLibraryWorkspace.h"
#include "ui/workspaces/CharacterStudioWorkspace.h"
#include "ui/workspaces/DashboardWorkspace.h"
#include "ui/workspaces/ProductionStudioWorkspace.h"
#include "ui/workspaces/StoryStudioWorkspace.h"
#include "ui/workspaces/SceneStudioWorkspace.h"
#include "ui/workspaces/SettingsWorkspace.h"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QDir>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTimer>
#include <QUndoGroup>
#include <QUndoStack>

namespace cf::ui {

namespace {
constexpr int kWorkspaceIdRole = Qt::UserRole + 1;
}

MainWindow::MainWindow(ProjectManager& projects, AppSettings& settings, ThemeManager& theme, QWidget* parent)
    : QMainWindow(parent)
    , m_projects(projects)
    , m_settings(settings)
    , m_theme(theme)
{
    setObjectName(QStringLiteral("MainWindow"));
    setWindowIcon(loadIcon(QStringLiteral("app")));
    setMinimumSize(1000, 640);
    resize(1360, 840);

    m_stack = new QStackedWidget(this);
    setCentralWidget(m_stack);
    m_undoGroup = new QUndoGroup(this);

    buildWorkspaces();
    buildNavigation();
    buildMenus();
    buildStatusBar();

    connect(&m_projects, &ProjectManager::projectAboutToClose, this, [this] {
        for (Workspace* w : std::as_const(m_workspaces))
            w->setProject(nullptr);
    });
    connect(&m_projects, &ProjectManager::currentProjectChanged, this, &MainWindow::onCurrentProjectChanged);
    connect(&m_projects.autosave(), &AutosaveService::autosaved, this, [this](const QDateTime& utc) {
        m_autosaveLabel->setText(tr("Autosaved %1").arg(QLocale().toString(utc.toLocalTime().time(), QLocale::ShortFormat)));
    });
    connect(&m_projects.autosave(), &AutosaveService::autosaveFailed, this, [this](const QString& error) {
        m_autosaveLabel->setText(tr("Autosave failed"));
        m_autosaveLabel->setToolTip(error);
        showStatus(tr("Autosave failed: %1").arg(error), 10000);
    });
    connect(&m_settings, &AppSettings::themeChanged, &m_theme, &ThemeManager::apply);
    connect(&m_settings, &AppSettings::interfaceLevelChanged, this, &MainWindow::applyInterfaceLevel);
    connect(&m_settings, &AppSettings::ffmpegPathChanged, this, [this] {
        if (Project* p = m_projects.current())
            p->sounds().setFfmpegPath(ffmpeg::find(m_settings.ffmpegPath()));
    });

    if (!restoreGeometry(m_settings.windowGeometry()))
        resize(1360, 840);
    restoreState(m_settings.windowState());

    onCurrentProjectChanged(m_projects.current());
    applyInterfaceLevel();
    showWorkspace(QStringLiteral("dashboard"));
}

MainWindow::~MainWindow() = default;

// --------------------------------------------------------------------------
// Construction
// --------------------------------------------------------------------------

void MainWindow::buildWorkspaces()
{
    m_voices = VoiceService::createDefault(m_settings);
    m_writer = std::make_unique<StoryWriterService>(m_settings);
    m_dashboard = new DashboardWorkspace(m_settings, m_stack);
    connect(m_dashboard, &DashboardWorkspace::newProjectRequested, this, &MainWindow::newProject);
    connect(m_dashboard, &DashboardWorkspace::openProjectRequested, this, &MainWindow::openProject);
    connect(m_dashboard, &DashboardWorkspace::openRecentRequested, this, [this](const QString& path) {
        openProjectInteractive(path);
    });
    connect(m_dashboard, &DashboardWorkspace::projectPropertiesRequested, this, &MainWindow::showProjectProperties);
    connect(m_dashboard, &DashboardWorkspace::workspaceRequested, this, &MainWindow::showWorkspace);
    addWorkspace(m_dashboard);

    m_characters = new CharacterStudioWorkspace(m_stack);
    m_characters->setSettings(&m_settings);
    connect(m_characters, &CharacterStudioWorkspace::statusMessage, this,
            [this](const QString& text) { showStatus(text); });
    addWorkspace(m_characters);
    m_scenes = new SceneStudioWorkspace(m_stack);
    connect(m_scenes, &SceneStudioWorkspace::statusMessage, this, [this](const QString& text) { showStatus(text); });
    addWorkspace(m_scenes);
    m_animation = new AnimationStudioWorkspace(m_stack);
    connect(m_animation, &AnimationStudioWorkspace::statusMessage, this,
            [this](const QString& text) { showStatus(text); });
    addWorkspace(m_animation);
    m_story = new StoryStudioWorkspace(m_stack);
    m_story->setVoices(m_voices.get());
    m_story->setStoryWriter(m_writer.get());
    m_story->setSettings(&m_settings);
    connect(m_story, &StoryStudioWorkspace::statusMessage, this, [this](const QString& text) { showStatus(text); });
    connect(m_story, &StoryStudioWorkspace::openSceneRequested, this, [this](const QString& sceneId) {
        m_animation->selectScene(sceneId);
        showWorkspace(QStringLiteral("animation"));
    });
    m_story->setShowBuildTour(m_settings.showBuildTour());
    connect(m_story, &StoryStudioWorkspace::showBuildTourChanged, this,
            [this](bool show) { m_settings.setShowBuildTour(show); });
    connect(m_story, &StoryStudioWorkspace::buildTourRequested, this,
            [this](const QStringList& sceneIds, const QStringList& newCharacterIds) {
        BuildTourParts parts;
        parts.window = this;
        parts.nav = m_nav;
        parts.showWorkspace = [this](const QString& id) { showWorkspace(id); };
        parts.story = m_story;
        parts.characters = m_characters;
        parts.scenes = m_scenes;
        parts.animation = m_animation;
        parts.audio = m_audio;
        parts.project = m_projects.current();
        startBuildTour(parts, sceneIds, newCharacterIds);
    });
    addWorkspace(m_story);
    m_audio = new AudioStudioWorkspace(m_stack);
    m_audio->setVoices(m_voices.get());
    connect(m_audio, &AudioStudioWorkspace::statusMessage, this, [this](const QString& text) { showStatus(text); });
    addWorkspace(m_audio);
    m_production = new ProductionStudioWorkspace(m_settings, m_stack);
    connect(m_production, &ProductionStudioWorkspace::statusMessage, this,
            [this](const QString& text) { showStatus(text); });
    addWorkspace(m_production);

    m_assets = new AssetLibraryWorkspace(m_settings, m_stack);
    connect(m_assets, &AssetLibraryWorkspace::statusMessage, this, [this](const QString& text) { showStatus(text); });
    addWorkspace(m_assets);

    addWorkspace(new SettingsWorkspace(m_settings, m_voices.get(), m_stack, m_writer.get()));
}

void MainWindow::addWorkspace(Workspace* workspace)
{
    m_workspaces << workspace;
    m_stack->addWidget(workspace);
}

void MainWindow::buildNavigation()
{
    auto* dock = new QDockWidget(tr("Workspaces"), this);
    dock->setObjectName(QStringLiteral("NavigationDock"));
    dock->setFeatures(QDockWidget::DockWidgetMovable);
    dock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);

    m_nav = new QListWidget(dock);
    m_nav->setObjectName(QStringLiteral("NavigationList"));
    m_nav->setIconSize(QSize(22, 22));
    m_nav->setMinimumWidth(200);
    m_nav->setMaximumWidth(260);
    int index = 1;
    for (Workspace* w : std::as_const(m_workspaces)) {
        auto* item = new QListWidgetItem(w->icon(), w->title(), m_nav);
        item->setData(kWorkspaceIdRole, w->id());
        item->setToolTip(tr("%1 (Ctrl+%2)").arg(w->title()).arg(index++));
    }
    connect(m_nav, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0 || row >= m_workspaces.size())
            return;
        m_stack->setCurrentIndex(row);
        m_workspaces.at(row)->activated();
    });

    dock->setWidget(m_nav);
    addDockWidget(Qt::LeftDockWidgetArea, dock);
}

void MainWindow::buildMenus()
{
    QMenu* file = menuBar()->addMenu(tr("&File"));
    QAction* newAction = file->addAction(loadIcon(QStringLiteral("plus")), tr("&New Project…"), this, &MainWindow::newProject);
    newAction->setShortcut(QKeySequence::New);
    QAction* openAction = file->addAction(loadIcon(QStringLiteral("folder")), tr("&Open Project…"), this, &MainWindow::openProject);
    openAction->setShortcut(QKeySequence::Open);
    file->addSeparator();
    m_saveAction = file->addAction(tr("&Save"), this, &MainWindow::save);
    m_saveAction->setShortcut(QKeySequence::Save);
    m_saveAsAction = file->addAction(tr("Save &As…"), this, &MainWindow::saveAs);
    m_saveAsAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S));
    m_saveAsAction->setToolTip(tr("Save a copy of the project in a new folder and continue working on the copy"));
    file->addSeparator();
    m_propertiesAction = file->addAction(tr("Project &Properties…"), this, &MainWindow::showProjectProperties);
    m_closeAction = file->addAction(tr("&Close Project"), this, &MainWindow::closeProject);
    m_closeAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_W));
    file->addSeparator();
    QAction* quit = file->addAction(tr("E&xit"), this, &QWidget::close);
    quit->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Q));

    QMenu* edit = menuBar()->addMenu(tr("&Edit"));
    QAction* undo = m_undoGroup->createUndoAction(this, tr("&Undo"));
    undo->setShortcut(QKeySequence::Undo);
    undo->setObjectName(QStringLiteral("UndoAction"));
    QAction* redo = m_undoGroup->createRedoAction(this, tr("&Redo"));
    redo->setShortcuts({QKeySequence::Redo, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z)});
    redo->setObjectName(QStringLiteral("RedoAction"));
    edit->addAction(undo);
    edit->addAction(redo);

    QMenu* view = menuBar()->addMenu(tr("&View"));
    int index = 1;
    for (Workspace* w : std::as_const(m_workspaces)) {
        QAction* a = view->addAction(w->icon(), w->title());
        if (index <= 9)
            a->setShortcut(QKeySequence(Qt::CTRL | static_cast<Qt::Key>(Qt::Key_0 + index)));
        const QString id = w->id();
        connect(a, &QAction::triggered, this, [this, id] { showWorkspace(id); });
        ++index;
    }
    view->addSeparator();
    QAction* fullScreen = view->addAction(tr("&Full Screen"));
    fullScreen->setShortcut(QKeySequence::FullScreen);
    fullScreen->setCheckable(true);
    connect(fullScreen, &QAction::toggled, this, [this](bool on) { on ? showFullScreen() : showNormal(); });

    QMenu* help = menuBar()->addMenu(tr("&Help"));
    QAction* shortcuts = help->addAction(tr("&Keyboard Shortcuts"), this, &MainWindow::showShortcuts);
    shortcuts->setShortcut(QKeySequence::HelpContents);
    help->addSeparator();
    help->addAction(tr("&About CartoonForge Studio"), this, &MainWindow::showAbout);
    help->addAction(tr("About &Qt"), qApp, &QApplication::aboutQt);
}

void MainWindow::buildStatusBar()
{
    m_projectLabel = new QLabel(this);
    m_autosaveLabel = new QLabel(this);
    m_memoryLabel = new QLabel(this);
    m_memoryLabel->setToolTip(tr("Memory used by CartoonForge Studio (shown in Advanced mode)"));
    statusBar()->addPermanentWidget(m_projectLabel);
    statusBar()->addPermanentWidget(m_autosaveLabel);
    statusBar()->addPermanentWidget(m_memoryLabel);

    m_memoryTimer = new QTimer(this);
    m_memoryTimer->setInterval(2000);
    connect(m_memoryTimer, &QTimer::timeout, this, &MainWindow::updateMemoryLabel);
}

// --------------------------------------------------------------------------
// Workspaces
// --------------------------------------------------------------------------

QStringList MainWindow::workspaceIds() const
{
    QStringList ids;
    for (const Workspace* w : m_workspaces)
        ids << w->id();
    return ids;
}

QString MainWindow::currentWorkspaceId() const
{
    const int row = m_stack->currentIndex();
    return row >= 0 && row < m_workspaces.size() ? m_workspaces.at(row)->id() : QString();
}

Workspace* MainWindow::workspace(const QString& id) const
{
    for (Workspace* w : m_workspaces) {
        if (w->id() == id)
            return w;
    }
    return nullptr;
}

void MainWindow::showWorkspace(const QString& id)
{
    for (int i = 0; i < m_workspaces.size(); ++i) {
        if (m_workspaces.at(i)->id() == id) {
            if (m_nav->currentRow() == i) {
                m_workspaces.at(i)->activated();
            } else {
                m_nav->setCurrentRow(i); // triggers activation
            }
            return;
        }
    }
    qCWarning(lcUi) << "Unknown workspace" << id;
}

// --------------------------------------------------------------------------
// Project flows
// --------------------------------------------------------------------------

void MainWindow::newProject()
{
    if (!maybeSave())
        return;
    NewProjectDialog dialog(NewProjectDialog::Mode::Create, m_settings.defaultProjectsDirectory(),
                            m_settings.defaultVideoSettings(), tr("My Cartoon"), this);
    if (dialog.exec() != QDialog::Accepted)
        return;

    if (auto st = m_projects.createProject(dialog.location(), dialog.projectName(), dialog.video(),
                                           dialog.description());
        !st.ok()) {
        showError(tr("New Project"), st.error());
        return;
    }
    showStatus(tr("Created project \"%1\"").arg(dialog.projectName()));
    showWorkspace(QStringLiteral("dashboard"));
}

void MainWindow::openProject()
{
    if (!maybeSave())
        return;
    const QString file = QFileDialog::getOpenFileName(this, tr("Open Project"), m_settings.defaultProjectsDirectory(),
                                                      tr("CartoonForge project (project.json)"));
    if (!file.isEmpty())
        openProjectInteractive(file);
}

bool MainWindow::openProjectInteractive(const QString& path)
{
    if (m_projects.current() && !maybeSave())
        return false;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const Status st = m_projects.openProject(path);
    QApplication::restoreOverrideCursor();
    if (!st.ok()) {
        showError(tr("Open Project"), st.error());
        return false;
    }
    showOpenWarnings(m_projects.current());
    offerRecovery(m_projects.current());
    showStatus(tr("Opened \"%1\"").arg(m_projects.current()->name()));
    return true;
}

void MainWindow::offerRecovery(Project* project)
{
    if (!project || !project->hasRecoverableAutosave())
        return;
    const auto when = project->autosaveTimestampUtc();
    const QString time = when ? QLocale().toString(when->toLocalTime(), QLocale::ShortFormat) : tr("an unknown time");

    QMessageBox box(QMessageBox::Question, tr("Recover Unsaved Changes"),
                    tr("\"%1\" has unsaved changes from %2 that were not saved, probably because the application "
                       "closed unexpectedly.")
                        .arg(project->name(), time),
                    QMessageBox::NoButton, this);
    box.setInformativeText(tr("Do you want to recover them?"));
    QPushButton* recover = box.addButton(tr("Recover"), QMessageBox::AcceptRole);
    box.addButton(tr("Discard"), QMessageBox::DestructiveRole);
    box.setDefaultButton(recover);
    box.exec();

    if (box.clickedButton() == recover) {
        if (auto st = project->recoverFromAutosave(); !st.ok())
            showError(tr("Recover Unsaved Changes"), st.error());
        else
            showStatus(tr("Recovered unsaved changes. Save the project to keep them."), 10000);
    } else {
        project->discardAutosave();
    }
}

void MainWindow::showOpenWarnings(Project* project)
{
    if (!project || project->openWarnings().isEmpty())
        return;
    QMessageBox box(QMessageBox::Warning, tr("Some Project Files Were Skipped"),
                    tr("\"%1\" was opened, but some files could not be loaded. They were left unchanged in the "
                       "project folder.")
                        .arg(project->name()),
                    QMessageBox::Ok, this);
    box.setDetailedText(project->openWarnings().join(QStringLiteral("\n\n")));
    box.exec();
}

bool MainWindow::save()
{
    if (!m_projects.current())
        return false;
    if (auto st = m_projects.save(); !st.ok()) {
        showError(tr("Save Project"), st.error());
        return false;
    }
    m_autosaveLabel->clear();
    showStatus(tr("Saved \"%1\"").arg(m_projects.current()->name()));
    return true;
}

bool MainWindow::saveAs()
{
    Project* project = m_projects.current();
    if (!project)
        return false;
    NewProjectDialog dialog(NewProjectDialog::Mode::SaveAs, QFileInfo(project->rootPath()).absolutePath(), {},
                            tr("%1 copy").arg(project->name()), this);
    if (dialog.exec() != QDialog::Accepted)
        return false;

    QApplication::setOverrideCursor(Qt::WaitCursor);
    const Status st = m_projects.saveAs(dialog.location(), dialog.projectName());
    QApplication::restoreOverrideCursor();
    if (!st.ok()) {
        showError(tr("Save Project As"), st.error());
        return false;
    }
    showStatus(tr("Saved a copy as \"%1\". You are now working on the copy.").arg(dialog.projectName()), 8000);
    return true;
}

void MainWindow::closeProject()
{
    if (!m_projects.current() || !maybeSave())
        return;
    m_projects.closeProject();
    showWorkspace(QStringLiteral("dashboard"));
}

void MainWindow::showProjectProperties()
{
    if (Project* project = m_projects.current()) {
        ProjectPropertiesDialog dialog(*project, this);
        dialog.exec();
    }
}

bool MainWindow::maybeSave()
{
    Project* project = m_projects.current();
    if (!project || !project->isDirty())
        return true;
    const auto answer = QMessageBox::warning(this, tr("Unsaved Changes"),
                                             tr("Save changes to \"%1\" before closing it?").arg(project->name()),
                                             QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
                                             QMessageBox::Save);
    if (answer == QMessageBox::Cancel)
        return false;
    if (answer == QMessageBox::Save)
        return save();
    return true;
}

void MainWindow::onCurrentProjectChanged(Project* project)
{
    if (m_connectedProject)
        disconnect(m_connectedProject, nullptr, this, nullptr);
    m_connectedProject = project;
    for (QUndoStack* stack : m_undoGroup->stacks())
        m_undoGroup->removeStack(stack);
    if (project) {
        m_undoGroup->addStack(project->undoStack());
        m_undoGroup->setActiveStack(project->undoStack());
        connect(project, &Project::dirtyChanged, this, &MainWindow::updateWindowTitle);
        connect(project, &Project::metadataChanged, this, &MainWindow::updateWindowTitle);
        project->sounds().setFfmpegPath(ffmpeg::find(m_settings.ffmpegPath()));
    }
    for (Workspace* w : std::as_const(m_workspaces))
        w->setProject(project);
    m_autosaveLabel->clear();
    updateWindowTitle();
    updateActions();
}

void MainWindow::updateWindowTitle()
{
    Project* project = m_projects.current();
    if (project) {
        setWindowTitle(QStringLiteral("%1[*] — %2").arg(project->name(), app::name()));
        setWindowModified(project->isDirty());
        m_projectLabel->setText(project->isDirty() ? tr("%1 — unsaved changes").arg(project->name())
                                                   : project->name());
    } else {
        setWindowTitle(app::name());
        setWindowModified(false);
        m_projectLabel->setText(tr("No project open"));
    }
}

void MainWindow::updateActions()
{
    const bool has = m_projects.current() != nullptr;
    m_saveAction->setEnabled(has);
    m_saveAsAction->setEnabled(has);
    m_closeAction->setEnabled(has);
    m_propertiesAction->setEnabled(has);
}

// --------------------------------------------------------------------------
// Status, help, shutdown
// --------------------------------------------------------------------------

void MainWindow::applyInterfaceLevel()
{
    const bool advanced = m_settings.interfaceLevel() == InterfaceLevel::Advanced;
    m_memoryLabel->setVisible(advanced);
    if (advanced) {
        updateMemoryLabel();
        m_memoryTimer->start();
    } else {
        m_memoryTimer->stop();
    }
}

void MainWindow::updateMemoryLabel()
{
    const auto mem = sys::currentProcessMemory();
    if (!mem) {
        m_memoryLabel->setText(tr("Memory: n/a"));
        return;
    }
    m_memoryLabel->setText(tr("Memory: %1 (peak %2)")
                               .arg(fs::formatBytes(qint64(mem->workingSetBytes)),
                                    fs::formatBytes(qint64(mem->peakWorkingSetBytes))));
}

void MainWindow::showError(const QString& title, const QString& message)
{
    qCWarning(lcUi) << title << ":" << message;
    QMessageBox::critical(this, title, message);
}

void MainWindow::showStatus(const QString& message, int timeoutMs) { statusBar()->showMessage(message, timeoutMs); }

void MainWindow::showShortcuts()
{
    const QString rows = QStringLiteral(
        "<tr><td><b>Ctrl+N</b></td><td>New project</td></tr>"
        "<tr><td><b>Ctrl+O</b></td><td>Open project</td></tr>"
        "<tr><td><b>Ctrl+S</b></td><td>Save</td></tr>"
        "<tr><td><b>Ctrl+Shift+S</b></td><td>Save as (copy)</td></tr>"
        "<tr><td><b>Ctrl+W</b></td><td>Close project</td></tr>"
        "<tr><td><b>Ctrl+Z</b></td><td>Undo</td></tr>"
        "<tr><td><b>Ctrl+Y / Ctrl+Shift+Z</b></td><td>Redo</td></tr>"
        "<tr><td><b>Ctrl+1 … Ctrl+9</b></td><td>Switch workspace</td></tr>"
        "<tr><td><b>F11</b></td><td>Full screen</td></tr>"
        "<tr><td><b>F1</b></td><td>This list</td></tr>"
        "<tr><td><b>Ctrl+Q</b></td><td>Exit</td></tr>");
    QMessageBox::information(this, tr("Keyboard Shortcuts"),
                             QStringLiteral("<table cellspacing='6'>%1</table>").arg(rows));
}

void MainWindow::showAbout()
{
    QMessageBox::about(
        this, tr("About %1").arg(app::name()),
        tr("<h3>%1 %2</h3>"
           "<p>A free, offline-first 2D cartoon creation studio.</p>"
           "<p>No telemetry. Your projects never leave your computer.</p>"
           "<p>Built with Qt %3 (LGPL-3.0, dynamically linked). Third-party licences are listed in "
           "THIRD_PARTY_LICENSES.md.</p>")
            .arg(app::name(), app::version(), QString::fromLatin1(qVersion())));
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    if (!maybeSave()) {
        event->ignore();
        return;
    }
    m_settings.setWindowLayout(saveGeometry(), saveState());
    m_settings.sync();
    m_projects.closeProject();
    event->accept();
}

} // namespace cf::ui
