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

// --- Bones -------------------------------------------------------------------

/// The four two-segment limbs of a parts character.
enum class LimbId { LeftArm, RightArm, LeftLeg, RightLeg };
inline constexpr LimbId kAllLimbs[] = {LimbId::LeftArm, LimbId::RightArm, LimbId::LeftLeg, LimbId::RightLeg};

/// Joint positions of one limb in character units (body offset included).
struct LimbPoints {
    QPointF root;  ///< Shoulder or hip
    QPointF joint; ///< Elbow or knee
    QPointF end;   ///< Wrist or ankle
};

/// Where the limb is drawn for this design and pose. Image characters have
/// no limbs (all points are at the origin).
LimbPoints limbPoints(const Character& character, const Pose& pose, LimbId limb);

/// Two-bone inverse kinematics: returns pose with the limb's two angles
/// changed so its end reaches target (character units) as closely as the
/// limb lengths allow. Of the two possible bends it keeps the one closest to
/// the current pose. Other joints are unchanged.
Pose solveLimbIK(const Character& character, const Pose& pose, LimbId limb, const QPointF& target);

/// Where a hand is in the character's own coordinates (feet at 0,0) for a
/// pose (TD-044): right = the hand on the right as drawn. Characters built
/// from parts and rigged pictures follow the arm; other pictures and layers
/// give a point at the side, a little above the middle.
QPointF handPoint(const Character& character, const Pose& pose, bool right, const ImageResolver& images = {});

} // namespace cf::character
