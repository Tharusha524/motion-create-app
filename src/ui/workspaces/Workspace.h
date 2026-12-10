#pragma once

#include <QIcon>
#include <QString>
#include <QWidget>

namespace cf {
class Project;
}

namespace cf::ui {

/// Base class of every main-window workspace (Dashboard, Scene Studio, ...).
///
/// The main window owns the workspaces and tells them when the open project
/// changes. A workspace must drop every pointer into the old project when
/// setProject() is called (with nullptr when the project is closed).
class Workspace : public QWidget {
    Q_OBJECT

public:
    Workspace(QString id, QString title, QIcon icon, QWidget* parent = nullptr);

    const QString& id() const { return m_id; }
    const QString& title() const { return m_title; }
    const QIcon& icon() const { return m_icon; }

    virtual void setProject(Project* project) { Q_UNUSED(project) }

    /// Called each time the workspace becomes the visible one.
    virtual void activated() {}

private:
    QString m_id;
    QString m_title;
    QIcon m_icon;
};

} // namespace cf::ui
