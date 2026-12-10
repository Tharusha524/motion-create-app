#include "core/project/Project.h"
#include "core/project/ProjectManager.h"
#include "core/settings/AppSettings.h"
#include "support/TestSupport.h"

#include <QDir>
#include <QSignalSpy>

#include <gtest/gtest.h>

using namespace cf;

namespace {
const VideoSettings kVideo{1280, 720, 24};

struct Fixture {
    std::unique_ptr<QTemporaryDir> tmp = test::makeTempDir();
    std::unique_ptr<AppSettings> settings =
        AppSettings::createAt(QDir(tmp->path()).filePath(QStringLiteral("settings.ini")));
    QString projectsDir = QDir(tmp->path()).filePath(QStringLiteral("projects"));
};
} // namespace

TEST(ProjectManager, CreateOpenCloseLifecycle)
{
    Fixture f;
    ProjectManager manager(*f.settings);
    QSignalSpy changed(&manager, &ProjectManager::currentProjectChanged);

    ASSERT_TRUE(manager.createProject(f.projectsDir, QStringLiteral("First"), kVideo).ok());
    ASSERT_TRUE(manager.hasProject());
    const QString firstRoot = manager.current()->rootPath();
    EXPECT_EQ(changed.count(), 1);
    EXPECT_EQ(f.settings->recentProjects().value(0), QDir::cleanPath(firstRoot));

    ASSERT_TRUE(manager.createProject(f.projectsDir, QStringLiteral("Second"), kVideo).ok());
    EXPECT_EQ(manager.current()->name(), QStringLiteral("Second"));

    // The first project was closed (lock released), so it can be reopened.
    ASSERT_TRUE(manager.openProject(firstRoot).ok());
    EXPECT_EQ(manager.current()->name(), QStringLiteral("First"));
    EXPECT_EQ(f.settings->recentProjects().size(), 2);

    manager.closeProject();
    EXPECT_FALSE(manager.hasProject());
    EXPECT_EQ(changed.last().at(0).value<Project*>(), nullptr);
}

TEST(ProjectManager, OpeningCurrentProjectAgainIsNoOp)
{
    Fixture f;
    ProjectManager manager(*f.settings);
    ASSERT_TRUE(manager.createProject(f.projectsDir, QStringLiteral("P"), kVideo).ok());
    Project* before = manager.current();
    ASSERT_TRUE(manager.openProject(before->rootPath()).ok());
    EXPECT_EQ(manager.current(), before);
}

TEST(ProjectManager, FailedOpenKeepsCurrentProject)
{
    Fixture f;
    ProjectManager manager(*f.settings);
    ASSERT_TRUE(manager.createProject(f.projectsDir, QStringLiteral("P"), kVideo).ok());
    Project* before = manager.current();
    EXPECT_FALSE(manager.openProject(QDir(f.tmp->path()).filePath(QStringLiteral("missing"))).ok());
    EXPECT_EQ(manager.current(), before);
}

TEST(ProjectManager, SaveAsSwitchesToCopy)
{
    Fixture f;
    ProjectManager manager(*f.settings);
    ASSERT_TRUE(manager.createProject(f.projectsDir, QStringLiteral("P"), kVideo).ok());
    manager.current()->setDescription(QStringLiteral("draft"));
    ASSERT_TRUE(manager.current()->writeAutosave().ok());
    const QString originalRoot = manager.current()->rootPath();

    ASSERT_TRUE(manager.saveAs(f.projectsDir, QStringLiteral("P copy")).ok());
    EXPECT_EQ(manager.current()->name(), QStringLiteral("P copy"));
    EXPECT_EQ(manager.current()->manifest().description, QStringLiteral("draft"));

    // The original's autosave is gone (its changes moved to the copy).
    auto original = Project::open(originalRoot);
    ASSERT_TRUE(original.ok());
    EXPECT_FALSE(original.value()->hasRecoverableAutosave());
}

TEST(ProjectManager, CloseDiscardsAutosaveButDestructionKeepsIt)
{
    Fixture f;
    QString root;
    {
        ProjectManager manager(*f.settings);
        ASSERT_TRUE(manager.createProject(f.projectsDir, QStringLiteral("P"), kVideo).ok());
        root = manager.current()->rootPath();
        manager.current()->setName(QStringLiteral("P2"));
        ASSERT_TRUE(manager.autosave().autosaveNow().ok());
        // Manager destroyed without closeProject(): behaves like a crash.
    }
    {
        auto p = Project::open(root);
        ASSERT_TRUE(p.ok());
        EXPECT_TRUE(p.value()->hasRecoverableAutosave());
    }
    {
        ProjectManager manager(*f.settings);
        ASSERT_TRUE(manager.openProject(root).ok());
        manager.closeProject(); // user decided: autosave is no longer needed
    }
    auto p = Project::open(root);
    ASSERT_TRUE(p.ok());
    EXPECT_FALSE(p.value()->hasRecoverableAutosave());
}

TEST(ProjectManager, AutosaveIntervalFollowsSettings)
{
    Fixture f;
    f.settings->setAutosaveIntervalMinutes(5);
    ProjectManager manager(*f.settings);
    EXPECT_EQ(manager.autosave().interval(), std::chrono::minutes(5));
    f.settings->setAutosaveIntervalMinutes(0);
    EXPECT_FALSE(manager.autosave().isEnabled());
}
