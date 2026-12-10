#include "ui/Icons.h"

#include <QHash>

namespace cf::ui {

QIcon loadIcon(const QString& name)
{
    static QHash<QString, QIcon> cache;
    auto it = cache.find(name);
    if (it == cache.end())
        it = cache.insert(name, QIcon(QStringLiteral(":/icons/%1.svg").arg(name)));
    return it.value();
}

} // namespace cf::ui
