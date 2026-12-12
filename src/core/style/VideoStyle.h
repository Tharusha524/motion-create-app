#pragma once

#include "core/util/Result.h"

#include <QColor>
#include <QImage>
#include <QJsonObject>
#include <QList>
#include <QSize>
#include <QString>
#include <QStringList>

#include <atomic>
#include <functional>

class QRandomGenerator;

namespace cf::character {
struct CharacterDesign;
}
namespace cf::scene {
struct Scene;
}
namespace cf::story {
struct Storyboard;
}

/// Style from a video (TD-036): the app studies a cartoon the user likes
/// (its colours, light, shot lengths, camera and the colours its characters
/// wear) and uses that style for the user's own story. Only the style is
/// taken: characters, places and drawings stay the app's own, so nothing of
/// the video itself is copied into the project.
namespace cf::style {

inline constexpr int kMaxPaletteColors = 8;
inline constexpr int kMaxCharacterColors = 6;
/// Only the first part of a long video is studied.
inline constexpr double kMaxStudySeconds = 20 * 60;

/// One shot of the video (from one cut to the next).
struct Shot {
    double start = 0;      ///< Seconds
    double seconds = 0;    ///< Length
    QColor average;        ///< Average colour
    double brightness = 0; ///< 0 … 1
    double saturation = 0; ///< 0 … 1: how colourful (max - min of the colour channels)
    double warmth = 0;     ///< -1 (blue) … 1 (orange)
    double motion = 0;     ///< 0 … 1: how much the picture changes within the shot
    QString light;         ///< Lighting preset id that fits it (day, morning, evening, night, indoor)

    friend bool operator==(const Shot&, const Shot&) = default;
};

struct VideoStyle {
    QString source;   ///< File name of the video (no folder)
    QSize videoSize;  ///< Size of the video's picture
    double seconds = 0;
    QList<Shot> shots;
    QList<QColor> palette;         ///< Main colours, most used first
    QList<QColor> characterColors; ///< Colours the characters wear (common in the middle, rare at the edges)
    QColor skin;                   ///< Skin colour of the characters; invalid = not found
    QColor hair;                   ///< Hair colour; invalid = not found
    double brightness = 0.5;
    double saturation = 0.25; ///< How colourful, as in Shot
    double warmth = 0;
    QString light = QStringLiteral("day"); ///< Light of most of the video (lighting preset id)
    bool stillCamera = false;              ///< The picture hardly moves within shots

    bool isEmpty() const { return shots.isEmpty(); }
    double averageShotSeconds() const;
    /// "slow", "normal" or "fast".
    QString pace() const;
    /// How much longer (> 1) or shorter (< 1) story moments should take.
    double paceFactor() const;
    /// Words for the look: "dark", "muted", "cool"…
    QStringList moodWords() const;
    /// One line for the user: "dark, muted · night · slow · still camera".
    QString summary() const;

    QJsonObject toJson() const;
    /// Bad or missing values are left at their defaults.
    static VideoStyle fromJson(const QJsonObject& json);

    friend bool operator==(const VideoStyle&, const VideoStyle&) = default;
};

/// Studies pictures of a video taken sampleFps times a second.
VideoStyle analyzeFrames(const QList<QImage>& frames, double sampleFps, const QSize& videoSize = {});

/// Studies a video file with FFmpeg (pictures only; the sound is not used).
/// progress gets the seconds studied so far.
Result<VideoStyle> analyzeVideo(const QString& path, const QString& ffmpegPath, const std::atomic_bool* cancel = nullptr,
                                const std::function<void(double seconds)>& progress = {});

/// Colours a new character in the style: skin and hair from the video,
/// clothes from the colours its characters wear. Shapes stay the
/// character's own.
void styleCharacter(character::CharacterDesign& design, const VideoStyle& style, QRandomGenerator& random);

/// Moves a colour towards the style: its saturation, brightness and the
/// nearest hue of the palette.
QColor harmonize(const QColor& color, const VideoStyle& style);

/// Recolours the shapes and background of a built scene in the style and
/// moves its light colour and brightness towards the video's.
void styleScene(scene::Scene& scene, const VideoStyle& style);

/// Lengthens or shortens action and narration moments to the video's pace.
void applyPace(story::Storyboard& board, const VideoStyle& style);
/// Multiplies the length of action and narration moments by factor.
void scalePace(story::Storyboard& board, double factor);

/// A project video size with the video's shape (its own size when it is
/// usable, rounded to even numbers).
QSize projectSizeFor(const VideoStyle& style);

} // namespace cf::style
