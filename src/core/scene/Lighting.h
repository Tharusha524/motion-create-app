#pragma once

#include <QColor>
#include <QJsonObject>
#include <QList>
#include <QString>

namespace cf::scene {

inline constexpr double kMinBrightness = 0.2;
inline constexpr double kMaxBrightness = 1.5;
inline constexpr double kMaxShadowAngle = 80.0;
inline constexpr double kMinShadowLength = 0.1;
inline constexpr double kMaxShadowLength = 2.0;

/// The light of a scene (TD-030): a colour wash over the whole picture,
/// a brightness, and the shadows that objects cast on the ground. The
/// default changes nothing (scenes made before 0.8.2 look the same).
struct Lighting {
    QColor tint;               ///< Colour of the light; invalid = none
    double tintAmount = 0.0;   ///< 0 … 1: how strongly the tint colours the picture
    double brightness = 1.0;   ///< kMinBrightness … kMaxBrightness
    bool shadows = false;      ///< Objects that cast shadows draw them
    double shadowAngle = 30.0; ///< Where shadows fall, degrees: 0 = straight back, + = to the right
    double shadowLength = 0.8; ///< Shadow length compared with the object's height
    double shadowOpacity = 0.3;

    /// True when drawing with this light changes nothing.
    bool isNeutral() const;

    friend bool operator==(const Lighting&, const Lighting&) = default;
};

struct LightingPreset {
    QString id;
    QString name;
    QString description;
    Lighting lighting;
};

/// None, Daylight, Morning, Evening, Night, Indoor.
QList<LightingPreset> lightingPresets();
/// Lighting of a preset (the default Lighting for unknown ids).
Lighting lightingPreset(const QString& id);
/// The preset that `lighting` matches (the shadow direction is ignored), or
/// "" when it was changed by hand.
QString matchingLightingPreset(const Lighting& lighting);

QJsonObject lightingToJson(const Lighting& lighting);
/// Values out of range are clamped; a bad tint is dropped.
Lighting lightingFromJson(const QJsonObject& json);

} // namespace cf::scene
