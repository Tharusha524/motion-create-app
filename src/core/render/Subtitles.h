#pragma once

#include "core/scene/Scene.h"

#include <QList>
#include <QString>
#include <QStringList>

class QPainter;
class QRect;

/// Subtitles (TD-026): made from the spoken lines of the film's scenes.
namespace cf::render {

struct FilmTiming;

inline constexpr int kSubtitleLineChars = 42; ///< Per line, the usual limit
inline constexpr int kSubtitleLines = 2;      ///< Lines per subtitle

struct SubtitleCue {
    qint64 startMs = 0;
    qint64 endMs = 0;
    QString text; ///< One or two lines, separated by '\n'

    friend bool operator==(const SubtitleCue&, const SubtitleCue&) = default;
};

/// Breaks text into lines of at most maxChars, at spaces (a word longer
/// than a line is cut).
QStringList wrapSubtitle(const QString& text, int maxChars = kSubtitleLineChars);

/// One cue per line clip (a clip with a sound and a `line`, not muted),
/// placed in film time. Long lines are split into several cues of at most
/// two lines, sharing the clip's time by length. Sound after the end of its
/// scene is not heard, so cues stop there too.
QList<SubtitleCue> filmSubtitles(const QList<scene::Scene>& scenes, const FilmTiming& timing, double projectFps);

/// SubRip (.srt) and WebVTT (.vtt) text.
QString toSrt(const QList<SubtitleCue>& cues);
QString toVtt(const QList<SubtitleCue>& cues);

/// The text shown at a time ("" when none; overlapping cues are stacked).
QString subtitleAt(const QList<SubtitleCue>& cues, qint64 ms);

/// Draws a subtitle at the bottom of a frame: white text with a dark
/// outline and a soft box, sized to the frame.
void drawSubtitle(QPainter& painter, const QRect& frame, const QString& text);

} // namespace cf::render
