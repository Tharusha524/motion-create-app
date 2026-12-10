#include "core/settings/AppSettings.h"
#include "support/TestSupport.h"

#include <QDir>
#include <QSignalSpy>

#include <gtest/gtest.h>

using namespace cf;

namespace {
std::unique_ptr<AppSettings> makeSettings(const QTemporaryDir& tmp)
{
    return AppSettings::createAt(QDir(tmp.path()).filePath(QStringLiteral("settings.ini")));
}
} // namespace

TEST(AppSettings, Defaults)
{
    auto tmp = test::makeTempDir();
    auto s = makeSettings(*tmp);
    EXPECT_EQ(s->theme(), ThemeId::Dark);
    EXPECT_EQ(s->interfaceLevel(), InterfaceLevel::Beginner);
    EXPECT_EQ(s->autosaveIntervalMinutes(), AppSettings::kDefaultAutosaveMinutes);
    EXPECT_EQ(s->defaultVideoSettings(), VideoSettings{});
    EXPECT_TRUE(s->recentProjects().isEmpty());
    EXPECT_FALSE(s->defaultProjectsDirectory().isEmpty());
}

TEST(AppSettings, ValuesPersist)
{
    auto tmp = test::makeTempDir();
    {
        auto s = makeSettings(*tmp);
        s->setTheme(ThemeId::Light);
        s->setInterfaceLevel(InterfaceLevel::Advanced);
        s->setAutosaveIntervalMinutes(7);
        s->setDefaultVideoSettings({1280, 720, 30});
        s->setDefaultProjectsDirectory(tmp->path());
    }
    auto s = makeSettings(*tmp);
    EXPECT_EQ(s->theme(), ThemeId::Light);
    EXPECT_EQ(s->interfaceLevel(), InterfaceLevel::Advanced);
    EXPECT_EQ(s->autosaveIntervalMinutes(), 7);
    EXPECT_EQ(s->defaultVideoSettings(), (VideoSettings{1280, 720, 30}));
    EXPECT_EQ(QDir::cleanPath(s->defaultProjectsDirectory()), QDir::cleanPath(tmp->path()));
}

TEST(AppSettings, AutosaveIsClamped)
{
    auto tmp = test::makeTempDir();
    auto s = makeSettings(*tmp);
    s->setAutosaveIntervalMinutes(-5);
    EXPECT_EQ(s->autosaveIntervalMinutes(), 0);
    s->setAutosaveIntervalMinutes(1000);
    EXPECT_EQ(s->autosaveIntervalMinutes(), AppSettings::kMaxAutosaveMinutes);
}

TEST(AppSettings, InvalidDefaultVideoIsIgnored)
{
    auto tmp = test::makeTempDir();
    auto s = makeSettings(*tmp);
    s->setDefaultVideoSettings({1281, 720, 24});
    EXPECT_EQ(s->defaultVideoSettings(), VideoSettings{});
}

TEST(AppSettings, RecentProjectsAreOrderedDeduplicatedAndCapped)
{
    auto tmp = test::makeTempDir();
    auto s = makeSettings(*tmp);
    QSignalSpy spy(s.get(), &AppSettings::recentProjectsChanged);

    for (int i = 0; i < 15; ++i)
        s->addRecentProject(QStringLiteral("D:/projects/p%1").arg(i));
    EXPECT_EQ(s->recentProjects().size(), AppSettings::kMaxRecentProjects);
    EXPECT_EQ(s->recentProjects().first(), QStringLiteral("D:/projects/p14"));

    s->addRecentProject(QStringLiteral("d:/PROJECTS/p10")); // same path, different case
    EXPECT_EQ(s->recentProjects().size(), AppSettings::kMaxRecentProjects);
    EXPECT_EQ(s->recentProjects().first().toLower(), QStringLiteral("d:/projects/p10"));

    s->removeRecentProject(QStringLiteral("D:/projects/p14"));
    EXPECT_FALSE(s->recentProjects().contains(QStringLiteral("D:/projects/p14")));

    s->clearRecentProjects();
    EXPECT_TRUE(s->recentProjects().isEmpty());
    EXPECT_GE(spy.count(), 18);
}

TEST(AppSettings, SignalsOnChange)
{
    auto tmp = test::makeTempDir();
    auto s = makeSettings(*tmp);
    QSignalSpy theme(s.get(), &AppSettings::themeChanged);
    QSignalSpy autosave(s.get(), &AppSettings::autosaveIntervalChanged);
    s->setTheme(ThemeId::Light);
    s->setTheme(ThemeId::Light); // unchanged: no second signal
    s->setAutosaveIntervalMinutes(3);
    EXPECT_EQ(theme.count(), 1);
    EXPECT_EQ(autosave.count(), 1);
}
