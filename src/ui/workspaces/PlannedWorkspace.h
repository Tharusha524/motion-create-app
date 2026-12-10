#pragma once

#include "ui/workspaces/Workspace.h"

#include <QStringList>

namespace cf::ui {

/// Information page for a workspace that has not been built yet.
///
/// It deliberately contains no controls: it states which development phase
/// will deliver the workspace and what it will do, instead of showing
/// buttons that do nothing.
class PlannedWorkspace : public Workspace {
    Q_OBJECT

public:
    PlannedWorkspace(const QString& id, const QString& title, const QIcon& icon, int phase,
                     const QString& summary, const QStringList& plannedFeatures, QWidget* parent = nullptr);

    int phase() const { return m_phase; }

private:
    int m_phase;
};

} // namespace cf::ui
