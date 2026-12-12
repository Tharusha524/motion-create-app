#include "core/assets/AssetManager.h"
#include "core/assets/AssetModelCache.h"
#include "core/character/CharacterLibrary.h"
#include "core/project/Project.h"
#include "core/project/ProjectManager.h"
#include "core/scene/SceneLibrary.h"
#include "core/scene/SceneTemplates.h"
#include "core/settings/AppSettings.h"
#include "support/TestSupport.h"
#include "ui/MainWindow.h"
#include "ui/scene/SceneCanvas.h"
#include "ui/theme/ThemeManager.h"
#include "ui/workspaces/AssetLibraryWorkspace.h"
#include "ui/workspaces/SceneStudioWorkspace.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QDropEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMimeData>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalSpy>
#include <QStackedWidget>
#include <QTest>
#include <QToolButton>
#include <QUndoStack>

#include <gtest/gtest.h>

using namespace cf;
using namespace cf::scene;
using namespace cf::ui;

namespace {

struct SceneFixture {
    std::unique_ptr<QTemporaryDir> tmp = test::makeTempDir();
    std::unique_ptr<AppSettings> settings =
        AppSettings::createAt(QDir(tmp->path()).filePath(QStringLiteral("settings.ini")));
    ThemeManager theme;
    ProjectManager projects{*settings};
    std::unique_ptr<MainWindow> window;
    SceneStudioWorkspace* studio = nullptr;

    explicit SceneFixture(bool withProject = true)
    {
        theme.apply(settings->theme());
        window = std::make_unique<MainWindow>(projects, *settings, theme);
        window->resize(1440, 860);
        studio = qobject_cast<SceneStudioWorkspace*>(window->workspace(QStringLiteral("scene")));
        if (withProject) {
            EXPECT_TRUE(projects
                            .createProject(QDir(tmp->path()).filePath(QStringLiteral("projects")),
                                           QStringLiteral("Scene Test"), {1280, 720, 24})
                            .ok());
        }
        window->showWorkspace(QStringLiteral("scene"));
        window->show();
        QCoreApplication::processEvents();
    }
    ~SceneFixture()
    {
        projects.closeProject();
        window.reset();
    }

    Project& project() { return *projects.current(); }
    SceneLibrary& lib() { return project().scenes(); }
    QUndoStack& undo() { return *project().undoStack(); }
    const Scene& current() { return *lib().find(studio->currentSceneId()); }
    const SceneObject& selected() { return *current().object(studio->selectedObjectId()); }
    template <typename T>
    T* child(const QString& name)
    {
        T* w = window->findChild<T*>(name);
        EXPECT_NE(w, nullptr) << name.toStdString();
        return w;
    }
    QString addCharacter(const QString& name)
    {
        auto id = project().characters().add(character::makeCharacter(name));
        EXPECT_TRUE(id.ok());
        return id.ok() ? id.value() : QString();
    }
    QListWidgetItem* paletteItem(QListWidget* list, const QString& payloadPrefix)
    {
        for (int i = 0; i < list->count(); ++i) {
            if (list->item(i)->data(Qt::UserRole + 2).toString().startsWith(payloadPrefix))
                return list->item(i);
        }
        return nullptr;
    }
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

TEST(SceneStudio, ReplacesThePlaceholderAndNeedsAProject)
{
    SceneFixture f(false);
    ASSERT_NE(f.studio, nullptr);
    EXPECT_EQ(f.window->currentWorkspaceId(), QStringLiteral("scene"));
    EXPECT_TRUE(f.studio->currentSceneId().isEmpty());
    EXPECT_FALSE(f.studio->canvas()->scene().has_value());
}

TEST(SceneStudio, NewSceneFromTemplateWithUndo)
{
    SceneFixture f;
    const QString id = f.studio->createScene(QStringLiteral("park"));
    ASSERT_FALSE(id.isEmpty());
    EXPECT_EQ(f.lib().count(), 1);
    EXPECT_EQ(f.current().name, QStringLiteral("Sunny park"));
    ASSERT_TRUE(f.studio->canvas()->scene().has_value());
    EXPECT_EQ(f.studio->layerList()->count(), f.current().objects.size());
    EXPECT_EQ(f.studio->sceneList()->count(), 1);
    EXPECT_FALSE(f.studio->sceneList()->item(0)->icon().isNull()) << "scene thumbnail";
    EXPECT_TRUE(f.project().isDirty());

    // The New Scene button offers every template.
    auto* button = f.child<QPushButton>(QStringLiteral("NewSceneButton"));
    ASSERT_NE(button->menu(), nullptr);
    EXPECT_EQ(button->menu()->actions().size(), sceneTemplates().size());

    f.undo().undo();
    EXPECT_EQ(f.lib().count(), 0);
    EXPECT_FALSE(f.studio->canvas()->scene().has_value());
    f.undo().redo();
    EXPECT_EQ(f.studio->currentSceneId(), id);
}

TEST(SceneStudio, AddCharactersImagesAndShapesFromThePalette)
{
    SceneFixture f;
    f.addCharacter(QStringLiteral("Mia"));
    f.studio->createScene(QStringLiteral("blank"));

    QListWidgetItem* mia = f.paletteItem(f.studio->characterPalette(), QStringLiteral("character:"));
    ASSERT_NE(mia, nullptr) << "palette lists the new character";
    emit f.studio->characterPalette()->itemDoubleClicked(mia);
    ASSERT_EQ(f.current().objects.size(), 1);
    EXPECT_EQ(f.selected().kind, SceneObjectKind::Character);
    EXPECT_EQ(f.selected().name, QStringLiteral("Mia"));
    // Feet near the bottom of the camera frame, centred.
    EXPECT_NEAR(f.selected().position.x(), 640, 1);
    EXPECT_GT(f.selected().position.y(), 600);

    QListWidgetItem* ellipse = f.paletteItem(f.studio->shapePalette(), QStringLiteral("shape:ellipse"));
    ASSERT_NE(ellipse, nullptr);
    emit f.studio->shapePalette()->itemDoubleClicked(ellipse);
    ASSERT_EQ(f.current().objects.size(), 2);
    EXPECT_EQ(f.selected().shape, ShapeType::Ellipse);

    // Drag and drop onto the canvas puts the object where it was dropped.
    SceneCanvas* canvas = f.studio->canvas();
    const QPointF target = canvas->mapFromScene(QPointF(300, 200));
    QMimeData mime;
    mime.setData(kSceneItemMimeType, "shape:triangle");
    QDragEnterEvent enter(target.toPoint(), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(canvas, &enter);
    EXPECT_TRUE(enter.isAccepted());
    QDropEvent drop(target, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(canvas, &drop);
    ASSERT_EQ(f.current().objects.size(), 3);
    EXPECT_EQ(f.selected().shape, ShapeType::Triangle);
    EXPECT_NEAR(f.selected().position.x(), 300, 2);
    EXPECT_NEAR(f.selected().position.y(), 200, 2);

    EXPECT_FALSE(f.studio->addItem(QStringLiteral("character:does-not-exist")).size());
    EXPECT_EQ(f.current().objects.size(), 3);
}

TEST(SceneStudio, DraggingOnTheCanvasIsOneUndoStep)
{
    SceneFixture f;
    f.studio->createScene(QStringLiteral("blank"));
    const QString id = f.studio->addItem(QStringLiteral("shape:rectangle"), QPointF(640, 360));
    ASSERT_FALSE(id.isEmpty());
    SceneCanvas* canvas = f.studio->canvas();
    f.studio->selectObject(QString());
    const int steps = f.undo().count();

    const QPoint start = canvas->mapFromScene(QPointF(640, 360)).toPoint();
    const QPoint end = canvas->mapFromScene(QPointF(740, 410)).toPoint();
    QTest::mousePress(canvas, Qt::LeftButton, {}, start);
    EXPECT_EQ(f.studio->selectedObjectId(), id) << "click selects";
    for (int i = 1; i <= 5; ++i)
        QTest::mouseMove(canvas, start + (end - start) * i / 5);
    EXPECT_EQ(f.undo().count(), steps) << "no undo step while dragging";
    QTest::mouseRelease(canvas, Qt::LeftButton, {}, end);

    EXPECT_EQ(f.undo().count(), steps + 1);
    EXPECT_NEAR(f.selected().position.x(), 740, 3);
    EXPECT_NEAR(f.selected().position.y(), 410, 3);
    EXPECT_TRUE(f.undo().undoText().startsWith(QStringLiteral("Move")));

    // Arrow keys nudge; repeated nudges merge into one step.
    QTest::keyClick(canvas, Qt::Key_Right);
    QTest::keyClick(canvas, Qt::Key_Right, Qt::ShiftModifier);
    EXPECT_EQ(f.undo().count(), steps + 2);
    EXPECT_NEAR(f.selected().position.x(), 751, 3);

    f.undo().undo();
    f.undo().undo();
    EXPECT_NEAR(f.current().object(id)->position.x(), 640, 0.01);

    // Clicking empty space clears the selection.
    QTest::mouseClick(canvas, Qt::LeftButton, {}, canvas->mapFromScene(QPointF(50, 50)).toPoint());
    EXPECT_TRUE(f.studio->selectedObjectId().isEmpty());
    EXPECT_EQ(f.studio->propertiesStack()->currentIndex(), 0) << "scene properties when nothing is selected";
}

TEST(SceneStudio, RotateAndScaleHandles)
{
    SceneFixture f;
    f.studio->createScene(QStringLiteral("blank"));
    const QString id = f.studio->addItem(QStringLiteral("shape:rectangle"), QPointF(640, 360));
    SceneCanvas* canvas = f.studio->canvas();
    const SceneObject start = f.selected();
    const QRectF bounds = objectBounds(start, canvas->context());

    // Bottom-right corner handle: drag outwards to double the distance.
    const QPointF corner = bounds.bottomRight();
    const QPointF farther = start.position + (corner - start.position) * 2;
    QTest::mousePress(canvas, Qt::LeftButton, {}, canvas->mapFromScene(corner).toPoint());
    QTest::mouseMove(canvas, canvas->mapFromScene(farther).toPoint());
    QTest::mouseRelease(canvas, Qt::LeftButton, {}, canvas->mapFromScene(farther).toPoint());
    EXPECT_NEAR(f.current().object(id)->scale, start.scale * 2, 0.1);
    EXPECT_TRUE(f.undo().undoText().startsWith(QStringLiteral("Resize")));
    f.undo().undo();

    // Rotate handle sits above the top edge; drag it to the right side.
    const QPointF topMid = canvas->mapFromScene(QPointF(start.position.x(), bounds.top()));
    const QPoint handle = (topMid + QPointF(0, -26)).toPoint();
    const QPoint right = canvas->mapFromScene(start.position + QPointF(400, 0)).toPoint();
    QTest::mousePress(canvas, Qt::LeftButton, {}, handle);
    QTest::mouseMove(canvas, right);
    QTest::mouseRelease(canvas, Qt::LeftButton, Qt::ShiftModifier, right);
    EXPECT_NEAR(f.current().object(id)->rotation, 90, 2);
}

TEST(SceneStudio, LayersVisibilityLockOrderDuplicateDelete)
{
    SceneFixture f;
    f.studio->createScene(QStringLiteral("blank"));
    const QString a = f.studio->addItem(QStringLiteral("shape:rectangle"), QPointF(400, 300));
    const QString b = f.studio->addItem(QStringLiteral("shape:ellipse"), QPointF(500, 300));
    ASSERT_EQ(f.studio->layerList()->count(), 2);
    EXPECT_EQ(f.studio->layerList()->item(0)->data(Qt::UserRole + 1).toString(), b) << "front at top";

    // Order
    f.studio->selectObject(a);
    f.child<QPushButton>(QStringLiteral("LayerUp"))->click();
    EXPECT_EQ(f.current().objects.last().id, a);
    f.child<QPushButton>(QStringLiteral("LayerDown"))->click();
    EXPECT_EQ(f.current().objects.first().id, a);

    // Visibility through the checkbox
    QListWidgetItem* itemB = f.studio->layerList()->item(0);
    itemB->setCheckState(Qt::Unchecked);
    QCoreApplication::processEvents();
    EXPECT_FALSE(f.current().object(b)->visible);
    f.undo().undo();
    EXPECT_TRUE(f.current().object(b)->visible);

    // Lock: a locked object cannot be clicked on the canvas.
    f.studio->selectObject(b);
    f.child<QPushButton>(QStringLiteral("LayerLock"))->click();
    EXPECT_TRUE(f.current().object(b)->locked);
    f.studio->selectObject(QString());
    QTest::mouseClick(f.studio->canvas(), Qt::LeftButton, {},
                      f.studio->canvas()->mapFromScene(QPointF(500, 300)).toPoint());
    EXPECT_NE(f.studio->selectedObjectId(), b);

    // Duplicate (button and Ctrl+D) and delete
    f.studio->selectObject(a);
    f.child<QPushButton>(QStringLiteral("LayerDuplicate"))->click();
    EXPECT_EQ(f.current().objects.size(), 3);
    EXPECT_TRUE(f.selected().name.endsWith(QStringLiteral("copy")));
    // Shortcuts only fire in the active window.
    f.window->activateWindow();
    ASSERT_TRUE(QTest::qWaitForWindowActive(f.window.get()));
    f.studio->canvas()->setFocus();
    QTest::keyClick(f.studio->canvas(), Qt::Key_D, Qt::ControlModifier);
    EXPECT_EQ(f.current().objects.size(), 4);
    QTest::keyClick(f.studio->canvas(), Qt::Key_Delete);
    EXPECT_EQ(f.current().objects.size(), 3);
    EXPECT_TRUE(f.studio->selectedObjectId().isEmpty()) << "deleted object is no longer selected";
    EXPECT_FALSE(f.child<QPushButton>(QStringLiteral("LayerDelete"))->isEnabled());
    f.studio->selectObject(a);
    f.child<QPushButton>(QStringLiteral("LayerDelete"))->click();
    EXPECT_EQ(f.current().objects.size(), 2);
}

TEST(SceneStudio, PropertiesEditObjectAndCamera)
{
    SceneFixture f;
    f.studio->createScene(QStringLiteral("blank"));
    const QString id = f.studio->addItem(QStringLiteral("shape:rectangle"), QPointF(400, 300));
    ASSERT_EQ(f.studio->propertiesStack()->currentIndex(), 1);

    f.child<QDoubleSpinBox>(QStringLiteral("ObjectX"))->setValue(123);
    f.child<QDoubleSpinBox>(QStringLiteral("ObjectRotation"))->setValue(45);
    f.child<QDoubleSpinBox>(QStringLiteral("ObjectScale"))->setValue(150);
    f.child<QDoubleSpinBox>(QStringLiteral("ObjectOpacity"))->setValue(40);
    f.child<QCheckBox>(QStringLiteral("ObjectFlip"))->setChecked(true);
    f.child<QDoubleSpinBox>(QStringLiteral("ObjectWidth"))->setValue(222);
    f.child<QDoubleSpinBox>(QStringLiteral("ObjectDepth"))->setValue(0.4);
    const SceneObject& o = *f.current().object(id);
    EXPECT_DOUBLE_EQ(o.depth, 0.4);
    EXPECT_DOUBLE_EQ(o.position.x(), 123);
    EXPECT_DOUBLE_EQ(o.rotation, 45);
    EXPECT_DOUBLE_EQ(o.scale, 1.5);
    EXPECT_DOUBLE_EQ(o.opacity, 0.4);
    EXPECT_TRUE(o.flipped);
    EXPECT_DOUBLE_EQ(o.size.width(), 222);

    auto* name = f.child<QLineEdit>(QStringLiteral("ObjectName"));
    name->setText(QStringLiteral("Big box"));
    emit name->editingFinished();
    EXPECT_EQ(f.current().object(id)->name, QStringLiteral("Big box"));

    // Repeated steps of one spin box merge into one undo step.
    auto* x = f.child<QDoubleSpinBox>(QStringLiteral("ObjectX"));
    const int steps = f.undo().count();
    x->stepBy(1);
    x->stepBy(1);
    x->stepBy(1);
    EXPECT_EQ(f.undo().count(), steps + 1);
    EXPECT_DOUBLE_EQ(f.current().object(id)->position.x(), 126);

    // Fill the camera (background helper)
    f.child<QPushButton>(QStringLiteral("AlignFill"))->click();
    EXPECT_EQ(f.current().object(id)->size, QSizeF(1280, 720));
    EXPECT_EQ(f.current().object(id)->position, QPointF(640, 360));

    // Scene properties when nothing is selected
    f.studio->selectObject(QString());
    ASSERT_EQ(f.studio->propertiesStack()->currentIndex(), 0);
    f.child<QDoubleSpinBox>(QStringLiteral("CameraZoom"))->setValue(200);
    f.child<QDoubleSpinBox>(QStringLiteral("CameraX"))->setValue(500);
    EXPECT_DOUBLE_EQ(f.current().camera.zoom, 2.0);
    EXPECT_DOUBLE_EQ(f.current().camera.center.x(), 500);
    auto* sceneName = f.child<QLineEdit>(QStringLiteral("SceneName"));
    sceneName->setText(QStringLiteral("Opening"));
    emit sceneName->editingFinished();
    EXPECT_EQ(f.current().name, QStringLiteral("Opening"));
    f.child<QPushButton>(QStringLiteral("ResetCameraButton"))->click();
    EXPECT_DOUBLE_EQ(f.current().camera.zoom, 1.0);
}

TEST(SceneStudio, CameraFrameCanBeDragged)
{
    SceneFixture f;
    f.studio->createScene(QStringLiteral("blank"));
    SceneCanvas* canvas = f.studio->canvas();
    // Grab the camera frame's left edge (no object there) and drag it.
    const QPoint edge = canvas->mapFromScene(QPointF(0, 360)).toPoint();
    const QPoint moved = edge + QPoint(40, 0);
    QTest::mousePress(canvas, Qt::LeftButton, {}, edge);
    QTest::mouseMove(canvas, moved);
    QTest::mouseRelease(canvas, Qt::LeftButton, {}, moved);
    EXPECT_GT(f.current().camera.center.x(), 640 + 20);
    EXPECT_EQ(f.undo().undoText(), QStringLiteral("Move camera"));
}

TEST(SceneStudio, ScenesSaveReopenAndShowMissingItems)
{
    SceneFixture f;
    const QString charId = f.addCharacter(QStringLiteral("Leo"));
    f.studio->createScene(QStringLiteral("room"));
    f.studio->addItem(QStringLiteral("character:") + charId);
    f.studio->duplicateCurrentScene();
    EXPECT_EQ(f.lib().count(), 2);
    ASSERT_TRUE(f.project().save().ok());

    const QString root = f.project().rootPath();
    f.projects.closeProject();
    EXPECT_FALSE(f.studio->canvas()->scene().has_value());
    ASSERT_TRUE(f.projects.openProject(root).ok());
    EXPECT_EQ(f.lib().count(), 2);
    EXPECT_EQ(f.studio->sceneList()->count(), 2);
    ASSERT_TRUE(f.studio->canvas()->scene().has_value());

    ASSERT_TRUE(f.project().characters().remove(charId).ok());
    const QList<QLabel*> labels = f.studio->findChildren<QLabel*>(QStringLiteral("ErrorText"));
    bool shown = false;
    for (QLabel* l : labels)
        shown = shown || (l->isVisible() && l->text().contains(QStringLiteral("no longer exists")));
    EXPECT_TRUE(shown) << "warns about the deleted character";

    EXPECT_TRUE(f.studio->deleteCurrentScene(false));
    EXPECT_EQ(f.lib().count(), 1);
}

TEST(SceneStudio, BackgroundImportThenUseImageInScene)
{
    SceneFixture f;
    auto* assets = qobject_cast<AssetLibraryWorkspace*>(f.window->workspace(QStringLiteral("assets")));
    ASSERT_NE(assets, nullptr);
    const QString png = test::writePng(f.tmp->path(), QStringLiteral("hill.png"), 640, 200, QColor(80, 160, 60));

    QSignalSpy finished(assets, &AssetLibraryWorkspace::importFinished);
    ASSERT_TRUE(assets->startImport({png}));
    EXPECT_TRUE(assets->isImporting());
    EXPECT_FALSE(assets->startImport({png})) << "one import at a time";
    ASSERT_TRUE(finished.wait(20000));
    EXPECT_FALSE(assets->isImporting());
    EXPECT_EQ(f.project().assets().count().value(), 1);

    f.window->showWorkspace(QStringLiteral("scene")); // activated() refreshes the palette
    f.studio->createScene(QStringLiteral("blank"));
    QListWidgetItem* item = f.paletteItem(f.studio->imagePalette(), QStringLiteral("image:"));
    ASSERT_NE(item, nullptr);
    emit f.studio->imagePalette()->itemDoubleClicked(item);
    ASSERT_EQ(f.current().objects.size(), 1);
    EXPECT_EQ(f.selected().kind, SceneObjectKind::Image);
    EXPECT_EQ(f.selected().size, QSizeF(640, 200));
}

TEST(SceneStudio, LightingAndShadowControls)
{
    SceneFixture f;
    const QString mia = f.addCharacter(QStringLiteral("Mia"));
    f.studio->createScene(QStringLiteral("blank"));
    EXPECT_TRUE(f.current().lighting.isNeutral());
    f.studio->selectObject(QString());
    auto* preset = f.child<QComboBox>(QStringLiteral("LightingPreset"));
    ASSERT_NE(preset, nullptr);
    EXPECT_EQ(preset->currentData().toString(), QStringLiteral("none"));
    EXPECT_FALSE(f.child<QDoubleSpinBox>(QStringLiteral("ShadowAngle"))->isEnabled());

    // Choosing a light keeps the shadow direction; one undo step.
    f.undo().clear();
    f.child<QDoubleSpinBox>(QStringLiteral("ShadowAngle"))->setValue(-50);
    preset->setCurrentIndex(preset->findData(QStringLiteral("evening")));
    emit preset->activated(preset->currentIndex());
    EXPECT_EQ(matchingLightingPreset(f.current().lighting), QStringLiteral("evening"));
    EXPECT_DOUBLE_EQ(f.current().lighting.shadowAngle, -50);
    EXPECT_TRUE(f.child<QCheckBox>(QStringLiteral("ShadowsCheck"))->isChecked());
    EXPECT_TRUE(f.child<QDoubleSpinBox>(QStringLiteral("ShadowAngle"))->isEnabled());

    // Changing a value by hand shows "Custom".
    f.child<QDoubleSpinBox>(QStringLiteral("LightBrightness"))->setValue(60);
    EXPECT_DOUBLE_EQ(f.current().lighting.brightness, 0.6);
    EXPECT_TRUE(preset->currentData().toString().isEmpty());
    f.child<QDoubleSpinBox>(QStringLiteral("ShadowLength"))->setValue(150);
    f.child<QDoubleSpinBox>(QStringLiteral("ShadowStrength"))->setValue(45);
    f.child<QDoubleSpinBox>(QStringLiteral("LightAmount"))->setValue(20);
    EXPECT_DOUBLE_EQ(f.current().lighting.shadowLength, 1.5);
    EXPECT_DOUBLE_EQ(f.current().lighting.shadowOpacity, 0.45);
    EXPECT_DOUBLE_EQ(f.current().lighting.tintAmount, 0.2);
    f.child<QCheckBox>(QStringLiteral("ShadowsCheck"))->setChecked(false);
    EXPECT_FALSE(f.current().lighting.shadows);
    f.child<QCheckBox>(QStringLiteral("ShadowsCheck"))->setChecked(true);

    // Objects: characters cast shadows; shapes can, and can glow.
    const QString who = f.studio->addItem(QStringLiteral("character:") + mia, QPointF(500, 640));
    EXPECT_TRUE(f.current().object(who)->castShadow);
    EXPECT_TRUE(f.child<QCheckBox>(QStringLiteral("ObjectShadow"))->isChecked());
    const QString lamp = f.studio->addItem(QStringLiteral("shape:ellipse"), QPointF(900, 200));
    EXPECT_FALSE(f.current().object(lamp)->castShadow);
    f.child<QDoubleSpinBox>(QStringLiteral("ObjectGlow"))->setValue(80);
    f.child<QCheckBox>(QStringLiteral("ObjectShadow"))->setChecked(true);
    EXPECT_DOUBLE_EQ(f.current().object(lamp)->glow, 0.8);
    EXPECT_TRUE(f.current().object(lamp)->castShadow);
    f.undo().undo();
    EXPECT_FALSE(f.current().object(lamp)->castShadow);

    // Built-in backgrounds come lit.
    f.studio->createScene(QStringLiteral("night"), QStringLiteral("Night"));
    f.studio->addItem(QStringLiteral("character:") + mia, QPointF(560, 650));
    f.studio->selectObject(QString());
    QCoreApplication::processEvents();
    EXPECT_EQ(preset->currentData().toString(), QStringLiteral("night"));
    f.screenshot(QStringLiteral("phase8-lighting"));
}

TEST(SceneStudio, ThreeDModels)
{
    SceneFixture f;
    f.studio->createScene(QStringLiteral("park"));
    // The 3D tab offers the built-in samples before any model is imported.
    QListWidgetItem* robot = f.paletteItem(f.studio->modelPalette(), QStringLiteral("sample-model:robot"));
    ASSERT_NE(robot, nullptr);
    EXPECT_FALSE(robot->icon().isNull());
    const int before = int(f.current().objects.size());
    emit f.studio->modelPalette()->itemDoubleClicked(robot);
    ASSERT_EQ(int(f.current().objects.size()), before + 1);
    const SceneObject model = f.selected();
    EXPECT_EQ(model.kind, SceneObjectKind::Model);
    EXPECT_EQ(model.name, QStringLiteral("Robot"));
    // Copied into the project as an asset; the palette now lists it.
    auto record = f.project().assets().find(model.refId);
    ASSERT_TRUE(record.ok() && record.value());
    EXPECT_EQ(record.value()->category, AssetCategory::Model);
    EXPECT_NE(f.paletteItem(f.studio->modelPalette(), QStringLiteral("model:") + model.refId), nullptr);
    EXPECT_EQ(f.paletteItem(f.studio->modelPalette(), QStringLiteral("sample-model:robot")), nullptr);
    // Adding the sample again reuses the same asset.
    ASSERT_FALSE(f.studio->addItem(QStringLiteral("model:") + model.refId).isEmpty());
    EXPECT_EQ(f.selected().refId, model.refId);
    f.undo().undo();
    f.studio->selectObject(model.id);

    // Properties: turn, tilt, motion, look and outline, each undoable.
    auto* yaw = f.child<QDoubleSpinBox>(QStringLiteral("ModelYaw"));
    auto* pitch = f.child<QDoubleSpinBox>(QStringLiteral("ModelPitch"));
    auto* clip = f.child<QComboBox>(QStringLiteral("ModelClip"));
    auto* style = f.child<QComboBox>(QStringLiteral("ModelStyle"));
    auto* outline = f.child<QCheckBox>(QStringLiteral("ModelOutline"));
    ASSERT_TRUE(yaw && pitch && clip && style && outline);
    EXPECT_TRUE(yaw->isVisibleTo(f.window.get()));
    EXPECT_FALSE(f.child<QComboBox>(QStringLiteral("ObjectExpression"))->isVisibleTo(f.window.get()));
    yaw->setValue(90);
    EXPECT_EQ(f.selected().modelYaw, 90);
    pitch->setValue(20);
    EXPECT_EQ(f.selected().modelPitch, 20);
    EXPECT_EQ(clip->count(), 4) << "Standing still + Idle, Wave, Walk";
    clip->setCurrentIndex(clip->findData(QStringLiteral("Wave")));
    emit clip->activated(clip->currentIndex());
    EXPECT_EQ(f.selected().modelClip, QStringLiteral("Wave"));
    style->setCurrentIndex(style->findData(QStringLiteral("soft")));
    emit style->activated(style->currentIndex());
    EXPECT_EQ(f.selected().modelStyle, QStringLiteral("soft"));
    outline->setChecked(false);
    EXPECT_FALSE(f.selected().modelOutline);
    f.undo().undo();
    EXPECT_TRUE(f.selected().modelOutline);
    f.screenshot(QStringLiteral("scene-3d-model"));

    // Saved and opened again.
    const QString sceneId = f.current().id;
    const QString root = f.project().rootPath();
    ASSERT_TRUE(f.project().save().ok());
    f.projects.closeProject();
    ASSERT_TRUE(f.projects.openProject(root).ok());
    const Scene* reopened = f.projects.current()->scenes().find(sceneId);
    ASSERT_NE(reopened, nullptr);
    const SceneObject* back = reopened->object(model.id);
    ASSERT_NE(back, nullptr);
    EXPECT_EQ(back->modelYaw, 90);
    EXPECT_EQ(back->modelClip, QStringLiteral("Wave"));
    EXPECT_TRUE(f.projects.current()->assetModels().model(back->refId));
}

TEST(SceneStudio, Screenshots)
{
    SceneFixture f;
    const QString mia = f.addCharacter(QStringLiteral("Mia"));
    const QString leo = f.addCharacter(QStringLiteral("Leo"));
    f.studio->createScene(QStringLiteral("park"), QStringLiteral("Park walk"));
    f.studio->addItem(QStringLiteral("character:") + mia, QPointF(480, 640));
    f.studio->addItem(QStringLiteral("character:") + leo, QPointF(820, 650));
    f.child<QCheckBox>(QStringLiteral("ObjectFlip"))->setChecked(true);
    f.studio->createScene(QStringLiteral("night"), QStringLiteral("Night talk"));
    f.studio->createScene(QStringLiteral("beach"));
    f.studio->createScene(QStringLiteral("room"));
    QCoreApplication::processEvents();
    f.studio->selectScene(f.lib().scenes().at(2).id); // "Park walk" in name order
    f.studio->selectObject(f.current().objects.last().id);
    QCoreApplication::processEvents();
    f.screenshot(QStringLiteral("phase3-scene-studio"));

    f.studio->selectObject(QString());
    f.child<QDoubleSpinBox>(QStringLiteral("CameraZoom"))->setValue(160);
    f.studio->canvas()->zoomBy(0.8);
    QCoreApplication::processEvents();
    f.screenshot(QStringLiteral("phase3-scene-camera"));
    SUCCEED();
}
