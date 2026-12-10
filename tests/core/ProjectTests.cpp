#include "core/assets/AssetManager.h"
#include "core/project/Project.h"
#include "core/project/ProjectFormat.h"
#include "support/TestSupport.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSignalSpy>

#include <gtest/gtest.h>

using namespace cf;

namespace {
const VideoSettings kVideo{1280, 720, 24};
}

TEST(Project, CreateMakesStandardLayout)
{
    auto tmp = test::makeTempDir();
    auto project = Project::create(tmp->path(), QStringLiteral("Lost in the Jungle"), kVideo);
    ASSERT_TRUE(project.ok()) << project.error().toStdString();

    const QString root = project.value()->rootPath();
    EXPECT_EQ(QFileInfo(root).fileName(), QStringLiteral("Lost in the Jungle"));
    EXPECT_TRUE(QFile::exists(QDir(root).filePath(format::kManifestFile)));
    EXPECT_TRUE(QFile::exists(QDir(root).filePath(format::kDatabaseFile)));
    for (const QString& folder : format::kStandardFolders)
        EXPECT_TRUE(QFileInfo(QDir(root).filePath(folder)).isDir()) << folder.toStdString();
    EXPECT_FALSE(project.value()->isDirty());
    EXPECT_EQ(project.value()->manifest().video, kVideo);
}

TEST(Project, CreateRejectsExistingNonEmptyFolder)
{
    auto tmp = test::makeTempDir();
    QDir().mkpath(QDir(tmp->path()).filePath(QStringLiteral("Taken")));
    test::writeFile(QDir(tmp->path()).filePath(QStringLiteral("Taken")), QStringLiteral("x.txt"), "x");

    auto project = Project::create(tmp->path(), QStringLiteral("Taken"), kVideo);
    ASSERT_FALSE(project.ok());
    EXPECT_TRUE(project.error().contains(QStringLiteral("already exists")));
    EXPECT_TRUE(QFile::exists(QDir(tmp->path()).filePath(QStringLiteral("Taken/x.txt")))); // untouched
}

TEST(Project, CreateRejectsBadInput)
{
    auto tmp = test::makeTempDir();
    EXPECT_FALSE(Project::create(tmp->path(), QStringLiteral("   "), kVideo).ok());
    EXPECT_FALSE(Project::create(tmp->path(), QStringLiteral("???"), kVideo).ok());
    EXPECT_FALSE(Project::create(tmp->path(), QStringLiteral("Ok"), VideoSettings{101, 100, 24}).ok());
    EXPECT_FALSE(Project::create(QString(), QStringLiteral("Ok"), kVideo).ok());
}

TEST(Project, CreateSanitizesFolderName)
{
    auto tmp = test::makeTempDir();
    auto project = Project::create(tmp->path(), QStringLiteral("Cat: The Movie?"), kVideo);
    ASSERT_TRUE(project.ok());
    EXPECT_EQ(QFileInfo(project.value()->rootPath()).fileName(), QStringLiteral("Cat_ The Movie_"));
    EXPECT_EQ(project.value()->name(), QStringLiteral("Cat: The Movie?"));
}

TEST(Project, SaveAndReopenPreservesMetadata)
{
    auto tmp = test::makeTempDir();
    QString root;
    QUuid id;
    {
        auto project = Project::create(tmp->path(), QStringLiteral("Original"), kVideo);
        ASSERT_TRUE(project.ok());
        Project& p = *project.value();
        root = p.rootPath();
        id = p.manifest().id;

        QSignalSpy dirtySpy(&p, &Project::dirtyChanged);
        p.setName(QStringLiteral("Renamed"));
        p.setDescription(QStringLiteral("Desc"));
        ASSERT_TRUE(p.setVideoSettings({1920, 1080, 30}).ok());
        EXPECT_TRUE(p.isDirty());
        EXPECT_EQ(dirtySpy.count(), 1);

        ASSERT_TRUE(p.save().ok());
        EXPECT_FALSE(p.isDirty());
    }

    auto reopened = Project::open(root);
    ASSERT_TRUE(reopened.ok()) << reopened.error().toStdString();
    const ProjectManifest& m = reopened.value()->manifest();
    EXPECT_EQ(m.id, id);
    EXPECT_EQ(m.name, QStringLiteral("Renamed"));
    EXPECT_EQ(m.description, QStringLiteral("Desc"));
    EXPECT_EQ(m.video, (VideoSettings{1920, 1080, 30}));
}

TEST(Project, OpenAcceptsManifestFilePath)
{
    auto tmp = test::makeTempDir();
    QString manifest;
    {
        auto project = Project::create(tmp->path(), QStringLiteral("P"), kVideo);
        ASSERT_TRUE(project.ok());
        manifest = project.value()->manifestPath();
    }
    EXPECT_TRUE(Project::open(manifest).ok());
}

TEST(Project, SaveKeepsBackups)
{
    auto tmp = test::makeTempDir();
    auto project = Project::create(tmp->path(), QStringLiteral("P"), kVideo);
    ASSERT_TRUE(project.ok());
    Project& p = *project.value();
    p.setName(QStringLiteral("Second"));
    ASSERT_TRUE(p.save().ok());

    EXPECT_TRUE(QFile::exists(QDir(p.rootPath()).filePath(format::kManifestBackupFile)));
    EXPECT_TRUE(QFile::exists(
        QDir(p.rootPath()).filePath(format::kBackupDir + QStringLiteral("/") + format::kDatabaseBackupFile)));

    auto backup = ProjectManifest::readFile(QDir(p.rootPath()).filePath(format::kManifestBackupFile));
    ASSERT_TRUE(backup.ok());
    EXPECT_EQ(backup.value().name, QStringLiteral("P")); // previous version
}

TEST(Project, OpenFailsForMissingOrForeignFolders)
{
    auto tmp = test::makeTempDir();
    auto missing = Project::open(QDir(tmp->path()).filePath(QStringLiteral("does-not-exist")));
    ASSERT_FALSE(missing.ok());
    EXPECT_TRUE(missing.error().contains(QStringLiteral("could not be found")));

    auto notProject = Project::open(tmp->path());
    ASSERT_FALSE(notProject.ok());
    EXPECT_TRUE(notProject.error().contains(QStringLiteral("project.json is missing")));
}

TEST(Project, OpenReportsCorruptManifestAndBackup)
{
    auto tmp = test::makeTempDir();
    QString root;
    {
        auto project = Project::create(tmp->path(), QStringLiteral("P"), kVideo);
        ASSERT_TRUE(project.ok());
        root = project.value()->rootPath();
        project.value()->setName(QStringLiteral("P2"));
        ASSERT_TRUE(project.value()->save().ok()); // creates project.json.bak
    }
    test::writeFile(root, format::kManifestFile, "{ broken");

    auto opened = Project::open(root);
    ASSERT_FALSE(opened.ok());
    EXPECT_TRUE(opened.error().contains(QStringLiteral("damaged")));
    EXPECT_TRUE(opened.error().contains(QStringLiteral("project.json.bak")));
}

TEST(Project, OpenReportsMissingDatabase)
{
    auto tmp = test::makeTempDir();
    QString root;
    {
        auto project = Project::create(tmp->path(), QStringLiteral("P"), kVideo);
        ASSERT_TRUE(project.ok());
        root = project.value()->rootPath();
    }
    ASSERT_TRUE(QFile::remove(QDir(root).filePath(format::kDatabaseFile)));
    auto opened = Project::open(root);
    ASSERT_FALSE(opened.ok());
    EXPECT_TRUE(opened.error().contains(QStringLiteral("project.db")));
}

TEST(Project, LockPreventsOpeningTwice)
{
    auto tmp = test::makeTempDir();
    auto first = Project::create(tmp->path(), QStringLiteral("P"), kVideo);
    ASSERT_TRUE(first.ok());

    auto second = Project::open(first.value()->rootPath());
    ASSERT_FALSE(second.ok());
    EXPECT_TRUE(second.error().contains(QStringLiteral("already open")));

    const QString root = first.value()->rootPath();
    first.value().reset(); // closing releases the lock
    EXPECT_TRUE(Project::open(root).ok());
}

TEST(Project, RecreatesDeletedStandardFoldersOnOpen)
{
    auto tmp = test::makeTempDir();
    QString root;
    {
        auto project = Project::create(tmp->path(), QStringLiteral("P"), kVideo);
        ASSERT_TRUE(project.ok());
        root = project.value()->rootPath();
    }
    ASSERT_TRUE(QDir(QDir(root).filePath(QStringLiteral("renders"))).removeRecursively());
    ASSERT_TRUE(Project::open(root).ok());
    EXPECT_TRUE(QFileInfo(QDir(root).filePath(QStringLiteral("renders"))).isDir());
}

TEST(Project, SaveCopyAsCreatesIndependentCopyWithAssets)
{
    auto tmp = test::makeTempDir();
    auto project = Project::create(tmp->path(), QStringLiteral("Original"), kVideo);
    ASSERT_TRUE(project.ok());
    Project& original = *project.value();

    const QString png = test::writePng(tmp->path(), QStringLiteral("tree.png"), 32, 32, Qt::green);
    ASSERT_TRUE(original.assets().importFile(png).ok());
    original.setDescription(QStringLiteral("unsaved change"));

    const QString copies = QDir(tmp->path()).filePath(QStringLiteral("copies"));
    auto copy = original.saveCopyAs(copies, QStringLiteral("The Copy"));
    ASSERT_TRUE(copy.ok()) << copy.error().toStdString();
    Project& c = *copy.value();

    EXPECT_NE(c.manifest().id, original.manifest().id);
    EXPECT_EQ(c.name(), QStringLiteral("The Copy"));
    EXPECT_EQ(c.manifest().description, QStringLiteral("unsaved change"));
    EXPECT_FALSE(c.isDirty());
    auto count = c.assets().count();
    ASSERT_TRUE(count.ok());
    EXPECT_EQ(count.value(), 1);
    auto missing = c.assets().findMissing();
    ASSERT_TRUE(missing.ok());
    EXPECT_TRUE(missing.value().isEmpty());

    // The original on disk is unchanged.
    auto onDisk = ProjectManifest::readFile(original.manifestPath());
    ASSERT_TRUE(onDisk.ok());
    EXPECT_EQ(onDisk.value().description, QString());
}

TEST(Project, SaveCopyAsRejectsTargetInsideProject)
{
    auto tmp = test::makeTempDir();
    auto project = Project::create(tmp->path(), QStringLiteral("P"), kVideo);
    ASSERT_TRUE(project.ok());
    auto copy = project.value()->saveCopyAs(project.value()->rootPath(), QStringLiteral("Inner"));
    EXPECT_FALSE(copy.ok());
}
