#pragma once

#include "ui/workspaces/Workspace.h"

#include <QPointer>

class QFrame;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QPushButton;

namespace cf {
class AppSettings;
}

namespace cf::ui {

/// Start page: create/open projects, recent projects and an overview of the
/// open project. Actions are emitted as signals so the main window can apply
/// its "unsaved changes?" handling in one place.
class DashboardWorkspace : public Workspace {
    Q_OBJECT

public:
    explicit DashboardWorkspace(AppSettings& settings, QWidget* parent = nullptr);

    void setProject(Project* project) override;
    void activated() override;

    /// For tests: number of entries in the recent list.
    int recentCount() const;
    /// For tests: whether the open-project card is shown.
    bool isProjectCardVisible() const;

signals:
    void newProjectRequested();
    void openProjectRequested();
    void openRecentRequested(const QString& path);
    void projectPropertiesRequested();
    void workspaceRequested(const QString& workspaceId);

private:
    QFrame* buildActionsCard();
    QFrame* buildProjectCard();
    QFrame* buildRecentCard();
    void refreshRecent();
    void refreshProjectCard();
    void showRecentContextMenu(const QPoint& pos);

    AppSettings& m_settings;
    QPointer<Project> m_project;

    QFrame* m_projectCard = nullptr;
    QFrame* m_noProjectCard = nullptr;
    QLabel* m_projectName = nullptr;
    QLabel* m_projectDetails = nullptr;
    QLabel* m_projectStatus = nullptr;
    QListWidget* m_recentList = nullptr;
    QLabel* m_recentEmpty = nullptr;
    QPushButton* m_clearRecent = nullptr;
};

} // namespace cf::ui
