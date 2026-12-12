#include "core/assets/AssetManager.h"
#include "core/character/CharacterLibrary.h"
#include "core/project/Project.h"
#include "core/project/ProjectManager.h"
#include "core/scene/Lighting.h"
#include "core/scene/SceneAnimation.h"
#include "core/scene/SceneLibrary.h"
#include "core/settings/AppSettings.h"
#include "support/TestSupport.h"
#include "ui/MainWindow.h"
#include "ui/animation/TimelineWidget.h"
#include "ui/scene/SceneCanvas.h"
#include "ui/theme/ThemeManager.h"
#include "ui/workspaces/AnimationStudioWorkspace.h"
#include "model3d/ModelBuilder.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QListWidget>
#include <QPushButton>
#include <QTest>
#include <QUndoStack>

#include <gtest/gtest.h>

using namespace cf;
using namespace cf::scene;
using namespace cf::ui;
using anim::Property;

namespace {

struct AnimFixture {
    std::unique_ptr<QTemporaryDir> tmp = test::makeTempDir();
    std::unique_ptr<AppSettings> settings =
        AppSettings::createAt(QDir(tmp->path()).filePath(QStringLiteral("settings.ini")));
    ThemeManager theme;
    ProjectManager projects{*settings};
    std::unique_ptr<MainWindow> window;
    AnimationStudioWorkspace* studio = nullptr;
    QString sceneId;
    QString characterObjectId;
    QString shapeObjectId;

    explicit AnimFixture(bool withProject = true)
    {
        theme.apply(settings->theme());
        window = std::make_unique<MainWindow>(projects, *settings, theme);
        window->resize(1440, 860);
        studio = qobject_cast<AnimationStudioWorkspace*>(window->workspace(QStringLiteral("animation")));
        if (withProject) {
            EXPECT_TRUE(projects
                            .createProject(QDir(tmp->path()).filePath(QStringLiteral("projects")),
                                           QStringLiteral("Anim Test"), {1280, 720, 24})
                            .ok());
            auto charId = project().characters().add(character::makeCharacter(QStringLiteral("Mia")));
            EXPECT_TRUE(charId.ok());
            Scene s = makeScene(QStringLiteral("Park"), QSizeF(1280, 720));
            SceneObject shape = makeShapeObject(ShapeType::Rectangle, QStringLiteral("Box"),
                                                QRectF(100, 100, 120, 80), QColor(Qt::red));
            shapeObjectId = shape.id;
            s.objects << shape;
            SceneObject mia =
                makeCharacterObject(*project().characters().find(charId.value()), QPointF(640, 650), 720);
            characterObjectId = mia.id;
            s.objects << mia;
            auto added = lib().add(s);
            EXPECT_TRUE(added.ok());
            sceneId = added.ok() ? added.value() : QString();
            undo().clear();
        }
        window->showWorkspace(QStringLiteral("animation"));
        window->show();
        QCoreApplication::processEvents();
        if (withProject)
            studio->selectScene(sceneId);
    }
    ~AnimFixture()
    {
        projects.closeProject();
        window.reset();
    }

    Project& project() { return *projects.current(); }
    SceneLibrary& lib() { return project().scenes(); }
    QUndoStack& undo() { return *project().undoStack(); }
    const Scene& scene() { return *lib().find(sceneId); }
    const anim::Track* track(const QString& id, Property p) { return scene().animation.track(id, p); }
    template <typename T>
    T* child(const QString& name)
    {
        T* w = studio->findChild<T*>(name);
        EXPECT_NE(w, nullptr) << name.toStdString();
        return w;
    }
    void screenshot(const QString& name)
    {
        const QString dir = qEnvironmentVariable("CF_SCREENSHOT_DIR");
        if (dir.isEmpty())
            return;
        QDir().mkpath(dir);
        QCoreApplication::processEvents();
        window->grab().save(QDir(dir).filePath(name + QStringLiteral(".png")));
    }
};

} // namespace

TEST(AnimationStudio, ReplacesThePlaceholderAndNeedsAProject)
{
    AnimFixture f(false);
    ASSERT_NE(f.studio, nullptr);
    EXPECT_EQ(f.window->currentWorkspaceId(), QStringLiteral("animation"));
    EXPECT_TRUE(f.studio->currentSceneId().isEmpty());
}

TEST(AnimationStudio, ShowsScenesOfTheProject)
{
    AnimFixture f;
    EXPECT_EQ(f.studio->currentSceneId(), f.sceneId);
    EXPECT_EQ(f.studio->sceneCombo()->count(), 1);
    EXPECT_DOUBLE_EQ(f.studio->fps(), 24.0);
    EXPECT_EQ(f.studio->currentFrame(), 0);
    // The camera frame fills most of the canvas even though the scene was
    // loaded while the workspace was hidden.
    QCoreApplication::processEvents();
    SceneCanvas* canvas = f.studio->canvas();
    const double shownWidth = canvas->mapFromScene(QPointF(1280, 0)).x() - canvas->mapFromScene(QPointF(0, 0)).x();
    EXPECT_GT(shownWidth, canvas->width() * 0.6);
}

TEST(AnimationStudio, EditWithoutAutoKeyChangesTheBaseValue)
{
    AnimFixture f;
    f.studio->selectObject(f.shapeObjectId);
    f.studio->setCurrentFrame(30);
    ASSERT_TRUE(f.studio->editSelected([](SceneObject& o) { o.rotation = 45; }, QStringLiteral("Rotate")));
    EXPECT_EQ(f.track(f.shapeObjectId, Property::Rotation), nullptr);
    EXPECT_DOUBLE_EQ(f.scene().object(f.shapeObjectId)->rotation, 45.0);
}

TEST(AnimationStudio, AutoKeyCreatesTrackAndKeepsEarlierFrames)
{
    AnimFixture f;
    f.studio->selectObject(f.shapeObjectId);
    f.studio->setAutoKey(true);
    f.studio->setCurrentFrame(24);
    ASSERT_TRUE(f.studio->editSelected([](SceneObject& o) { o.position.setX(500); }, QStringLiteral("Move")));

    const anim::Track* t = f.track(f.shapeObjectId, Property::PositionX);
    ASSERT_NE(t, nullptr);
    ASSERT_EQ(t->keys.size(), 2);
    EXPECT_EQ(t->keys[0].frame, 0);
    EXPECT_EQ(t->keys[1].frame, 24);
    EXPECT_DOUBLE_EQ(t->valueAt(24), 500.0);
    EXPECT_DOUBLE_EQ(t->valueAt(0), f.scene().object(f.shapeObjectId)->position.x());

    // Once a track exists, edits at another frame add a key even without Auto-key.
    f.studio->setAutoKey(false);
    f.studio->setCurrentFrame(48);
    ASSERT_TRUE(f.studio->editSelected([](SceneObject& o) { o.position.setX(800); }, QStringLiteral("Move")));
    EXPECT_EQ(f.track(f.shapeObjectId, Property::PositionX)->keys.size(), 3);

    // Every edit is one undo step.
    f.undo().undo();
    EXPECT_EQ(f.track(f.shapeObjectId, Property::PositionX)->keys.size(), 2);
    f.undo().undo();
    EXPECT_EQ(f.track(f.shapeObjectId, Property::PositionX), nullptr);
}

TEST(AnimationStudio, ValueSpinBoxShowsTheFrameAndKeysIt)
{
    AnimFixture f;
    f.studio->selectObject(f.shapeObjectId);
    f.studio->setAutoKey(true);
    auto* spin = f.child<QDoubleSpinBox>(QStringLiteral("Value_rotation"));
    ASSERT_NE(spin, nullptr);
    f.studio->setCurrentFrame(12);
    spin->setValue(90);
    ASSERT_NE(f.track(f.shapeObjectId, Property::Rotation), nullptr);

    f.studio->setCurrentFrame(0);
    EXPECT_NEAR(spin->value(), 0.0, 1e-6);
    f.studio->setCurrentFrame(12);
    EXPECT_NEAR(spin->value(), 90.0, 1e-6);
    f.studio->setCurrentFrame(6);
    EXPECT_GT(spin->value(), 0.0);
    EXPECT_LT(spin->value(), 90.0);
}

TEST(AnimationStudio, SetKeyAndDeleteKey)
{
    AnimFixture f;
    f.studio->selectObject(f.characterObjectId);
    f.studio->setCurrentFrame(10);
    ASSERT_TRUE(f.studio->setKeyForSelected());
    for (Property p : {Property::PositionX, Property::PositionY, Property::Rotation, Property::Scale,
                       Property::LeftShoulder, Property::RightKnee}) {
        const anim::Track* t = f.track(f.characterObjectId, p);
        ASSERT_NE(t, nullptr) << anim::toString(p).toStdString();
        EXPECT_NE(t->keyAt(10), nullptr);
    }
    EXPECT_EQ(f.scene().animation.keyFrames(f.characterObjectId), QList<int>{10});

    ASSERT_TRUE(f.studio->deleteKeysForSelected());
    EXPECT_TRUE(f.scene().animation.keyFrames(f.characterObjectId).isEmpty());
}

TEST(AnimationStudio, MoveCopyPasteAndDeleteKeys)
{
    AnimFixture f;
    f.studio->selectObject(f.shapeObjectId);
    f.studio->setAutoKey(true);
    f.studio->setCurrentFrame(20);
    ASSERT_TRUE(f.studio->editSelected([](SceneObject& o) { o.scale = 2.0; }, QStringLiteral("Scale")));

    const QList<KeyRef> key20 = {{f.shapeObjectId, Property::Scale, 20}};
    ASSERT_TRUE(f.studio->moveKeys(key20, 10));
    const anim::Track* t = f.track(f.shapeObjectId, Property::Scale);
    ASSERT_NE(t, nullptr);
    EXPECT_EQ(t->keyAt(20), nullptr);
    ASSERT_NE(t->keyAt(30), nullptr);
    EXPECT_DOUBLE_EQ(t->keyAt(30)->value, 2.0);

    // Keys cannot move before frame 0.
    EXPECT_FALSE(f.studio->moveKeys({{f.shapeObjectId, Property::Scale, 0}}, -5));

    const QList<KeyRef> key30 = {{f.shapeObjectId, Property::Scale, 30}};
    f.studio->copyKeys(key30);
    ASSERT_TRUE(f.studio->pasteKeys(60));
    t = f.track(f.shapeObjectId, Property::Scale);
    ASSERT_NE(t->keyAt(60), nullptr);
    EXPECT_DOUBLE_EQ(t->keyAt(60)->value, 2.0);

    ASSERT_TRUE(f.studio->setInterpolation(key30, anim::Interpolation::Step));
    EXPECT_EQ(f.track(f.shapeObjectId, Property::Scale)->keyAt(30)->interpolation, anim::Interpolation::Step);

    ASSERT_TRUE(f.studio->deleteKeys(key30));
    EXPECT_EQ(f.track(f.shapeObjectId, Property::Scale)->keyAt(30), nullptr);
}

TEST(AnimationStudio, JumpBetweenKeys)
{
    AnimFixture f;
    f.studio->selectObject(f.shapeObjectId);
    f.studio->setAutoKey(true);
    for (int frame : {10, 40}) {
        f.studio->setCurrentFrame(frame);
        f.studio->editSelected([frame](SceneObject& o) { o.opacity = frame == 10 ? 0.5 : 0.8; },
                               QStringLiteral("Fade"));
    }
    f.studio->setCurrentFrame(20);
    EXPECT_TRUE(f.studio->jumpToKey(+1));
    EXPECT_EQ(f.studio->currentFrame(), 40);
    EXPECT_FALSE(f.studio->jumpToKey(+1));
    EXPECT_TRUE(f.studio->jumpToKey(-1));
    EXPECT_EQ(f.studio->currentFrame(), 10);
}

TEST(AnimationStudio, FaceControlsKeyMouthShapeBlinkAndLook)
{
    AnimFixture f;
    f.studio->selectObject(f.characterObjectId);
    f.studio->setAutoKey(true);
    auto* shape = f.child<QComboBox>(QStringLiteral("MouthShapeCombo"));
    auto* blink = f.child<QDoubleSpinBox>(QStringLiteral("Value_blink"));
    auto* lookX = f.child<QDoubleSpinBox>(QStringLiteral("Value_lookX"));
    ASSERT_TRUE(shape && blink && lookX);
    EXPECT_EQ(shape->count(), 7); // Automatic + six shapes
    EXPECT_TRUE(shape->currentData().toString().isEmpty());

    f.studio->setCurrentFrame(12);
    shape->setCurrentIndex(shape->findData(QStringLiteral("o")));
    blink->setValue(1.0);
    lookX->setValue(-0.5);
    const anim::Track* t = f.track(f.characterObjectId, Property::MouthShape);
    ASSERT_NE(t, nullptr);
    EXPECT_EQ(t->textAt(12), QStringLiteral("o"));
    EXPECT_TRUE(t->textAt(0).isEmpty());
    EXPECT_DOUBLE_EQ(f.track(f.characterObjectId, Property::Blink)->valueAt(12), 1.0);
    EXPECT_DOUBLE_EQ(f.track(f.characterObjectId, Property::LookX)->valueAt(12), -0.5);
    EXPECT_EQ(blink->maximum(), 1.0);
    EXPECT_EQ(lookX->minimum(), -1.0);

    // The controls follow the frame.
    f.studio->setCurrentFrame(0);
    EXPECT_TRUE(shape->currentData().toString().isEmpty());
    EXPECT_NEAR(blink->value(), 0.0, 1e-6);
    f.studio->setCurrentFrame(12);
    EXPECT_EQ(shape->currentData().toString(), QStringLiteral("o"));

    // Set Key keys face values only once they are animated.
    f.studio->setCurrentFrame(30);
    ASSERT_TRUE(f.studio->setKeyForSelected());
    EXPECT_NE(f.track(f.characterObjectId, Property::Blink)->keyAt(30), nullptr);
    EXPECT_EQ(f.track(f.characterObjectId, Property::LookY), nullptr);

    // Blink and Look around presets.
    ASSERT_TRUE(f.studio->applyPreset(QStringLiteral("blink"), 4.0));
    ASSERT_TRUE(f.studio->applyPreset(QStringLiteral("look"), 2.0));
    f.screenshot(QStringLiteral("phase8-face-controls"));
    f.undo().undo();
    EXPECT_EQ(f.track(f.characterObjectId, Property::LookX)->valueAt(12), -0.5);
}

TEST(AnimationStudio, CharactersCanTurnAround)
{
    AnimFixture f;
    f.studio->selectObject(f.characterObjectId);
    f.studio->setAutoKey(true);
    auto* facing = f.child<QCheckBox>(QStringLiteral("FacingCheck"));
    ASSERT_NE(facing, nullptr);
    EXPECT_FALSE(facing->isChecked());

    // Turning at frame 24 keeps earlier frames facing right.
    f.studio->setCurrentFrame(24);
    facing->setChecked(true);
    const anim::Track* t = f.track(f.characterObjectId, Property::Flipped);
    ASSERT_NE(t, nullptr);
    EXPECT_EQ(t->keys.size(), 2);
    for (const anim::Keyframe& k : t->keys)
        EXPECT_EQ(k.interpolation, anim::Interpolation::Step);
    f.studio->setCurrentFrame(23);
    EXPECT_FALSE(facing->isChecked());
    f.studio->setCurrentFrame(30);
    EXPECT_TRUE(facing->isChecked());
    EXPECT_TRUE(f.studio->canvas()->scene()->object(f.characterObjectId)->flipped);

    // The Turn around motion flips from the playhead; walking afterwards
    // goes the new way.
    f.studio->setCurrentFrame(48);
    ASSERT_TRUE(f.studio->applyPreset(QStringLiteral("turn"), 0.4));
    f.studio->setCurrentFrame(60);
    EXPECT_FALSE(facing->isChecked());
    const double before = f.scene().object(f.characterObjectId)->position.x();
    f.studio->setCurrentFrame(30); // facing left here
    ASSERT_TRUE(f.studio->applyPreset(QStringLiteral("walk"), 0.5));
    EXPECT_LT(f.track(f.characterObjectId, Property::PositionX)->valueAt(42), before);
    f.undo().undo();
    f.undo().undo();
    f.undo().undo();
    EXPECT_EQ(f.track(f.characterObjectId, Property::Flipped), nullptr);
}

TEST(AnimationStudio, ThreeDModelsTurnAndMove)
{
    AnimFixture f;
    // Put the sample robot into the scene.
    const QString path = test::writeFile(f.tmp->path(), QStringLiteral("Robot.glb"),
                                         model3d::sampleModelGlb(QStringLiteral("robot")));
    auto imported = f.project().assets().importFile(path);
    ASSERT_TRUE(imported.ok()) << imported.error().toStdString();
    Scene s = f.scene();
    const SceneObject robot = makeModelObject(imported.value().record.id, QStringLiteral("Robot"), 0.6,
                                              QPointF(900, 650), QSizeF(1280, 720));
    s.objects << robot;
    ASSERT_TRUE(f.lib().update(s, QStringLiteral("Add robot")).ok());
    f.undo().clear();

    f.studio->selectObject(robot.id);
    f.studio->setAutoKey(true);
    auto* yaw = f.child<QDoubleSpinBox>(QStringLiteral("Value_modelYaw"));
    auto* clip = f.child<QComboBox>(QStringLiteral("ModelClipCombo"));
    ASSERT_TRUE(yaw && clip);
    EXPECT_TRUE(yaw->isVisibleTo(f.window.get()));
    EXPECT_FALSE(f.child<QComboBox>(QStringLiteral("MouthShapeCombo"))->isVisibleTo(f.window.get()));

    // A half turn over a second.
    f.studio->setCurrentFrame(24);
    yaw->setValue(180);
    const anim::Track* turn = f.track(robot.id, Property::ModelYaw);
    ASSERT_NE(turn, nullptr);
    EXPECT_EQ(turn->valueAt(0), 0);
    EXPECT_EQ(turn->valueAt(24), 180);
    f.studio->setCurrentFrame(12);
    EXPECT_GT(yaw->value(), 20);
    EXPECT_LT(yaw->value(), 160);

    // The robot starts waving at frame 12 (a stepped key).
    ASSERT_EQ(clip->count(), 4);
    clip->setCurrentIndex(clip->findData(QStringLiteral("Wave")));
    emit clip->activated(clip->currentIndex());
    const anim::Track* motion = f.track(robot.id, Property::ModelClip);
    ASSERT_NE(motion, nullptr);
    EXPECT_EQ(motion->textAt(6), QString());
    EXPECT_EQ(motion->textAt(12), QStringLiteral("Wave"));
    EXPECT_EQ(f.studio->canvas()->scene()->object(robot.id)->modelClip, QStringLiteral("Wave"));
    // Set Key records turn, tilt and motion too.
    f.studio->setCurrentFrame(36);
    ASSERT_TRUE(f.child<QPushButton>(QStringLiteral("SetKeyButton")));
    emit f.child<QPushButton>(QStringLiteral("SetKeyButton"))->clicked();
    EXPECT_NE(f.track(robot.id, Property::ModelPitch), nullptr);
    EXPECT_NE(f.track(robot.id, Property::ModelClip)->keyAt(36), nullptr);
}

TEST(AnimationStudio, CameraMovesAndParallax)
{
    AnimFixture f;
    // The box is far away: it should drift at half the camera's speed.
    Scene far = f.scene();
    far.object(f.shapeObjectId)->depth = 0.5;
    ASSERT_TRUE(f.lib().update(far, QStringLiteral("Depth")).ok());
    f.undo().clear();

    // A camera move needs no selection.
    f.studio->selectObject(QString());
    auto* list = f.child<QListWidget>(QStringLiteral("PresetList"));
    QListWidgetItem* pan = nullptr;
    for (int i = 0; i < list->count(); ++i)
        if (list->item(i)->data(Qt::UserRole + 1).toString() == QStringLiteral("camera-pan-right"))
            pan = list->item(i);
    ASSERT_NE(pan, nullptr);
    list->setCurrentItem(pan);
    EXPECT_TRUE(f.child<QPushButton>(QStringLiteral("ApplyPresetButton"))->isEnabled());
    ASSERT_TRUE(f.studio->applyPreset(QStringLiteral("camera-pan-right"), 2.0));
    const anim::Track* cx = f.track(anim::kCameraTarget, Property::CameraX);
    ASSERT_NE(cx, nullptr);
    const double moved = cx->valueAt(48) - cx->valueAt(0);
    EXPECT_NEAR(moved, 0.25 * 1280 / f.scene().camera.zoom, 1.0);

    // The canvas draws the far box half-way along; the character normally.
    f.studio->setCurrentFrame(48);
    const Scene& drawn = *f.studio->canvas()->scene();
    const QPointF real = f.scene().object(f.shapeObjectId)->position;
    EXPECT_NEAR(drawn.object(f.shapeObjectId)->position.x(), real.x() + moved / 2, 0.01);
    EXPECT_EQ(drawn.object(f.characterObjectId)->position, f.scene().object(f.characterObjectId)->position);

    // Dragging it on the canvas stores its real position, not the drawn one.
    SceneObject dragged = *drawn.object(f.shapeObjectId);
    dragged.position.rx() += 30;
    emit f.studio->canvas()->objectEdited(dragged, QStringLiteral("Move"), 0);
    EXPECT_NEAR(f.scene().object(f.shapeObjectId)->position.x(), real.x() + 30, 0.01);
    f.screenshot(QStringLiteral("phase8-parallax"));

    // Without changes there are no stray keys.
    f.undo().undo();
    SceneObject same = *f.studio->canvas()->scene()->object(f.shapeObjectId);
    same.rotation = 10;
    emit f.studio->canvas()->objectEdited(same, QStringLiteral("Rotate"), 0);
    EXPECT_EQ(f.track(f.shapeObjectId, Property::PositionX), nullptr);
    EXPECT_DOUBLE_EQ(f.scene().object(f.shapeObjectId)->position.x(), real.x());
}

TEST(AnimationStudio, LightChangesDuringTheScene)
{
    AnimFixture f;
    f.studio->selectObject(QString()); // a light change needs no selection
    auto* list = f.child<QListWidget>(QStringLiteral("PresetList"));
    QListWidgetItem* sunset = nullptr;
    int lightItems = 0;
    for (int i = 0; i < list->count(); ++i) {
        const QString id = list->item(i)->data(Qt::UserRole + 1).toString();
        lightItems += id.startsWith(QStringLiteral("light-")) ? 1 : 0;
        if (id == QStringLiteral("light-sunset"))
            sunset = list->item(i);
    }
    EXPECT_EQ(lightItems, 7);
    ASSERT_NE(sunset, nullptr);
    list->setCurrentItem(sunset);
    EXPECT_TRUE(f.child<QPushButton>(QStringLiteral("ApplyPresetButton"))->isEnabled());

    f.studio->setCurrentFrame(12);
    ASSERT_TRUE(f.studio->applyPreset(QStringLiteral("light-sunset"), 2.0));
    ASSERT_NE(f.track(anim::kLightTarget, Property::LightAmount), nullptr);
    EXPECT_GE(f.studio->timeline()->rowIndexOf(anim::kLightTarget, std::nullopt), 0) << "a Light row";
    f.studio->setCurrentFrame(12 + 48);
    EXPECT_EQ(matchingLightingPreset(f.studio->canvas()->scene()->lighting), QStringLiteral("evening"));
    f.studio->setCurrentFrame(0);
    EXPECT_NE(matchingLightingPreset(f.studio->canvas()->scene()->lighting), QStringLiteral("evening"));
    f.studio->setCurrentFrame(36);
    f.screenshot(QStringLiteral("light-change-animation-studio"));

    // Deleting every light key keeps the last light, so nothing jumps.
    QList<KeyRef> keys;
    for (const anim::Track* t : f.scene().animation.tracksFor(anim::kLightTarget))
        for (const anim::Keyframe& k : t->keys)
            keys << KeyRef{anim::kLightTarget, t->property, k.frame};
    ASSERT_TRUE(f.studio->deleteKeys(keys));
    EXPECT_TRUE(f.scene().animation.tracksFor(anim::kLightTarget).isEmpty());
    EXPECT_EQ(matchingLightingPreset(f.scene().lighting), QStringLiteral("evening"));

    // One undo step each.
    f.undo().undo();
    EXPECT_FALSE(f.scene().animation.tracksFor(anim::kLightTarget).isEmpty());
    f.undo().undo();
    EXPECT_TRUE(f.scene().animation.tracksFor(anim::kLightTarget).isEmpty());
    EXPECT_NE(matchingLightingPreset(f.scene().lighting), QStringLiteral("evening"));
}

TEST(AnimationStudio, PresetWritesKeysForCharacters)
{
    AnimFixture f;
    f.studio->selectObject(f.shapeObjectId);
    EXPECT_FALSE(f.studio->applyPreset(QStringLiteral("wave"), 2.0)) << "presets are for characters";

    f.studio->selectObject(f.characterObjectId);
    ASSERT_TRUE(f.studio->applyPreset(QStringLiteral("wave"), 2.0));
    const anim::Track* t = f.track(f.characterObjectId, Property::RightShoulder);
    ASSERT_NE(t, nullptr);
    EXPECT_GE(t->keys.size(), 3);
    EXPECT_LE(t->keys.last().frame, 48);
    f.screenshot(QStringLiteral("phase4-animation-studio"));

    f.undo().undo();
    EXPECT_TRUE(f.scene().animation.keyFrames(f.characterObjectId).isEmpty());
}

TEST(AnimationStudio, DurationChangeIsUndoable)
{
    AnimFixture f;
    const int before = f.scene().animation.durationFrames;
    ASSERT_TRUE(f.studio->setDuration(240));
    EXPECT_EQ(f.scene().animation.durationFrames, 240);
    f.studio->setCurrentFrame(1000);
    EXPECT_EQ(f.studio->currentFrame(), 239);
    f.undo().undo();
    EXPECT_EQ(f.scene().animation.durationFrames, before);
}

TEST(AnimationStudio, PlaybackAdvancesInRealTime)
{
    AnimFixture f;
    f.studio->setLooping(false);
    f.studio->play();
    EXPECT_TRUE(f.studio->isPlaying());
    QElapsedTimer clock;
    clock.start();
    // At least 400 ms; longer if a busy machine stalls the event loop (KI-027).
    while (clock.elapsed() < 400 || (f.studio->currentFrame() < 5 && clock.elapsed() < 5000))
        QTest::qWait(20);
    const qint64 ms = clock.elapsed();
    f.studio->pause();
    EXPECT_FALSE(f.studio->isPlaying());
    // 24 fps: the frame follows the clock, never runs ahead of it.
    EXPECT_GE(f.studio->currentFrame(), 5);
    EXPECT_LE(f.studio->currentFrame(), ms * 24 / 1000 + 3);

    // Space in the timeline toggles playback; arrows step the playhead.
    f.studio->timeline()->setFocus();
    QTest::keyClick(f.studio->timeline(), Qt::Key_Space);
    EXPECT_TRUE(f.studio->isPlaying());
    QTest::keyClick(f.studio->timeline(), Qt::Key_Space);
    EXPECT_FALSE(f.studio->isPlaying());
    QTest::keyClick(f.studio->timeline(), Qt::Key_Home);
    QTest::keyClick(f.studio->timeline(), Qt::Key_Right, Qt::ShiftModifier);
    EXPECT_EQ(f.studio->currentFrame(), 10);
}

TEST(AnimationStudio, AnimationSurvivesSaveAndReopen)
{
    AnimFixture f;
    f.studio->selectObject(f.shapeObjectId);
    f.studio->setAutoKey(true);
    f.studio->setCurrentFrame(24);
    ASSERT_TRUE(f.studio->editSelected([](SceneObject& o) { o.rotation = 30; }, QStringLiteral("Rotate")));
    const anim::Animation saved = f.scene().animation;
    const QString path = f.project().rootPath();
    ASSERT_TRUE(f.projects.save().ok());
    f.projects.closeProject();
    ASSERT_TRUE(f.projects.openProject(path).ok());
    const Scene* reopened = f.lib().find(f.sceneId);
    ASSERT_NE(reopened, nullptr);
    EXPECT_EQ(reopened->animation, saved);
}
