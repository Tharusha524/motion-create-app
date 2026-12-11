#pragma once

#include <QMainWindow>
#include <QPointer>

#include <memory>

class QAction;
class QLabel;
class QListWidget;
class QStackedWidget;
class QTimer;
class QUndoGroup;

namespace cf {
class AppSettings;
class Project;
class ProjectManager;
} // namespace cf

namespace cf::ui {

class AssetLibraryWorkspace;
class CharacterStudioWorkspace;
class SceneStudioWorkspace;
class AnimationStudioWorkspace;
class ProductionStudioWorkspace;
class AudioStudioWorkspace;
class StoryStudioWorkspace;
class DashboardWorkspace;
class ThemeManager;
class StoryWriterService;
class VoiceService;
class Workspace;

/// The application window: workspace navigation, menus, status bar, and the
/// interactive project flows (new/open/save/close with unsaved-change and
/// crash-recovery prompts).
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    MainWindow(ProjectManager& projects, AppSettings& settings, ThemeManager& theme, QWidget* parent = nullptr);
    ~MainWindow() override;

    QStringList workspaceIds() const;
    QString currentWorkspaceId() const;
    Workspace* workspace(const QString& id) const;
    void showWorkspace(const QString& id);

    QUndoGroup* undoGroup() const { return m_undoGroup; }

    /// Opens a project, offering crash recovery if autosaved data exists.
    /// Shows errors in a message box. Returns true on success.
    bool openProjectInteractive(const QString& path);

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void buildWorkspaces();
    void buildNavigation();
    void buildMenus();
    void buildStatusBar();
    void addWorkspace(Workspace* workspace);

    void newProject();
    void openProject();
    bool save();
    bool saveAs();
    void closeProject();
    void showProjectProperties();
    void showShortcuts();
    void showAbout();

    /// Asks to save unsaved changes. Returns false if the user cancelled.
    bool maybeSave();
    void offerRecovery(Project* project);
    void showOpenWarnings(Project* project);
    void onCurrentProjectChanged(Project* project);
    void updateWindowTitle();
    void updateActions();
    void updateMemoryLabel();
    void applyInterfaceLevel();
    void showError(const QString& title, const QString& message);
    void showStatus(const QString& message, int timeoutMs = 5000);

    ProjectManager& m_projects;
    AppSettings& m_settings;
    ThemeManager& m_theme;

    QListWidget* m_nav = nullptr;
    QStackedWidget* m_stack = nullptr;
    QList<Workspace*> m_workspaces;
    DashboardWorkspace* m_dashboard = nullptr;
    AssetLibraryWorkspace* m_assets = nullptr;
    CharacterStudioWorkspace* m_characters = nullptr;
    SceneStudioWorkspace* m_scenes = nullptr;
    AnimationStudioWorkspace* m_animation = nullptr;
    ProductionStudioWorkspace* m_production = nullptr;
    AudioStudioWorkspace* m_audio = nullptr;
    StoryStudioWorkspace* m_story = nullptr;
    std::unique_ptr<VoiceService> m_voices;
    std::unique_ptr<StoryWriterService> m_writer;
    QUndoGroup* m_undoGroup = nullptr;

    QAction* m_saveAction = nullptr;
    QAction* m_saveAsAction = nullptr;
    QAction* m_closeAction = nullptr;
    QAction* m_propertiesAction = nullptr;

    QLabel* m_projectLabel = nullptr;
    QLabel* m_autosaveLabel = nullptr;
    QLabel* m_memoryLabel = nullptr;
    QTimer* m_memoryTimer = nullptr;
    QPointer<Project> m_connectedProject;
};

} // namespace cf::ui
