#include "core/project/AutosaveService.h"
#include "core/project/Project.h"
#include "support/TestSupport.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QSignalSpy>

#include <gtest/gtest.h>

#include <functional>

using namespace cf;

namespace {
const VideoSettings kVideo{1280, 720, 24};

bool waitFor(const std::function<bool()>& condition, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < timeoutMs)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    return condition();
}
} // namespace

TEST(CrashRecovery, AutosaveSurvivesSimulatedCrashAndCanBeRecovered)
{
    auto tmp = test::makeTempDir();
    QString root;
    {
        auto project = Project::create(tmp->path(), QStringLiteral("Story"), kVideo);
        ASSERT_TRUE(project.ok());
        root = project.value()->rootPath();
        project.value()->setName(QStringLiteral("Story (edited)"));
        ASSERT_TRUE(project.value()->writeAutosave().ok());
        // Simulated crash: the Project is destroyed without save() and
        // without discardAutosave().
    }

    auto reopened = Project::open(root);
    ASSERT_TRUE(reopened.ok()) << reopened.error().toStdString();
    Project& p = *reopened.value();
    EXPECT_EQ(p.name(), QStringLiteral("Story")); // saved version
    ASSERT_TRUE(p.hasRecoverableAutosave());
    EXPECT_TRUE(p.autosaveTimestampUtc().has_value());

    ASSERT_TRUE(p.recoverFromAutosave().ok());
    EXPECT_EQ(p.name(), QStringLiteral("Story (edited)"));
    EXPECT_TRUE(p.isDirty());

    ASSERT_TRUE(p.save().ok());
    EXPECT_FALSE(p.hasRecoverableAutosave()); // saving clears recovery data
}

TEST(CrashRecovery, DiscardRemovesAutosave)
{
    auto tmp = test::makeTempDir();
    auto project = Project::create(tmp->path(), QStringLiteral("P"), kVideo);
    ASSERT_TRUE(project.ok());
    project.value()->setName(QStringLiteral("Q"));
    ASSERT_TRUE(project.value()->writeAutosave().ok());
    ASSERT_TRUE(project.value()->hasRecoverableAutosave());
    project.value()->discardAutosave();
    EXPECT_FALSE(project.value()->hasRecoverableAutosave());
}

TEST(CrashRecovery, AutosaveFromAnotherProjectIsRejected)
{
    auto tmp = test::makeTempDir();
    auto a = Project::create(tmp->path(), QStringLiteral("A"), kVideo);
    auto b = Project::create(tmp->path(), QStringLiteral("B"), kVideo);
    ASSERT_TRUE(a.ok());
    ASSERT_TRUE(b.ok());
    a.value()->setName(QStringLiteral("A2"));
    ASSERT_TRUE(a.value()->writeAutosave().ok());

    QDir().mkpath(QFileInfo(b.value()->autosaveManifestPath()).absolutePath());
    ASSERT_TRUE(QFile::copy(a.value()->autosaveManifestPath(), b.value()->autosaveManifestPath()));

    auto st = b.value()->recoverFromAutosave();
    EXPECT_FALSE(st.ok());
    EXPECT_EQ(b.value()->name(), QStringLiteral("B"));
}

TEST(AutosaveService, WritesOnlyWhenDirty)
{
    auto tmp = test::makeTempDir();
    auto project = Project::create(tmp->path(), QStringLiteral("P"), kVideo);
    ASSERT_TRUE(project.ok());
    Project& p = *project.value();

    AutosaveService service;
    service.setProject(&p);
    ASSERT_TRUE(service.autosaveNow().ok());
    EXPECT_FALSE(p.hasRecoverableAutosave()); // clean project: nothing written

    p.setName(QStringLiteral("Changed"));
    QSignalSpy spy(&service, &AutosaveService::autosaved);
    ASSERT_TRUE(service.autosaveNow().ok());
    EXPECT_TRUE(p.hasRecoverableAutosave());
    EXPECT_EQ(spy.count(), 1);
    EXPECT_TRUE(service.lastAutosaveUtc().has_value());
}

TEST(AutosaveService, TimerTriggersAutosave)
{
    auto tmp = test::makeTempDir();
    auto project = Project::create(tmp->path(), QStringLiteral("P"), kVideo);
    ASSERT_TRUE(project.ok());
    Project& p = *project.value();
    p.setName(QStringLiteral("Changed"));

    AutosaveService service;
    service.setProject(&p);
    service.setInterval(std::chrono::milliseconds(50));
    EXPECT_TRUE(waitFor([&] { return p.hasRecoverableAutosave(); }, 3000));

    service.setInterval(std::chrono::milliseconds(0));
    EXPECT_FALSE(service.isEnabled());
}

TEST(AutosaveService, DetachingProjectStopsAutosave)
{
    auto tmp = test::makeTempDir();
    auto project = Project::create(tmp->path(), QStringLiteral("P"), kVideo);
    ASSERT_TRUE(project.ok());
    Project& p = *project.value();
    p.setName(QStringLiteral("Changed"));

    AutosaveService service;
    service.setInterval(std::chrono::milliseconds(30));
    service.setProject(&p);
    service.setProject(nullptr);
    waitFor([] { return false; }, 200);
    EXPECT_FALSE(p.hasRecoverableAutosave());
}
