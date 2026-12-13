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
#include "ui/dialogs/PictureCharacterDialog.h"
#include "core/character/CharacterPictures.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QTest>
#include <QDoubleSpinBox>
#include <QPainter>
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

namespace {

/// A drawn "person" on a white background, saved as a PNG.
QString writePerson(const QString& dir, const QString& name, const QColor& body, int w, int h)
{
    QImage img(w, h, QImage::Format_RGB32);
    img.fill(Qt::white);
    QPainter p(&img);
    p.setPen(QPen(Qt::black, 3));
    p.setBrush(body);
    p.drawRect(QRectF(w * 0.3, h * 0.35, w * 0.4, h * 0.55));
    p.setBrush(QColor(0xE8, 0xB0, 0x88));
    p.drawEllipse(QRectF(w * 0.3, h * 0.08, w * 0.4, h * 0.26));
    p.end();
    const QString file = QDir(dir).filePath(name);
    img.save(file);
    return file;
}

} // namespace

TEST(CharacterStudio, PictureCharacterFromPicturesAndASheet)
{
    StudioFixture f;
    const QString dir = f.tmp->path();
    const QString stand = writePerson(dir, QStringLiteral("stand.png"), QColor(200, 40, 40), 300, 700);
    const QString walk = writePerson(dir, QStringLiteral("walk.png"), QColor(40, 160, 40), 300, 700);
    // A sheet: three small figures in a row on a pale background.
    QImage sheet(600, 300, QImage::Format_RGB32);
    sheet.fill(QColor(0xF0, 0xF3, 0xFA));
    {
        QPainter p(&sheet);
        for (int i = 0; i < 3; ++i) {
            p.setPen(QPen(Qt::black, 3));
            p.setBrush(QColor(60 + i * 60, 90, 200));
            p.drawEllipse(QRectF(40 + i * 190, 30, 110, 240));
        }
    }
    const QString sheetFile = QDir(dir).filePath(QStringLiteral("sheet.png"));
    sheet.save(sheetFile);

    PictureCharacterDialog dialog(QStringLiteral("Nila")); // not shown: a missing file would ask
    EXPECT_FALSE(dialog.problem().isEmpty()); // no pictures yet
    ASSERT_EQ(dialog.addFiles({stand, walk, QDir(dir).filePath(QStringLiteral("missing.png"))}), 2);
    EXPECT_EQ(dialog.item(0).role, kStandRole);
    EXPECT_EQ(dialog.item(1).role, QStringLiteral("walk"));
    // The white background is gone and the picture is cropped.
    EXPECT_EQ(qAlpha(dialog.item(0).image.pixel(0, 0)), 0);
    EXPECT_LT(dialog.item(0).image.width(), 300);
    EXPECT_TRUE(dialog.hint().contains(QStringLiteral("eyes"))) << dialog.hint().toStdString();
    EXPECT_TRUE(dialog.problem().isEmpty());

    // Face marks: three clicks; half-marked pictures must be finished.
    dialog.setCurrent(0);
    dialog.markAt(QPointF(0.6, 0.2)); // clicked the right one first
    EXPECT_FALSE(dialog.problem().isEmpty());
    dialog.markAt(QPointF(0.4, 0.2));
    dialog.markAt(QPointF(0.5, 0.3));
    EXPECT_TRUE(dialog.item(0).hasFace());
    EXPECT_LT(dialog.item(0).leftEye.x(), dialog.item(0).rightEye.x()); // put in order
    EXPECT_TRUE(dialog.problem().isEmpty());

    // A sheet: split into three unused pictures; give one a use.
    ASSERT_EQ(dialog.addSheet(sheetFile), 3);
    EXPECT_EQ(dialog.count(), 5);
    EXPECT_TRUE(dialog.item(2).role.isEmpty()); // there is a standing picture already
    dialog.setRole(4, QStringLiteral("sit"));
    dialog.setRole(3, QStringLiteral("walk")); // takes "walk" from the walking picture
    EXPECT_TRUE(dialog.item(1).role.isEmpty());
    dialog.setScale(4, 0.9);
    const QString shotDir = qEnvironmentVariable("CF_SCREENSHOT_DIR");
    if (!shotDir.isEmpty())
        dialog.grab().save(QDir(shotDir).filePath(QStringLiteral("picture-character-dialog.png")));
    const QList<PictureCharacterDialog::Item> used = dialog.usedItems();
    ASSERT_EQ(used.size(), 3);

    // Making the character adds the pictures as assets.
    const int assetsBefore = f.project().assets().count().value();
    const QString id = f.studio->createPictureCharacter(dialog.name(), used);
    ASSERT_FALSE(id.isEmpty());
    EXPECT_EQ(f.project().assets().count().value(), assetsBefore + 3);
    const Character& c = f.current();
    EXPECT_EQ(c.name, QStringLiteral("Nila"));
    EXPECT_TRUE(c.isPictureCharacter());
    ASSERT_EQ(c.pictures.size(), 3);
    EXPECT_TRUE(findPicture(c, kStandRole)->hasFace());
    EXPECT_DOUBLE_EQ(findPicture(c, QStringLiteral("sit"))->scale, 0.9);
    EXPECT_FALSE(f.child<QPushButton>(QStringLiteral("EditPicturesButton"))->isHidden());
    for (const CharacterPicture& p : c.pictures)
        EXPECT_FALSE(f.project().assetImages().image(p.assetId).isNull());
    f.screenshot(QStringLiteral("picture-character-studio"));

    // Changing the pictures: existing ones are kept, one undo step.
    QList<PictureCharacterDialog::Item> items = f.studio->currentPictures();
    ASSERT_EQ(items.size(), 3);
    EXPECT_FALSE(items.at(0).image.isNull());
    items[2].role = faceRole(QStringLiteral("happy"));
    ASSERT_TRUE(f.studio->setPictures(items));
    EXPECT_EQ(f.project().assets().count().value(), assetsBefore + 3); // nothing new imported
    EXPECT_NE(findPicture(f.current(), faceRole(QStringLiteral("happy"))), nullptr);
    f.undoAction()->trigger();
    EXPECT_EQ(findPicture(f.current(), faceRole(QStringLiteral("happy"))), nullptr);
    EXPECT_NE(findPicture(f.current(), QStringLiteral("sit")), nullptr);
}

// The fix-up brush in the picture dialog (TD-048): strokes change the
// picture, right-click takes a colour, and Undo puts it back.
TEST(CharacterStudio, PictureFixUpBrush)
{
    StudioFixture f;
    const QString stand = writePerson(f.tmp->path(), QStringLiteral("stand.png"), QColor(200, 40, 40), 200, 400);
    PictureCharacterDialog dialog(QStringLiteral("Nila"));
    ASSERT_EQ(dialog.addFiles({stand}), 1);
    dialog.setCurrent(0);
    const QImage before = dialog.item(0).image;
    EXPECT_FALSE(dialog.canUndoPictureEdit());

    dialog.setClickMode(PictureCharacterDialog::ClickMode::Brush);
    EXPECT_TRUE(dialog.clickHint().contains(QStringLiteral("Drag"))) << dialog.clickHint().toStdString();
    // Take the shirt colour, then paint the face with it.
    dialog.pickColourAt(QPointF(0.5, 0.7));
    EXPECT_EQ(dialog.brushMode(), BrushMode::Paint);
    EXPECT_EQ(dialog.brushColour(), QColor(200, 40, 40));
    ASSERT_TRUE(dialog.brushAt({QPointF(0.5, 0.2)}, 6));
    const QImage& after = dialog.item(0).image;
    EXPECT_EQ(after.pixelColor(after.width() / 2, int(after.height() * 0.2)), QColor(200, 40, 40));
    EXPECT_TRUE(dialog.item(0).assetId.isEmpty());
    EXPECT_TRUE(dialog.canUndoPictureEdit());
    auto* kind = dialog.findChild<QComboBox*>(QStringLiteral("BrushKind"));
    ASSERT_NE(kind, nullptr);
    EXPECT_TRUE(kind->isEnabled());

    // Erase from the box of brush kinds; a click is a dab.
    kind->setCurrentIndex(kind->findData(int(BrushMode::Erase)));
    EXPECT_EQ(dialog.brushMode(), BrushMode::Erase);
    dialog.clickAt(QPointF(0.5, 0.7));
    EXPECT_LT(qAlpha(dialog.item(0).image.pixel(dialog.item(0).image.width() / 2,
                                                int(dialog.item(0).image.height() * 0.7))), 10);

    // Undo twice: back to the first picture.
    EXPECT_TRUE(dialog.undoPictureEdit());
    EXPECT_TRUE(dialog.undoPictureEdit());
    EXPECT_EQ(dialog.item(0).image, before);
    EXPECT_FALSE(dialog.undoPictureEdit());
}

// Small pictures are made 4x bigger and sharper (TD-039): with the AI
// upscaler (here the stand-in program) in the background, else the simple way.
TEST(CharacterStudio, PicturesAreMadeSharper)
{
    StudioFixture f;
    const QString dir = f.tmp->path();
    const QString stand = writePerson(dir, QStringLiteral("stand.png"), QColor(200, 40, 40), 120, 260);
    const QString walk = writePerson(dir, QStringLiteral("walk.png"), QColor(40, 160, 40), 120, 260);
    const QString big = writePerson(dir, QStringLiteral("big.png"), QColor(40, 40, 160), 600, 1300);

    // A drawing folder with the stand-in program and an upscaler model.
    const QDir root(QDir(dir).filePath(QStringLiteral("Drawing")));
    ASSERT_TRUE(QDir().mkpath(root.filePath(QStringLiteral("engine"))));
    ASSERT_TRUE(QDir().mkpath(root.filePath(QStringLiteral("upscale"))));
    ASSERT_TRUE(QFile::copy(QStringLiteral(CF_FAKE_DRAW), root.filePath(QStringLiteral("engine/sd-cli.exe"))));
    {
        QFile m(root.filePath(QStringLiteral("upscale/anime.pth")));
        ASSERT_TRUE(m.open(QIODevice::WriteOnly));
        ASSERT_TRUE(m.resize(2 * 1024 * 1024));
    }

    PictureCharacterDialog dialog(QStringLiteral("Nila"));
    EXPECT_FALSE(dialog.canUpscaleWithAi());
    dialog.setDrawingFolder(root.path());
    EXPECT_TRUE(dialog.canUpscaleWithAi());
    ASSERT_EQ(dialog.addFiles({stand, walk, big}), 3);
    dialog.setCurrent(0);
    dialog.markAt(QPointF(0.4, 0.2));
    dialog.markAt(QPointF(0.6, 0.2));
    dialog.markAt(QPointF(0.5, 0.3));
    const PictureCharacterDialog::Item before = dialog.item(0);
    EXPECT_TRUE(dialog.hint().contains(QStringLiteral("Sharper"))) << dialog.hint().toStdString();
    // The big picture is sharp enough already.
    EXPECT_EQ(dialog.smallPictures(), (QList<int>{0, 1}));
    auto* all = dialog.findChild<QPushButton*>(QStringLiteral("SharpenSmallPictures"));
    ASSERT_TRUE(all);
    EXPECT_TRUE(all->isEnabled());

    bool finished = false;
    QObject::connect(&dialog, &PictureCharacterDialog::sharpeningFinished, [&] { finished = true; });
    all->click();
    EXPECT_TRUE(dialog.isSharpening());
    EXPECT_FALSE(dialog.findChild<QPushButton*>(QStringLiteral("PictureCharacterOk"))->isEnabled());
    EXPECT_TRUE(QTest::qWaitFor([&] { return finished; }, 30000));
    EXPECT_FALSE(dialog.isSharpening());
    for (int i : {0, 1}) {
        EXPECT_TRUE(dialog.item(i).sharpened);
        EXPECT_EQ(dialog.item(i).image.height(), before.image.height() * 4);
    }
    EXPECT_FALSE(dialog.item(2).sharpened);
    // Face marks and see-through parts stay.
    EXPECT_EQ(dialog.item(0).leftEye, before.leftEye);
    EXPECT_EQ(dialog.item(0).mouth, before.mouth);
    EXPECT_EQ(qAlpha(dialog.item(0).image.pixel(0, 0)), 0);
    EXPECT_TRUE(dialog.smallPictures().isEmpty());
    EXPECT_FALSE(all->isEnabled());
    auto* status = dialog.findChild<QLabel*>(QStringLiteral("SharpenStatus"));
    ASSERT_TRUE(status);
    EXPECT_TRUE(status->text().contains(QStringLiteral("2 picture"))) << status->text().toStdString();
    EXPECT_TRUE(dialog.problem().isEmpty());

    // A changed picture is saved as a new asset when the character is made.
    const int assetsBefore = f.project().assets().count().value();
    ASSERT_FALSE(f.studio->createPictureCharacter(dialog.name(), dialog.usedItems()).isEmpty());
    // (The stand-in makes the same orange picture for both, kept once.)
    EXPECT_EQ(f.project().assets().count().value(), assetsBefore + 2);
    const QImage saved = f.project().assetImages().image(f.current().pictures.at(0).assetId);
    EXPECT_EQ(saved.height(), before.image.height() * 4);

    // Without an upscaler: the simple way, at once.
    PictureCharacterDialog plain(QStringLiteral("Ravi"));
    plain.setDrawingFolder(QDir(dir).filePath(QStringLiteral("nothing-here")));
    ASSERT_EQ(plain.addFiles({stand}), 1);
    const int h = plain.item(0).image.height();
    plain.makeSharper({0});
    EXPECT_FALSE(plain.isSharpening());
    EXPECT_TRUE(plain.item(0).sharpened);
    EXPECT_EQ(plain.item(0).image.height(), h * 4);
    EXPECT_TRUE(plain.findChild<QLabel*>(QStringLiteral("SharpenStatus"))->text().contains(QStringLiteral("simple")));
}

// Fixing what was placed wrong (TD-052): a joint or face mark is dragged
// to its place with the mouse, one undo step each; a click away from them
// no longer starts the marking again.
TEST(CharacterStudio, MisplacedJointsAndMarksAreDragged)
{
    StudioFixture f;
    const QString stand = writePerson(f.tmp->path(), QStringLiteral("stand.png"), QColor(200, 40, 40), 300, 700);
    PictureCharacterDialog dialog(QStringLiteral("Nila"));
    ASSERT_EQ(dialog.addFiles({stand}), 1);
    dialog.setCurrent(0);
    dialog.resize(900, 700);
    dialog.show();
    ASSERT_TRUE(QTest::qWaitForWindowExposed(&dialog));

    dialog.setClickMode(PictureCharacterDialog::ClickMode::Joints);
    const QList<QPointF> joints{{0.5, 0.33}, {0.3, 0.36}, {0.25, 0.5}, {0.22, 0.62}, {0.7, 0.36}, {0.75, 0.5}, {0.78, 0.62},
                                {0.4, 0.62}, {0.4, 0.78}, {0.4, 0.95}, {0.6, 0.62}, {0.6, 0.78}, {0.6, 0.95}};
    for (const QPointF& j : joints)
        dialog.clickAt(j);
    ASSERT_TRUE(dialog.item(0).isRigged());
    EXPECT_TRUE(dialog.clickHint().contains(QStringLiteral("Drag"))) << dialog.clickHint().toStdString();
    // A click away from the joints changes nothing now.
    dialog.clickAt(QPointF(0.1, 0.1));
    EXPECT_EQ(dialog.item(0).joints, joints);

    // Drag the left elbow (joint 2) with the mouse.
    auto* preview = dialog.findChild<QWidget*>(QStringLiteral("PicturePreview"));
    ASSERT_NE(preview, nullptr);
    QTest::qWait(50); // the longer hint lays the window out again
    const QImage& image = dialog.item(0).image;
    QSizeF shown = image.size();
    shown.scale(QSizeF(preview->size()) - QSizeF(16, 16), Qt::KeepAspectRatio);
    const QRectF r(QPointF((preview->width() - shown.width()) / 2, (preview->height() - shown.height()) / 2), shown);
    auto onScreen = [&](const QPointF& fr) {
        return QPoint(int(std::lround(r.left() + fr.x() * r.width())), int(std::lround(r.top() + fr.y() * r.height())));
    };
    const QPoint from = onScreen(joints[2]);
    const QPoint to = onScreen(QPointF(0.18, 0.47));
    QTest::mouseMove(preview, from);
    QTest::mousePress(preview, Qt::LeftButton, {}, from);
    QTest::mouseMove(preview, (from + to) / 2);
    QTest::mouseMove(preview, to);
    QTest::mouseRelease(preview, Qt::LeftButton, {}, to);
    const QPointF moved = dialog.item(0).joints.at(2);
    EXPECT_NEAR(moved.x(), 0.18, 0.01);
    EXPECT_NEAR(moved.y(), 0.47, 0.01);
    for (int i : {0, 1, 3, 12})
        EXPECT_EQ(dialog.item(0).joints.at(i), joints[i]); // the others stay
    EXPECT_TRUE(dialog.item(0).isRigged());
    if (const QString dir = qEnvironmentVariable("CF_SCREENSHOT_DIR"); !dir.isEmpty()) {
        QTest::mouseMove(preview, to);
        dialog.grab().save(QDir(dir).filePath(QStringLiteral("picture-drag-joint.png")));
    }

    // The arrow keys nudge the chosen joint a pixel at a time (Shift: ten);
    // a run of nudges is one undo step.
    const QPointF dragged = dialog.item(0).joints.at(2);
    preview->setFocus();
    QTest::keyClick(preview, Qt::Key_Right);
    QTest::keyClick(preview, Qt::Key_Right);
    QTest::keyClick(preview, Qt::Key_Down, Qt::ShiftModifier);
    EXPECT_NEAR((dialog.item(0).joints.at(2).x() - dragged.x()) * r.width(), 2.0, 0.01);
    EXPECT_NEAR((dialog.item(0).joints.at(2).y() - dragged.y()) * r.height(), 10.0, 0.01);
    EXPECT_TRUE(dialog.undoPictureEdit());
    EXPECT_EQ(dialog.item(0).joints.at(2), dragged);

    // A press away from every joint is no drag.
    const QImage beforeMiss = dialog.item(0).image;
    QTest::mouseClick(preview, Qt::LeftButton, {}, onScreen(QPointF(0.05, 0.05)));
    EXPECT_NEAR(dialog.item(0).joints.at(2).x(), 0.18, 0.01);

    // Undo puts the elbow back.
    auto* undo = dialog.findChild<QPushButton*>(QStringLiteral("UndoPictureEdit"));
    ASSERT_NE(undo, nullptr);
    EXPECT_TRUE(undo->isVisible());
    undo->click();
    EXPECT_EQ(dialog.item(0).joints, joints);

    // The face: three clicks, then dragging; moving an eye past the other
    // keeps left on the left.
    dialog.setClickMode(PictureCharacterDialog::ClickMode::Face);
    dialog.clickAt(QPointF(0.4, 0.2));
    dialog.clickAt(QPointF(0.6, 0.2));
    dialog.clickAt(QPointF(0.5, 0.3));
    ASSERT_TRUE(dialog.item(0).hasFace());
    dialog.clickAt(QPointF(0.5, 0.5)); // nothing now
    EXPECT_EQ(dialog.item(0).mouth, QPointF(0.5, 0.3));
    EXPECT_TRUE(dialog.movePoint(PictureCharacterDialog::MouthHandle, QPointF(0.5, 0.28)));
    EXPECT_EQ(dialog.item(0).mouth, QPointF(0.5, 0.28));
    EXPECT_TRUE(dialog.movePoint(PictureCharacterDialog::LeftEyeHandle, QPointF(0.7, 0.21)));
    EXPECT_EQ(dialog.item(0).leftEye, QPointF(0.6, 0.2));
    EXPECT_EQ(dialog.item(0).rightEye, QPointF(0.7, 0.21));
    EXPECT_FALSE(dialog.movePoint(99, QPointF(0.5, 0.5))); // no such point
    EXPECT_TRUE(dialog.undoPictureEdit());
    EXPECT_TRUE(dialog.undoPictureEdit());
    EXPECT_EQ(dialog.item(0).mouth, QPointF(0.5, 0.3));
    EXPECT_EQ(dialog.item(0).leftEye, QPointF(0.4, 0.2));
    // Clear Face starts again.
    dialog.clearMarks(0);
    dialog.clickAt(QPointF(0.45, 0.2));
    EXPECT_EQ(dialog.item(0).leftEye, QPointF(0.45, 0.2));
}

// Joints make a picture bend smoothly (TD-040); background left inside a
// picture can be erased.
TEST(CharacterStudio, PicturesGetJointsAndBend)
{
    StudioFixture f;
    const QString dir = f.tmp->path();
    // A person with a white hole inside its body (background left there).
    const QString file = QDir(dir).filePath(QStringLiteral("holey.png"));
    {
        QImage img(300, 700, QImage::Format_RGB32);
        img.fill(Qt::white);
        QPainter p(&img);
        p.setPen(QPen(Qt::black, 3));
        p.setBrush(QColor(200, 40, 40));
        p.drawRect(QRectF(90, 245, 120, 385));
        p.setBrush(Qt::white);
        p.drawEllipse(QPointF(150, 430), 30, 30);
        p.setBrush(QColor(0xE8, 0xB0, 0x88));
        p.drawEllipse(QRectF(90, 56, 120, 182));
        p.end();
        img.save(file);
    }
    PictureCharacterDialog dialog(QStringLiteral("Nila"));
    ASSERT_EQ(dialog.addFiles({file, writePerson(dir, QStringLiteral("walk.png"), QColor(40, 160, 40), 300, 700)}), 2);
    dialog.setCurrent(0);
    const QImage before = dialog.item(0).image;

    // Erase: a click on the white hole clears it; a click on clear does nothing.
    dialog.setClickMode(PictureCharacterDialog::ClickMode::Erase);
    const QSize size = before.size();
    // The hole's middle on the cropped picture.
    QPoint hole;
    for (int y = 0; y < size.height() && hole.isNull(); ++y)
        for (int x = size.width() / 3; x < size.width() * 2 / 3 && hole.isNull(); ++x)
            if (before.pixelColor(x, y) == QColor(Qt::white) && y > size.height() / 2)
                hole = QPoint(x, y);
    ASSERT_FALSE(hole.isNull());
    dialog.clickAt(QPointF((hole.x() + 0.5) / size.width(), (hole.y() + 0.5) / size.height()));
    EXPECT_EQ(qAlpha(dialog.item(0).image.pixel(hole)), 0);
    EXPECT_EQ(qAlpha(dialog.item(0).image.pixel(size.width() / 2, size.height() - 20)), 255); // body kept
    EXPECT_FALSE(dialog.eraseAt(QPointF(0.01, 0.01)));

    // Joints: thirteen clicks in order, named in the hint.
    dialog.setClickMode(PictureCharacterDialog::ClickMode::Joints);
    EXPECT_TRUE(dialog.findChild<QLabel*>(QStringLiteral("PictureMarkHint"))->text().contains(QStringLiteral("Neck")));
    const QList<QPointF> joints{{0.5, 0.33}, {0.3, 0.36}, {0.25, 0.5}, {0.22, 0.62}, {0.7, 0.36}, {0.75, 0.5}, {0.78, 0.62},
                                {0.4, 0.62}, {0.4, 0.78}, {0.4, 0.95}, {0.6, 0.62}, {0.6, 0.78}, {0.6, 0.95}};
    for (int i = 0; i < 5; ++i)
        dialog.clickAt(joints[i]);
    EXPECT_FALSE(dialog.problem().isEmpty()); // half done
    EXPECT_TRUE(dialog.findChild<QLabel*>(QStringLiteral("PictureMarkHint"))->text().contains(QStringLiteral("6 of 13")));
    for (int i = 5; i < joints.size(); ++i)
        dialog.clickAt(joints[i]);
    ASSERT_TRUE(dialog.item(0).isRigged());
    EXPECT_TRUE(dialog.problem().isEmpty());
    EXPECT_TRUE(dialog.findChild<QListWidget*>(QStringLiteral("PictureList"))->item(0)->text().contains(QStringLiteral("bends")));
    dialog.setFacing(0, 1);
    EXPECT_EQ(dialog.item(0).facing, 1);
    // A face click mode still marks the face.
    dialog.setClickMode(PictureCharacterDialog::ClickMode::Face);
    dialog.clickAt(QPointF(0.4, 0.18));
    EXPECT_EQ(dialog.item(0).leftEye, QPointF(0.4, 0.18));
    dialog.clearMarks(0);

    // Trying a move draws the picture moving.
    auto* tryMove = dialog.findChild<QComboBox*>(QStringLiteral("PictureTryMove"));
    ASSERT_TRUE(tryMove);
    EXPECT_TRUE(tryMove->isEnabled());
    for (auto move : {PictureCharacterDialog::TryMove::Walk, PictureCharacterDialog::TryMove::Wave,
                      PictureCharacterDialog::TryMove::Cheer, PictureCharacterDialog::TryMove::Squat}) {
        dialog.setTryMove(move);
        EXPECT_FALSE(dialog.grab().isNull());
    }
    const QString shotDir = qEnvironmentVariable("CF_SCREENSHOT_DIR");
    if (!shotDir.isEmpty())
        dialog.grab().save(QDir(shotDir).filePath(QStringLiteral("picture-joints-dialog.png")));
    dialog.setTryMove(PictureCharacterDialog::TryMove::None);
    dialog.setCurrent(1);
    EXPECT_FALSE(tryMove->isEnabled()); // the other picture has no joints

    // Saved with the character and back for editing.
    ASSERT_FALSE(f.studio->createPictureCharacter(dialog.name(), dialog.usedItems()).isEmpty());
    const CharacterPicture* stand = findPicture(f.current(), kStandRole);
    ASSERT_TRUE(stand);
    EXPECT_TRUE(stand->isRigged());
    EXPECT_EQ(stand->facing, 1);
    EXPECT_EQ(qAlpha(f.project().assetImages().image(stand->assetId).pixel(hole)), 0);
    const QList<PictureCharacterDialog::Item> again = f.studio->currentPictures();
    ASSERT_FALSE(again.isEmpty());
    EXPECT_EQ(again.at(0).joints.size(), kRigJointCount);
    dialog.clearJoints(0);
    EXPECT_TRUE(dialog.item(0).joints.isEmpty());
}

// A T-pose picture gets its joints by itself (TD-046).
TEST(CharacterStudio, TPosePicturesGetTheirJoints)
{
    StudioFixture f;
    const QString dir = f.tmp->path();
    const QString file = QDir(dir).filePath(QStringLiteral("tpose.png"));
    {
        QImage img(400, 420, QImage::Format_RGB32);
        img.fill(Qt::white);
        QPainter p(&img);
        p.setPen(QPen(QColor(200, 40, 40), 16, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(20, 110), QPointF(380, 110));
        p.setPen(QPen(QColor(60, 40, 120), 26, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(185, 250), QPointF(170, 400));
        p.drawLine(QPointF(215, 250), QPointF(230, 400));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(40, 60, 200));
        p.drawRect(QRectF(160, 95, 80, 160));
        p.setBrush(QColor(230, 200, 60));
        p.drawEllipse(QPointF(200, 55), 32, 36);
        p.drawRect(QRectF(192, 85, 16, 14));
        p.end();
        img.save(file);
    }
    PictureCharacterDialog dialog(QStringLiteral("Nila"));
    ASSERT_EQ(dialog.addFiles({file, writePerson(dir, QStringLiteral("person.png"), QColor(40, 160, 40), 300, 700)}), 2);
    EXPECT_TRUE(dialog.item(0).isRigged()); // found at once
    EXPECT_FALSE(dialog.item(1).isRigged()); // not a T-pose
    EXPECT_TRUE(dialog.findChild<QListWidget*>(QStringLiteral("PictureList"))->item(0)->text().contains(QStringLiteral("bends")));
    dialog.clearJoints(0);
    EXPECT_FALSE(dialog.item(0).isRigged());
    EXPECT_TRUE(dialog.findJoints(0));
    EXPECT_TRUE(dialog.item(0).isRigged());
    EXPECT_FALSE(dialog.findJoints(1));
}
