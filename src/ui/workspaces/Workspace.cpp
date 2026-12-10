#include "ui/workspaces/Workspace.h"

namespace cf::ui {

Workspace::Workspace(QString id, QString title, QIcon icon, QWidget* parent)
    : QWidget(parent)
    , m_id(std::move(id))
    , m_title(std::move(title))
    , m_icon(std::move(icon))
{
    setObjectName(QStringLiteral("Workspace_%1").arg(m_id));
}

} // namespace cf::ui
