#include "core/project/ProjectDatabase.h"
#include "core/project/ProjectFormat.h"
#include "support/TestSupport.h"

#include <QDir>
#include <QFile>
#include <QSqlQuery>

#include <gtest/gtest.h>

using namespace cf;

TEST(ProjectDatabase, CreatesCurrentSchema)
{
    auto tmp = test::makeTempDir();
    auto db = ProjectDatabase::open(QDir(tmp->path()).filePath(QStringLiteral("p.db")));
    ASSERT_TRUE(db.ok()) << db.error().toStdString();
    EXPECT_EQ(db.value()->schemaVersion(), format::kCurrentSchemaVersion);

    QSqlQuery q(db.value()->connection());
    ASSERT_TRUE(q.exec(QStringLiteral("SELECT name FROM sqlite_master WHERE type='table' AND name='assets'")));
    EXPECT_TRUE(q.next());
}

TEST(ProjectDatabase, ReopenKeepsData)
{
    auto tmp = test::makeTempDir();
    const QString path = QDir(tmp->path()).filePath(QStringLiteral("p.db"));
    {
        auto db = ProjectDatabase::open(path);
        ASSERT_TRUE(db.ok());
        ASSERT_TRUE(db.value()
                        ->exec(QStringLiteral("INSERT INTO assets (id, name, category, rel_path, sha256, size_bytes, "
                                              "imported_utc) VALUES ('a', 'n', 'image', 'x/y.png', 'h', 1, 't')"))
                        .ok());
    }
    auto db = ProjectDatabase::open(path);
    ASSERT_TRUE(db.ok());
    QSqlQuery q(db.value()->connection());
    ASSERT_TRUE(q.exec(QStringLiteral("SELECT COUNT(*) FROM assets")));
    ASSERT_TRUE(q.next());
    EXPECT_EQ(q.value(0).toInt(), 1);
}

TEST(ProjectDatabase, RejectsNewerSchema)
{
    auto tmp = test::makeTempDir();
    const QString path = QDir(tmp->path()).filePath(QStringLiteral("p.db"));
    {
        auto db = ProjectDatabase::open(path);
        ASSERT_TRUE(db.ok());
        ASSERT_TRUE(db.value()->exec(QStringLiteral("PRAGMA user_version = 99")).ok());
    }
    auto db = ProjectDatabase::open(path);
    ASSERT_FALSE(db.ok());
    EXPECT_TRUE(db.error().contains(QStringLiteral("newer version")));
}

TEST(ProjectDatabase, BackupProducesUsableCopy)
{
    auto tmp = test::makeTempDir();
    auto db = ProjectDatabase::open(QDir(tmp->path()).filePath(QStringLiteral("p.db")));
    ASSERT_TRUE(db.ok());
    const QString backup = QDir(tmp->path()).filePath(QStringLiteral("backup's copy.db"));
    ASSERT_TRUE(db.value()->backupTo(backup).ok());
    ASSERT_TRUE(db.value()->backupTo(backup).ok()); // overwriting an old backup works
    EXPECT_TRUE(QFile::exists(backup));

    auto copy = ProjectDatabase::open(backup);
    ASSERT_TRUE(copy.ok());
    EXPECT_EQ(copy.value()->schemaVersion(), format::kCurrentSchemaVersion);
}

TEST(ProjectDatabase, NonDatabaseFileFailsCleanly)
{
    auto tmp = test::makeTempDir();
    const QString path = test::writeFile(tmp->path(), QStringLiteral("junk.db"), QByteArray(4096, 'z'));
    auto db = ProjectDatabase::open(path);
    EXPECT_FALSE(db.ok());
}
