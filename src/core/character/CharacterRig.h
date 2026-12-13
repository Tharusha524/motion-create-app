#pragma once

#include "core/character/Character.h"

#include <QImage>
#include <QList>
#include <QPoint>
#include <QPointF>
#include <QSize>
#include <QString>
#include <QTransform>

#include <array>
#include <functional>

class QPainter;

/// Rigged pictures (TD-040): a picture character's picture with its joints
/// marked is cut into body parts — body, head, upper arms, forearms,
/// thighs, shins — and the parts turn at the joints with the pose, so every
/// motion bends smoothly instead of jumping from picture to picture.
namespace cf::character {

enum class Bone {
    Torso,
    Head,
    LeftUpperArm,
    LeftForearm,
    RightUpperArm,
    RightForearm,
    LeftThigh,
    LeftShin,
    RightThigh,
    RightShin,
    Count
};
inline constexpr int kBoneCount = int(Bone::Count);

/// What to click for a joint ("Neck", "Left elbow" …); for a side view the
/// left limbs are called the far ones.
QString rigJointName(int joint, int facing = 0);

/// The joints in picture pixels.
QList<QPointF> jointPixels(const CharacterPicture& picture, const QSize& imageSize);

struct RigPiece {
    Bone bone = Bone::Torso;
    QImage image;   ///< Same pixel size as the picture
    QPoint topLeft; ///< Where it sits on the picture
};

struct RigPieces {
    QList<RigPiece> pieces;
    double armWidth = 0; ///< Half the thickness of an arm, in pixels
    double legWidth = 0; ///< Half the thickness of a leg, in pixels

    const RigPiece* piece(Bone bone) const;
};

/// Cuts a picture into its parts by the joints (pixels): each pixel goes
/// with the nearest limb when it is within the limb's thickness, the part
/// above the neck is the head, the rest the body. Round areas around the
/// joints are in both parts that meet there, so no gap opens when a part
/// turns, and the body is filled in where an arm lay over it.
RigPieces cutRigPieces(const QImage& image, const QList<QPointF>& joints, int facing);

/// cutRigPieces, kept for the next frame.
RigPieces rigPiecesFor(const QImage& image, const CharacterPicture& picture);

/// How each part moves for a pose (picture pixels to picture pixels).
/// offset is the body's move in pixels; when the body is lowered the feet
/// stay on the ground and the knees bend.
std::array<QTransform, kBoneCount> boneTransforms(const QList<QPointF>& joints, int facing, const Pose& pose,
                                                  const QPointF& offset);

/// Draws a rigged picture into rect (character units) for the pose;
/// drawFace is called in the head's coordinates (character units, after
/// the head) to draw face changes.
void paintRigged(QPainter& painter, const QImage& image, const CharacterPicture& picture, const QRectF& rect,
                 const Pose& pose, const std::function<void()>& drawFace);

/// The area a rigged picture can reach (arms raised, legs out), in the same
/// units as rect.
QRectF riggedReach(const CharacterPicture& picture, const QSize& imageSize, const QRectF& rect);

} // namespace cf::character
