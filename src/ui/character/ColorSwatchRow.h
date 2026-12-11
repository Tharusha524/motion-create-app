#pragma once

#include <QColor>
#include <QList>
#include <QWidget>

class QToolButton;

namespace cf::ui {

/// A row of colour swatches plus a "custom colour" button.
class ColorSwatchRow : public QWidget {
    Q_OBJECT

public:
    ColorSwatchRow(const QList<QColor>& palette, const QString& dialogTitle, QWidget* parent = nullptr);

    QColor color() const { return m_color; }
    /// Updates the selection without emitting colorPicked.
    void setColor(const QColor& color);
    /// Selects swatch i as if clicked (used by tests).
    void clickSwatch(int index);
    int swatchCount() const { return int(m_swatches.size()); }

signals:
    void colorPicked(const QColor& color);

private:
    void pick(const QColor& color);
    void refresh();

    QList<QColor> m_palette;
    QList<QToolButton*> m_swatches;
    QToolButton* m_custom = nullptr;
    QString m_dialogTitle;
    QColor m_color;
};

} // namespace cf::ui
