#include "core/project/ProjectManager.h"

#include "core/project/Project.h"
#include "core/settings/AppSettings.h"
#include "core/util/Logging.h"

#include <QDir>
#include <QFileInfo>

namespace cf {

ProjectManager::ProjectManager(AppSettings& settings, QObject* parent)
    : QObject(parent)
    , m_settings(settings)
{
    applyAutosaveInterval();
    connect(&m_settings, &AppSettings::autosaveIntervalChanged, this, [this] { applyAutosaveInterval(); });
}

ProjectManager::~ProjectManager()
{
    // A clean shutdown path goes through closeProject() after the UI asked
    // about unsaved changes. If we get here with a project still open, keep
    // its autosave so the work can be recovered next time.
    m_autosave.setProject(nullptr);
    m_project.reset();
}

void ProjectManager::applyAutosaveInterval()
{
    m_autosave.setInterval(std::chrono::minutes(m_settings.autosaveIntervalMinutes()));
}

void ProjectManager::adopt(std::unique_ptr<Project> project)
{
    closeProject();
    m_project = std::move(project);
    m_autosave.setProject(m_project.get());
    m_settings.addRecentProject(m_project->rootPath());
    emit currentProjectChanged(m_project.get());
}

Status ProjectManager::createProject(const QString& parentDir, const QString& name, const VideoSettings& video,
                                     const QString& description)
{
    auto created = Project::create(parentDir, name, video, description);
    if (!created.ok())
        return created.status();
    adopt(std::move(created).value());
    return Status::success();
}

Status ProjectManager::openProject(const QString& path)
{
    if (m_project) {
        const QFileInfo info(path);
        const QString root = QDir::cleanPath(info.isDir() ? info.absoluteFilePath() : info.absolutePath());
        if (root.compare(m_project->rootPath(), Qt::CaseInsensitive) == 0)
            return Status::success();
    }

    auto opened = Project::open(path);
    if (!opened.ok()) {
        qCWarning(lcProject) << "Open failed:" << opened.error();
        return opened.status();
    }
    adopt(std::move(opened).value());
    return Status::success();
}

Status ProjectManager::save()
{
    if (!m_project)
        return Status::failure(QStringLiteral("No project is open."));
    return m_project->save();
}

Status ProjectManager::saveAs(const QString& parentDir, const QString& newName)
{
    if (!m_project)
        return Status::failure(QStringLiteral("No project is open."));
    auto copy = m_project->saveCopyAs(parentDir, newName);
    if (!copy.ok())
        return copy.status();
    // The unsaved changes now live in the copy, so the original's autosave
    // is discarded by closeProject() inside adopt().
    adopt(std::move(copy).value());
    return Status::success();
}

void ProjectManager::closeProject()
{
    if (!m_project)
        return;
    emit projectAboutToClose(m_project.get());
    m_autosave.setProject(nullptr);
    m_project->discardAutosave();
    m_project.reset();
    emit currentProjectChanged(nullptr);
}

} // namespace cf
