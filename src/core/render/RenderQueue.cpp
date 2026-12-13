#include "core/render/RenderQueue.h"

#include <QDir>
#include <QFileInfo>

namespace cf::render {

QString displayName(TaskState state)
{
    switch (state) {
    case TaskState::Waiting: return QObject::tr("waiting");
    case TaskState::Running: return QObject::tr("making…");
    case TaskState::Done: return QObject::tr("done");
    case TaskState::Failed: return QObject::tr("failed");
    case TaskState::Cancelled: return QObject::tr("stopped");
    }
    return {};
}

RenderQueue::RenderQueue(MakeInput makeInput, LogPath logPath, QObject* parent)
    : QObject(parent)
    , m_makeInput(std::move(makeInput))
    , m_logPath(std::move(logPath))
{
}

RenderQueue::~RenderQueue()
{
    if (m_job) {
        m_job->disconnect(this);
        m_job->cancel();
        m_job.reset(); // waits for the worker
    }
}

int RenderQueue::add(RenderTask task)
{
    task.sceneIds.removeAll(QString());
    if (task.sceneIds.isEmpty())
        return -1;
    const QString path = QDir::cleanPath(task.settings.outputPath);
    for (const RenderTask& t : m_tasks) {
        if ((t.state == TaskState::Waiting || t.state == TaskState::Running) &&
            QDir::cleanPath(t.settings.outputPath).compare(path, Qt::CaseInsensitive) == 0)
            return -1;
    }
    task.state = TaskState::Waiting;
    task.result = {};
    m_tasks << task;
    emit changed();
    return int(m_tasks.size()) - 1;
}

bool RenderQueue::remove(int index)
{
    if (index < 0 || index >= m_tasks.size() || index == m_running)
        return false;
    m_tasks.removeAt(index);
    if (m_running > index)
        --m_running;
    emit changed();
    return true;
}

int RenderQueue::clearFinished()
{
    int n = 0;
    for (int i = int(m_tasks.size()) - 1; i >= 0; --i) {
        const TaskState s = m_tasks.at(i).state;
        if (s == TaskState::Done || s == TaskState::Failed || s == TaskState::Cancelled) {
            m_tasks.removeAt(i);
            if (m_running > i)
                --m_running;
            ++n;
        }
    }
    if (n)
        emit changed();
    return n;
}

void RenderQueue::clear()
{
    if (m_job) {
        m_job->disconnect(this);
        m_job->cancel();
        m_job.reset();
    }
    m_running = -1;
    m_stopping = false;
    m_tasks.clear();
    emit changed();
}

int RenderQueue::count(TaskState state) const
{
    return int(std::count_if(m_tasks.begin(), m_tasks.end(), [state](const RenderTask& t) { return t.state == state; }));
}

bool RenderQueue::start()
{
    if (isRunning() || count(TaskState::Waiting) == 0)
        return false;
    m_done = 0;
    m_failed = 0;
    m_stopping = false;
    runNext();
    return true;
}

void RenderQueue::stop()
{
    if (!isRunning())
        return;
    m_stopping = true;
    if (m_job)
        m_job->cancel();
}

void RenderQueue::runNext()
{
    int next = -1;
    for (int i = 0; i < m_tasks.size() && !m_stopping; ++i) {
        if (m_tasks.at(i).state == TaskState::Waiting) {
            next = i;
            break;
        }
    }
    if (next < 0) {
        const bool stopped = m_stopping;
        m_running = -1;
        m_stopping = false;
        emit changed();
        emit finished(m_done, m_failed, stopped);
        return;
    }
    m_running = next;
    RenderTask& task = m_tasks[next];
    task.state = TaskState::Running;
    task.warnings.clear();
    ExportInput input = m_makeInput ? m_makeInput(task, &task.warnings) : ExportInput{};
    m_job = std::make_unique<ExportJob>(std::move(input), task.settings, m_logPath ? m_logPath(task) : QString());
    connect(m_job.get(), &ExportJob::progress, this, [this](const ExportProgress& p) {
        if (m_running >= 0)
            emit progress(m_running, p);
    });
    connect(m_job.get(), &ExportJob::finished, this, &RenderQueue::onFinished);
    emit changed();
    emit taskStarted(next);
    m_job->start();
}

void RenderQueue::onFinished(const ExportResult& result)
{
    // The job emitted this signal: delete it once the signal has returned.
    if (m_job)
        m_job.release()->deleteLater();
    const int index = m_running;
    if (index >= 0 && index < m_tasks.size()) {
        RenderTask& task = m_tasks[index];
        task.result = result;
        task.state = result.status.ok() ? TaskState::Done
                                        : (result.cancelled ? TaskState::Cancelled : TaskState::Failed);
        if (task.state == TaskState::Done)
            ++m_done;
        else if (task.state == TaskState::Failed)
            ++m_failed;
        // A stopped task waits again for the next Start.
        if (task.state == TaskState::Cancelled && m_stopping)
            task.state = TaskState::Waiting;
        emit taskFinished(index, result);
    }
    runNext();
}

} // namespace cf::render
