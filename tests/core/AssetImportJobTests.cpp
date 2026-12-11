#include "core/assets/AssetImportJob.h"
#include "core/assets/AssetManager.h"
#include "core/project/Project.h"
#include "core/project/ProjectFormat.h"
#include "core/util/FileUtils.h"
#include "support/TestSupport.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QSignalSpy>
#include <QElapsedTimer>
#include <QThread>
#include <QTimer>

#include <iostream>

#include <gtest/gtest.h>

using namespace cf;

namespace {

const VideoSettings kVideo{1280, 720, 24};

struct Fixture {
    std::unique_ptr<QTemporaryDir> tmp = test::makeTempDir();
    std::unique_ptr<QTemporaryDir> sources = test::makeTempDir();
    std::unique_ptr<Project> project;

    Fixture()
    {
        auto created = Project::create(tmp->path(), QStringLiteral("Import"), kVideo);
        EXPECT_TRUE(created.ok()) << created.error().toStdString();
        project = std::move(created).value();
    }
    QString stagingDir() const { return QDir(project->rootPath()).filePath(format::kCacheDir + "/import"); }
    int stagedFiles() const
    {
        int n = 0;
        QDirIterator it(stagingDir(), QDir::Files);
        while (it.hasNext()) {
            it.next();
            ++n;
        }
        return n;
    }
};

AssetImportSummary waitFor(AssetImportJob& job, int timeoutMs = 30000)
{
    QSignalSpy done(&job, &AssetImportJob::finished);
    EXPECT_TRUE(done.wait(timeoutMs));
    return done.isEmpty() ? AssetImportSummary{} : done.first().first().value<AssetImportSummary>();
}

} // namespace

TEST(AssetImport, PrepareAndCommitMatchSynchronousImport)
{
    Fixture f;
    const QString png = test::writePng(f.sources->path(), QStringLiteral("sky.png"), 64, 32, Qt::blue);
    auto prepared = AssetManager::prepareImport(f.project->rootPath(), png);
    ASSERT_TRUE(prepared.ok()) << prepared.error().toStdString();
    EXPECT_TRUE(QFileInfo::exists(prepared.value().stagedPath));
    EXPECT_EQ(prepared.value().sha256, fs::sha256OfFile(png).value());

    auto committed = f.project->assets().commitImport(prepared.value());
    ASSERT_TRUE(committed.ok()) << committed.error().toStdString();
    EXPECT_FALSE(committed.value().duplicate);
    EXPECT_FALSE(QFileInfo::exists(prepared.value().stagedPath));
    EXPECT_TRUE(QFileInfo::exists(f.project->assets().absolutePath(committed.value().record)));

    // Same content again: reported as duplicate, staged copy discarded.
    auto again = AssetManager::prepareImport(f.project->rootPath(), png);
    ASSERT_TRUE(again.ok());
    auto dup = f.project->assets().commitImport(again.value());
    ASSERT_TRUE(dup.ok());
    EXPECT_TRUE(dup.value().duplicate);
    EXPECT_EQ(f.stagedFiles(), 0);
    EXPECT_EQ(f.project->assets().count().value(), 1);
}

TEST(AssetImport, PrepareRejectsBadFilesWithoutLeftovers)
{
    Fixture f;
    EXPECT_FALSE(AssetManager::prepareImport(f.project->rootPath(), f.sources->filePath("missing.png")).ok());
    const QString txt = test::writeFile(f.sources->path(), QStringLiteral("notes.txt"), "hello");
    EXPECT_FALSE(AssetManager::prepareImport(f.project->rootPath(), txt).ok());

    std::atomic_bool cancel{true};
    const QString png = test::writePng(f.sources->path(), QStringLiteral("a.png"), 8, 8, Qt::red);
    auto r = AssetManager::prepareImport(f.project->rootPath(), png, &cancel);
    EXPECT_FALSE(r.ok());
    EXPECT_EQ(f.stagedFiles(), 0);
}

TEST(AssetImport, JobImportsInBackgroundAndReportsProgress)
{
    qRegisterMetaType<cf::AssetImportSummary>();
    Fixture f;
    QStringList files;
    for (int i = 0; i < 4; ++i)
        files << test::writePng(f.sources->path(), QStringLiteral("img%1.png").arg(i), 300, 200, QColor(i * 50, 10, 10));
    files << test::writeFile(f.sources->path(), QStringLiteral("bad.txt"), "x");
    files << files.first(); // duplicate

    AssetImportJob job(f.project->assets(), f.project->rootPath(), files);
    QSignalSpy progress(&job, &AssetImportJob::progress);
    QSignalSpy imported(&job, &AssetImportJob::fileImported);
    job.start();
    EXPECT_TRUE(job.isRunning());
    const AssetImportSummary summary = waitFor(job);

    EXPECT_FALSE(job.isRunning());
    EXPECT_FALSE(summary.cancelled);
    EXPECT_EQ(summary.results.size(), 5);
    EXPECT_EQ(summary.errors.size(), 1);
    EXPECT_TRUE(summary.results.last().duplicate);
    EXPECT_EQ(imported.count(), 5);
    EXPECT_GE(progress.count(), 1);
    EXPECT_EQ(f.project->assets().count().value(), 4);
    EXPECT_EQ(f.stagedFiles(), 0);
}

TEST(AssetImport, CancelStopsAndDestroyingWaits)
{
    qRegisterMetaType<cf::AssetImportSummary>();
    Fixture f;
    // A large file so the copy is still running when we cancel.
    const QString big = test::writeFile(f.sources->path(), QStringLiteral("big.wav"), QByteArray(64 * 1024 * 1024, 'a'));
    {
        AssetImportJob job(f.project->assets(), f.project->rootPath(), {big});
        job.start();
        job.cancel();
        const AssetImportSummary summary = waitFor(job);
        EXPECT_TRUE(summary.cancelled);
        EXPECT_TRUE(summary.results.isEmpty());
    }
    {
        // Deleting a running job must not crash or leave the thread running.
        auto job = std::make_unique<AssetImportJob>(f.project->assets(), f.project->rootPath(), QStringList{big});
        job->start();
        job.reset();
    }
    QCoreApplication::processEvents();
    EXPECT_EQ(f.project->assets().count().value(), 0);
    // Leftovers of the deleted job (if any) are removed when the project opens again.
    const QString root = f.project->rootPath();
    f.project.reset();
    auto reopened = Project::open(root);
    ASSERT_TRUE(reopened.ok());
    f.project = std::move(reopened).value();
    EXPECT_EQ(f.stagedFiles(), 0);
}

TEST(AssetImport, EventLoopKeepsRunningDuringLargeImport)
{
    qRegisterMetaType<cf::AssetImportSummary>();
    Fixture f;
    const QString big = test::writeFile(f.sources->path(), QStringLiteral("long.wav"), QByteArray(256 * 1024 * 1024, 'b'));
    AssetImportJob job(f.project->assets(), f.project->rootPath(), {big});
    int ticks = 0;
    qint64 longestGapMs = 0;
    QElapsedTimer gap;
    QTimer timer;
    timer.setInterval(20);
    QObject::connect(&timer, &QTimer::timeout, [&] {
        longestGapMs = std::max(longestGapMs, gap.restart());
        ++ticks;
    });
    QElapsedTimer total;
    total.start();
    gap.start();
    timer.start();
    job.start();
    const AssetImportSummary summary = waitFor(job, 120000);
    timer.stop();
    ASSERT_EQ(summary.results.size(), 1);
    std::cout << "[ perf ] 256 MB import: " << total.elapsed() << " ms, " << ticks
              << " UI timer ticks, longest gap " << longestGapMs << " ms\n";
    EXPECT_GE(ticks, 3) << "the main thread must keep processing events";
    EXPECT_LT(longestGapMs, 500);
}
