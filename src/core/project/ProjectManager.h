#pragma once

#include "core/project/AutosaveService.h"
#include "core/project/ProjectManifest.h"
#include "core/util/Result.h"

#include <QObject>
#include <QString>

#include <memory>

namespace cf {

class AppSettings;
class Project;

/// Owns the currently open project (at most one per window) and coordinates
/// creating, opening, saving and closing it, the recent-projects list and
/// autosave.
///
/// The manager never asks the user anything: callers (the UI) must resolve
/// "save changes?" before calling closeProject() or opening another project.
/// Closing therefore always discards autosave data, because the user has
/// already decided what to do with unsaved changes.
class ProjectManager : public QObject {
    Q_OBJECT

public:
    explicit ProjectManager(AppSettings& settings, QObject* parent = nullptr);
    ~ProjectManager() override;

    Project* current() const { return m_project.get(); }
    bool hasProject() const { return m_project != nullptr; }

    Status createProject(const QString& parentDir, const QString& name, const VideoSettings& video,
                         const QString& description = {});
    /// Opening the project that is already open is a no-op success.
    Status openProject(const QString& path);
    Status save();
    Status saveAs(const QString& parentDir, const QString& newName);
    void closeProject();

    AutosaveService& autosave() { return m_autosave; }

signals:
    /// Emitted before the current project is destroyed; drop pointers to it.
    void projectAboutToClose(cf::Project* project);
    /// Emitted after the current project changed (nullptr when closed).
    void currentProjectChanged(cf::Project* project);

private:
    void adopt(std::unique_ptr<Project> project);
    void applyAutosaveInterval();

    AppSettings& m_settings;
    std::unique_ptr<Project> m_project;
    AutosaveService m_autosave;
};

} // namespace cf
