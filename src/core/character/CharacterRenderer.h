#pragma once

#include "core/character/Character.h"

#include <QColor>
#include <QImage>
#include <QRectF>
#include <QSize>

#include <functional>

class QPainter;

/// Draws characters with QPainter.
///
/// Characters are drawn in "character units": the origin is the point on
/// the ground between the feet, y grows downward, and a default character
/// is about 400 units tall. Parts are original vector shapes generated in
/// code, so every colour can change and the result scales without loss.
namespace cf::character {

/// Returns the decoded image of an asset, or a null image if it is missing.
using ImageResolver = std::function<QImage(const QString& assetId)>;

/// Height in character units of an image layer with scale 1.0.
inline constexpr double kStandardHeight = 400.0;

/// Area the character can occupy in its default pose (plus room for raised
/// arms and expression extras). Depends only on the design / layers, so a
/// preview does not jump when the expression or pose changes.
QRectF characterBounds(const Character& character, const ImageResolver& images = {});

/// Draws the character in character units at the painter's current
/// transform. Image-based characters ignore the expression.
void paintCharacter(QPainter& painter, const Character& character, const Expression& expression,
                    const Pose& pose = {}, const ImageResolver& images = {}, bool groundShadow = true);

/// Draws the character scaled to fit inside target (keeping proportions).
void paintCharacterFitted(QPainter& painter, const QRectF& target, const Character& character,
                          const Expression& expression, const Pose& pose = {}, const ImageResolver& images = {},
                          bool groundShadow = true);

/// Renders the character into a new image of the given size.
QImage renderCharacter(const Character& character, const QSize& size, const Expression& expression,
                       const Pose& pose = {}, const ImageResolver& images = {},
                       const QColor& background = Qt::transparent);

/// Rectangle (character units) covered by one image layer.
QRectF imageLayerRect(const ImageLayer& layer, const QImage& image);

} // namespace cf::character
