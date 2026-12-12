#include "core/style/VideoStyle.h"

#include "core/character/Character.h"
#include "core/scene/Lighting.h"
#include "core/scene/Scene.h"
#include "core/story/Story.h"

#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QProcess>
#include <QRandomGenerator>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <vector>

namespace cf::style {

namespace {

constexpr int kStudyWidth = 160; ///< Pictures are studied at this width
constexpr int kThumb = 16;       ///< Side of the small picture used to find cuts
constexpr int kBins = 4096;      ///< 4 bits per colour channel
constexpr double kSampleFps = 3.0;

namespace key {
const QString source = QStringLiteral("source");
const QString width = QStringLiteral("width");
const QString height = QStringLiteral("height");
const QString seconds = QStringLiteral("seconds");
const QString shots = QStringLiteral("shots");
const QString start = QStringLiteral("start");
const QString average = QStringLiteral("average");
const QString brightness = QStringLiteral("brightness");
const QString saturation = QStringLiteral("saturation");
const QString warmth = QStringLiteral("warmth");
const QString motion = QStringLiteral("motion");
const QString light = QStringLiteral("light");
const QString palette = QStringLiteral("palette");
const QString characterColors = QStringLiteral("characterColors");
const QString skin = QStringLiteral("skin");
const QString hair = QStringLiteral("hair");
const QString camera = QStringLiteral("camera");
} // namespace key

double clamp01(double v) { return std::clamp(v, 0.0, 1.0); }

double luma(const QColor& c) { return (0.299 * c.redF() + 0.587 * c.greenF() + 0.114 * c.blueF()); }

double distance(const QColor& a, const QColor& b)
{
    const double dr = a.red() - b.red(), dg = a.green() - b.green(), db = a.blue() - b.blue();
    return std::sqrt(dr * dr + dg * dg + db * db);
}

bool isSkin(const QColor& c)
{
    const double h = c.hsvHueF() * 360.0, s = c.hsvSaturationF(), v = c.valueF();
    return c.red() > c.green() && c.green() >= c.blue() && h >= 5 && h <= 45 && s >= 0.18 && s <= 0.68 && v >= 0.35;
}

/// Colour counts by region, with the summed colour of each bin so the mean
/// colour of a bin is exact.
struct Bins {
    std::vector<double> count = std::vector<double>(kBins, 0.0);
    std::vector<std::array<double, 3>> sum = std::vector<std::array<double, 3>>(kBins, {0, 0, 0});
    double total = 0;

    void add(int r, int g, int b)
    {
        const int i = ((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4);
        count[i] += 1;
        sum[i][0] += r;
        sum[i][1] += g;
        sum[i][2] += b;
        total += 1;
    }
    QColor color(int i) const
    {
        if (count[i] <= 0)
            return {};
        return QColor(int(std::lround(sum[i][0] / count[i])), int(std::lround(sum[i][1] / count[i])),
                      int(std::lround(sum[i][2] / count[i])));
    }
    double share(int i) const { return total > 0 ? count[i] / total : 0.0; }
};

struct Cluster {
    QColor color;
    double share = 0;
};

/// Groups the bins that pass `keep` into colours at least minDistance apart,
/// most used first.
QList<Cluster> clusters(const Bins& bins, const std::function<bool(int, const QColor&)>& keep, double minDistance,
                        double minShare, int maxCount)
{
    std::vector<int> order;
    for (int i = 0; i < kBins; ++i) {
        if (bins.count[i] > 0)
            order.push_back(i);
    }
    std::sort(order.begin(), order.end(), [&](int a, int b) { return bins.count[a] > bins.count[b]; });
    QList<Cluster> out;
    std::vector<std::array<double, 4>> sums; // r, g, b, count of each cluster
    for (int i : order) {
        const QColor c = bins.color(i);
        if (!keep(i, c))
            continue;
        int into = -1;
        for (int k = 0; k < out.size(); ++k) {
            if (distance(out[k].color, c) < minDistance) {
                into = k;
                break;
            }
        }
        if (into < 0) {
            out << Cluster{c, 0};
            sums.push_back({0, 0, 0, 0});
            into = int(out.size()) - 1;
        }
        auto& s = sums[into];
        s[0] += bins.sum[i][0];
        s[1] += bins.sum[i][1];
        s[2] += bins.sum[i][2];
        s[3] += bins.count[i];
        out[into].share += bins.share(i);
    }
    for (int k = 0; k < out.size(); ++k) {
        const auto& s = sums[k];
        out[k].color = QColor(int(std::lround(s[0] / s[3])), int(std::lround(s[1] / s[3])), int(std::lround(s[2] / s[3])));
    }
    std::stable_sort(out.begin(), out.end(), [](const Cluster& a, const Cluster& b) { return a.share > b.share; });
    out.erase(std::remove_if(out.begin(), out.end(), [&](const Cluster& c) { return c.share < minShare; }), out.end());
    if (out.size() > maxCount)
        out.resize(maxCount);
    return out;
}

QString lightFor(double brightness, double saturation, double warmth)
{
    if (brightness < 0.30 || (brightness < 0.40 && warmth < -0.02))
        return QStringLiteral("night");
    if (warmth > 0.10 && brightness < 0.62)
        return QStringLiteral("evening");
    if (warmth > 0.06)
        return QStringLiteral("morning");
    if (saturation < 0.15 && brightness < 0.6)
        return QStringLiteral("indoor");
    return QStringLiteral("day");
}

/// Studies pictures one at a time, so a long video never has to be kept in
/// memory.
class Analyzer {
public:
    explicit Analyzer(double sampleFps)
        : m_fps(sampleFps > 0 ? sampleFps : kSampleFps)
    {
    }

    void add(const QImage& input)
    {
        if (input.isNull())
            return;
        QImage img = input.width() > kStudyWidth ? input.scaledToWidth(kStudyWidth, Qt::SmoothTransformation) : input;
        img = img.convertToFormat(QImage::Format_RGB32);
        const int w = img.width(), h = img.height();

        Frame f;
        const QImage thumb = img.scaled(kThumb, kThumb, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        for (int y = 0; y < kThumb; ++y) {
            const QRgb* line = reinterpret_cast<const QRgb*>(thumb.constScanLine(y));
            for (int x = 0; x < kThumb; ++x) {
                f.thumb[(y * kThumb + x) * 3 + 0] = float(qRed(line[x]) / 255.0);
                f.thumb[(y * kThumb + x) * 3 + 1] = float(qGreen(line[x]) / 255.0);
                f.thumb[(y * kThumb + x) * 3 + 2] = float(qBlue(line[x]) / 255.0);
            }
        }
        double sumR = 0, sumG = 0, sumB = 0, sumLuma = 0, sumSat = 0;
        for (int y = 0; y < h; ++y) {
            const QRgb* line = reinterpret_cast<const QRgb*>(img.constScanLine(y));
            const double fy = (y + 0.5) / h;
            for (int x = 0; x < w; ++x) {
                const int r = qRed(line[x]), g = qGreen(line[x]), b = qBlue(line[x]);
                sumR += r;
                sumG += g;
                sumB += b;
                sumLuma += 0.299 * r + 0.587 * g + 0.114 * b;
                sumSat += (std::max({r, g, b}) - std::min({r, g, b})) / 255.0; // colourfulness
                f.hist[((r >> 6) << 4) | ((g >> 6) << 2) | (b >> 6)] += 1;

                const double fx = (x + 0.5) / w;
                m_all.add(r, g, b);
                if (fx < 0.12 || fx > 0.88 || fy < 0.12)
                    m_border.add(r, g, b);
                if (fx > 0.3 && fx < 0.7 && fy > 0.2 && fy < 0.95)
                    m_centre.add(r, g, b);
                if (fx > 0.3 && fx < 0.7 && fy > 0.12 && fy < 0.42)
                    m_upper.add(r, g, b);
            }
        }
        const double n = double(w) * h;
        for (double& v : f.hist)
            v /= n;
        f.average = QColor(int(sumR / n), int(sumG / n), int(sumB / n));
        f.brightness = sumLuma / n / 255.0;
        f.saturation = sumSat / n;
        f.warmth = (sumR - sumB) / n / 255.0;
        if (m_size.isEmpty())
            m_size = input.size();

        // A cut: the colours of the picture change a lot at once.
        if (!m_frames.empty()) {
            const Frame& prev = m_frames.back();
            double hist = 0;
            for (int i = 0; i < 64; ++i)
                hist += std::abs(prev.hist[i] - f.hist[i]);
            hist /= 2;
            double thumbDiff = 0;
            for (int i = 0; i < kThumb * kThumb * 3; ++i)
                thumbDiff += std::abs(prev.thumb[i] - f.thumb[i]);
            thumbDiff /= kThumb * kThumb * 3;
            f.cut = hist > 0.5 || (thumbDiff > 0.2 && hist > 0.25);
            f.change = thumbDiff;
        } else {
            f.cut = true;
        }
        m_frames.push_back(f);
    }

    VideoStyle finish(const QSize& videoSize) const
    {
        VideoStyle style;
        style.videoSize = videoSize.isValid() ? videoSize : m_size;
        if (m_frames.empty())
            return style;
        style.seconds = m_frames.size() / m_fps;

        // Shots.
        std::map<QString, double> lightSeconds;
        double sumB = 0, sumS = 0, sumW = 0, motionWeighted = 0;
        for (size_t i = 0; i < m_frames.size();) {
            size_t j = i + 1;
            while (j < m_frames.size() && !m_frames[j].cut)
                ++j;
            Shot shot;
            shot.start = i / m_fps;
            shot.seconds = (j - i) / m_fps;
            double r = 0, g = 0, b = 0, change = 0;
            for (size_t k = i; k < j; ++k) {
                const Frame& f = m_frames[k];
                r += f.average.red();
                g += f.average.green();
                b += f.average.blue();
                shot.brightness += f.brightness;
                shot.saturation += f.saturation;
                shot.warmth += f.warmth;
                if (k > i)
                    change += f.change;
            }
            const double n = double(j - i);
            shot.average = QColor(int(r / n), int(g / n), int(b / n));
            shot.brightness /= n;
            shot.saturation /= n;
            shot.warmth /= n;
            shot.motion = n > 1 ? clamp01(change / (n - 1) * 5.0) : 0.0;
            shot.light = lightFor(shot.brightness, shot.saturation, shot.warmth);
            i = j;
            if (shot.brightness < 0.04 && shot.seconds < 0.7)
                continue; // a black flash between shots
            lightSeconds[shot.light] += shot.seconds;
            sumB += shot.brightness * shot.seconds;
            sumS += shot.saturation * shot.seconds;
            sumW += shot.warmth * shot.seconds;
            motionWeighted += shot.motion * shot.seconds;
            style.shots << shot;
        }
        double counted = 0;
        for (const Shot& shot : style.shots)
            counted += shot.seconds;
        if (counted <= 0)
            return VideoStyle{};
        style.brightness = clamp01(sumB / counted);
        style.saturation = clamp01(sumS / counted);
        style.warmth = std::clamp(sumW / counted, -1.0, 1.0);
        style.stillCamera = motionWeighted / counted < 0.2;
        double best = -1;
        for (const auto& [light, secs] : lightSeconds) {
            if (secs > best) {
                best = secs;
                style.light = light;
            }
        }

        // Colours.
        auto everything = [](int, const QColor&) { return true; };
        for (const Cluster& c : clusters(m_all, everything, 48, 0.01, kMaxPaletteColors))
            style.palette << c.color;

        const auto skins = clusters(
            m_centre, [](int, const QColor& c) { return isSkin(c); }, 40, 0.003, 1);
        if (!skins.isEmpty())
            style.skin = skins.first().color;

        // Clothes: colours of the middle that the edges (the background) seldom have.
        // Outlines (near black) and skin are left out.
        const Bins& border = m_border;
        const Bins& centre = m_centre;
        auto worn = [&](int i, const QColor& c) {
            return c.valueF() > 0.12 && !isSkin(c) && centre.share(i) > 2.0 * border.share(i) + 0.0005;
        };
        for (const Cluster& c : clusters(m_centre, worn, 48, 0.006, kMaxCharacterColors))
            style.characterColors << c.color;

        // Hair: a dark colour in the upper middle that the edges seldom have.
        const Bins& upper = m_upper;
        auto hairLike = [&](int i, const QColor& c) {
            return c.valueF() < 0.5 && !isSkin(c) && upper.share(i) > 2.0 * border.share(i) + 0.001;
        };
        const auto hairs = clusters(m_upper, hairLike, 48, 0.015, 1);
        if (!hairs.isEmpty())
            style.hair = hairs.first().color;
        return style;
    }

private:
    struct Frame {
        std::array<float, kThumb * kThumb * 3> thumb{};
        std::array<double, 64> hist{};
        QColor average;
        double brightness = 0, saturation = 0, warmth = 0, change = 0;
        bool cut = false;
    };

    double m_fps;
    QSize m_size;
    std::vector<Frame> m_frames;
    Bins m_all, m_border, m_centre, m_upper;
};

QColor withLightness(const QColor& c, double lightness)
{
    return QColor::fromHslF(std::max(0.0f, c.hslHueF()), c.hslSaturationF(), float(clamp01(lightness)));
}

QColor jitter(const QColor& c, QRandomGenerator& random, double amount)
{
    const double l = c.lightnessF() + (random.generateDouble() * 2 - 1) * amount;
    return withLightness(c, std::clamp(l, 0.05, 0.95));
}

QJsonArray colorsToJson(const QList<QColor>& colors)
{
    QJsonArray a;
    for (const QColor& c : colors)
        a.append(c.name());
    return a;
}

QList<QColor> colorsFromJson(const QJsonValue& v, int max)
{
    QList<QColor> out;
    for (const QJsonValue& c : v.toArray()) {
        const QColor color(c.toString());
        if (color.isValid() && out.size() < max)
            out << color;
    }
    return out;
}

bool isLightPreset(const QString& id)
{
    static const QStringList ok = {QStringLiteral("day"), QStringLiteral("morning"), QStringLiteral("evening"),
                                   QStringLiteral("night"), QStringLiteral("indoor")};
    return ok.contains(id);
}

} // namespace

// ---- VideoStyle ---------------------------------------------------------

double VideoStyle::averageShotSeconds() const { return shots.isEmpty() ? 0.0 : seconds / shots.size(); }

QString VideoStyle::pace() const
{
    const double s = averageShotSeconds();
    if (s <= 0)
        return QStringLiteral("normal");
    if (s < 2.0)
        return QStringLiteral("fast");
    if (s > 4.5)
        return QStringLiteral("slow");
    return QStringLiteral("normal");
}

double VideoStyle::paceFactor() const
{
    const QString p = pace();
    if (p == QLatin1String("fast"))
        return 0.8;
    if (p == QLatin1String("slow"))
        return 1.3;
    return 1.0;
}

QStringList VideoStyle::moodWords() const
{
    QStringList out;
    if (brightness < 0.35)
        out << QObject::tr("dark");
    else if (brightness > 0.6)
        out << QObject::tr("bright");
    if (saturation < 0.15)
        out << QObject::tr("muted");
    else if (saturation > 0.35)
        out << QObject::tr("colourful");
    if (warmth > 0.06)
        out << QObject::tr("warm");
    else if (warmth < -0.04)
        out << QObject::tr("cool");
    if (out.isEmpty())
        out << QObject::tr("balanced");
    return out;
}

QString VideoStyle::summary() const
{
    if (isEmpty())
        return {};
    const QString lightName = [&] {
        for (const scene::LightingPreset& p : scene::lightingPresets())
            if (p.id == light)
                return p.name.toLower();
        return light;
    }();
    const QString paceName = pace() == QLatin1String("fast")   ? QObject::tr("fast cuts")
                             : pace() == QLatin1String("slow") ? QObject::tr("slow shots")
                                                               : QObject::tr("normal pace");
    return QStringLiteral("%1 · %2 · %3 · %4")
        .arg(moodWords().join(QStringLiteral(", ")), lightName, paceName,
             stillCamera ? QObject::tr("still camera") : QObject::tr("moving camera"));
}

QJsonObject VideoStyle::toJson() const
{
    QJsonObject j;
    j[key::source] = source;
    if (videoSize.isValid()) {
        j[key::width] = videoSize.width();
        j[key::height] = videoSize.height();
    }
    j[key::seconds] = seconds;
    QJsonArray s;
    for (const Shot& shot : shots) {
        s.append(QJsonObject{{key::start, shot.start},
                             {key::seconds, shot.seconds},
                             {key::average, shot.average.name()},
                             {key::brightness, shot.brightness},
                             {key::saturation, shot.saturation},
                             {key::warmth, shot.warmth},
                             {key::motion, shot.motion},
                             {key::light, shot.light}});
    }
    j[key::shots] = s;
    j[key::palette] = colorsToJson(palette);
    j[key::characterColors] = colorsToJson(characterColors);
    if (skin.isValid())
        j[key::skin] = skin.name();
    if (hair.isValid())
        j[key::hair] = hair.name();
    j[key::brightness] = brightness;
    j[key::saturation] = saturation;
    j[key::warmth] = warmth;
    j[key::light] = light;
    j[key::camera] = stillCamera ? QStringLiteral("still") : QStringLiteral("moving");
    return j;
}

VideoStyle VideoStyle::fromJson(const QJsonObject& j)
{
    VideoStyle s;
    s.source = j.value(key::source).toString().left(260);
    const int w = j.value(key::width).toInt(), h = j.value(key::height).toInt();
    if (w > 0 && h > 0 && w <= 16384 && h <= 16384)
        s.videoSize = QSize(w, h);
    s.seconds = std::clamp(j.value(key::seconds).toDouble(), 0.0, kMaxStudySeconds);
    for (const QJsonValue& v : j.value(key::shots).toArray()) {
        const QJsonObject o = v.toObject();
        Shot shot;
        shot.start = std::max(0.0, o.value(key::start).toDouble());
        shot.seconds = std::max(0.0, o.value(key::seconds).toDouble());
        shot.average = QColor(o.value(key::average).toString());
        shot.brightness = clamp01(o.value(key::brightness).toDouble());
        shot.saturation = clamp01(o.value(key::saturation).toDouble());
        shot.warmth = std::clamp(o.value(key::warmth).toDouble(), -1.0, 1.0);
        shot.motion = clamp01(o.value(key::motion).toDouble());
        shot.light = o.value(key::light).toString();
        if (!isLightPreset(shot.light))
            shot.light = QStringLiteral("day");
        if (shot.seconds > 0 && s.shots.size() < 100000)
            s.shots << shot;
    }
    s.palette = colorsFromJson(j.value(key::palette), kMaxPaletteColors);
    s.characterColors = colorsFromJson(j.value(key::characterColors), kMaxCharacterColors);
    s.skin = QColor(j.value(key::skin).toString());
    s.hair = QColor(j.value(key::hair).toString());
    s.brightness = clamp01(j.value(key::brightness).toDouble(0.5));
    s.saturation = clamp01(j.value(key::saturation).toDouble(0.4));
    s.warmth = std::clamp(j.value(key::warmth).toDouble(), -1.0, 1.0);
    s.light = j.value(key::light).toString();
    if (!isLightPreset(s.light))
        s.light = QStringLiteral("day");
    s.stillCamera = j.value(key::camera).toString() == QLatin1String("still");
    return s;
}

// ---- Studying ------------------------------------------------------------

VideoStyle analyzeFrames(const QList<QImage>& frames, double sampleFps, const QSize& videoSize)
{
    Analyzer a(sampleFps);
    for (const QImage& f : frames)
        a.add(f);
    return a.finish(videoSize);
}

namespace {

/// Reads binary PPM pictures ("P6 w h 255" + pixels) from a stream.
class PpmReader {
public:
    void append(const QByteArray& data) { m_buffer += data; }

    /// Next whole picture, or a null image when more data is needed.
    QImage next()
    {
        qsizetype pos = 0;
        auto token = [&]() -> QByteArray {
            while (pos < m_buffer.size()) {
                const char c = m_buffer.at(pos);
                if (c == '#') {
                    while (pos < m_buffer.size() && m_buffer.at(pos) != '\n')
                        ++pos;
                } else if (c == ' ' || c == '\n' || c == '\r' || c == '\t') {
                    ++pos;
                } else {
                    break;
                }
            }
            const qsizetype start = pos;
            auto space = [](char c) { return c == ' ' || c == '\n' || c == '\r' || c == '\t'; };
            while (pos < m_buffer.size() && !space(m_buffer.at(pos)))
                ++pos;
            if (pos >= m_buffer.size())
                return {};
            return m_buffer.mid(start, pos - start);
        };
        const QByteArray magic = token();
        if (magic.isEmpty())
            return {};
        if (magic != "P6") {
            m_bad = true;
            return {};
        }
        const QByteArray ws = token(), hs = token(), ms = token();
        if (ms.isEmpty())
            return {};
        const int w = ws.toInt(), h = hs.toInt(), max = ms.toInt();
        if (w <= 0 || h <= 0 || w > 16384 || h > 16384 || max != 255) {
            m_bad = true;
            return {};
        }
        ++pos; // the single white-space after the header
        const qsizetype bytes = qsizetype(w) * h * 3;
        if (m_buffer.size() - pos < bytes)
            return {};
        QImage img(reinterpret_cast<const uchar*>(m_buffer.constData() + pos), w, h, w * 3, QImage::Format_RGB888);
        img = img.copy();
        m_buffer.remove(0, pos + bytes);
        return img;
    }

    bool bad() const { return m_bad; }

private:
    QByteArray m_buffer;
    bool m_bad = false;
};

/// Runs FFmpeg and hands each picture it writes to onFrame.
Status readFrames(const QString& ffmpegPath, const QStringList& args, const std::atomic_bool* cancel,
                  const std::function<bool(const QImage&)>& onFrame)
{
    if (ffmpegPath.isEmpty())
        return Status::failure(QObject::tr("FFmpeg was not found. Set its location in Settings."));
    QProcess p;
    p.setProgram(ffmpegPath);
    p.setArguments(args);
    p.start();
    if (!p.waitForStarted(10000))
        return Status::failure(QObject::tr("FFmpeg could not be started: %1").arg(p.errorString()));
    p.closeWriteChannel();
    PpmReader reader;
    QByteArray err;
    QElapsedTimer clock;
    clock.start();
    bool stop = false;
    auto drain = [&] {
        reader.append(p.readAllStandardOutput());
        for (QImage img = reader.next(); !img.isNull(); img = reader.next()) {
            if (!onFrame(img)) {
                stop = true;
                break;
            }
        }
    };
    while (p.state() != QProcess::NotRunning) {
        p.waitForReadyRead(100);
        drain();
        err += p.readAllStandardError();
        if (err.size() > 65536)
            err = err.right(16384);
        if (stop || reader.bad() || (cancel && *cancel) || clock.elapsed() > 30 * 60 * 1000) {
            p.kill();
            p.waitForFinished(5000);
            if (stop)
                return Status::success();
            if (reader.bad())
                return Status::failure(QObject::tr("FFmpeg wrote pictures this program cannot read."));
            return Status::failure(cancel && *cancel ? QObject::tr("Cancelled.")
                                                     : QObject::tr("Studying the video took too long and was stopped."));
        }
    }
    drain();
    err += p.readAllStandardError();
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        const QString detail = QString::fromUtf8(err).trimmed().section(QLatin1Char('\n'), -3);
        return Status::failure(QObject::tr("FFmpeg could not read the video%1")
                                   .arg(detail.isEmpty() ? QStringLiteral(".") : QStringLiteral(":\n") + detail));
    }
    return Status::success();
}

} // namespace

Result<VideoStyle> analyzeVideo(const QString& path, const QString& ffmpegPath, const std::atomic_bool* cancel,
                                const std::function<void(double)>& progress)
{
    if (!QFileInfo(path).isFile())
        return Status::failure(QObject::tr("The video file was not found."));
    const QString common = QStringLiteral("-hide_banner -nostdin -v error");

    // The size of the picture: one picture at full size.
    QSize size;
    auto first = readFrames(ffmpegPath,
                            common.split(QLatin1Char(' ')) +
                                QStringList{QStringLiteral("-i"), path, QStringLiteral("-an"), QStringLiteral("-frames:v"),
                                            QStringLiteral("1"), QStringLiteral("-f"), QStringLiteral("image2pipe"),
                                            QStringLiteral("-vcodec"), QStringLiteral("ppm"), QStringLiteral("-")},
                            cancel, [&](const QImage& img) {
                                size = img.size();
                                return false;
                            });
    if (!first.ok())
        return first;
    if (size.isEmpty())
        return Status::failure(QObject::tr("The file has no pictures. Choose a video."));

    Analyzer analyzer(kSampleFps);
    int count = 0;
    auto all = readFrames(
        ffmpegPath,
        common.split(QLatin1Char(' ')) +
            QStringList{QStringLiteral("-t"), QString::number(kMaxStudySeconds), QStringLiteral("-i"), path,
                        QStringLiteral("-an"), QStringLiteral("-sn"), QStringLiteral("-vf"),
                        QStringLiteral("fps=%1,scale=%2:-2:flags=area").arg(kSampleFps).arg(kStudyWidth),
                        QStringLiteral("-f"), QStringLiteral("image2pipe"), QStringLiteral("-vcodec"),
                        QStringLiteral("ppm"), QStringLiteral("-")},
        cancel, [&](const QImage& img) {
            analyzer.add(img);
            ++count;
            if (progress)
                progress(count / kSampleFps);
            return true;
        });
    if (!all.ok())
        return all;
    if (count == 0)
        return Status::failure(QObject::tr("The file has no pictures. Choose a video."));
    VideoStyle style = analyzer.finish(size);
    style.source = QFileInfo(path).fileName();
    return style;
}

// ---- Using the style -----------------------------------------------------

void styleCharacter(character::CharacterDesign& d, const VideoStyle& style, QRandomGenerator& random)
{
    if (style.isEmpty())
        return;
    if (style.skin.isValid())
        d.skin = jitter(style.skin, random, 0.06);
    if (style.hair.isValid())
        d.hairColor = jitter(style.hair, random, 0.04);

    QList<QColor> wear = style.characterColors;
    for (const QColor& c : style.palette) {
        if (wear.size() >= 4)
            break;
        if (c.valueF() > 0.12 && !isSkin(c) &&
            std::none_of(wear.begin(), wear.end(), [&](const QColor& w) { return distance(w, c) < 48; }))
            wear << c;
    }
    if (wear.isEmpty())
        return;
    const int top = int(random.bounded(quint32(std::min<qsizetype>(3, wear.size()))));
    d.topColor = wear.at(top);
    // Trousers: a different colour, the darker ones more often.
    QList<QColor> others;
    for (int i = 0; i < wear.size(); ++i) {
        if (i != top && distance(wear.at(i), d.topColor) > 40)
            others << wear.at(i);
    }
    std::sort(others.begin(), others.end(), [](const QColor& a, const QColor& b) { return luma(a) < luma(b); });
    if (!others.isEmpty())
        d.bottomColor = others.at(int(random.bounded(quint32(std::min<qsizetype>(2, others.size())))));
    else
        d.bottomColor = withLightness(d.topColor, d.topColor.lightnessF() * 0.45);
    d.shoeColor = withLightness(d.bottomColor, std::min(0.3, d.bottomColor.lightnessF() * 0.7));
    d.accessoryColor = wear.at(int(random.bounded(quint32(wear.size()))));
}

QColor harmonize(const QColor& color, const VideoStyle& style)
{
    if (!color.isValid() || style.isEmpty())
        return color;
    const int alpha = color.alpha();
    double h = color.hslHueF(), s = color.hslSaturationF(), l = color.lightnessF();
    // Saturation and brightness follow the video.
    const double satRatio = std::clamp(style.saturation / 0.25, 0.35, 1.4);
    s = clamp01(s * (1.0 + (satRatio - 1.0) * 0.7));
    const double lightRatio = std::clamp(style.brightness / 0.5, 0.6, 1.3);
    l = clamp01(l * (1.0 + (lightRatio - 1.0) * 0.3));
    // Hue moves part of the way to the nearest colourful palette hue, the
    // less the farther it is: a hue more than 60° away stays (an orange
    // table must not turn green because the video is blue).
    if (h >= 0 && s > 0.08) {
        double best = 1e9, target = h;
        for (const QColor& p : style.palette) {
            if (p.hslSaturationF() < 0.15 || p.hslHueF() < 0)
                continue;
            double d = std::abs(p.hslHueF() - h);
            d = std::min(d, 1.0 - d);
            if (d < best) {
                best = d;
                target = p.hslHueF();
            }
        }
        constexpr double kReach = 60.0 / 360.0;
        if (best < kReach) {
            double diff = target - h;
            if (diff > 0.5)
                diff -= 1.0;
            if (diff < -0.5)
                diff += 1.0;
            h = h + diff * 0.35 * (1.0 - best / kReach);
            if (h < 0)
                h += 1.0;
            if (h >= 1)
                h -= 1.0;
        }
    }
    QColor out = QColor::fromHslF(h < 0 ? -1.0f : float(h), float(s), float(l));
    out.setAlpha(alpha);
    return out;
}

void styleScene(scene::Scene& s, const VideoStyle& style)
{
    if (style.isEmpty())
        return;
    s.background = harmonize(s.background, style);
    for (scene::SceneObject& o : s.objects) {
        if (o.kind != scene::SceneObjectKind::Shape)
            continue;
        if (o.glow > 0)
            continue; // lamps, the sun and the moon keep their light
        o.fill = harmonize(o.fill, style);
        if (o.fill2.isValid())
            o.fill2 = harmonize(o.fill2, style);
    }
    // The light takes on the colour cast of the video.
    QColor cast;
    double r = 0, g = 0, b = 0, total = 0;
    for (const Shot& shot : style.shots) {
        r += shot.average.redF() * shot.seconds;
        g += shot.average.greenF() * shot.seconds;
        b += shot.average.blueF() * shot.seconds;
        total += shot.seconds;
    }
    if (total > 0)
        cast = withLightness(QColor::fromRgbF(float(r / total), float(g / total), float(b / total)), 0.6);
    if (cast.isValid() && cast.hslSaturationF() > 0.05) {
        if (s.lighting.tint.isValid()) {
            const QColor t = s.lighting.tint;
            s.lighting.tint = QColor::fromRgbF(float(t.redF() * 0.7 + cast.redF() * 0.3),
                                               float(t.greenF() * 0.7 + cast.greenF() * 0.3),
                                               float(t.blueF() * 0.7 + cast.blueF() * 0.3));
        } else {
            s.lighting.tint = cast;
            s.lighting.tintAmount = 0.12;
        }
    }
    s.lighting.brightness = std::clamp(s.lighting.brightness * (1.0 + (style.brightness - 0.5) * 0.3),
                                       scene::kMinBrightness, scene::kMaxBrightness);
}

void applyPace(story::Storyboard& board, const VideoStyle& style)
{
    if (!style.isEmpty())
        scalePace(board, style.paceFactor());
}

void scalePace(story::Storyboard& board, double f)
{
    if (!(f > 0) || std::abs(f - 1.0) < 1e-9)
        return;
    for (story::StoryScene& sc : board.scenes) {
        for (story::StoryBeat& b : sc.beats) {
            if (b.kind == story::BeatKind::Dialogue)
                continue; // a spoken line takes as long as it is said
            b.seconds = std::clamp(std::round(b.seconds * f * 4.0) / 4.0, story::kMinBeatSeconds, story::kMaxBeatSeconds);
        }
    }
}

QSize projectSizeFor(const VideoStyle& style)
{
    QSize s = style.videoSize;
    if (!s.isValid() || s.isEmpty())
        return {1920, 1080};
    // Keep the shape; at most 1920 on the long side, at least 360 on the short side.
    const double longSide = std::max(s.width(), s.height());
    const double shortSide = std::min(s.width(), s.height());
    double scale = 1.0;
    if (longSide > 1920)
        scale = 1920.0 / longSide;
    if (shortSide * scale < 360)
        scale = 360.0 / shortSide;
    const int w = std::max(16, int(std::lround(s.width() * scale / 2.0)) * 2);
    const int h = std::max(16, int(std::lround(s.height() * scale / 2.0)) * 2);
    return {w, h};
}

} // namespace cf::style
