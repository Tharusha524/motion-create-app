#pragma once

#include "core/settings/AppSettings.h"

#include <QColor>
#include <QMap>
#include <QObject>
#include <QPalette>
#include <QString>

namespace cf::ui {

/// Colour set of one theme. The same tokens are substituted into the
/// stylesheet template (resources/themes/base.qss) as @name.
struct ThemeColors {
    QColor window, panel, panelAlt, input, border, hover, selection;
    QColor text, textMuted, accent, accentHover, accentText, danger, success;

    static ThemeColors forTheme(ThemeId id);
    QMap<QString, QColor> tokens() const;
};

/// Applies the Fusion style, a palette and the themed stylesheet to the
/// whole application.
class ThemeManager : public QObject {
    Q_OBJECT

public:
    explicit ThemeManager(QObject* parent = nullptr);

    void apply(ThemeId theme);
    ThemeId current() const { return m_current; }
    const ThemeColors& colors() const { return m_colors; }

    /// Stylesheet text for a theme (template with tokens replaced).
    static QString styleSheetFor(ThemeId theme);
    static QPalette paletteFor(ThemeId theme);

signals:
    void themeApplied(cf::ThemeId theme);

private:
    ThemeId m_current = ThemeId::Dark;
    ThemeColors m_colors;
};

} // namespace cf::ui
