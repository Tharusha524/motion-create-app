#include "core/assets/AssetManager.h"
#include "core/character/CharacterLibrary.h"
#include "core/project/Project.h"
#include "core/project/ProjectFormat.h"
#include "support/TestSupport.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSignalSpy>
#include <QUndoStack>

#include <gtest/gtest.h>

using namespace cf;
using namespace cf::character;

namespace {

const VideoSettings kVideo{1280, 720, 24};

struct Fixture {
    std::unique_ptr<QTemporaryDir> tmp = test::makeTempDir();
    std::unique_ptr<Project> project;

    Fixture()
    {
        auto created = Project::create(tmp->path(), QStringLiteral("Chars"), kVideo);
        EXPECT_TRUE(created.ok()) << created.error().toStdString();
        project = std::move(created).value();
    }
    CharacterLibrary& lib() { return project->characters(); }
    QUndoStack& undo() { return *project->undoStack(); }
    QString charactersDir() const { return QDir(project->rootPath()).filePath(format::kCharactersDir); }

    void reopen()
    {
        const QString root = project->rootPath();
        project.reset();
        auto opened = Project::open(root);
        ASSERT_TRUE(opened.ok()) << opened.error().toStdString();
        project = std::move(opened).value();
    }
};

QString addCharacter(CharacterLibrary& lib, const QString& name, const QString& category = {})
{
    Character c = makeCharacter(name);
    c.category = category;
    auto id = lib.add(c);
    EXPECT_TRUE(id.ok()) << id.error().toStdString();
    return id.ok() ? id.value() : QString();
}

} // namespace

TEST(CharacterLibrary, AddUpdateRemoveWithUndoRedo)
{
    Fixture f;
    QSignalSpy added(&f.lib(), &CharacterLibrary::characterAdded);
    QSignalSpy changed(&f.lib(), &CharacterLibrary::characterChanged);
    QSignalSpy removed(&f.lib(), &CharacterLibrary::characterRemoved);

    const QString id = addCharacter(f.lib(), QStringLiteral("Bo"));
    EXPECT_EQ(f.lib().count(), 1);
    EXPECT_EQ(added.count(), 1);
    EXPECT_TRUE(f.project->isDirty());

    Character c = *f.lib().find(id);
    c.design.hair = HairStyle::Curly;
    ASSERT_TRUE(f.lib().update(c, QStringLiteral("Change hair")).ok());
    EXPECT_EQ(f.lib().find(id)->design.hair, HairStyle::Curly);
    EXPECT_EQ(changed.count(), 1);
    EXPECT_EQ(f.undo().undoText(), QStringLiteral("Change hair"));

    ASSERT_TRUE(f.lib().remove(id).ok());
    EXPECT_EQ(f.lib().count(), 0);
    EXPECT_EQ(removed.count(), 1);

    f.undo().undo(); // remove
    ASSERT_NE(f.lib().find(id), nullptr);
    EXPECT_EQ(f.lib().find(id)->design.hair, HairStyle::Curly);
    f.undo().undo(); // update
    EXPECT_EQ(f.lib().find(id)->design.hair, CharacterDesign{}.hair);
    f.undo().undo(); // add
    EXPECT_EQ(f.lib().count(), 0);
    EXPECT_FALSE(f.project->isDirty()); // back to the saved state

    f.undo().redo();
    f.undo().redo();
    EXPECT_EQ(f.lib().find(id)->design.hair, HairStyle::Curly);
    EXPECT_TRUE(f.project->isDirty());
}

TEST(CharacterLibrary, RejectsInvalidAndIgnoresNoOpUpdates)
{
    Fixture f;
    EXPECT_FALSE(f.lib().add(makeCharacter(QStringLiteral("   "))).ok());
    const QString id = addCharacter(f.lib(), QStringLiteral("Bo"));
    const int steps = f.undo().count();

    ASSERT_TRUE(f.lib().update(*f.lib().find(id), QStringLiteral("Nothing")).ok());
    EXPECT_EQ(f.undo().count(), steps);

    Character bad = *f.lib().find(id);
    bad.name.clear();
    EXPECT_FALSE(f.lib().update(bad, QStringLiteral("Bad")).ok());
    EXPECT_EQ(f.lib().find(id)->name, QStringLiteral("Bo"));

    Character ghost = makeCharacter(QStringLiteral("Ghost"));
    EXPECT_FALSE(f.lib().update(ghost, QStringLiteral("x")).ok());
    EXPECT_FALSE(f.lib().remove(ghost.id).ok());
}

TEST(CharacterLibrary, MergeKeyCombinesContinuousEdits)
{
    Fixture f;
    const QString id = addCharacter(f.lib(), QStringLiteral("Bo"));
    const int steps = f.undo().count();
    for (int i = 0; i < 5; ++i) {
        Character c = *f.lib().find(id);
        c.name = QStringLiteral("Bob") + QString(i, QLatin1Char('!'));
        ASSERT_TRUE(f.lib().update(c, QStringLiteral("Rename"), 1).ok());
    }
    EXPECT_EQ(f.undo().count(), steps + 1);
    f.undo().undo();
    EXPECT_EQ(f.lib().find(id)->name, QStringLiteral("Bo"));
}

TEST(CharacterLibrary, SortedSearchAndCategories)
{
    Fixture f;
    addCharacter(f.lib(), QStringLiteral("zed"), QStringLiteral("Villains"));
    addCharacter(f.lib(), QStringLiteral("Anna"), QStringLiteral("Heroes"));
    addCharacter(f.lib(), QStringLiteral("bob"), QStringLiteral("heroes"));
    addCharacter(f.lib(), QStringLiteral("Cleo"));

    QStringList names;
    for (const Character& c : f.lib().characters())
        names << c.name;
    EXPECT_EQ(names, (QStringList{QStringLiteral("Anna"), QStringLiteral("bob"), QStringLiteral("Cleo"),
                                  QStringLiteral("zed")}));
    EXPECT_EQ(f.lib().categories(), (QStringList{QStringLiteral("Heroes"), QStringLiteral("Villains")}));
    EXPECT_EQ(f.lib().search(QString(), QStringLiteral("HEROES")).size(), 2);
    EXPECT_EQ(f.lib().search(QStringLiteral("vill")).size(), 1);
    EXPECT_EQ(f.lib().search(QStringLiteral("AN")).size(), 1);
    EXPECT_EQ(f.lib().search(QStringLiteral("nobody")).size(), 0);
}

TEST(CharacterLibrary, DuplicateGetsNewIdAndUniqueName)
{
    Fixture f;
    const QString id = addCharacter(f.lib(), QStringLiteral("Bo"));
    auto copy = f.lib().duplicate(id);
    ASSERT_TRUE(copy.ok());
    EXPECT_NE(copy.value(), id);
    EXPECT_EQ(f.lib().find(copy.value())->name, QStringLiteral("Bo copy"));
    auto copy2 = f.lib().duplicate(id);
    ASSERT_TRUE(copy2.ok());
    EXPECT_EQ(f.lib().find(copy2.value())->name, QStringLiteral("Bo copy 2"));
}

TEST(CharacterLibrary, SaveWritesFilesAndReopenLoadsThem)
{
    Fixture f;
    const QString a = addCharacter(f.lib(), QStringLiteral("Anna"));
    const QString b = addCharacter(f.lib(), QStringLiteral("Bob"));
    Character anna = *f.lib().find(a);
    anna.design.top = TopStyle::Dress;
    ASSERT_TRUE(f.lib().update(anna, QStringLiteral("Dress")).ok());

    // Nothing is written before Save.
    EXPECT_TRUE(QDir(f.charactersDir()).isEmpty());
    ASSERT_TRUE(f.project->save().ok());
    EXPECT_FALSE(f.project->isDirty());
    EXPECT_TRUE(QFile::exists(QDir(f.charactersDir()).filePath(a + QStringLiteral(".json"))));
    EXPECT_TRUE(QFile::exists(QDir(f.charactersDir()).filePath(b + QStringLiteral(".json"))));

    ASSERT_TRUE(f.lib().remove(b).ok());
    ASSERT_TRUE(f.project->save().ok());
    EXPECT_FALSE(QFile::exists(QDir(f.charactersDir()).filePath(b + QStringLiteral(".json"))));

    f.reopen();
    ASSERT_EQ(f.lib().count(), 1);
    EXPECT_EQ(f.lib().find(a)->design.top, TopStyle::Dress);
    EXPECT_TRUE(f.project->openWarnings().isEmpty());
    EXPECT_FALSE(f.project->isDirty());
}

TEST(CharacterLibrary, DamagedFilesAreSkippedAndKept)
{
    Fixture f;
    addCharacter(f.lib(), QStringLiteral("Good"));
    ASSERT_TRUE(f.project->save().ok());
    const QString damaged = test::writeFile(f.charactersDir(), QStringLiteral("broken.json"), "{ \"format\": ");

    f.reopen();
    EXPECT_EQ(f.lib().count(), 1);
    ASSERT_EQ(f.project->openWarnings().size(), 1);
    EXPECT_TRUE(f.project->openWarnings().constFirst().contains(QStringLiteral("broken.json")));

    addCharacter(f.lib(), QStringLiteral("Another"));
    ASSERT_TRUE(f.project->save().ok());
    EXPECT_TRUE(QFile::exists(damaged)); // never deleted
    EXPECT_EQ(f.lib().unmanagedFiles(), QStringList{damaged});
}

TEST(CharacterLibrary, DuplicateIdFilesKeepTheFirst)
{
    Fixture f;
    const QString id = addCharacter(f.lib(), QStringLiteral("Twin"));
    ASSERT_TRUE(f.project->save().ok());
    QFile::copy(QDir(f.charactersDir()).filePath(id + QStringLiteral(".json")),
                QDir(f.charactersDir()).filePath(QStringLiteral("zz-copy.json")));
    f.reopen();
    EXPECT_EQ(f.lib().count(), 1);
    EXPECT_EQ(f.project->openWarnings().size(), 1);
}

TEST(CharacterLibrary, SnapshotRestore)
{
    Fixture f;
    addCharacter(f.lib(), QStringLiteral("One"));
    const QByteArray snap = f.lib().snapshot();
    addCharacter(f.lib(), QStringLiteral("Two"));
    QSignalSpy reset(&f.lib(), &CharacterLibrary::libraryReset);
    ASSERT_TRUE(f.lib().restoreSnapshot(snap).ok());
    EXPECT_EQ(f.lib().count(), 1);
    EXPECT_EQ(reset.count(), 1);
    EXPECT_FALSE(f.lib().restoreSnapshot("garbage").ok());
    EXPECT_EQ(f.lib().count(), 1);
}

TEST(CharacterLibrary, ExportImportWithImagesAcrossProjects)
{
    Fixture source;
    const QString png = test::writePng(source.tmp->path(), QStringLiteral("body.png"), 40, 80, QColor(200, 30, 30));
    auto asset = source.project->assets().importFile(png);
    ASSERT_TRUE(asset.ok());

    Character c = makeCharacter(QStringLiteral("Paper cat"), CharacterKind::Image);
    c.layers << ImageLayer{asset.value().record.id, QStringLiteral("Body"), 0, 0, 1.0};
    auto id = source.lib().add(c);
    ASSERT_TRUE(id.ok());
    EXPECT_EQ(source.lib().charactersUsingAsset(asset.value().record.id), QStringList{QStringLiteral("Paper cat")});

    const QString file = QDir(source.tmp->path()).filePath(QStringLiteral("cat.cfchar"));
    ASSERT_TRUE(source.lib().exportCharacter(id.value(), file, source.project->assets()).ok());

    Fixture target;
    auto imported = target.lib().importCharacter(file, target.project->assets());
    ASSERT_TRUE(imported.ok()) << imported.error().toStdString();
    const Character* got = target.lib().find(imported.value());
    ASSERT_NE(got, nullptr);
    EXPECT_EQ(got->name, QStringLiteral("Paper cat"));
    ASSERT_EQ(got->layers.size(), 1);
    auto record = target.project->assets().find(got->layers.at(0).assetId);
    ASSERT_TRUE(record.ok() && record.value().has_value());
    EXPECT_EQ(record.value()->sha256, asset.value().record.sha256);

    // Importing again reuses the image and gives the character a new name.
    auto again = target.lib().importCharacter(file, target.project->assets());
    ASSERT_TRUE(again.ok());
    EXPECT_EQ(target.lib().find(again.value())->name, QStringLiteral("Paper cat 2"));
    EXPECT_EQ(target.project->assets().count().value(), 1);
    // The temporary import folder is cleaned up.
    const QStringList leftovers =
        QDir(QDir(target.project->rootPath()).filePath(format::kCacheDir)).entryList({QStringLiteral("import-*")});
    EXPECT_TRUE(leftovers.isEmpty());
}

TEST(CharacterLibrary, ImportRejectsDamagedFiles)
{
    Fixture f;
    const QString notJson = test::writeFile(f.tmp->path(), QStringLiteral("a.cfchar"), "nope");
    EXPECT_FALSE(f.lib().importCharacter(notJson, f.project->assets()).ok());

    // Valid structure but tampered image data.
    const QString png = test::writePng(f.tmp->path(), QStringLiteral("p.png"), 10, 10, Qt::red);
    auto asset = f.project->assets().importFile(png);
    ASSERT_TRUE(asset.ok());
    Character c = makeCharacter(QStringLiteral("T"), CharacterKind::Image);
    c.layers << ImageLayer{asset.value().record.id, QStringLiteral("L"), 0, 0, 1.0};
    auto id = f.lib().add(c);
    ASSERT_TRUE(id.ok());
    const QString file = QDir(f.tmp->path()).filePath(QStringLiteral("t.cfchar"));
    ASSERT_TRUE(f.lib().exportCharacter(id.value(), file, f.project->assets()).ok());
    QFile in(file);
    ASSERT_TRUE(in.open(QIODevice::ReadOnly));
    QByteArray bytes = in.readAll();
    in.close();
    bytes.replace("\"sha256\": \"", "\"sha256\": \"00");
    const QString tampered = test::writeFile(f.tmp->path(), QStringLiteral("bad.cfchar"), bytes);
    const int before = f.lib().count();
    auto result = f.lib().importCharacter(tampered, f.project->assets());
    ASSERT_FALSE(result.ok());
    EXPECT_TRUE(result.error().contains(QStringLiteral("damaged")));
    EXPECT_EQ(f.lib().count(), before);
}
