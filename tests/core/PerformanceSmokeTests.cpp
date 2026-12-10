// Coarse timing of common operations on the developer's real disk.
// Limits are deliberately generous: these tests catch regressions of an
// order of magnitude, not small slowdowns. Timings are printed so they can be
// copied into docs/TEST_REPORT.md.

#include "core/assets/AssetManager.h"
#include "core/project/Project.h"
#include "support/TestSupport.h"

#include <QDir>
#include <QElapsedTimer>

#include <gtest/gtest.h>

#include <cstdio>

using namespace cf;

TEST(PerformanceSmoke, ProjectAndAssetOperations)
{
    auto tmp = test::makeTempDir();
    const QString src = QDir(tmp->path()).filePath(QStringLiteral("src"));
    QDir().mkpath(src);
    QStringList images;
    for (int i = 0; i < 20; ++i)
        images << test::writePng(src, QStringLiteral("img%1.png").arg(i), 256, 256, QColor(i * 10, 100, 200));

    QElapsedTimer t;
    t.start();
    auto created = Project::create(QDir(tmp->path()).filePath(QStringLiteral("p")), QStringLiteral("Perf"),
                                   {1920, 1080, 24});
    const qint64 createMs = t.restart();
    ASSERT_TRUE(created.ok());
    Project& project = *created.value();

    for (const QString& image : images)
        ASSERT_TRUE(project.assets().importFile(image).ok());
    const qint64 importMs = t.restart();

    auto listed = project.assets().list();
    const qint64 listMs = t.restart();
    ASSERT_TRUE(listed.ok());
    ASSERT_EQ(listed.value().size(), 20);

    project.setName(QStringLiteral("Perf 2"));
    ASSERT_TRUE(project.save().ok());
    const qint64 saveMs = t.restart();

    const QString root = project.rootPath();
    created.value().reset();
    const qint64 closeMs = t.restart();

    auto reopened = Project::open(root);
    const qint64 openMs = t.restart();
    ASSERT_TRUE(reopened.ok());

    std::printf("[perf] create %lld ms | import 20 x 256px PNG %lld ms (%.1f ms each) | list %lld ms | "
                "save %lld ms | close %lld ms | open %lld ms\n",
                createMs, importMs, importMs / 20.0, listMs, saveMs, closeMs, openMs);

    EXPECT_LT(createMs, 5000);
    EXPECT_LT(importMs, 20000);
    EXPECT_LT(listMs, 1000);
    EXPECT_LT(saveMs, 5000);
    EXPECT_LT(openMs, 5000);
}
