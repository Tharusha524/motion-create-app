#include "core/assets/AssetManager.h"
#include "core/project/Project.h"
#include "support/TestSupport.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <gtest/gtest.h>

using namespace cf;

namespace {

struct AssetFixture {
    std::unique_ptr<QTemporaryDir> tmp = test::makeTempDir();
    QString sourceDir;
    std::unique_ptr<Project> project;

    AssetFixture()
    {
        sourceDir = QDir(tmp->path()).filePath(QStringLiteral("source"));
        QDir().mkpath(sourceDir);
        auto created = Project::create(QDir(tmp->path()).filePath(QStringLiteral("projects")),
                                       QStringLiteral("Assets"), {1280, 720, 24});
        if (created.ok())
            project = std::move(created).value();
    }
    AssetManager& assets() { return project->assets(); }
};

} // namespace

TEST(AssetManager, ImportCopiesFileAndRecordsMetadata)
{
    AssetFixture f;
    ASSERT_TRUE(f.project);
    const QString png = test::writePng(f.sourceDir, QStringLiteral("Big Tree.png"), 64, 48, Qt::darkGreen);

    auto result = f.assets().importFile(png);
    ASSERT_TRUE(result.ok()) << result.error().toStdString();
    const AssetRecord& r = result.value().record;
    EXPECT_FALSE(result.value().duplicate);
    EXPECT_EQ(r.name, QStringLiteral("Big Tree"));
    EXPECT_EQ(r.category, AssetCategory::Image);
    EXPECT_EQ(r.relativePath, QStringLiteral("imported_assets/images/Big Tree.png"));
    EXPECT_EQ(r.sizeBytes, QFileInfo(png).size());
    EXPECT_EQ(r.sha256.size(), 64);

    const QString copy = f.assets().absolutePath(r);
    EXPECT_TRUE(QFileInfo(copy).isFile());
    EXPECT_FALSE(f.assets().isMissing(r));
    EXPECT_TRUE(QFile::exists(png)); // original untouched
}

TEST(AssetManager, DuplicateContentIsDetected)
{
    AssetFixture f;
    ASSERT_TRUE(f.project);
    const QString a = test::writePng(f.sourceDir, QStringLiteral("a.png"), 16, 16, Qt::red);
    const QString b = QDir(f.sourceDir).filePath(QStringLiteral("renamed copy.png"));
    ASSERT_TRUE(QFile::copy(a, b));

    auto first = f.assets().importFile(a);
    auto second = f.assets().importFile(b);
    ASSERT_TRUE(first.ok());
    ASSERT_TRUE(second.ok());
    EXPECT_TRUE(second.value().duplicate);
    EXPECT_EQ(second.value().record.id, first.value().record.id);
    EXPECT_EQ(f.assets().count().value(), 1);
}

TEST(AssetManager, SameNameDifferentContentGetsUniqueFile)
{
    AssetFixture f;
    ASSERT_TRUE(f.project);
    const QString dir1 = QDir(f.sourceDir).filePath(QStringLiteral("one"));
    const QString dir2 = QDir(f.sourceDir).filePath(QStringLiteral("two"));
    QDir().mkpath(dir1);
    QDir().mkpath(dir2);
    auto r1 = f.assets().importFile(test::writePng(dir1, QStringLiteral("sky.png"), 8, 8, Qt::blue));
    auto r2 = f.assets().importFile(test::writePng(dir2, QStringLiteral("sky.png"), 8, 8, Qt::cyan));
    ASSERT_TRUE(r1.ok());
    ASSERT_TRUE(r2.ok());
    EXPECT_NE(r1.value().record.relativePath, r2.value().record.relativePath);
    EXPECT_TRUE(r2.value().record.relativePath.endsWith(QStringLiteral("sky_2.png")));
}

TEST(AssetManager, RejectsUnsupportedAndMissingFiles)
{
    AssetFixture f;
    ASSERT_TRUE(f.project);
    auto exe = f.assets().importFile(test::writeFile(f.sourceDir, QStringLiteral("tool.exe"), "MZ"));
    ASSERT_FALSE(exe.ok());
    EXPECT_TRUE(exe.error().contains(QStringLiteral("unsupported")));

    auto missing = f.assets().importFile(QDir(f.sourceDir).filePath(QStringLiteral("ghost.png")));
    ASSERT_FALSE(missing.ok());
    EXPECT_TRUE(missing.error().contains(QStringLiteral("not found")));

    EXPECT_FALSE(f.assets().importFile(f.sourceDir).ok()); // a folder
    EXPECT_EQ(f.assets().count().value(), 0);
}

TEST(AssetManager, CategoriesByExtension)
{
    EXPECT_EQ(AssetManager::categoryForFile(QStringLiteral("a.PNG")), AssetCategory::Image);
    EXPECT_EQ(AssetManager::categoryForFile(QStringLiteral("a.svg")), AssetCategory::Vector);
    EXPECT_EQ(AssetManager::categoryForFile(QStringLiteral("a.wav")), AssetCategory::Audio);
    EXPECT_EQ(AssetManager::categoryForFile(QStringLiteral("a.mp4")), AssetCategory::Video);
    EXPECT_FALSE(AssetManager::categoryForFile(QStringLiteral("a.docx")).has_value());
    EXPECT_TRUE(AssetManager::fileDialogFilter().contains(QStringLiteral("*.svg")));
}

TEST(AssetManager, MissingFileDetectionAndRestoreByReimport)
{
    AssetFixture f;
    ASSERT_TRUE(f.project);
    const QString png = test::writePng(f.sourceDir, QStringLiteral("house.png"), 20, 20, Qt::yellow);
    auto imported = f.assets().importFile(png);
    ASSERT_TRUE(imported.ok());
    const AssetRecord record = imported.value().record;

    ASSERT_TRUE(QFile::remove(f.assets().absolutePath(record)));
    auto missing = f.assets().findMissing();
    ASSERT_TRUE(missing.ok());
    ASSERT_EQ(missing.value().size(), 1);
    EXPECT_EQ(missing.value().first().id, record.id);

    auto again = f.assets().importFile(png);
    ASSERT_TRUE(again.ok());
    EXPECT_TRUE(again.value().duplicate);
    EXPECT_TRUE(again.value().restoredMissingFile);
    EXPECT_TRUE(f.assets().findMissing().value().isEmpty());
}

TEST(AssetManager, RelocateReplacesMissingFile)
{
    AssetFixture f;
    ASSERT_TRUE(f.project);
    auto imported = f.assets().importFile(test::writePng(f.sourceDir, QStringLiteral("cat.png"), 10, 10, Qt::gray));
    ASSERT_TRUE(imported.ok());
    const AssetRecord record = imported.value().record;
    ASSERT_TRUE(f.assets().setTags(record.id, {QStringLiteral("pet")}).ok());
    ASSERT_TRUE(QFile::remove(f.assets().absolutePath(record)));

    const QString replacement = test::writePng(f.sourceDir, QStringLiteral("cat-v2.png"), 12, 12, Qt::black);
    ASSERT_TRUE(f.assets().relocate(record.id, replacement).ok());

    auto updated = f.assets().find(record.id);
    ASSERT_TRUE(updated.ok() && updated.value().has_value());
    EXPECT_FALSE(f.assets().isMissing(*updated.value()));
    EXPECT_NE(updated.value()->sha256, record.sha256);
    EXPECT_EQ(updated.value()->tags, QStringList{QStringLiteral("pet")}); // identity kept

    // A different kind of file is refused.
    EXPECT_FALSE(f.assets().relocate(record.id, test::writeFile(f.sourceDir, QStringLiteral("x.wav"), "RIFF")).ok());
}

TEST(AssetManager, RemoveDeletesFileAndRow)
{
    AssetFixture f;
    ASSERT_TRUE(f.project);
    auto imported = f.assets().importFile(test::writePng(f.sourceDir, QStringLiteral("rock.png"), 10, 10, Qt::gray));
    ASSERT_TRUE(imported.ok());
    const QString path = f.assets().absolutePath(imported.value().record);

    ASSERT_TRUE(f.assets().remove(imported.value().record.id).ok());
    EXPECT_FALSE(QFile::exists(path));
    EXPECT_EQ(f.assets().count().value(), 0);
    EXPECT_FALSE(f.assets().remove(imported.value().record.id).ok());
}

TEST(AssetManager, ListFiltersByTextCategoryAndFavorite)
{
    AssetFixture f;
    ASSERT_TRUE(f.project);
    auto tree = f.assets().importFile(test::writePng(f.sourceDir, QStringLiteral("Oak Tree.png"), 8, 8, Qt::green));
    auto river = f.assets().importFile(test::writePng(f.sourceDir, QStringLiteral("River.png"), 8, 8, Qt::blue));
    auto svg = f.assets().importFile(test::writeFile(
        f.sourceDir, QStringLiteral("star.svg"),
        R"(<svg xmlns="http://www.w3.org/2000/svg" width="10" height="10"><rect width="10" height="10"/></svg>)"));
    ASSERT_TRUE(tree.ok() && river.ok() && svg.ok());

    ASSERT_TRUE(f.assets().setTags(river.value().record.id, {QStringLiteral(" Water "), QStringLiteral("water")}).ok());
    ASSERT_TRUE(f.assets().setFavorite(tree.value().record.id, true).ok());

    EXPECT_EQ(f.assets().list({QStringLiteral("tree"), {}, false}).value().size(), 1);
    EXPECT_EQ(f.assets().list({QStringLiteral("WATER"), {}, false}).value().size(), 1);
    EXPECT_EQ(f.assets().list({QString(), AssetCategory::Vector, false}).value().size(), 1);
    EXPECT_EQ(f.assets().list({QString(), {}, true}).value().size(), 1);
    EXPECT_EQ(f.assets().list({QStringLiteral("100%_"), {}, false}).value().size(), 0); // LIKE wildcards escaped
    EXPECT_EQ(f.assets().list().value().size(), 3);

    auto riverRecord = f.assets().find(river.value().record.id);
    EXPECT_EQ(riverRecord.value()->tags, QStringList{QStringLiteral("water")}); // normalized, de-duplicated
}

TEST(AssetManager, RenameValidates)
{
    AssetFixture f;
    ASSERT_TRUE(f.project);
    auto imported = f.assets().importFile(test::writePng(f.sourceDir, QStringLiteral("a.png"), 8, 8, Qt::red));
    ASSERT_TRUE(imported.ok());
    EXPECT_FALSE(f.assets().rename(imported.value().record.id, QStringLiteral("  ")).ok());
    ASSERT_TRUE(f.assets().rename(imported.value().record.id, QStringLiteral("Red Ball")).ok());
    EXPECT_EQ(f.assets().find(imported.value().record.id).value()->name, QStringLiteral("Red Ball"));
}

TEST(AssetManager, AssetsPersistAcrossReopen)
{
    AssetFixture f;
    ASSERT_TRUE(f.project);
    auto imported = f.assets().importFile(test::writePng(f.sourceDir, QStringLiteral("a.png"), 8, 8, Qt::red));
    ASSERT_TRUE(imported.ok());
    const QString root = f.project->rootPath();
    f.project.reset();

    auto reopened = Project::open(root);
    ASSERT_TRUE(reopened.ok());
    auto all = reopened.value()->assets().list();
    ASSERT_TRUE(all.ok());
    ASSERT_EQ(all.value().size(), 1);
    EXPECT_EQ(all.value().first().id, imported.value().record.id);
    EXPECT_EQ(all.value().first().importedUtc.isValid(), true);
}

TEST(AssetManager, PathOutsideProjectIsTreatedAsMissing)
{
    AssetFixture f;
    ASSERT_TRUE(f.project);
    AssetRecord evil;
    evil.relativePath = QStringLiteral("../../outside.png");
    EXPECT_TRUE(f.assets().absolutePath(evil).isEmpty());
    EXPECT_TRUE(f.assets().isMissing(evil));
}
