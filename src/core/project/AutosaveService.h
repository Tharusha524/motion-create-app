#pragma once

#include "core/util/Result.h"

#include <QDateTime>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include <chrono>
#include <optional>

namespace cf {

class Project;

/// Periodically writes a recovery snapshot of the open project when it has
/// unsaved changes. Snapshots go to <project>/.autosave/ and never replace
/// the user's own save.
class AutosaveService : public QObject {
    Q_OBJECT

public:
    explicit AutosaveService(QObject* parent = nullptr);

    void setProject(Project* project);
    Project* project() const;

    /// Zero disables autosave.
    void setInterval(std::chrono::milliseconds interval);
    std::chrono::milliseconds interval() const { return m_interval; }
    bool isEnabled() const { return m_interval.count() > 0; }

    /// Writes a snapshot now if the project has unsaved changes.
    /// Returns success (and does nothing) when there is nothing to save.
    Status autosaveNow();

    std::optional<QDateTime> lastAutosaveUtc() const { return m_last; }

signals:
    void autosaved(const QDateTime& utc);
    void autosaveFailed(const QString& error);

private:
    void restartTimer();

    QPointer<Project> m_project;
    QTimer m_timer;
    std::chrono::milliseconds m_interval{0};
    std::optional<QDateTime> m_last;
};

} // namespace cf
