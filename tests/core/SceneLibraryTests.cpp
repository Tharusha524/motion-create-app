#include "core/character/CharacterLibrary.h"
#include "core/project/Project.h"
#include "core/project/ProjectFormat.h"
#include "core/scene/SceneLibrary.h"
#include "core/scene/SceneTemplates.h"
#include "support/TestSupport.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSignalSpy>
#include <QUndoStack>

#include <gtest/gtest.h>

using namespace cf;
using namespace cf::scene;

namespace {

const VideoSettings kVideo{1280, 720, 24};
const QSizeF kVideoSize(1280, 720);

struct Fixture {
    std::unique_ptr<QTemporaryDir> tmp = test::makeTempDir();
    std::unique_ptr<Project> project;

    Fixture()
    {
        auto created = Project::create(tmp->path(), QStringLiteral("Scenes"), kVideo);
        EXPECT_TRUE(created.ok()) << created.error().toStdString();
        project = std::move(created).value();
    }
    SceneLibrary& lib() { return project->scenes(); }
    QUndoStack& undo() { return *project->undoStack(); }
    QString scenesDir() const { return QDir(project->rootPath()).filePath(format::kScenesDir); }

    QString addScene(const QString& name, const QString& templateId = QStringLiteral("blank"))
    {
        auto id = lib().add(makeSceneFromTemplate(templateId, name, kVideoSize));
        EXPECT_TRUE(id.ok()) << id.error().toStdString();
        return id.ok() ? id.value() : QString();
    }

    void reopen()
    {
        const QString root = project->rootPath();
        project.reset();
        auto opened = Project::open(root);
        ASSERT_TRUE(opened.ok()) << opened.error().toStdString();
        project = std::move(opened).value();
    }
};

} // namespace

TEST(SceneLibrary, AddUpdateRemoveWithUndoRedo)
{
    Fixture f;
    QSignalSpy added(&f.lib(), &SceneLibrary::sceneAdded);
    QSignalSpy changed(&f.lib(), &SceneLibrary::sceneChanged);
    QSignalSpy removed(&f.lib(), &SceneLibrary::sceneRemoved);

    const QString id = f.addScene(QStringLiteral("Intro"), QStringLiteral("park"));
    EXPECT_EQ(f.lib().count(), 1);
    EXPECT_EQ(added.count(), 1);
    EXPECT_TRUE(f.project->isDirty());

    Scene s = *f.lib().find(id);
    s.objects[0].position += QPointF(10, 0);
    ASSERT_TRUE(f.lib().update(s, QStringLiteral("Move object")).ok());
    EXPECT_EQ(changed.count(), 1);
    EXPECT_EQ(f.undo().undoText(), QStringLiteral("Move object"));

    // An identical update is not an undo step.
    const int steps = f.undo().count();
    ASSERT_TRUE(f.lib().update(*f.lib().find(id), QStringLiteral("Nothing")).ok());
    EXPECT_EQ(f.undo().count(), steps);

    ASSERT_TRUE(f.lib().remove(id).ok());
    EXPECT_EQ(f.lib().count(), 0);
    EXPECT_EQ(removed.count(), 1);

    f.undo().undo(); // remove
    ASSERT_NE(f.lib().find(id), nullptr);
    f.undo().undo(); // move
    EXPECT_NE(f.lib().find(id)->objects[0].position, s.objects[0].position);
    f.undo().undo(); // add
    EXPECT_EQ(f.lib().count(), 0);
    EXPECT_FALSE(f.project->isDirty());

    f.undo().redo();
    f.undo().redo();
    EXPECT_EQ(f.lib().find(id)->objects[0].position, s.objects[0].position);
}

TEST(SceneLibrary, DragUpdatesMergeIntoOneStep)
{
    Fixture f;
    const QString id = f.addScene(QStringLiteral("Intro"));
    const int before = f.undo().count();
    for (int i = 1; i <= 5; ++i) {
        Scene s = *f.lib().find(id);
        s.camera.center.rx() += 10;
        ASSERT_TRUE(f.lib().update(s, QStringLiteral("Move camera"), 7).ok());
    }
    EXPECT_EQ(f.undo().count(), before + 1);
    f.undo().undo();
    EXPECT_DOUBLE_EQ(f.lib().find(id)->camera.center.x(), 640);
}

TEST(SceneLibrary, NamesSortNaturallyAndStayUnique)
{
    Fixture f;
    f.addScene(QStringLiteral("Scene 10"));
    f.addScene(QStringLiteral("Scene 2"));
    f.addScene(QStringLiteral("apple"));
    QStringList names;
    for (const Scene& s : f.lib().scenes())
        names << s.name;
    EXPECT_EQ(names, (QStringList{QStringLiteral("apple"), QStringLiteral("Scene 2"), QStringLiteral("Scene 10")}));
    EXPECT_EQ(f.lib().uniqueName(QStringLiteral("scene 2")), QStringLiteral("scene 2 2"));
    EXPECT_EQ(f.lib().uniqueName(QStringLiteral("Fresh")), QStringLiteral("Fresh"));

    auto copy = f.lib().duplicate(f.lib().scenes().first().id);
    ASSERT_TRUE(copy.ok());
    EXPECT_EQ(f.lib().find(copy.value())->name, QStringLiteral("apple copy"));
}

TEST(SceneLibrary, InvalidScenesAreRejected)
{
    Fixture f;
    Scene s = makeScene(QStringLiteral("   "), kVideoSize);
    EXPECT_FALSE(f.lib().add(s).ok());
    EXPECT_EQ(f.lib().count(), 0);
    EXPECT_FALSE(f.lib().update(makeScene(QStringLiteral("Ghost"), kVideoSize), QStringLiteral("x")).ok());
    EXPECT_FALSE(f.lib().remove(QStringLiteral("nope")).ok());
}

TEST(SceneLibrary, SaveWritesOnlyChangesAndReloads)
{
    Fixture f;
    const QString a = f.addScene(QStringLiteral("A"), QStringLiteral("room"));
    const QString b = f.addScene(QStringLiteral("B"));
    ASSERT_TRUE(f.project->save().ok());
    const QString fileA = QDir(f.scenesDir()).filePath(a + QStringLiteral(".json"));
    const QString fileB = QDir(f.scenesDir()).filePath(b + QStringLiteral(".json"));
    ASSERT_TRUE(QFileInfo::exists(fileA));
    ASSERT_TRUE(QFileInfo::exists(fileB));
    const QDateTime aTime = QFileInfo(fileA).lastModified();

    Scene sb = *f.lib().find(b);
    sb.background = Qt::black;
    ASSERT_TRUE(f.lib().update(sb, QStringLiteral("Background")).ok());
    ASSERT_TRUE(f.project->save().ok());
    EXPECT_EQ(QFileInfo(fileA).lastModified(), aTime) << "unchanged scene was rewritten";

    ASSERT_TRUE(f.lib().remove(a).ok());
    ASSERT_TRUE(f.project->save().ok());
    EXPECT_FALSE(QFileInfo::exists(fileA));

    f.reopen();
    ASSERT_EQ(f.lib().count(), 1);
    EXPECT_EQ(f.lib().find(b)->background, QColor(Qt::black));
    EXPECT_FALSE(f.project->isDirty());
}

TEST(SceneLibrary, DamagedFilesAreSkippedAndKept)
{
    Fixture f;
    f.addScene(QStringLiteral("Good"));
    ASSERT_TRUE(f.project->save().ok());
    const QString bad = test::writeFile(f.scenesDir(), QStringLiteral("broken.json"), "{ nope");
    f.reopen();
    EXPECT_EQ(f.lib().count(), 1);
    ASSERT_FALSE(f.project->openWarnings().isEmpty());
    EXPECT_TRUE(f.project->openWarnings().join(' ').contains(QStringLiteral("broken.json")));

    f.addScene(QStringLiteral("Another"));
    ASSERT_TRUE(f.project->save().ok());
    EXPECT_TRUE(QFileInfo::exists(bad)) << "damaged files are never deleted";
}

TEST(SceneLibrary, AutosaveRecoveryRestoresScenes)
{
    Fixture f;
    const QString id = f.addScene(QStringLiteral("Saved"));
    ASSERT_TRUE(f.project->save().ok());
    f.addScene(QStringLiteral("Unsaved"), QStringLiteral("beach"));
    ASSERT_TRUE(f.project->writeAutosave().ok());
    EXPECT_TRUE(QFileInfo::exists(
        QDir(f.project->rootPath()).filePath(format::kAutosaveDir + QLatin1Char('/') + format::kAutosaveScenesFile)));

    // Simulate a crash: reopen without saving.
    f.reopen();
    EXPECT_EQ(f.lib().count(), 1);
    ASSERT_TRUE(f.project->hasRecoverableAutosave());
    ASSERT_TRUE(f.project->recoverFromAutosave().ok());
    EXPECT_EQ(f.lib().count(), 2);
    EXPECT_TRUE(f.project->isDirty());
    ASSERT_TRUE(f.project->save().ok());
    f.reopen();
    EXPECT_EQ(f.lib().count(), 2);
    EXPECT_NE(f.lib().find(id), nullptr);
}

TEST(SceneLibrary, SaveAsCopiesUnsavedScenes)
{
    Fixture f;
    f.addScene(QStringLiteral("Saved"));
    ASSERT_TRUE(f.project->save().ok());
    f.addScene(QStringLiteral("Unsaved"));
    test::writeFile(f.scenesDir(), QStringLiteral("broken.json"), "{ nope");

    auto copy = f.project->saveCopyAs(f.tmp->path(), QStringLiteral("Copy"));
    ASSERT_TRUE(copy.ok()) << copy.error().toStdString();
    EXPECT_EQ(copy.value()->scenes().count(), 2);
    EXPECT_TRUE(QFileInfo::exists(QDir(copy.value()->rootPath()).filePath(QStringLiteral("scenes/broken.json"))));
    EXPECT_EQ(f.lib().count(), 2) << "the original keeps its unsaved state";
}

TEST(SceneLibrary, FindsScenesUsingCharactersAndAssets)
{
    Fixture f;
    const character::Character bo = character::makeCharacter(QStringLiteral("Bo"));
    Scene s = makeScene(QStringLiteral("With Bo"), kVideoSize);
    s.objects << makeCharacterObject(bo, QPointF(100, 600), 720);
    s.objects << makeImageObject(QStringLiteral("asset-9"), QStringLiteral("Img"), QSizeF(10, 10), QPointF(), kVideoSize);
    ASSERT_TRUE(f.lib().add(s).ok());
    f.addScene(QStringLiteral("Empty"));

    EXPECT_EQ(f.lib().scenesUsingCharacter(bo.id), QStringList{QStringLiteral("With Bo")});
    EXPECT_EQ(f.lib().scenesUsingAsset(QStringLiteral("asset-9")), QStringList{QStringLiteral("With Bo")});
    EXPECT_TRUE(f.lib().scenesUsingAsset(QStringLiteral("other")).isEmpty());
}
