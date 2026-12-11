#include "ui/character/ColorSwatchRow.h"

#include <QColorDialog>
#include <QGridLayout>
#include <QPainter>
#include <QToolButton>

namespace cf::ui {

namespace {

constexpr int kSwatch = 22;

QIcon swatchIcon(const QColor& color, bool selected)
{
    QPixmap pm(kSwatch * 2, kSwatch * 2);
    pm.setDevicePixelRatio(2);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r(2, 2, kSwatch - 4, kSwatch - 4);
    p.setPen(QPen(selected ? QColor(79, 140, 255) : QColor(0, 0, 0, 70), selected ? 3 : 1));
    p.setBrush(color);
    p.drawEllipse(r);
    p.end();
    return QIcon(pm);
}

} // namespace

ColorSwatchRow::ColorSwatchRow(const QList<QColor>& palette, const QString& dialogTitle, QWidget* parent)
    : QWidget(parent)
    , m_palette(palette)
    , m_dialogTitle(dialogTitle)
{
    // Up to six swatches per row so long palettes stay inside narrow panels.
    constexpr int kColumns = 6;
    auto* layout = new QGridLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);
    int index = 0;
    for (const QColor& c : m_palette) {
        auto* b = new QToolButton(this);
        b->setProperty("swatch", true);
        b->setAutoRaise(true);
        b->setFixedSize(kSwatch + 4, kSwatch + 4);
        b->setIconSize(QSize(kSwatch, kSwatch));
        b->setToolTip(c.name());
        b->setAccessibleName(tr("Colour %1").arg(c.name()));
        connect(b, &QToolButton::clicked, this, [this, c] { pick(c); });
        layout->addWidget(b, index / kColumns, index % kColumns);
        ++index;
        m_swatches << b;
    }
    m_custom = new QToolButton(this);
    m_custom->setProperty("swatch", true);
    m_custom->setFixedSize(kSwatch + 4, kSwatch + 4);
    m_custom->setText(QStringLiteral("…"));
    m_custom->setToolTip(tr("Choose any colour"));
    connect(m_custom, &QToolButton::clicked, this, [this] {
        const QColor c = QColorDialog::getColor(m_color, this, m_dialogTitle);
        if (c.isValid())
            pick(c);
    });
    layout->addWidget(m_custom, index / kColumns, index % kColumns);
    layout->setColumnStretch(kColumns, 1);
    refresh();
}

void ColorSwatchRow::setColor(const QColor& color)
{
    if (color == m_color)
        return;
    m_color = color;
    refresh();
}

void ColorSwatchRow::clickSwatch(int index)
{
    if (index >= 0 && index < m_swatches.size())
        m_swatches.at(index)->click();
}

void ColorSwatchRow::pick(const QColor& color)
{
    setColor(color);
    emit colorPicked(color);
}

void ColorSwatchRow::refresh()
{
    bool matched = false;
    for (int i = 0; i < m_swatches.size(); ++i) {
        const bool selected = m_palette.at(i).rgb() == m_color.rgb();
        matched = matched || selected;
        m_swatches.at(i)->setIcon(swatchIcon(m_palette.at(i), selected));
    }
    // A custom colour is shown on the "…" button.
    m_custom->setIcon(matched || !m_color.isValid() ? QIcon() : swatchIcon(m_color, true));
    m_custom->setToolButtonStyle(matched ? Qt::ToolButtonTextOnly : Qt::ToolButtonIconOnly);
    m_custom->setIconSize(QSize(kSwatch, kSwatch));
}

} // namespace cf::ui
