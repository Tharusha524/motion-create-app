#include "core/assets/ThumbnailCache.h"
#include "support/TestSupport.h"

#include <QDir>
#include <QFile>

#include <gtest/gtest.h>

using namespace cf;

TEST(ThumbnailCache, RendersWithinMaxEdgeKeepingAspect)
{
    auto tmp = test::makeTempDir();
    const QString png = test::writePng(tmp->path(), QStringLiteral("wide.png"), 800, 400, Qt::red);
    auto image = ThumbnailCache::render(png, 100);
    ASSERT_TRUE(image.ok()) << image.error().toStdString();
    EXPECT_EQ(image.value().width(), 100);
    EXPECT_EQ(image.value().height(), 50);
}

TEST(ThumbnailCache, SmallImagesAreNotUpscaled)
{
    auto tmp = test::makeTempDir();
    const QString png = test::writePng(tmp->path(), QStringLiteral("small.png"), 20, 10, Qt::red);
    auto image = ThumbnailCache::render(png, 100);
    ASSERT_TRUE(image.ok());
    EXPECT_EQ(image.value().size(), QSize(20, 10));
}

TEST(ThumbnailCache, CachesOnDisk)
{
    auto tmp = test::makeTempDir();
    const QString png = test::writePng(tmp->path(), QStringLiteral("a.png"), 300, 300, Qt::blue);
    ThumbnailCache cache(QDir(tmp->path()).filePath(QStringLiteral("cache")), 64);

    EXPECT_FALSE(cache.loadCached(QStringLiteral("key")).has_value());
    auto first = cache.getOrCreate(QStringLiteral("key"), png);
    ASSERT_TRUE(first.ok());
    EXPECT_TRUE(QFile::exists(cache.pathFor(QStringLiteral("key"))));

    // The cached copy is used even if the source disappears.
    ASSERT_TRUE(QFile::remove(png));
    auto second = cache.getOrCreate(QStringLiteral("key"), png);
    ASSERT_TRUE(second.ok());
    EXPECT_EQ(second.value().size(), QSize(64, 64));
}

TEST(ThumbnailCache, InvalidImageFails)
{
    auto tmp = test::makeTempDir();
    const QString bad = test::writeFile(tmp->path(), QStringLiteral("bad.png"), "not an image");
    EXPECT_FALSE(ThumbnailCache::render(bad, 64).ok());
}
