#include "core/render/Subtitles.h"

#include "core/render/ExportJob.h"

#include <QFont>
#include <QGuiApplication>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

namespace cf::render {

QStringList wrapSubtitle(const QString& text, int maxChars)
{
    maxChars = std::max(8, maxChars);
    QStringList lines;
    QString current;
    for (QString word : text.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
        while (word.size() > maxChars) {
            if (!current.isEmpty()) {
                lines << current;
                current.clear();
            }
            lines << word.left(maxChars);
            word = word.mid(maxChars);
        }
        if (current.isEmpty())
            current = word;
        else if (current.size() + 1 + word.size() <= maxChars)
            current += QLatin1Char(' ') + word;
        else {
            lines << current;
            current = word;
        }
    }
    if (!current.isEmpty())
        lines << current;
    return lines;
}

QList<SubtitleCue> filmSubtitles(const QList<scene::Scene>& scenes, const FilmTiming& timing, double projectFps)
{
    QList<SubtitleCue> cues;
    if (projectFps <= 0)
        return cues;
    for (int k = 0; k < scenes.size() && k < timing.sceneStart.size(); ++k) {
        const scene::Scene& s = scenes.at(k);
        const qint64 sceneStart = qint64(std::llround(timing.sceneStart.at(k) * 1000.0));
        const qint64 sceneEnd = sceneStart + qint64(std::llround(s.animation.durationFrames * 1000.0 / projectFps));
        for (const audio::AudioTrack& t : s.audio.tracks) {
            if (t.muted)
                continue;
            for (const audio::AudioClip& c : t.clips) {
                const QString text = c.line.simplified();
                if (c.isPlaceholder() || c.muted || text.isEmpty())
                    continue;
                const qint64 start = sceneStart + qint64(std::llround(c.startFrame * 1000.0 / projectFps));
                const qint64 end = std::min(sceneEnd, start + c.lengthMs);
                if (end <= start)
                    continue;
                // Split into pieces of at most two lines; time shared by length.
                const QStringList lines = wrapSubtitle(text);
                QStringList pieces;
                for (int i = 0; i < lines.size(); i += kSubtitleLines)
                    pieces << lines.mid(i, kSubtitleLines).join(QLatin1Char('\n'));
                qint64 total = 0;
                for (const QString& p : pieces)
                    total += p.size();
                qint64 at = start;
                qint64 done = 0;
                for (const QString& p : pieces) {
                    done += p.size();
                    const qint64 to = start + (end - start) * done / std::max<qint64>(1, total);
                    cues << SubtitleCue{at, std::max(at + 1, to), p};
                    at = to;
                }
            }
        }
    }
    std::stable_sort(cues.begin(), cues.end(),
                     [](const SubtitleCue& a, const SubtitleCue& b) { return a.startMs < b.startMs; });
    return cues;
}

namespace {

QString clock(qint64 ms, QChar separator)
{
    ms = std::max<qint64>(0, ms);
    return QStringLiteral("%1:%2:%3%4%5")
        .arg(ms / 3600000, 2, 10, QLatin1Char('0'))
        .arg(ms / 60000 % 60, 2, 10, QLatin1Char('0'))
        .arg(ms / 1000 % 60, 2, 10, QLatin1Char('0'))
        .arg(separator)
        .arg(ms % 1000, 3, 10, QLatin1Char('0'));
}

/// Text inside a cue may not contain an empty line (it would end the cue).
QString cueText(const QString& text)
{
    QStringList lines;
    for (const QString& l : text.split(QLatin1Char('\n'))) {
        if (!l.trimmed().isEmpty())
            lines << l.trimmed();
    }
    return lines.join(QLatin1Char('\n'));
}

} // namespace

QString toSrt(const QList<SubtitleCue>& cues)
{
    QString out;
    int n = 0;
    for (const SubtitleCue& c : cues) {
        out += QStringLiteral("%1\r\n%2 --> %3\r\n%4\r\n\r\n")
                   .arg(++n)
                   .arg(clock(c.startMs, QLatin1Char(',')), clock(c.endMs, QLatin1Char(',')))
                   .arg(cueText(c.text).replace(QLatin1Char('\n'), QStringLiteral("\r\n")));
    }
    return out;
}

QString toVtt(const QList<SubtitleCue>& cues)
{
    QString out = QStringLiteral("WEBVTT\n\n");
    for (const SubtitleCue& c : cues) {
        QString text = cueText(c.text);
        text.replace(QLatin1Char('&'), QStringLiteral("&amp;"))
            .replace(QLatin1Char('<'), QStringLiteral("&lt;"))
            .replace(QLatin1Char('>'), QStringLiteral("&gt;"));
        out += QStringLiteral("%1 --> %2\n%3\n\n")
                   .arg(clock(c.startMs, QLatin1Char('.')), clock(c.endMs, QLatin1Char('.')), text);
    }
    return out;
}

QString subtitleAt(const QList<SubtitleCue>& cues, qint64 ms)
{
    QStringList shown;
    for (const SubtitleCue& c : cues) {
        if (c.startMs > ms)
            break;
        if (ms < c.endMs)
            shown << c.text;
    }
    return shown.mid(std::max<qsizetype>(0, shown.size() - 2)).join(QLatin1Char('\n'));
}

void drawSubtitle(QPainter& p, const QRect& frame, const QString& text)
{
    // Text needs the font system, which only a GUI application has.
    if (text.isEmpty() || frame.isEmpty() || !qobject_cast<QGuiApplication*>(QCoreApplication::instance()))
        return;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QFont font(QStringLiteral("Segoe UI"));
    font.setPixelSize(std::max(10, int(frame.height() * 0.055)));
    font.setWeight(QFont::DemiBold);
    const QFontMetricsF fm(font);
    const QStringList lines = text.split(QLatin1Char('\n'));
    const double lineHeight = fm.lineSpacing();
    const double margin = frame.height() * 0.06;
    double y = frame.bottom() - margin - lineHeight * (lines.size() - 1);
    for (const QString& line : lines) {
        const double w = fm.horizontalAdvance(line);
        const double x = frame.left() + (frame.width() - w) / 2.0;
        // A soft box behind, then an outlined text: readable on any picture.
        const QRectF box(x - lineHeight * 0.3, y - fm.ascent() - lineHeight * 0.12, w + lineHeight * 0.6,
                         lineHeight * 1.1);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 110));
        p.drawRoundedRect(box, lineHeight * 0.2, lineHeight * 0.2);
        QPainterPath path;
        path.addText(QPointF(x, y), font, line);
        p.setPen(QPen(QColor(0, 0, 0, 220), std::max(1.5, font.pixelSize() * 0.12), Qt::SolidLine, Qt::RoundCap,
                      Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::white);
        p.drawPath(path);
        y += lineHeight;
    }
    p.restore();
}

} // namespace cf::render
