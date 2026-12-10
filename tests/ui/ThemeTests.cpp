#include "ui/theme/ThemeManager.h"

#include <QApplication>

#include <gtest/gtest.h>

using namespace cf;
using namespace cf::ui;

TEST(Theme, StyleSheetHasNoUnresolvedTokens)
{
    for (ThemeId id : {ThemeId::Dark, ThemeId::Light}) {
        const QString qss = ThemeManager::styleSheetFor(id);
        ASSERT_FALSE(qss.isEmpty());
        EXPECT_FALSE(qss.contains(QLatin1Char('@'))) << "unresolved token in theme " << int(id);
        EXPECT_TRUE(qss.contains(ThemeColors::forTheme(id).accent.name()));
    }
}

TEST(Theme, TextContrastsWithBackground)
{
    for (ThemeId id : {ThemeId::Dark, ThemeId::Light}) {
        const ThemeColors c = ThemeColors::forTheme(id);
        const int diff = std::abs(c.text.lightness() - c.window.lightness());
        EXPECT_GT(diff, 150) << "theme " << int(id);
    }
}

TEST(Theme, ApplySetsApplicationPalette)
{
    ThemeManager manager;
    manager.apply(ThemeId::Light);
    EXPECT_EQ(QApplication::palette().color(QPalette::Window), ThemeColors::forTheme(ThemeId::Light).window);
    manager.apply(ThemeId::Dark);
    EXPECT_EQ(QApplication::palette().color(QPalette::Window), ThemeColors::forTheme(ThemeId::Dark).window);
}
