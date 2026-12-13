#pragma once

#include "core/character/CharacterRenderer.h"

#include <QImage>
#include <QList>
#include <QRect>
#include <QString>
#include <QStringList>

class QPainter;

/// Picture characters (TD-038): a character drawn elsewhere (for example by
/// an AI image maker) as a set of pictures, one per pose and per face. The
/// app chooses the picture from the pose each frame, so every motion works
/// without new animation data: a walk shows the walking picture(s), "sit"
/// the sitting one, raised arms the waving one. With face marks (eyes and
/// mouth) the app also blinks, talks and changes the face on the picture.
namespace cf::character {

struct PictureRole {
    QString id;
    QString name;
};

/// Pose pictures first ("stand" is the main one), then faces
/// ("face:<expression id>" for the built-in expressions except neutral).
QList<PictureRole> pictureRoles();
QString pictureRoleName(const QString& role);
bool isFaceRole(const QString& role);
QString faceRole(const QString& expressionId);
inline const QString kStandRole = QStringLiteral("stand");

/// The pose picture to show for a pose, from the roles the character has.
QString poseRoleFor(const Pose& pose, const QStringList& poseRoles);

const CharacterPicture* findPicture(const Character& c, const QString& role);
/// The character's pose pictures' roles.
QStringList poseRoles(const Character& c);

/// Where a pose picture is drawn, in character units, for the standing
/// position (feet at the origin). The standing picture is kStandardHeight
/// × its scale tall; the others are as big as the standing one where both
/// have face marks (same distance between the eyes), else a usual size for
/// their pose (sitting is lower).
QRectF pictureRect(const Character& c, const CharacterPicture& picture, const ImageResolver& images);

/// Area all pose pictures can cover.
QRectF picturesBounds(const Character& c, const ImageResolver& images);

/// Where a hand of a picture character is for a pose (TD-044), in
/// character units: a rigged picture's hand joint as bent, else a point at
/// the picture's side a little above its middle.
QPointF pictureHandPoint(const Character& c, const Pose& pose, bool right, const ImageResolver& images);

/// Draws a picture character (used by paintCharacter).
void paintPictures(QPainter& painter, const Character& c, const Expression& expression, const Pose& pose,
                   const ImageResolver& images, bool groundShadow);

// --- Getting pictures ready ---------------------------------------------------

/// Makes the plain background around a picture transparent: the colour of
/// the picture's edges is followed inward as long as it stays close
/// (tolerance 0…255), so a white shirt inside an outline stays. Pictures
/// that already have a transparent edge are returned unchanged.
QImage removeBackground(const QImage& image, int tolerance = 40);

/// Makes the area of about the same colour around a point transparent
/// (background left inside a picture, for example between an arm and the
/// body). The image is unchanged when the point is already clear.
QImage eraseArea(const QImage& image, const QPoint& at, int tolerance = 40);

/// What the fix-up brush does (TD-048).
enum class BrushMode {
    Mend,  ///< Fills the stroke from the colours around it (lines, spots)
    Paint, ///< Paints a colour
    Erase, ///< Makes it see-through
};

/// One brush stroke along points (picture pixels) with a round brush of
/// radius pixels and a soft edge. Mend fills what the stroke covers from
/// the picture just outside it, see-through parts included. The image is
/// returned unchanged for an empty stroke.
QImage brushStroke(const QImage& image, const QList<QPointF>& points, double radius, BrushMode mode,
                   const QColor& colour = Qt::black);

/// Cuts away the transparent border, keeping a small margin.
QImage cropToContent(const QImage& image, int margin = 4);

/// The separate pictures on a sheet whose background was removed: each
/// figure or head, in reading order. Labels (wide and short), lines and
/// specks are left out; small parts inside a figure's box join it.
QList<QRect> findPictures(const QImage& cutOut);

} // namespace cf::character
