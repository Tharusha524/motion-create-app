#pragma once

#include "core/render/ExportJob.h"

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>

/// The render queue (TD-050): several exports — the film, episodes or
/// scenes, each with its own settings — made one after another in the
/// background.
namespace cf::render {

enum class TaskState { Waiting, Running, Done, Failed, Cancelled };

struct RenderTask {
    QString title;       ///< "Episode 2 (MP4, 1080p)"
    QString episodeId;   ///< The film it came from ("" = main film or a scene)
    QStringList sceneIds; ///< In play order
    ExportSettings settings;
    TaskState state = TaskState::Waiting;
    ExportResult result;  ///< Set once it has run
    QStringList warnings; ///< From preparing its input (missing files …)
};

/// Runs queued exports one at a time. The input of each is made just
/// before it runs, so it uses the project as it is then. A failed export
/// does not stop the queue; Stop cancels the running one and keeps the
/// waiting ones for the next Start.
class RenderQueue : public QObject {
    Q_OBJECT

public:
    /// Makes what an export needs (on the main thread); may add warnings.
    using MakeInput = std::function<ExportInput(const RenderTask& task, QStringList* warnings)>;
    /// Where an export's log goes.
    using LogPath = std::function<QString(const RenderTask& task)>;

    RenderQueue(MakeInput makeInput, LogPath logPath, QObject* parent = nullptr);
    ~RenderQueue() override;

    /// Adds a task (waiting); returns its index, or -1 when it has no scenes
    /// or its output path is taken by another waiting task.
    int add(RenderTask task);
    /// Removes a task that is not running.
    bool remove(int index);
    /// Removes every task that has run (done, failed or cancelled).
    int clearFinished();
    /// Removes everything; stops first.
    void clear();

    const QList<RenderTask>& tasks() const { return m_tasks; }
    int count(TaskState state) const;
    bool isRunning() const { return m_running >= 0; }
    int runningIndex() const { return m_running; }

    /// Starts the waiting tasks; false when there are none or it runs.
    bool start();
    /// Cancels the running task; the others keep waiting.
    void stop();

signals:
    void changed();
    void taskStarted(int index);
    void progress(int index, const cf::render::ExportProgress& progress);
    void taskFinished(int index, const cf::render::ExportResult& result);
    /// No more waiting tasks (or stopped): how many were done and failed in this run.
    void finished(int done, int failed, bool stopped);

private:
    void runNext();
    void onFinished(const ExportResult& result);

    MakeInput m_makeInput;
    LogPath m_logPath;
    QList<RenderTask> m_tasks;
    std::unique_ptr<ExportJob> m_job;
    int m_running = -1;
    bool m_stopping = false;
    int m_done = 0;
    int m_failed = 0;
};

QString displayName(TaskState state);

} // namespace cf::render
