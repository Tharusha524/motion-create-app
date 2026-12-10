#pragma once

#include <QIcon>
#include <QString>

namespace cf::ui {

/// Icon from the built-in resource set (resources/icons/<name>.svg).
QIcon loadIcon(const QString& name);

} // namespace cf::ui
