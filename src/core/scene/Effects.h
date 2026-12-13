#pragma once

#include <QJsonObject>
#include <QList>
#include <QRectF>
#include <QString>

class QImage;
class QPainter;

/// Scene effects (TD-047): weather drawn over the scene as light particles,
/// glow and blur of the whole picture, and how a scene starts after the one
/// before it (a transition).
namespace cf::scene {

enum class WeatherKind { None, Rain, Snow, Leaves, Sparkles, Fog, Smoke, Dust };

struct Weather {
    WeatherKind kind = WeatherKind::None;
    double amount = 0.5; ///< 0 … 1: how much
    double wind = 0.0;   ///< -1 (to the left) … 1 (to the right)

    bool isNone() const { return kind == WeatherKind::None; }
    friend bool operator==(const Weather&, const Weather&) = default;
};

/// The whole picture.
struct PictureEffects {
    double glow = 0.0; ///< 0 … 1: bright parts shine softly
    double blur = 0.0; ///< 0 … 1: soft, dreamy

    bool isNone() const { return glow <= 0.0 && blur <= 0.0; }
    friend bool operator==(const PictureEffects&, const PictureEffects&) = default;
};

enum class TransitionKind { Cut, Fade, Dissolve, WipeLeft, WipeRight };

/// How a scene starts after the one before it in the film.
struct Transition {
    TransitionKind kind = TransitionKind::Cut;
    double seconds = 0.6;

    bool isCut() const { return kind == TransitionKind::Cut || seconds <= 0.0; }
    friend bool operator==(const Transition&, const Transition&) = default;
};

inline constexpr double kMaxTransitionSeconds = 5.0;

QString toString(WeatherKind kind);
WeatherKind weatherFromString(const QString& id);
QString displayName(WeatherKind kind);
QList<WeatherKind> allWeatherKinds();

QString toString(TransitionKind kind);
TransitionKind transitionFromString(const QString& id);
QString displayName(TransitionKind kind);
QList<TransitionKind> allTransitionKinds();

QJsonObject weatherToJson(const Weather& weather);
Weather weatherFromJson(const QJsonObject& json);
QJsonObject pictureEffectsToJson(const PictureEffects& effects);
PictureEffects pictureEffectsFromJson(const QJsonObject& json);
QJsonObject transitionToJson(const Transition& transition);
Transition transitionFromJson(const QJsonObject& json);

/// Draws the weather over area (what the camera shows) at a time in
/// seconds. The same time always gives the same picture; particles move
/// smoothly from one time to the next and wrap round at the edges.
void paintWeather(QPainter& painter, const Weather& weather, const QRectF& area, double seconds);

/// Glow and blur applied to a finished picture.
void applyPictureEffects(QImage& image, const PictureEffects& effects);

/// A frame during a transition: `from` (the end of the scene before) and
/// `to` (the new scene), progress 0 … 1. A cut shows `to`.
QImage blendTransition(const QImage& from, const QImage& to, TransitionKind kind, double progress);

} // namespace cf::scene
