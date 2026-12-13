#pragma once

#include "core/character/Character.h"
#include "core/story/StoryCheck.h"

#include <QDialog>

#include <functional>

class QLabel;
class QPushButton;
class QTreeWidget;

namespace cf::ui {

/// Check Story (TD-043): what the story needs and what the app can do —
/// characters, places, things and actions — each ready, made when
/// building, or missing with a fix (a motion to choose, a background to
/// draw). The user approves, then builds.
class CheckStoryDialog : public QDialog {
    Q_OBJECT

public:
    enum Outcome { Cancelled, Build, DrawBackgrounds, DrawThings };

    CheckStoryDialog(const story::Storyboard& board,
                     std::function<const character::Character*(const QString&)> findCharacter,
                     QWidget* parent = nullptr);

    /// The storyboard with the motions chosen here.
    story::Storyboard board() const { return m_board; }
    bool changed() const { return m_changed; }
    const story::StoryCheck& check() const { return m_check; }
    Outcome outcome() const { return m_outcome; }

    /// Uses a motion for a missing action (index into check().items); ""
    /// leaves it still. Returns false for other items.
    bool chooseMotion(int item, const QString& motionId);
    /// Uses the nearest motion for every missing action that has one.
    int useNearestMotions();

private:
    void refresh();
    void finish(Outcome outcome);

    story::Storyboard m_board;
    std::function<const character::Character*(const QString&)> m_find;
    story::StoryCheck m_check;
    bool m_changed = false;
    Outcome m_outcome = Cancelled;

    QLabel* m_summary = nullptr;
    QTreeWidget* m_tree = nullptr;
    QPushButton* m_nearest = nullptr;
    QPushButton* m_draw = nullptr;
    QPushButton* m_drawThings = nullptr;
    QPushButton* m_build = nullptr;
};

} // namespace cf::ui
