#pragma once

#include "core/character/CharacterRenderer.h"

#include <QWidget>

#include <optional>

namespace cf::ui {

/// Shows one character, scaled to fit, on a soft stage background.
class CharacterCanvas : public QWidget {
    Q_OBJECT

public:
    explicit CharacterCanvas(QWidget* parent = nullptr);

    void setCharacter(const std::optional<character::Character>& character);
    void setExpression(const character::Expression& expression);
    void setPose(const character::Pose& pose);
    void setImageResolver(character::ImageResolver resolver);
    void setPlaceholderText(const QString& text);

    const std::optional<character::Character>& character() const { return m_character; }
    const character::Expression& expression() const { return m_expression; }

    QSize sizeHint() const override { return {420, 520}; }
    QSize minimumSizeHint() const override { return {200, 260}; }

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    std::optional<character::Character> m_character;
    character::Expression m_expression;
    character::Pose m_pose;
    character::ImageResolver m_resolver;
    QString m_placeholder;
};

} // namespace cf::ui
