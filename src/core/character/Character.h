#pragma once

#include "core/character/CharacterTypes.h"
#include "core/util/Result.h"

#include <QByteArray>
#include <QColor>
#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QPointF>
#include <QString>

class QRandomGenerator;

namespace cf::character {

inline const QString kCharacterFormatId = QStringLiteral("cartoonforge-character");
inline constexpr int kCharacterFormatVersion = 1;
inline constexpr int kMaxNameLength = 100;
inline constexpr int kMaxCategoryLength = 60;
inline constexpr double kMinLayerScale = 0.05;
inline constexpr double kMaxLayerScale = 4.0;
inline constexpr double kMaxLayerOffset = 2000.0;

/// Joints of a rigged picture (TD-040), in the order they are clicked.
/// Left and right are the picture's sides as seen on screen.
enum RigJoint {
    kNeck,
    kLeftShoulder,
    kLeftElbow,
    kLeftHand,
    kRightShoulder,
    kRightElbow,
    kRightHand,
    kLeftHip,
    kLeftKnee,
    kLeftFoot,
    kRightHip,
    kRightKnee,
    kRightFoot,
    kRigJointCount
};

/// Appearance of a character built from the built-in parts.
struct CharacterDesign {
    HeadShape head = HeadShape::Round;
    BodyShape body = BodyShape::Regular;
    LegLength legs = LegLength::Regular;
    HandStyle hands = HandStyle::Mitten;
    QColor skin{0xF2, 0xC9, 0xA0};
    EyeStyle eyes = EyeStyle::Round;
    QColor eyeColor{0x5B, 0x3A, 0x29};
    BrowStyle brows = BrowStyle::Thin;
    NoseStyle nose = NoseStyle::Button;
    MouthSize mouth = MouthSize::Medium;
    HairStyle hair = HairStyle::Short;
    QColor hairColor{0x4A, 0x2F, 0x1E};
    TopStyle top = TopStyle::TShirt;
    QColor topColor{0x4F, 0x8C, 0xFF};
    BottomStyle bottom = BottomStyle::Pants;
    QColor bottomColor{0x2E, 0x3A, 0x59};
    ShoeStyle shoes = ShoeStyle::Sneakers;
    QColor shoeColor{0xE5, 0x4B, 0x4B};
    QList<Accessory> accessories; ///< Sorted, no duplicates
    QColor accessoryColor{0xFF, 0xC1, 0x07};

    bool has(Accessory a) const { return accessories.contains(a); }
    void setAccessory(Accessory a, bool on);

    friend bool operator==(const CharacterDesign&, const CharacterDesign&) = default;
};

/// A facial expression: how the eyes, brows and mouth look, plus extras
/// such as tears. Built-in expressions are shared by all characters; custom
/// expressions belong to one character.
struct Expression {
    QString id;
    QString name;
    EyeState eyes = EyeState::Normal;
    BrowState brows = BrowState::Neutral;
    MouthState mouth = MouthState::Neutral;
    QList<FaceExtra> extras;
    bool builtIn = false;

    bool has(FaceExtra e) const { return extras.contains(e); }

    friend bool operator==(const Expression&, const Expression&) = default;
};

/// One imported image of an image-based character. The image's bottom
/// centre is placed at the character's feet position plus the offset.
struct ImageLayer {
    QString assetId;
    QString name;
    double offsetX = 0.0;
    double offsetY = 0.0;
    double scale = 1.0;

    friend bool operator==(const ImageLayer&, const ImageLayer&) = default;
};

/// One picture of a picture character (TD-038): the character in one
/// pose ("stand", "walk", "sit" …) or one face ("face:happy" …). Pictures
/// are cut out (transparent background) and cropped. The picture's bottom
/// centre stands at the character's feet plus the offset.
struct CharacterPicture {
    QString role;
    QString assetId;
    double scale = 1.0; ///< Size compared with what the app works out
    double offsetX = 0.0;
    double offsetY = 0.0;
    /// Face marks, as fractions of the picture (0…1); x < 0 = not marked.
    /// With them the app blinks, talks and swaps faces on the picture.
    QPointF leftEye{-1, -1};
    QPointF rightEye{-1, -1};
    QPointF mouth{-1, -1};
    /// Joints for bending the picture (TD-040), as fractions of the
    /// picture, in RigJoint order (kRigJointCount points); empty = not
    /// rigged. "Left" is the picture's left side (for a side view: the far
    /// arm and leg).
    QList<QPointF> joints;
    /// 0 = drawn from the front, 1 = side view facing right, -1 = facing left.
    int facing = 0;

    bool hasFace() const { return leftEye.x() >= 0 && rightEye.x() >= 0 && mouth.x() >= 0; }
    bool isRigged() const;

    friend bool operator==(const CharacterPicture&, const CharacterPicture&) = default;
};

/// Talking mouth shapes (TD-028), drawn instead of the expression's mouth:
/// "a" (A, I: wide open), "e" (E: wide, teeth), "o" (O: round), "u" (U, W,
/// OO: small and pushed forward), "f" (F, V: teeth on the lower lip),
/// "m" (M, B, P: lips pressed together).
QStringList mouthShapeIds();
QString mouthShapeLabel(const QString& id);
bool isMouthShape(const QString& id);

/// Joint angles in degrees added to the default standing pose. Left and
/// right are as seen on screen. Positive
/// shoulder/hip values move the limb outward. Used by the animation engine
/// (Phase 4); the Character Studio shows the default pose.
struct Pose {
    double headTilt = 0.0;
    double leftShoulder = 0.0;
    double leftElbow = 0.0;
    double rightShoulder = 0.0;
    double rightElbow = 0.0;
    double leftHip = 0.0;
    double leftKnee = 0.0;
    double rightHip = 0.0;
    double rightKnee = 0.0;
    QPointF bodyOffset;
    /// Talking / lip-sync helper: above 0.5 the mouth is drawn open,
    /// whatever the expression says.
    double mouthOpen = 0.0;
    /// Mouth shape while talking (kMouthShapes id; empty = from the
    /// expression and mouthOpen). See TD-028.
    QString mouthShape;
    double blink = 0.0; ///< 0 = eyes open … 1 = closed
    double lookX = 0.0; ///< -1 left … 1 right (the character's own left/right)
    double lookY = 0.0; ///< -1 up … 1 down

    friend bool operator==(const Pose&, const Pose&) = default;
};

struct Character {
    QString id; ///< UUID without braces
    QString name;
    QString category; ///< Free text; empty = uncategorized
    CharacterKind kind = CharacterKind::Parts;
    CharacterDesign design;               ///< Used when kind == Parts
    QList<ImageLayer> layers;             ///< Used when kind == Image (back to front)
    /// Picture character (kind == Image, TD-038): one picture per pose and
    /// face; when there are any, they are drawn instead of the layers.
    QList<CharacterPicture> pictures;
    QList<Expression> customExpressions;  ///< Character-specific expressions
    QString defaultExpressionId = QStringLiteral("neutral");
    QDateTime createdUtc;
    QDateTime modifiedUtc;
    QJsonObject unknownFields; ///< Preserved for forward compatibility

    /// Built-in expressions followed by this character's custom ones.
    QList<Expression> allExpressions() const;
    /// Expression with the given id, or the neutral expression.
    Expression expression(const QString& expressionId) const;
    Expression defaultExpression() const { return expression(defaultExpressionId); }
    /// Assets of the layers and pictures, each once.
    QStringList imageAssetIds() const;
    bool isPictureCharacter() const { return kind == CharacterKind::Image && !pictures.isEmpty(); }

    QJsonObject toJson() const;
    QByteArray toJsonBytes() const;
    static Result<Character> fromJson(const QJsonObject& json);
    static Result<Character> fromJsonBytes(const QByteArray& bytes);

    friend bool operator==(const Character&, const Character&) = default;
};

/// The 10 built-in expressions (neutral, happy, sad, angry, surprised,
/// scared, laughing, crying, confused, sleeping).
const QList<Expression>& builtInExpressions();
bool isBuiltInExpressionId(const QString& id);

/// New character with a fresh id, default look and timestamps.
Character makeCharacter(const QString& name, CharacterKind kind = CharacterKind::Parts);

/// A new custom expression based on another one.
Expression makeCustomExpression(const Expression& base, const QString& name);

Status validateCharacter(const Character& character);

/// Picks random but coherent options and colours (used by "Randomize").
void randomizeDesign(CharacterDesign& design, QRandomGenerator& random);

/// Pose as JSON; only non-zero joints are written. Missing keys read as 0.
QJsonObject poseToJson(const Pose& pose);
Pose poseFromJson(const QJsonObject& json);

const QList<QColor>& skinPalette();
const QList<QColor>& hairPalette();
const QList<QColor>& eyePalette();
const QList<QColor>& clothingPalette();

} // namespace cf::character
