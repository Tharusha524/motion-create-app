#include "ui/character/CharacterCanvas.h"

#include <QLinearGradient>
#include <QPainter>

namespace cf::ui {

using namespace character;

CharacterCanvas::CharacterCanvas(QWidget* parent)
    : QWidget(parent)
    , m_expression(builtInExpressions().constFirst())
{
    setObjectName(QStringLiteral("CharacterCanvas"));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void CharacterCanvas::setCharacter(const std::optional<Character>& character)
{
    m_character = character;
    update();
}

void CharacterCanvas::setExpression(const Expression& expression)
{
    m_expression = expression;
    update();
}

void CharacterCanvas::setPose(const Pose& pose)
{
    m_pose = pose;
    update();
}

void CharacterCanvas::setImageResolver(ImageResolver resolver)
{
    m_resolver = std::move(resolver);
    update();
}

void CharacterCanvas::setPlaceholderText(const QString& text)
{
    m_placeholder = text;
    update();
}

void CharacterCanvas::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r = rect();

    // Stage: light backdrop with a floor, independent of the UI theme so
    // character colours are judged against the same background.
    QLinearGradient sky(r.topLeft(), r.bottomLeft());
    sky.setColorAt(0, QColor(232, 240, 252));
    sky.setColorAt(1, QColor(214, 226, 244));
    p.fillRect(r, sky);
    const double floorY = r.top() + r.height() * 0.86;
    p.fillRect(QRectF(r.left(), floorY, r.width(), r.bottom() - floorY), QColor(200, 214, 234));

    if (!m_character) {
        p.setPen(QColor(90, 104, 130));
        p.drawText(r.adjusted(24, 24, -24, -24), Qt::AlignCenter | Qt::TextWordWrap, m_placeholder);
        return;
    }

    // Fit the character so its feet (y = 0) stand on the floor line.
    const QRectF bounds = characterBounds(*m_character, m_resolver);
    const double margin = 16;
    const double above = std::max(1.0, -bounds.top());
    const double scale =
        std::max(0.01, std::min((r.width() - 2 * margin) / bounds.width(), (floorY - r.top() - margin) / above));
    p.save();
    p.translate(r.center().x(), floorY);
    p.scale(scale, scale);
    p.translate(-bounds.center().x(), 0);
    paintCharacter(p, *m_character, m_expression, m_pose, m_resolver);
    p.restore();
}

} // namespace cf::ui
