#include "core/util/FileUtils.h"
#include "support/TestSupport.h"

#include <QDir>
#include <QFile>

#include <gtest/gtest.h>

using namespace cf;

TEST(FileUtils, SanitizeReplacesForbiddenCharacters)
{
    EXPECT_EQ(fs::sanitizeFileName(QStringLiteral("My: Cartoon?")), QStringLiteral("My_ Cartoon_"));
    EXPECT_EQ(fs::sanitizeFileName(QStringLiteral("  name.  ")), QStringLiteral("name"));
    EXPECT_EQ(fs::sanitizeFileName(QStringLiteral("a/b\\c")), QStringLiteral("a_b_c"));
}

TEST(FileUtils, SanitizeRejectsMeaninglessNames)
{
    EXPECT_TRUE(fs::sanitizeFileName(QStringLiteral("???")).isEmpty());
    EXPECT_TRUE(fs::sanitizeFileName(QStringLiteral("   ")).isEmpty());
    EXPECT_TRUE(fs::sanitizeFileName(QString()).isEmpty());
}

TEST(FileUtils, SanitizeAvoidsReservedWindowsNames)
{
    EXPECT_EQ(fs::sanitizeFileName(QStringLiteral("CON")), QStringLiteral("_CON"));
    EXPECT_EQ(fs::sanitizeFileName(QStringLiteral("com1.txt")), QStringLiteral("_com1.txt"));
    EXPECT_EQ(fs::sanitizeFileName(QStringLiteral("Console")), QStringLiteral("Console"));
}

TEST(FileUtils, SanitizeTruncatesLongNames)
{
    EXPECT_LE(fs::sanitizeFileName(QString(300, QLatin1Char('x'))).size(), 100);
}

TEST(FileUtils, IsPathInside)
{
    EXPECT_TRUE(fs::isPathInside(QStringLiteral("C:/proj"), QStringLiteral("C:/proj/a/b.png")));
    EXPECT_FALSE(fs::isPathInside(QStringLiteral("C:/proj"), QStringLiteral("C:/proj")));
    EXPECT_FALSE(fs::isPathInside(QStringLiteral("C:/proj"), QStringLiteral("C:/project2/x")));
    EXPECT_FALSE(fs::isPathInside(QStringLiteral("C:/proj"), QStringLiteral("C:/proj/../evil.txt")));
}

TEST(FileUtils, AtomicWriteAndRead)
{
    auto tmp = test::makeTempDir();
    const QString path = QDir(tmp->path()).filePath(QStringLiteral("a.txt"));
    ASSERT_TRUE(fs::writeFileAtomic(path, "hello").ok());
    ASSERT_TRUE(fs::writeFileAtomic(path, "world").ok());
    auto data = fs::readFile(path);
    ASSERT_TRUE(data.ok());
    EXPECT_EQ(data.value(), QByteArray("world"));
}

TEST(FileUtils, ReadFileFailsClearly)
{
    auto tmp = test::makeTempDir();
    auto missing = fs::readFile(QDir(tmp->path()).filePath(QStringLiteral("nope.txt")));
    EXPECT_FALSE(missing.ok());
    EXPECT_TRUE(missing.error().contains(QStringLiteral("not found")));

    const QString big = test::writeFile(tmp->path(), QStringLiteral("big.bin"), QByteArray(100, 'x'));
    auto tooBig = fs::readFile(big, 10);
    EXPECT_FALSE(tooBig.ok());
}

TEST(FileUtils, Sha256MatchesKnownValue)
{
    auto tmp = test::makeTempDir();
    const QString path = test::writeFile(tmp->path(), QStringLiteral("abc.txt"), "abc");
    auto hash = fs::sha256OfFile(path);
    ASSERT_TRUE(hash.ok());
    EXPECT_EQ(hash.value(), QStringLiteral("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
}

TEST(FileUtils, CopyDirectoryHonoursExcludes)
{
    auto tmp = test::makeTempDir();
    const QString src = QDir(tmp->path()).filePath(QStringLiteral("src"));
    QDir().mkpath(src + QStringLiteral("/sub"));
    QDir().mkpath(src + QStringLiteral("/skip"));
    test::writeFile(src, QStringLiteral("keep.txt"), "1");
    test::writeFile(src + QStringLiteral("/sub"), QStringLiteral("nested.txt"), "2");
    test::writeFile(src + QStringLiteral("/skip"), QStringLiteral("x.txt"), "3");

    const QString dst = QDir(tmp->path()).filePath(QStringLiteral("dst"));
    ASSERT_TRUE(fs::copyDirectory(src, dst, {QStringLiteral("skip")}).ok());
    EXPECT_TRUE(QFile::exists(dst + QStringLiteral("/keep.txt")));
    EXPECT_TRUE(QFile::exists(dst + QStringLiteral("/sub/nested.txt")));
    EXPECT_FALSE(QFile::exists(dst + QStringLiteral("/skip")));
}

TEST(FileUtils, EnsureDirFailsWhenPathIsAFile)
{
    auto tmp = test::makeTempDir();
    const QString file = test::writeFile(tmp->path(), QStringLiteral("f"), "x");
    EXPECT_FALSE(fs::ensureDir(file).ok());
    EXPECT_TRUE(fs::ensureDir(QDir(tmp->path()).filePath(QStringLiteral("a/b/c"))).ok());
}
