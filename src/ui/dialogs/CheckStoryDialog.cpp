#include "ui/dialogs/CheckStoryDialog.h"

#include "core/scene/AnimationPresets.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace cf::ui {

using story::CheckItem;
using story::CheckKind;
using story::CheckState;

namespace {

QString stateMark(CheckState s)
{
    switch (s) {
    case CheckState::Ready: return QStringLiteral("✅");
    case CheckState::WillMake: return QStringLiteral("➕");
    case CheckState::Missing: return QStringLiteral("❌");
    }
    return {};
}

QString stateText(CheckState s)
{
    switch (s) {
    case CheckState::Ready: return QObject::tr("Ready");
    case CheckState::WillMake: return QObject::tr("Will be made");
    case CheckState::Missing: return QObject::tr("Missing");
    }
    return {};
}

} // namespace

CheckStoryDialog::CheckStoryDialog(const story::Storyboard& board,
                                   std::function<const character::Character*(const QString&)> findCharacter,
                                   QWidget* parent)
    : QDialog(parent)
    , m_board(board)
    , m_find(std::move(findCharacter))
{
    setWindowTitle(tr("Check Story"));
    setObjectName(QStringLiteral("CheckStoryDialog"));
    resize(860, 620);
    auto* l = new QVBoxLayout(this);
    auto* intro = new QLabel(tr("Everything your story needs, and what the app can do with it. ✅ ready · ➕ made when "
                                "you build · ❌ missing: choose a fix, or leave it. Then build the scenes."),
                             this);
    intro->setWordWrap(true);
    l->addWidget(intro);
    m_summary = new QLabel(this);
    m_summary->setObjectName(QStringLiteral("CheckSummary"));
    m_summary->setWordWrap(true);
    l->addWidget(m_summary);

    m_tree = new QTreeWidget(this);
    m_tree->setObjectName(QStringLiteral("CheckList"));
    m_tree->setColumnCount(4);
    m_tree->setHeaderLabels({tr("What"), tr(""), tr("About it"), tr("Fix")});
    m_tree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_tree->header()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_tree->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_tree->setRootIsDecorated(true);
    m_tree->setUniformRowHeights(false);
    l->addWidget(m_tree, 1);

    auto* box = new QDialogButtonBox(this);
    m_nearest = box->addButton(tr("Use Nearest Motions"), QDialogButtonBox::ActionRole);
    m_nearest->setObjectName(QStringLiteral("UseNearestMotions"));
    m_nearest->setToolTip(tr("For every action the app has no motion for, use the motion that comes closest"));
    connect(m_nearest, &QPushButton::clicked, this, [this] { useNearestMotions(); });
    m_draw = box->addButton(tr("Draw Backgrounds…"), QDialogButtonBox::ActionRole);
    m_draw->setObjectName(QStringLiteral("CheckDrawBackgrounds"));
    connect(m_draw, &QPushButton::clicked, this, [this] { finish(DrawBackgrounds); });
    m_drawThings = box->addButton(tr("Draw Things…"), QDialogButtonBox::ActionRole);
    m_drawThings->setObjectName(QStringLiteral("CheckDrawThings"));
    connect(m_drawThings, &QPushButton::clicked, this, [this] { finish(DrawThings); });
    m_build = box->addButton(tr("Build Scenes"), QDialogButtonBox::AcceptRole);
    m_build->setObjectName(QStringLiteral("CheckBuildScenes"));
    m_build->setProperty("primary", true);
    connect(m_build, &QPushButton::clicked, this, [this] { finish(Build); });
    box->addButton(QDialogButtonBox::Cancel);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    l->addWidget(box);

    refresh();
}

bool CheckStoryDialog::chooseMotion(int item, const QString& motionId)
{
    if (item < 0 || item >= m_check.items.size())
        return false;
    const CheckItem& i = m_check.items.at(item);
    if (i.kind != CheckKind::Action || i.state != CheckState::Missing || i.beat < 0)
        return false;
    if (motionId.isEmpty())
        return true; // stays still
    m_board = story::withMotion(m_board, i.scene, i.beat, motionId);
    m_changed = true;
    refresh();
    return true;
}

int CheckStoryDialog::useNearestMotions()
{
    int used = 0;
    // Later items keep their indices while earlier ones are fixed: go in
    // reverse, then refresh once.
    for (int k = int(m_check.items.size()) - 1; k >= 0; --k) {
        const CheckItem& i = m_check.items.at(k);
        if (i.kind == CheckKind::Action && i.state == CheckState::Missing && !i.fix.isEmpty()) {
            m_board = story::withMotion(m_board, i.scene, i.beat, i.fix);
            ++used;
        }
    }
    if (used > 0) {
        m_changed = true;
        refresh();
    }
    return used;
}

void CheckStoryDialog::refresh()
{
    m_check = story::checkStory(m_board, m_find);
    m_tree->clear();
    const int missing = m_check.count(CheckState::Missing);
    m_summary->setText(missing == 0
                           ? tr("The app can make everything in this story. %n thing(s) will be made when you build.",
                                nullptr, m_check.count(CheckState::WillMake))
                           : tr("%n thing(s) are missing. Fix them below, or build anyway: missing actions stay still, "
                                "missing things are simple shapes.",
                                nullptr, missing));

    QList<scene::AnimationPreset> presets = scene::animationPresets();
    for (CheckKind kind : {CheckKind::Character, CheckKind::Place, CheckKind::Object, CheckKind::Action}) {
        auto* group = new QTreeWidgetItem(m_tree);
        int n = 0, bad = 0;
        for (const CheckItem& i : m_check.items) {
            if (i.kind != kind)
                continue;
            ++n;
            bad += i.state == CheckState::Missing ? 1 : 0;
        }
        group->setText(0, story::displayName(kind));
        group->setText(2, n == 0 ? tr("None in the story") : bad == 0 ? tr("%n in all", nullptr, n)
                                                                        : tr("%1 of %2 missing").arg(bad).arg(n));
        QFont f = group->font(0);
        f.setBold(true);
        group->setFont(0, f);
        group->setFirstColumnSpanned(false);
        for (int k = 0; k < m_check.items.size(); ++k) {
            const CheckItem& i = m_check.items.at(k);
            if (i.kind != kind)
                continue;
            auto* row = new QTreeWidgetItem(group);
            row->setText(0, i.name);
            row->setText(1, stateMark(i.state));
            row->setToolTip(1, stateText(i.state));
            QString detail = i.detail;
            if (i.scene >= 0 && i.scene < m_board.scenes.size() && kind != CheckKind::Place) {
                const QString title = m_board.scenes.at(i.scene).title.isEmpty()
                                          ? tr("Scene %1").arg(i.scene + 1)
                                          : m_board.scenes.at(i.scene).title;
                detail = tr("%1 (%2)").arg(detail, title);
            }
            row->setText(2, detail);
            row->setToolTip(2, detail);
            row->setData(0, Qt::UserRole, k);
            if (i.kind == CheckKind::Action && i.state == CheckState::Missing) {
                auto* motion = new QComboBox(m_tree);
                motion->setObjectName(QStringLiteral("CheckMotion"));
                motion->addItem(tr("Stay still"), QString());
                for (const scene::AnimationPreset& p : presets)
                    motion->addItem(p.name, p.id);
                motion->setCurrentIndex(0);
                const int item = k;
                connect(motion, &QComboBox::activated, this,
                        [this, motion, item] { chooseMotion(item, motion->currentData().toString()); });
                if (!i.fix.isEmpty())
                    motion->setToolTip(tr("Nearest: %1").arg(motion->itemText(motion->findData(i.fix))));
                m_tree->setItemWidget(row, 3, motion);
            } else if (i.kind == CheckKind::Place && i.state == CheckState::Missing) {
                row->setText(3, tr("Draw Backgrounds…"));
            } else if (i.kind == CheckKind::Object && i.state == CheckState::Missing) {
                row->setText(3, tr("Draw Things…"));
            }
        }
        group->setExpanded(bad > 0 || kind == CheckKind::Character);
    }
    const bool anyActions = std::any_of(m_check.items.begin(), m_check.items.end(), [](const CheckItem& i) {
        return i.kind == CheckKind::Action && i.state == CheckState::Missing && !i.fix.isEmpty();
    });
    m_nearest->setEnabled(anyActions);
    m_draw->setEnabled(m_check.count(CheckKind::Place, CheckState::Missing) > 0);
    m_drawThings->setEnabled(m_check.count(CheckKind::Object, CheckState::Missing) > 0);
}

void CheckStoryDialog::finish(Outcome outcome)
{
    m_outcome = outcome;
    accept();
}

} // namespace cf::ui
