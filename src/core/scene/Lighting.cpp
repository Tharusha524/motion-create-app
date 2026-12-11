#include "core/scene/Lighting.h"

#include <QObject>

#include <algorithm>
#include <cmath>

namespace cf::scene {

namespace {

double number(const QJsonObject& j, const char* key, double fallback, double low, double high)
{
    const QJsonValue v = j.value(QLatin1String(key));
    const double d = v.isDouble() ? v.toDouble() : fallback;
    return std::isfinite(d) ? std::clamp(d, low, high) : fallback;
}

Lighting make(QColor tint, double amount, double brightness, bool shadows, double length, double opacity)
{
    Lighting l;
    l.tint = tint;
    l.tintAmount = amount;
    l.brightness = brightness;
    l.shadows = shadows;
    l.shadowLength = length;
    l.shadowOpacity = opacity;
    return l;
}

} // namespace

bool Lighting::isNeutral() const
{
    return (!tint.isValid() || tintAmount <= 0.0) && brightness == 1.0 && !shadows;
}

QList<LightingPreset> lightingPresets()
{
    return {
        {QStringLiteral("none"), QObject::tr("None"), QObject::tr("Plain colours, no shadows."), Lighting{}},
        {QStringLiteral("day"), QObject::tr("Daylight"), QObject::tr("Warm sunshine with clear shadows."),
         make(QColor(255, 244, 214), 0.15, 1.0, true, 0.7, 0.3)},
        {QStringLiteral("morning"), QObject::tr("Morning"), QObject::tr("Soft golden light, long pale shadows."),
         make(QColor(255, 200, 150), 0.25, 1.0, true, 1.3, 0.22)},
        {QStringLiteral("evening"), QObject::tr("Evening"), QObject::tr("Orange sunset light, long shadows."),
         make(QColor(255, 150, 95), 0.35, 0.88, true, 1.6, 0.3)},
        {QStringLiteral("night"), QObject::tr("Night"), QObject::tr("Dark blue moonlight; lamps glow."),
         make(QColor(80, 105, 190), 0.4, 0.8, true, 0.9, 0.22)},
        {QStringLiteral("indoor"), QObject::tr("Indoor"), QObject::tr("Warm lamp light, short soft shadows."),
         make(QColor(255, 226, 180), 0.2, 0.95, true, 0.4, 0.25)},
    };
}

Lighting lightingPreset(const QString& id)
{
    for (const LightingPreset& p : lightingPresets()) {
        if (p.id == id)
            return p.lighting;
    }
    return {};
}

QString matchingLightingPreset(const Lighting& lighting)
{
    for (const LightingPreset& p : lightingPresets()) {
        Lighting l = p.lighting;
        l.shadowAngle = lighting.shadowAngle;
        if (l == lighting)
            return p.id;
    }
    return {};
}

QJsonObject lightingToJson(const Lighting& l)
{
    QJsonObject j;
    if (l.tint.isValid())
        j[QStringLiteral("tint")] = l.tint.name();
    j[QStringLiteral("tintAmount")] = l.tintAmount;
    j[QStringLiteral("brightness")] = l.brightness;
    j[QStringLiteral("shadows")] = l.shadows;
    j[QStringLiteral("shadowAngle")] = l.shadowAngle;
    j[QStringLiteral("shadowLength")] = l.shadowLength;
    j[QStringLiteral("shadowOpacity")] = l.shadowOpacity;
    return j;
}

Lighting lightingFromJson(const QJsonObject& j)
{
    Lighting l;
    const QColor tint(j.value(QStringLiteral("tint")).toString());
    if (tint.isValid())
        l.tint = tint;
    l.tintAmount = number(j, "tintAmount", 0.0, 0.0, 1.0);
    l.brightness = number(j, "brightness", 1.0, kMinBrightness, kMaxBrightness);
    l.shadows = j.value(QStringLiteral("shadows")).toBool(false);
    l.shadowAngle = number(j, "shadowAngle", 30.0, -kMaxShadowAngle, kMaxShadowAngle);
    l.shadowLength = number(j, "shadowLength", 0.8, kMinShadowLength, kMaxShadowLength);
    l.shadowOpacity = number(j, "shadowOpacity", 0.3, 0.0, 1.0);
    return l;
}

} // namespace cf::scene
