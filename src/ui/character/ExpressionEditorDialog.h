#pragma once

#include "core/character/Character.h"

#include <QDialog>
#include <QMap>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;

namespace cf::ui {

class CharacterCanvas;

/// Creates or edits a custom expression with a live preview.
class ExpressionEditorDialog : public QDialog {
    Q_OBJECT

public:
    ExpressionEditorDialog(const character::Character& character, const character::Expression& initial,
                           QWidget* parent = nullptr);

    character::Expression expression() const;

    QLineEdit* nameEdit() const { return m_name; }
    QComboBox* mouthCombo() const { return m_mouth; }

    void accept() override;

private:
    void updatePreview();

    character::Expression m_base;
    QLineEdit* m_name = nullptr;
    QComboBox* m_eyes = nullptr;
    QComboBox* m_brows = nullptr;
    QComboBox* m_mouth = nullptr;
    QMap<character::FaceExtra, QCheckBox*> m_extras;
    QLabel* m_error = nullptr;
    CharacterCanvas* m_preview = nullptr;
};

} // namespace cf::ui
