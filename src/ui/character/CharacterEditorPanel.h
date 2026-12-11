#pragma once

#include "core/character/Character.h"

#include <QWidget>

#include <functional>
#include <optional>

class QDoubleSpinBox;
class QFormLayout;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTabWidget;

namespace cf::ui {

/// Edits one character. Never changes the character itself: every edit is
/// reported through editRequested() so the owner can apply it as an
/// undoable step; the owner then calls setCharacter() with the result.
class CharacterEditorPanel : public QWidget {
    Q_OBJECT

public:
    explicit CharacterEditorPanel(QWidget* parent = nullptr);

    /// Shows the character's values (nullopt disables the panel). Does not
    /// emit editRequested.
    void setCharacter(const std::optional<character::Character>& character);
    const std::optional<character::Character>& character() const { return m_character; }

    /// Id of the expression selected in the Expressions tab.
    QString selectedExpressionId() const;
    void selectExpression(const QString& id);

    QTabWidget* tabs() const { return m_tabs; }
    QListWidget* expressionList() const { return m_expressions; }
    QListWidget* layerList() const { return m_layers; }

    /// Runs the randomizer on the current design (same as the button).
    void randomize();

signals:
    void editRequested(const cf::character::Character& after, const QString& undoText, int mergeKey);
    void expressionPreviewRequested(const QString& expressionId);
    void addLayersRequested();

private:
    QWidget* buildBodyTab();
    QWidget* buildFaceTab();
    QWidget* buildStyleTab();
    QWidget* buildAccessoriesTab();
    QWidget* buildExpressionsTab();
    QWidget* buildLayersTab();

    template <typename E>
    void addEnumRow(QFormLayout* form, const QString& label, const QString& objectName,
                    E character::CharacterDesign::*member);
    void addColorRow(QFormLayout* form, const QString& label, const QString& objectName,
                     const QList<QColor>& palette, QColor character::CharacterDesign::*member);

    void edit(const std::function<void(character::Character&)>& change, const QString& undoText, int mergeKey = -1);
    void refreshExpressions();
    void refreshLayers();
    void refreshLayerFields();
    int currentLayer() const;

    void newExpression();
    void editExpression();
    void deleteExpression();
    void setDefaultExpression();
    void moveLayer(int delta);
    void removeLayer();

    std::optional<character::Character> m_character;
    bool m_updating = false;
    QList<std::function<void()>> m_refreshers;

    QTabWidget* m_tabs = nullptr;
    int m_partsTabs[4] = {-1, -1, -1, -1};
    int m_expressionsTab = -1;
    int m_layersTab = -1;
    QPushButton* m_randomize = nullptr;

    QListWidget* m_expressions = nullptr;
    QPushButton* m_editExpression = nullptr;
    QPushButton* m_deleteExpression = nullptr;
    QPushButton* m_defaultExpression = nullptr;

    QListWidget* m_layers = nullptr;
    QLineEdit* m_layerName = nullptr;
    QDoubleSpinBox* m_layerX = nullptr;
    QDoubleSpinBox* m_layerY = nullptr;
    QDoubleSpinBox* m_layerScale = nullptr;
    QPushButton* m_layerUp = nullptr;
    QPushButton* m_layerDown = nullptr;
    QPushButton* m_layerRemove = nullptr;
};

} // namespace cf::ui
