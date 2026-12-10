#include "ui/theme/ThemeManager.h"

#include "core/util/Logging.h"

#include <QApplication>
#include <QFile>
#include <QRegularExpression>
#include <QStyleFactory>

#include <algorithm>

namespace cf::ui {

ThemeColors ThemeColors::forTheme(ThemeId id)
{
    ThemeColors c;
    if (id == ThemeId::Light) {
        c.window = QColor(0xF3, 0xF4, 0xF7);
        c.panel = QColor(0xFF, 0xFF, 0xFF);
        c.panelAlt = QColor(0xEC, 0xEE, 0xF2);
        c.input = QColor(0xFF, 0xFF, 0xFF);
        c.border = QColor(0xD4, 0xD8, 0xE0);
        c.hover = QColor(0xE4, 0xE8, 0xF0);
        c.selection = QColor(0xD6, 0xE4, 0xFF);
        c.text = QColor(0x1F, 0x24, 0x30);
        c.textMuted = QColor(0x5F, 0x68, 0x78);
        c.accent = QColor(0x2F, 0x6F, 0xE4);
        c.accentHover = QColor(0x24, 0x5E, 0xCC);
        c.accentText = QColor(0xFF, 0xFF, 0xFF);
        c.danger = QColor(0xC6, 0x28, 0x28);
        c.success = QColor(0x2E, 0x7D, 0x32);
    } else {
        c.window = QColor(0x1E, 0x21, 0x28);
        c.panel = QColor(0x25, 0x29, 0x32);
        c.panelAlt = QColor(0x2C, 0x31, 0x3C);
        c.input = QColor(0x1B, 0x1E, 0x24);
        c.border = QColor(0x3A, 0x40, 0x4D);
        c.hover = QColor(0x32, 0x38, 0x46);
        c.selection = QColor(0x2E, 0x45, 0x70);
        c.text = QColor(0xE6, 0xE9, 0xEF);
        c.textMuted = QColor(0x9A, 0xA3, 0xB2);
        c.accent = QColor(0x4F, 0x8C, 0xFF);
        c.accentHover = QColor(0x66, 0x9C, 0xFF);
        c.accentText = QColor(0xFF, 0xFF, 0xFF);
        c.danger = QColor(0xFF, 0x6B, 0x6B);
        c.success = QColor(0x66, 0xBB, 0x6A);
    }
    return c;
}

QMap<QString, QColor> ThemeColors::tokens() const
{
    return {
        {QStringLiteral("window"), window},       {QStringLiteral("panel"), panel},
        {QStringLiteral("panelAlt"), panelAlt},   {QStringLiteral("input"), input},
        {QStringLiteral("border"), border},       {QStringLiteral("hover"), hover},
        {QStringLiteral("selection"), selection}, {QStringLiteral("text"), text},
        {QStringLiteral("textMuted"), textMuted}, {QStringLiteral("accent"), accent},
        {QStringLiteral("accentHover"), accentHover}, {QStringLiteral("accentText"), accentText},
        {QStringLiteral("danger"), danger},       {QStringLiteral("success"), success},
    };
}

ThemeManager::ThemeManager(QObject* parent)
    : QObject(parent)
    , m_colors(ThemeColors::forTheme(ThemeId::Dark))
{
}

QString ThemeManager::styleSheetFor(ThemeId theme)
{
    QFile file(QStringLiteral(":/themes/base.qss"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qCWarning(lcUi) << "Theme stylesheet resource is missing";
        return {};
    }
    QString qss = QString::fromUtf8(file.readAll());

    // Replace longer token names first so "@accentHover" is not hit by "@accent".
    const auto tokens = ThemeColors::forTheme(theme).tokens();
    QStringList names = tokens.keys();
    std::sort(names.begin(), names.end(), [](const QString& a, const QString& b) { return a.size() > b.size(); });
    for (const QString& name : names)
        qss.replace(QLatin1Char('@') + name, tokens.value(name).name());

    static const QRegularExpression leftover(QStringLiteral("@[A-Za-z]+"));
    if (const auto match = leftover.match(qss); match.hasMatch())
        qCWarning(lcUi) << "Unknown theme token in stylesheet:" << match.captured();
    return qss;
}

QPalette ThemeManager::paletteFor(ThemeId theme)
{
    const ThemeColors c = ThemeColors::forTheme(theme);
    QPalette p;
    p.setColor(QPalette::Window, c.window);
    p.setColor(QPalette::WindowText, c.text);
    p.setColor(QPalette::Base, c.input);
    p.setColor(QPalette::AlternateBase, c.panelAlt);
    p.setColor(QPalette::ToolTipBase, c.panelAlt);
    p.setColor(QPalette::ToolTipText, c.text);
    p.setColor(QPalette::PlaceholderText, c.textMuted);
    p.setColor(QPalette::Text, c.text);
    p.setColor(QPalette::Button, c.panelAlt);
    p.setColor(QPalette::ButtonText, c.text);
    p.setColor(QPalette::BrightText, c.danger);
    p.setColor(QPalette::Highlight, c.accent);
    p.setColor(QPalette::HighlightedText, c.accentText);
    p.setColor(QPalette::Link, c.accent);
    p.setColor(QPalette::Mid, c.border);
    p.setColor(QPalette::Dark, c.border.darker(130));
    p.setColor(QPalette::Light, c.panelAlt.lighter(120));
    p.setColor(QPalette::Disabled, QPalette::Text, c.textMuted);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, c.textMuted);
    p.setColor(QPalette::Disabled, QPalette::WindowText, c.textMuted);
    return p;
}

void ThemeManager::apply(ThemeId theme)
{
    m_current = theme;
    m_colors = ThemeColors::forTheme(theme);

    if (auto* style = QStyleFactory::create(QStringLiteral("Fusion")))
        QApplication::setStyle(style);
    QApplication::setPalette(paletteFor(theme));
    if (auto* app = qobject_cast<QApplication*>(QCoreApplication::instance()))
        app->setStyleSheet(styleSheetFor(theme));
    emit themeApplied(theme);
}

} // namespace cf::ui
