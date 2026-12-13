#include "core/scene/Effects.h"

#include <QImage>
#include <QObject>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>

#include <algorithm>
#include <cmath>

namespace cf::scene {

namespace {

constexpr double kPi = 3.141592653589793;

struct WeatherInfo {
    WeatherKind kind;
    const char* id;
    const char* name;
};

constexpr WeatherInfo kWeather[] = {
    {WeatherKind::None, "none", QT_TRANSLATE_NOOP("Effects", "None")},
    {WeatherKind::Rain, "rain", QT_TRANSLATE_NOOP("Effects", "Rain")},
    {WeatherKind::Snow, "snow", QT_TRANSLATE_NOOP("Effects", "Snow")},
    {WeatherKind::Leaves, "leaves", QT_TRANSLATE_NOOP("Effects", "Falling leaves")},
    {WeatherKind::Sparkles, "sparkles", QT_TRANSLATE_NOOP("Effects", "Sparkles")},
    {WeatherKind::Fog, "fog", QT_TRANSLATE_NOOP("Effects", "Fog")},
    {WeatherKind::Smoke, "smoke", QT_TRANSLATE_NOOP("Effects", "Smoke")},
    {WeatherKind::Dust, "dust", QT_TRANSLATE_NOOP("Effects", "Dust")},
};

struct TransitionInfo {
    TransitionKind kind;
    const char* id;
    const char* name;
};

constexpr TransitionInfo kTransitions[] = {
    {TransitionKind::Cut, "cut", QT_TRANSLATE_NOOP("Effects", "Cut")},
    {TransitionKind::Fade, "fade", QT_TRANSLATE_NOOP("Effects", "Fade through black")},
    {TransitionKind::Dissolve, "dissolve", QT_TRANSLATE_NOOP("Effects", "Dissolve")},
    {TransitionKind::WipeLeft, "wipe-left", QT_TRANSLATE_NOOP("Effects", "Wipe from the right")},
    {TransitionKind::WipeRight, "wipe-right", QT_TRANSLATE_NOOP("Effects", "Wipe from the left")},
};

/// A repeatable random number 0 … 1 for particle i, value j.
double hashed(int i, int j)
{
    quint32 x = quint32(i) * 747796405u + quint32(j) * 2891336453u + 0x9E3779B9u;
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return double(x & 0xFFFFFF) / double(0x1000000);
}

double wrap(double v) { return v - std::floor(v); }

/// A blurred copy: down and up again with smoothing (cheap and good enough
/// for glow and blur).
QImage softened(const QImage& image, int factor)
{
    const QSize small(std::max(1, image.width() / factor), std::max(1, image.height() / factor));
    QImage s = image.scaled(small, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                   .convertToFormat(QImage::Format_ARGB32_Premultiplied);
    // Two passes of a 3 × 3 box on the small picture: no blocks when it
    // is stretched back.
    for (int pass = 0; pass < 2; ++pass) {
        const QImage src = s;
        const int w = s.width(), h = s.height();
        for (int y = 0; y < h; ++y) {
            auto* out = reinterpret_cast<QRgb*>(s.scanLine(y));
            for (int x = 0; x < w; ++x) {
                int r = 0, g = 0, b = 0, a = 0, n = 0;
                for (int dy = -1; dy <= 1; ++dy) {
                    const int yy = std::clamp(y + dy, 0, h - 1);
                    const auto* in = reinterpret_cast<const QRgb*>(src.constScanLine(yy));
                    for (int dx = -1; dx <= 1; ++dx) {
                        const QRgb c = in[std::clamp(x + dx, 0, w - 1)];
                        r += qRed(c);
                        g += qGreen(c);
                        b += qBlue(c);
                        a += qAlpha(c);
                        ++n;
                    }
                }
                out[x] = qRgba(r / n, g / n, b / n, a / n);
            }
        }
    }
    return s.scaled(image.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

} // namespace

QString toString(WeatherKind kind)
{
    for (const auto& w : kWeather) {
        if (w.kind == kind)
            return QString::fromLatin1(w.id);
    }
    return QStringLiteral("none");
}

WeatherKind weatherFromString(const QString& id)
{
    for (const auto& w : kWeather) {
        if (id == QLatin1String(w.id))
            return w.kind;
    }
    return WeatherKind::None;
}

QString displayName(WeatherKind kind)
{
    for (const auto& w : kWeather) {
        if (w.kind == kind)
            return QObject::tr(w.name);
    }
    return {};
}

QList<WeatherKind> allWeatherKinds()
{
    QList<WeatherKind> out;
    for (const auto& w : kWeather)
        out << w.kind;
    return out;
}

QString toString(TransitionKind kind)
{
    for (const auto& t : kTransitions) {
        if (t.kind == kind)
            return QString::fromLatin1(t.id);
    }
    return QStringLiteral("cut");
}

TransitionKind transitionFromString(const QString& id)
{
    for (const auto& t : kTransitions) {
        if (id == QLatin1String(t.id))
            return t.kind;
    }
    return TransitionKind::Cut;
}

QString displayName(TransitionKind kind)
{
    for (const auto& t : kTransitions) {
        if (t.kind == kind)
            return QObject::tr(t.name);
    }
    return {};
}

QList<TransitionKind> allTransitionKinds()
{
    QList<TransitionKind> out;
    for (const auto& t : kTransitions)
        out << t.kind;
    return out;
}

QJsonObject weatherToJson(const Weather& w)
{
    return {{QStringLiteral("kind"), toString(w.kind)},
            {QStringLiteral("amount"), w.amount},
            {QStringLiteral("wind"), w.wind}};
}

Weather weatherFromJson(const QJsonObject& j)
{
    Weather w;
    w.kind = weatherFromString(j.value(QStringLiteral("kind")).toString());
    w.amount = std::clamp(j.value(QStringLiteral("amount")).toDouble(0.5), 0.0, 1.0);
    w.wind = std::clamp(j.value(QStringLiteral("wind")).toDouble(0.0), -1.0, 1.0);
    if (!std::isfinite(w.amount))
        w.amount = 0.5;
    if (!std::isfinite(w.wind))
        w.wind = 0.0;
    return w;
}

QJsonObject pictureEffectsToJson(const PictureEffects& e)
{
    return {{QStringLiteral("glow"), e.glow}, {QStringLiteral("blur"), e.blur}};
}

PictureEffects pictureEffectsFromJson(const QJsonObject& j)
{
    PictureEffects e;
    e.glow = std::clamp(j.value(QStringLiteral("glow")).toDouble(0.0), 0.0, 1.0);
    e.blur = std::clamp(j.value(QStringLiteral("blur")).toDouble(0.0), 0.0, 1.0);
    if (!std::isfinite(e.glow))
        e.glow = 0;
    if (!std::isfinite(e.blur))
        e.blur = 0;
    return e;
}

QJsonObject transitionToJson(const Transition& t)
{
    return {{QStringLiteral("kind"), toString(t.kind)}, {QStringLiteral("seconds"), t.seconds}};
}

Transition transitionFromJson(const QJsonObject& j)
{
    Transition t;
    t.kind = transitionFromString(j.value(QStringLiteral("kind")).toString());
    t.seconds = std::clamp(j.value(QStringLiteral("seconds")).toDouble(0.6), 0.0, kMaxTransitionSeconds);
    if (!std::isfinite(t.seconds))
        t.seconds = 0.6;
    return t;
}

void paintWeather(QPainter& p, const Weather& w, const QRectF& area, double t)
{
    if (w.isNone() || area.isEmpty() || w.amount <= 0.0)
        return;
    const double W = area.width(), H = area.height();
    const double unit = H / 1080.0; // sizes as for a 1080-line picture
    const double amount = std::clamp(w.amount, 0.0, 1.0);
    p.save();
    p.setClipRect(area);
    p.setRenderHint(QPainter::Antialiasing, true);
    auto at = [&](double fx, double fy) { return QPointF(area.left() + wrap(fx) * W, area.top() + wrap(fy) * H); };

    switch (w.kind) {
    case WeatherKind::Rain: {
        const int n = int(60 + 340 * amount);
        const double slant = w.wind * 0.35;
        p.setPen(QPen(QColor(175, 195, 225, 190), std::max(1.0, 2.5 * unit), Qt::SolidLine, Qt::RoundCap));
        for (int i = 0; i < n; ++i) {
            const double speed = 1.6 + hashed(i, 2) * 0.8; // screens per second
            const double fy = hashed(i, 1) + t * speed;
            const double fx = hashed(i, 0) + slant * t * speed * H / W;
            const QPointF a = at(fx, fy);
            const double len = (40 + 30 * hashed(i, 3)) * unit;
            p.drawLine(a, a - QPointF(slant * len, len));
        }
        break;
    }
    case WeatherKind::Snow: {
        const int n = int(40 + 220 * amount);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 220));
        for (int i = 0; i < n; ++i) {
            const double speed = 0.08 + hashed(i, 2) * 0.1;
            const double sway = 0.012 * std::sin(t * (1.0 + hashed(i, 4)) + hashed(i, 5) * 6.28);
            const QPointF c = at(hashed(i, 0) + w.wind * 0.1 * t + sway, hashed(i, 1) + t * speed);
            const double r = (3 + 5 * hashed(i, 3)) * unit;
            p.drawEllipse(c, r, r);
        }
        break;
    }
    case WeatherKind::Leaves: {
        const int n = int(10 + 50 * amount);
        p.setPen(Qt::NoPen);
        for (int i = 0; i < n; ++i) {
            const double speed = 0.1 + hashed(i, 2) * 0.1;
            const double sway = 0.03 * std::sin(t * (1.2 + hashed(i, 4)) + hashed(i, 5) * 6.28);
            const QPointF c = at(hashed(i, 0) + (w.wind * 0.12 + 0.02) * t + sway, hashed(i, 1) + t * speed);
            static const QColor colours[] = {QColor(214, 120, 40), QColor(190, 70, 30), QColor(230, 170, 50),
                                             QColor(150, 110, 40)};
            p.save();
            p.translate(c);
            p.rotate(t * (90 + 120 * hashed(i, 6)) + 360 * hashed(i, 7));
            p.setBrush(colours[i % 4]);
            const double s = (8 + 6 * hashed(i, 3)) * unit;
            QPainterPath leaf;
            leaf.moveTo(-s, 0);
            leaf.quadTo(0, -s * 0.7, s, 0);
            leaf.quadTo(0, s * 0.7, -s, 0);
            p.drawPath(leaf);
            p.restore();
        }
        break;
    }
    case WeatherKind::Sparkles: {
        const int n = int(15 + 70 * amount);
        p.setPen(Qt::NoPen);
        for (int i = 0; i < n; ++i) {
            const double twinkle = 0.5 + 0.5 * std::sin(t * (3 + 3 * hashed(i, 2)) + hashed(i, 4) * 6.28);
            if (twinkle < 0.15)
                continue;
            const QPointF c = at(hashed(i, 0) + w.wind * 0.03 * t, hashed(i, 1) - t * 0.02);
            const double s = (6 + 10 * hashed(i, 3)) * unit * twinkle;
            p.setBrush(QColor(255, 225, 110, int(240 * twinkle)));
            QPainterPath star;
            star.moveTo(c.x(), c.y() - s * 2);
            star.quadTo(c.x(), c.y(), c.x() + s * 2, c.y());
            star.quadTo(c.x(), c.y(), c.x(), c.y() + s * 2);
            star.quadTo(c.x(), c.y(), c.x() - s * 2, c.y());
            star.quadTo(c.x(), c.y(), c.x(), c.y() - s * 2);
            p.drawPath(star);
        }
        break;
    }
    case WeatherKind::Fog: {
        // A haze over everything and slow, soft clouds of it.
        p.fillRect(area, QColor(230, 235, 240, int(60 * amount)));
        const int n = 8;
        p.setPen(Qt::NoPen);
        for (int i = 0; i < n; ++i) {
            const QPointF c = at(hashed(i, 0) + (0.015 + w.wind * 0.03) * t, 0.35 + 0.6 * hashed(i, 1));
            const double r = (300 + 300 * hashed(i, 2)) * unit;
            QRadialGradient g(c, r);
            g.setColorAt(0, QColor(240, 243, 247, int(150 * amount)));
            g.setColorAt(1, QColor(240, 243, 247, 0));
            p.setBrush(g);
            p.drawEllipse(c, r, r * 0.45);
        }
        break;
    }
    case WeatherKind::Smoke: {
        // Puffs rising from the bottom, growing and fading.
        const int n = int(8 + 24 * amount);
        p.setPen(Qt::NoPen);
        for (int i = 0; i < n; ++i) {
            const double life = 4.0 + 2.0 * hashed(i, 2);
            const double age = wrap((t + hashed(i, 3) * life) / life); // 0 … 1
            const double x = hashed(i, 0) * 0.4 + 0.3 + (w.wind * 0.15 + 0.03) * age;
            const QPointF c(area.left() + x * W, area.bottom() - age * H * 0.9);
            const double r = (40 + 160 * age) * unit;
            QRadialGradient g(c, r);
            const int a = int(140 * amount * (1.0 - age));
            g.setColorAt(0, QColor(110, 110, 115, a));
            g.setColorAt(1, QColor(110, 110, 115, 0));
            p.setBrush(g);
            p.drawEllipse(c, r, r);
        }
        break;
    }
    case WeatherKind::Dust: {
        const int n = int(30 + 150 * amount);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(190, 160, 110, 150));
        for (int i = 0; i < n; ++i) {
            const QPointF c = at(hashed(i, 0) + (0.05 + w.wind * 0.2) * t * (0.5 + hashed(i, 2)),
                                 hashed(i, 1) + 0.01 * std::sin(t * 2 + hashed(i, 4) * 6.28));
            const double r = (1.5 + 2.5 * hashed(i, 3)) * unit;
            p.drawEllipse(c, r, r);
        }
        break;
    }
    case WeatherKind::None: break;
    }
    p.restore();
}

void applyPictureEffects(QImage& image, const PictureEffects& e)
{
    if (image.isNull() || e.isNone())
        return;
    if (image.format() != QImage::Format_ARGB32_Premultiplied)
        image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (e.blur > 0.0) {
        const QImage soft = softened(image, 2 + int(std::lround(e.blur * 6)));
        QPainter p(&image);
        p.setOpacity(std::clamp(e.blur * 1.2, 0.0, 1.0));
        p.drawImage(0, 0, soft);
    }
    if (e.glow > 0.0) {
        // Bright parts spread out softly: a blurred copy laid on with
        // "screen" (it only lightens).
        const QImage soft = softened(image, 8);
        QPainter p(&image);
        p.setCompositionMode(QPainter::CompositionMode_Screen);
        p.setOpacity(std::clamp(e.glow * 0.7, 0.0, 1.0));
        p.drawImage(0, 0, soft);
    }
}

QImage blendTransition(const QImage& from, const QImage& to, TransitionKind kind, double progress)
{
    const double t = std::clamp(progress, 0.0, 1.0);
    if (kind == TransitionKind::Cut || t >= 1.0 || from.isNull())
        return to;
    QImage out(to.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::black);
    QPainter p(&out);
    const QImage a = from.size() == to.size() ? from : from.scaled(to.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    switch (kind) {
    case TransitionKind::Fade:
        // Down to black, then up from it.
        if (t < 0.5) {
            p.setOpacity(1.0 - t * 2);
            p.drawImage(0, 0, a);
        } else {
            p.setOpacity(t * 2 - 1.0);
            p.drawImage(0, 0, to);
        }
        break;
    case TransitionKind::Dissolve:
        p.drawImage(0, 0, a);
        p.setOpacity(t);
        p.drawImage(0, 0, to);
        break;
    case TransitionKind::WipeLeft:
    case TransitionKind::WipeRight: {
        p.drawImage(0, 0, a);
        // A soft edge sweeps across.
        const double w = to.width(), edge = w * 0.06;
        const double x = (w + edge) * (kind == TransitionKind::WipeRight ? t : 1.0 - t) -
                         (kind == TransitionKind::WipeRight ? edge : 0.0);
        QImage reveal = to.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        {
            QPainter m(&reveal);
            m.setCompositionMode(QPainter::CompositionMode_DestinationIn);
            QLinearGradient g(QPointF(x, 0), QPointF(x + edge, 0));
            if (kind == TransitionKind::WipeRight) {
                g.setColorAt(0, QColor(0, 0, 0, 255));
                g.setColorAt(1, QColor(0, 0, 0, 0));
            } else {
                g.setColorAt(0, QColor(0, 0, 0, 0));
                g.setColorAt(1, QColor(0, 0, 0, 255));
            }
            m.fillRect(reveal.rect(), g);
        }
        p.drawImage(0, 0, reveal);
        break;
    }
    case TransitionKind::Cut: break;
    }
    p.end();
    return out;
}

} // namespace cf::scene
