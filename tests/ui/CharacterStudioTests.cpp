#include "core/assets/AssetImageCache.h"
#include "core/assets/AssetManager.h"
#include "core/character/CharacterLibrary.h"
#include "core/project/Project.h"
#include "core/project/ProjectManager.h"
#include "core/settings/AppSettings.h"
#include "support/TestSupport.h"
#include "ui/MainWindow.h"
#include "ui/character/CharacterCanvas.h"
#include "ui/character/CharacterEditorPanel.h"
#include "ui/character/ColorSwatchRow.h"
#include "ui/theme/ThemeManager.h"
#include "ui/workspaces/CharacterStudioWorkspace.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QTabWidget>
#include <QUndoGroup>
#include <QUndoStack>

#include <gtest/gtest.h>

using namespace cf;
using namespace cf::character;
using namespace cf::ui;

namespace {

struct StudioFixture {
    std::unique_ptr<QTemporaryDir> tmp = test::makeTempDir();
    std::unique_ptr<AppSettings> settings =
        AppSettings::createAt(QDir(tmp->path()).filePath(QStringLiteral("settings.ini")));
    ThemeManager theme;
    ProjectManager projects{*settings};
    std::unique_ptr<MainWindow> window;
    CharacterStudioWorkspace* studio = nullptr;

    explicit StudioFixture(bool withProject = true)
    {
        theme.apply(settings->theme());
        window = std::make_unique<MainWindow>(projects, *settings, theme);
        window->resize(1360, 820);
        studio = qobject_cast<CharacterStudioWorkspace*>(window->workspace(QStringLiteral("character")));
        if (withProject) {
            EXPECT_TRUE(projects
                            .createProject(QDir(tmp->path()).filePath(QStringLiteral("projects")),
                                           QStringLiteral("Studio Test"), {1280, 720, 24})
                            .ok());
        }
        window->showWorkspace(QStringLiteral("character"));
    }
    ~StudioFixture()
    {
        projects.closeProject();
        window.reset();
    }

    Project& project() { return *projects.current(); }
    CharacterLibrary& lib() { return project().characters(); }
    const Character& current() { return *lib().find(studio->currentCharacterId()); }
    template <typename T>
    T* child(const QString& name)
    {
        T* w = window->findChild<T*>(name);
        EXPECT_NE(w, nullptr) << name.toStdString();
        return w;
    }
    QAction* undoAction() { return window->findChild<QAction*>(QStringLiteral("UndoAction")); }
    QAction* redoAction() { return window->findChild<QAction*>(QStringLiteral("RedoAction")); }

    void screenshot(const QString& name)
    {
        const QString dir = qEnvironmentVariable("CF_SCREENSHOT_DIR");
        if (dir.isEmpty())
            return;
        QDir().mkpath(dir);
        window->grab().save(QDir(dir).filePath(name + QStringLiteral(".png")));
    }
};

} // namespace

TEST(CharacterStudio, ReplacesThePlaceholderAndNeedsAProject)
{
    StudioFixture f(false);
    ASSERT_NE(f.studio, nullptr);
    EXPECT_EQ(f.window->currentWorkspaceId(), QStringLiteral("character"));
    EXPECT_TRUE(f.studio->currentCharacterId().isEmpty());
    EXPECT_FALSE(f.undoAction()->isEnabled());
}

TEST(CharacterStudio, NewCharacterButtonCreatesAndSelects)
{
    StudioFixture f;
    f.child<QPushButton>(QStringLiteral("NewCharacterButton"))->click();
    EXPECT_EQ(f.lib().count(), 1);
    EXPECT_EQ(f.studio->visibleCharacterCount(), 1);
    ASSERT_FALSE(f.studio->currentCharacterId().isEmpty());
    EXPECT_TRUE(f.studio->canvas()->character().has_value());
    EXPECT_EQ(f.studio->nameEdit()->text(), QStringLiteral("New character"));
    EXPECT_TRUE(f.project().isDirty());
    EXPECT_TRUE(f.window->isWindowModified());
    EXPECT_TRUE(f.undoAction()->isEnabled());

    f.child<QPushButton>(QStringLiteral("NewCharacterButton"))->click();
    EXPECT_EQ(f.lib().count(), 2);
    EXPECT_EQ(f.current().name, QStringLiteral("New character 2"));

    f.undoAction()->trigger();
    f.undoAction()->trigger();
    EXPECT_EQ(f.lib().count(), 0);
    EXPECT_TRUE(f.studio->currentCharacterId().isEmpty());
    EXPECT_FALSE(f.studio->canvas()->character().has_value());
    EXPECT_FALSE(f.window->isWindowModified());
}

TEST(CharacterStudio, EditorControlsChangeTheCharacterAndUndo)
{
    StudioFixture f;
    f.studio->createPartsCharacter(QStringLiteral("Mila"));

    auto* hair = f.child<QComboBox>(QStringLiteral("HairCombo"));
    hair->setCurrentIndex(hair->findData(QStringLiteral("curly")));
    EXPECT_EQ(f.current().design.hair, HairStyle::Curly);
    EXPECT_EQ(f.studio->canvas()->character()->design.hair, HairStyle::Curly);
    EXPECT_TRUE(f.undoAction()->text().contains(QStringLiteral("hair"), Qt::CaseInsensitive));

    auto* skin = f.child<ColorSwatchRow>(QStringLiteral("SkinColor"));
    skin->clickSwatch(4);
    EXPECT_EQ(f.current().design.skin, skinPalette().at(4));

    auto* glasses = f.child<QCheckBox>(QStringLiteral("Accessory_glasses"));
    glasses->setChecked(true);
    EXPECT_TRUE(f.current().design.has(Accessory::Glasses));

    f.undoAction()->trigger(); // glasses
    EXPECT_FALSE(f.current().design.has(Accessory::Glasses));
    EXPECT_FALSE(glasses->isChecked());
    f.undoAction()->trigger(); // skin
    f.undoAction()->trigger(); // hair
    EXPECT_EQ(f.current().design.hair, CharacterDesign{}.hair);
    EXPECT_EQ(hair->currentData().toString(), enumId(CharacterDesign{}.hair));
    f.redoAction()->trigger();
    EXPECT_EQ(hair->currentData().toString(), QStringLiteral("curly"));
}

TEST(CharacterStudio, RenameCategorySearchAndFilter)
{
    StudioFixture f;
    f.studio->createPartsCharacter(QStringLiteral("Anna"));
    const QString bob = f.studio->createPartsCharacter(QStringLiteral("Bob"));

    f.studio->nameEdit()->setText(QStringLiteral("Bobby"));
    emit f.studio->nameEdit()->editingFinished();
    EXPECT_EQ(f.lib().find(bob)->name, QStringLiteral("Bobby"));

    auto* category = f.child<QComboBox>(QStringLiteral("CharacterCategory"));
    category->setCurrentText(QStringLiteral("Villains"));
    emit category->lineEdit()->editingFinished();
    EXPECT_EQ(f.lib().find(bob)->category, QStringLiteral("Villains"));

    // An empty name is refused and the old one shown again.
    f.studio->nameEdit()->setText(QStringLiteral("  "));
    emit f.studio->nameEdit()->editingFinished();
    EXPECT_EQ(f.lib().find(bob)->name, QStringLiteral("Bobby"));
    EXPECT_EQ(f.studio->nameEdit()->text(), QStringLiteral("Bobby"));

    auto* filter = f.child<QComboBox>(QStringLiteral("CategoryFilter"));
    ASSERT_GE(filter->findData(QStringLiteral("Villains")), 0);
    filter->setCurrentIndex(filter->findData(QStringLiteral("Villains")));
    EXPECT_EQ(f.studio->visibleCharacterCount(), 1);
    filter->setCurrentIndex(0);
    EXPECT_EQ(f.studio->visibleCharacterCount(), 2);

    auto* search = f.studio->findChild<QLineEdit*>();
    Q_UNUSED(search)
    f.studio->selectCharacter(bob);
    EXPECT_EQ(f.studio->currentCharacterId(), bob);
}

TEST(CharacterStudio, ExpressionsPreviewAndCustomDefault)
{
    StudioFixture f;
    f.studio->createPartsCharacter(QStringLiteral("Face"));
    QListWidget* list = f.studio->editor()->expressionList();
    EXPECT_EQ(list->count(), 10);

    f.studio->editor()->selectExpression(QStringLiteral("surprised"));
    EXPECT_EQ(f.studio->canvas()->expression().id, QStringLiteral("surprised"));
    auto* preview = f.child<QComboBox>(QStringLiteral("PreviewExpression"));
    EXPECT_EQ(preview->currentData().toString(), QStringLiteral("surprised"));

    preview->setCurrentIndex(preview->findData(QStringLiteral("crying")));
    EXPECT_EQ(f.studio->canvas()->expression().id, QStringLiteral("crying"));

    // A custom expression added through the library appears in the editor.
    Character c = f.current();
    Expression e = makeCustomExpression(c.expression(QStringLiteral("happy")), QStringLiteral("Wink"));
    c.customExpressions << e;
    c.defaultExpressionId = e.id;
    ASSERT_TRUE(f.lib().update(c, QStringLiteral("Add")).ok());
    EXPECT_EQ(list->count(), 11);
    f.undoAction()->trigger();
    EXPECT_EQ(list->count(), 10);
}

TEST(CharacterStudio, RandomizeAndDuplicate)
{
    StudioFixture f;
    const QString id = f.studio->createPartsCharacter(QStringLiteral("Rand"));
    const CharacterDesign before = f.current().design;
    for (int i = 0; i < 5 && f.current().design == before; ++i)
        f.child<QPushButton>(QStringLiteral("RandomizeButton"))->click();
    EXPECT_NE(f.current().design, before);

    f.studio->selectCharacter(id);
    const int count = f.lib().count();
    for (QPushButton* b : f.studio->findChildren<QPushButton*>()) {
        if (b->text() == QStringLiteral("Duplicate")) {
            b->click();
            break;
        }
    }
    EXPECT_EQ(f.lib().count(), count + 1);
    EXPECT_EQ(f.current().name, QStringLiteral("Rand copy"));
    f.screenshot(QStringLiteral("10-character-studio"));
    f.studio->editor()->tabs()->setCurrentIndex(2);
    f.child<QComboBox>(QStringLiteral("PreviewPose"))->setCurrentIndex(1);
    f.studio->editor()->selectExpression(QStringLiteral("laughing"));
    f.screenshot(QStringLiteral("12-character-studio-clothes"));
}

TEST(CharacterStudio, ImageCharacterWithLayers)
{
    StudioFixture f;
    const QString body = test::writePng(f.tmp->path(), QStringLiteral("body.png"), 60, 120, QColor(220, 60, 60));
    const QString hat = test::writePng(f.tmp->path(), QStringLiteral("hat.png"), 60, 30, QColor(60, 60, 220));
    auto a = f.project().assets().importFile(body);
    auto b = f.project().assets().importFile(hat);
    ASSERT_TRUE(a.ok() && b.ok());

    const QString id = f.studio->createImageCharacter({a.value().record.id});
    ASSERT_FALSE(id.isEmpty());
    EXPECT_EQ(f.current().kind, CharacterKind::Image);
    EXPECT_EQ(f.current().name, QStringLiteral("body"));
    QTabWidget* tabs = f.studio->editor()->tabs();
    EXPECT_EQ(tabs->tabText(tabs->currentIndex()), QStringLiteral("Layers"));
    EXPECT_FALSE(f.child<QPushButton>(QStringLiteral("RandomizeButton"))->isVisible() &&
                 f.window->isVisible());

    ASSERT_TRUE(f.studio->addLayers({b.value().record.id}));
    ASSERT_EQ(f.current().layers.size(), 2);
    EXPECT_EQ(f.studio->editor()->layerList()->currentRow(), 1);

    // Dragging the size spin box creates one undo step.
    QDoubleSpinBox* size = nullptr;
    for (QDoubleSpinBox* s : f.studio->editor()->findChildren<QDoubleSpinBox*>()) {
        if (s->suffix() == QStringLiteral(" %"))
            size = s;
    }
    ASSERT_NE(size, nullptr);
    const int steps = f.project().undoStack()->count();
    size->setValue(30);
    size->setValue(25);
    EXPECT_DOUBLE_EQ(f.current().layers.at(1).scale, 0.25);
    EXPECT_EQ(f.project().undoStack()->count(), steps + 1);
    f.screenshot(QStringLiteral("11-character-studio-images"));

    // Removing a used asset shows the character with a placeholder and a warning.
    ASSERT_TRUE(f.project().assets().remove(b.value().record.id).ok());
    f.project().assetImages().invalidate(b.value().record.id);
    f.studio->selectCharacter(id);
    f.window->showWorkspace(QStringLiteral("assets"));
    f.window->showWorkspace(QStringLiteral("character"));
    Character c = f.current();
    c.name = QStringLiteral("Paper");
    ASSERT_TRUE(f.lib().update(c, QStringLiteral("Rename")).ok()); // triggers a refresh
    bool warningShown = false;
    for (QLabel* l : f.studio->findChildren<QLabel*>(QStringLiteral("ErrorText")))
        warningShown = warningShown || (!l->isHidden() && l->text().contains(QStringLiteral("could not be found")));
    EXPECT_TRUE(warningShown);
}

TEST(CharacterStudio, SavedCharactersAppearAfterReopen)
{
    StudioFixture f;
    f.studio->createPartsCharacter(QStringLiteral("Keeper"));
    const QString root = f.project().rootPath();
    ASSERT_TRUE(f.projects.save().ok());
    f.projects.closeProject();
    EXPECT_EQ(f.studio->visibleCharacterCount(), 0);
    ASSERT_TRUE(f.projects.openProject(root).ok());
    EXPECT_EQ(f.studio->visibleCharacterCount(), 1);
    EXPECT_EQ(f.current().name, QStringLiteral("Keeper"));
    EXPECT_FALSE(f.window->isWindowModified());
}
