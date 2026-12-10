#include "ui/workspaces/PlannedWorkspace.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>

namespace cf::ui {

PlannedWorkspace::PlannedWorkspace(const QString& id, const QString& title, const QIcon& icon, int phase,
                                   const QString& summary, const QStringList& plannedFeatures, QWidget* parent)
    : Workspace(id, title, icon, parent)
    , m_phase(phase)
{
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(40, 32, 40, 32);
    outer->setSpacing(16);

    auto* header = new QHBoxLayout();
    auto* iconLabel = new QLabel(this);
    iconLabel->setPixmap(icon.pixmap(40, 40));
    header->addWidget(iconLabel);

    auto* titleLabel = new QLabel(title, this);
    titleLabel->setObjectName(QStringLiteral("Heading"));
    header->addWidget(titleLabel);

    auto* badge = new QLabel(tr("Planned · Phase %1").arg(phase), this);
    badge->setObjectName(QStringLiteral("Badge"));
    header->addWidget(badge);
    header->addStretch();
    outer->addLayout(header);

    auto* summaryLabel = new QLabel(summary, this);
    summaryLabel->setWordWrap(true);
    summaryLabel->setObjectName(QStringLiteral("Muted"));
    outer->addWidget(summaryLabel);

    auto* card = new QFrame(this);
    card->setObjectName(QStringLiteral("Card"));
    auto* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(20, 16, 20, 16);

    auto* plannedTitle = new QLabel(tr("What this workspace will do"), card);
    plannedTitle->setObjectName(QStringLiteral("SubHeading"));
    cardLayout->addWidget(plannedTitle);

    QString bullets;
    for (const QString& feature : plannedFeatures)
        bullets += QStringLiteral("<li style='margin-bottom:4px'>%1</li>").arg(feature.toHtmlEscaped());
    auto* list = new QLabel(QStringLiteral("<ul style='margin-left:-20px'>%1</ul>").arg(bullets), card);
    list->setTextFormat(Qt::RichText);
    list->setWordWrap(true);
    cardLayout->addWidget(list);
    outer->addWidget(card);

    auto* note = new QLabel(tr("This workspace is not built yet, so it has no controls. Progress is tracked in "
                               "docs/DEVELOPMENT_STATUS.md."),
                            this);
    note->setObjectName(QStringLiteral("Muted"));
    note->setWordWrap(true);
    outer->addWidget(note);
    outer->addStretch();
}

} // namespace cf::ui
