#include "core/project/AutosaveService.h"

#include "core/project/Project.h"
#include "core/util/Logging.h"

namespace cf {

AutosaveService::AutosaveService(QObject* parent)
    : QObject(parent)
{
    m_timer.setSingleShot(false);
    connect(&m_timer, &QTimer::timeout, this, [this] {
        if (auto st = autosaveNow(); !st.ok()) {
            qCWarning(lcProject) << "Autosave failed:" << st.error();
            emit autosaveFailed(st.error());
        }
    });
}

void AutosaveService::setProject(Project* project)
{
    m_project = project;
    m_last.reset();
    restartTimer();
}

Project* AutosaveService::project() const { return m_project.data(); }

void AutosaveService::setInterval(std::chrono::milliseconds interval)
{
    m_interval = interval.count() > 0 ? interval : std::chrono::milliseconds(0);
    restartTimer();
}

void AutosaveService::restartTimer()
{
    m_timer.stop();
    if (m_project && isEnabled())
        m_timer.start(m_interval);
}

Status AutosaveService::autosaveNow()
{
    if (!m_project || !m_project->isDirty())
        return Status::success();
    if (auto st = m_project->writeAutosave(); !st.ok())
        return st;
    m_last = QDateTime::currentDateTimeUtc();
    emit autosaved(*m_last);
    return Status::success();
}

} // namespace cf
