#include "core/assets/AssetManager.h"
#include "core/project/Project.h"
#include "core/project/ProjectManager.h"
#include "core/settings/AppSettings.h"
#include "support/TestSupport.h"
#include "ui/MainWindow.h"
#include "ui/theme/ThemeManager.h"
#include "ui/workspaces/AssetLibraryWorkspace.h"
#include "ui/workspaces/DashboardWorkspace.h"
#include "ui/workspaces/PlannedWorkspace.h"

#include <QAbstractButton>
#include <QDir>
#include <QPixmap>

#include <gtest/gtest.h>

using namespace cf;
using namespace cf::ui;

namespace {

struct UiFixture {
    std::unique_ptr<QTemporaryDir> tmp = test::makeTempDir();
    std::unique_ptr<AppSettings> settings =
        AppSettings::createAt(QDir(tmp->path()).filePath(QStringLiteral("settings.ini")));
    ThemeManager theme;
    ProjectManager projects{*settings};
    std::unique_ptr<MainWindow> window;

    UiFixture()
    {
        theme.apply(settings->theme());
        window = std::make_unique<MainWindow>(projects, *settings, theme);
        window->resize(1280, 800);
    }
    ~UiFixture()
    {
        projects.closeProject();
        window.reset();
    }
    QString projectsDir() const { return QDir(tmp->path()).filePath(QStringLiteral("projects")); }

    /// Saves a screenshot when CF_SCREENSHOT_DIR is set (for visual review).
    void screenshot(const QString& name)
    {
        const QString dir = qEnvironmentVariable("CF_SCREENSHOT_DIR");
        if (dir.isEmpty())
            return;
        QDir().mkpath(dir);
        window->grab().save(QDir(dir).filePath(name + QStringLiteral(".png")));
    }
};

} // namespace

TEST(MainWindow, HasAllPlannedWorkspacesInOrder)
{
    UiFixture f;
    const QStringList expected = {QStringLiteral("dashboard"), QStringLiteral("character"),
                                  QStringLiteral("scene"),     QStringLiteral("animation"),
                                  QStringLiteral("story"),     QStringLiteral("audio"),
                                  QStringLiteral("production"), QStringLiteral("assets"),
                                  QStringLiteral("settings")};
    EXPECT_EQ(f.window->workspaceIds(), expected);
    EXPECT_EQ(f.window->currentWorkspaceId(), QStringLiteral("dashboard"));
}

TEST(MainWindow, NavigationSwitchesWorkspaces)
{
    UiFixture f;
    for (const QString& id : f.window->workspaceIds()) {
        f.window->showWorkspace(id);
        EXPECT_EQ(f.window->currentWorkspaceId(), id);
    }
    f.window->showWorkspace(QStringLiteral("does-not-exist"));
    EXPECT_EQ(f.window->currentWorkspaceId(), QStringLiteral("settings"));
}

TEST(MainWindow, UnbuiltWorkspacesAreHonestPlaceholders)
{
    UiFixture f;
    for (const QString& id : {QStringLiteral("animation"), QStringLiteral("audio"), QStringLiteral("production")})
        EXPECT_EQ(qobject_cast<PlannedWorkspace*>(f.window->workspace(id)), nullptr) << id.toStdString();
    for (const QString& id : {QStringLiteral("story")}) {
        auto* planned = qobject_cast<PlannedWorkspace*>(f.window->workspace(id));
        ASSERT_NE(planned, nullptr) << id.toStdString();
        EXPECT_GE(planned->phase(), 4);
        // No buttons: a planned workspace must not pretend to be functional.
        EXPECT_TRUE(planned->findChildren<QAbstractButton*>().isEmpty()) << id.toStdString();
    }
}

TEST(MainWindow, ReflectsProjectLifecycle)
{
    UiFixture f;
    auto* dashboard = qobject_cast<DashboardWorkspace*>(f.window->workspace(QStringLiteral("dashboard")));
    ASSERT_NE(dashboard, nullptr);
    EXPECT_FALSE(dashboard->isProjectCardVisible());
    f.screenshot(QStringLiteral("01-dashboard-empty"));

    ASSERT_TRUE(f.projects.createProject(f.projectsDir(), QStringLiteral("Jungle Story"), {1920, 1080, 24}).ok());
    EXPECT_TRUE(f.window->windowTitle().contains(QStringLiteral("Jungle Story")));
    EXPECT_TRUE(dashboard->isProjectCardVisible());
    EXPECT_EQ(dashboard->recentCount(), 1);
    f.screenshot(QStringLiteral("02-dashboard-project"));

    f.projects.current()->setName(QStringLiteral("Jungle Story 2"));
    EXPECT_TRUE(f.window->isWindowModified());
    EXPECT_TRUE(f.window->windowTitle().contains(QStringLiteral("Jungle Story 2")));

    ASSERT_TRUE(f.projects.save().ok());
    EXPECT_FALSE(f.window->isWindowModified());

    f.projects.closeProject();
    EXPECT_FALSE(dashboard->isProjectCardVisible());
    EXPECT_FALSE(f.window->windowTitle().contains(QStringLiteral("Jungle")));
}

TEST(MainWindow, AssetLibraryImportsAndShowsThumbnails)
{
    UiFixture f;
    auto* library = qobject_cast<AssetLibraryWorkspace*>(f.window->workspace(QStringLiteral("assets")));
    ASSERT_NE(library, nullptr);

    auto noProject = library->importFiles({QStringLiteral("x.png")});
    EXPECT_EQ(noProject.errors.size(), 1);

    ASSERT_TRUE(f.projects.createProject(f.projectsDir(), QStringLiteral("Assets"), {1280, 720, 24}).ok());
    const QString src = QDir(f.tmp->path()).filePath(QStringLiteral("src"));
    QDir().mkpath(src);
    const QStringList files = {
        test::writePng(src, QStringLiteral("sun.png"), 300, 300, QColor(255, 200, 60)),
        test::writePng(src, QStringLiteral("grass.png"), 400, 200, QColor(80, 170, 80)),
        test::writePng(src, QStringLiteral("sky.png"), 400, 200, QColor(110, 170, 255)),
        test::writeFile(src, QStringLiteral("notes.txt"), "unsupported"),
    };

    f.window->showWorkspace(QStringLiteral("assets"));
    auto summary = library->importFiles(files);
    EXPECT_EQ(summary.imported, 3);
    EXPECT_EQ(summary.errors.size(), 1);
    EXPECT_EQ(library->visibleAssetCount(), 3);

    auto again = library->importFiles({files.first()});
    EXPECT_EQ(again.duplicates, 1);
    EXPECT_EQ(library->visibleAssetCount(), 3);

    library->waitForThumbnails();
    const QDir cache(QDir(f.projects.current()->rootPath()).filePath(QStringLiteral(".cache/thumbnails")));
    EXPECT_EQ(cache.entryList({QStringLiteral("*.png")}, QDir::Files).size(), 3);
    f.screenshot(QStringLiteral("03-asset-library"));
}

TEST(MainWindow, SettingsWorkspaceRendersInBothThemes)
{
    UiFixture f;
    f.window->showWorkspace(QStringLiteral("settings"));
    f.screenshot(QStringLiteral("04-settings-dark"));
    f.settings->setTheme(ThemeId::Light);
    EXPECT_EQ(f.theme.current(), ThemeId::Light);
    f.window->showWorkspace(QStringLiteral("dashboard"));
    f.screenshot(QStringLiteral("05-dashboard-light"));
    f.settings->setTheme(ThemeId::Dark);
}
