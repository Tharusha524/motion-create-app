#include "core/draw/Drawing.h"

#include "core/character/CharacterPictures.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QTimer>

#include <algorithm>
#include <cmath>

namespace cf::draw {

namespace {

constexpr qint64 kMinModelBytes = 50LL * 1024 * 1024;
constexpr int kMaxLines = 40;

QString licenceFromFolder(const QDir& dir)
{
    for (const QString& name : {QStringLiteral("LICENSE"), QStringLiteral("LICENSE.txt"),
                                QStringLiteral("LICENSE.md"), QStringLiteral("LICENCE")}) {
        QFile f(dir.filePath(name));
        if (!f.open(QIODevice::ReadOnly))
            continue;
        const QString head = QString::fromUtf8(f.read(4096));
        if (head.contains(QLatin1String("CreativeML Open RAIL-M")))
            return QStringLiteral("CreativeML OpenRAIL-M");
        if (head.contains(QLatin1String("Apache License")))
            return QStringLiteral("Apache-2.0");
        if (head.contains(QLatin1String("MIT License")) || head.startsWith(QLatin1String("MIT")))
            return QStringLiteral("MIT");
        return QStringLiteral("See the LICENSE file");
    }
    return {};
}

/// A file that holds an image model: big enough, and a GGUF file whose
/// header does not say it is a language model, or a safetensors/ckpt file.
bool isImageModel(const QFileInfo& f)
{
    if (f.size() < kMinModelBytes)
        return false;
    const QString suffix = f.suffix().toLower();
    if (suffix == QLatin1String("safetensors") || suffix == QLatin1String("ckpt"))
        return true;
    if (suffix != QLatin1String("gguf"))
        return false;
    QFile file(f.absoluteFilePath());
    if (!file.open(QIODevice::ReadOnly) || file.read(4) != "GGUF")
        return false;
    // Language models name their architecture early in the header
    // ("general.architecture" = llama, qwen…); image model files made by
    // stable-diffusion.cpp do not have that key.
    const QByteArray head = file.read(64 * 1024);
    return !head.contains("general.architecture");
}

void addModels(const QDir& root, const QDir& dir, QList<DrawingModel>& out)
{
    QJsonObject info;
    QFile json(dir.filePath(QStringLiteral("model.json")));
    if (json.size() < 1024 * 1024 && json.open(QIODevice::ReadOnly))
        info = QJsonDocument::fromJson(json.readAll()).object();
    const QFileInfoList files =
        dir.entryInfoList({QStringLiteral("*.gguf"), QStringLiteral("*.safetensors"), QStringLiteral("*.ckpt")},
                          QDir::Files, QDir::Name);
    QFileInfoList models;
    for (const QFileInfo& f : files) {
        if (isImageModel(f) && !f.fileName().contains(QLatin1String("esrgan"), Qt::CaseInsensitive))
            models << f;
    }
    for (const QFileInfo& f : models) {
        DrawingModel m;
        m.id = QStringLiteral("draw:") + root.relativeFilePath(f.absoluteFilePath());
        // A model.json only describes the folder's model when it is alone.
        const QJsonObject own = models.size() == 1 ? info : QJsonObject();
        m.name = own.value(QStringLiteral("name")).toString().left(80);
        if (m.name.isEmpty())
            m.name = f.completeBaseName();
        m.file = f.absoluteFilePath();
        m.licence = info.value(QStringLiteral("licence")).toString(info.value(QStringLiteral("license")).toString());
        if (m.licence.isEmpty())
            m.licence = licenceFromFolder(dir);
        if (m.licence.isEmpty())
            m.licence = QStringLiteral("Not stated — check before sharing");
        m.sizeBytes = f.size();
        const bool turbo = (m.name + f.fileName()).contains(QLatin1String("turbo"), Qt::CaseInsensitive) ||
                           (m.name + f.fileName()).contains(QLatin1String("lcm"), Qt::CaseInsensitive);
        m.steps = std::clamp(own.value(QStringLiteral("steps")).toInt(turbo ? 2 : 20), 1, 100);
        m.cfg = std::clamp(own.value(QStringLiteral("cfg")).toDouble(turbo ? 1.0 : 7.0), 1.0, 30.0);
        m.sampler = own.value(QStringLiteral("sampler")).toString().left(40);
        m.side = std::clamp(own.value(QStringLiteral("size")).toInt(512), 256, 1024);
        // A fast decoder turns the drawing into pixels in seconds instead of
        // most of a minute on a laptop.
        const QString named = own.value(QStringLiteral("taesd")).toString();
        const QStringList found =
            dir.entryList({QStringLiteral("taesd*.safetensors"), QStringLiteral("taesd*.gguf")}, QDir::Files,
                          QDir::Name);
        const QString decoder = !named.isEmpty() ? named : found.value(0);
        if (!decoder.isEmpty() && QFileInfo(dir.filePath(decoder)).isFile())
            m.decoder = QFileInfo(dir.filePath(decoder)).absoluteFilePath();
        out << m;
    }
}

int roundTo64(double v) { return std::clamp(int(std::lround(v / 64.0)) * 64, 256, 1024); }

QString lightWords(const QString& light)
{
    if (light == QLatin1String("morning"))
        return QStringLiteral("soft morning light");
    if (light == QLatin1String("evening"))
        return QStringLiteral("warm sunset light, orange sky");
    if (light == QLatin1String("night"))
        return QStringLiteral("night time, dark blue colours, soft lamp light");
    if (light == QLatin1String("indoor"))
        return QStringLiteral("soft indoor lighting");
    if (light == QLatin1String("day"))
        return QStringLiteral("bright daylight");
    return {};
}

bool indoorPlace(const QString& place)
{
    static const QSet<QString> indoor{
        QStringLiteral("office"),    QStringLiteral("kitchen"),     QStringLiteral("bedroom"),
        QStringLiteral("bathroom"),  QStringLiteral("classroom"),   QStringLiteral("hospital"),
        QStringLiteral("shop"),      QStringLiteral("store"),       QStringLiteral("cafe"),
        QStringLiteral("restaurant"), QStringLiteral("library"),    QStringLiteral("hall"),
        QStringLiteral("apartment"), QStringLiteral("room"),        QStringLiteral("living room"),
        QStringLiteral("factory"),   QStringLiteral("bakery"),      QStringLiteral("bank"),
        QStringLiteral("supermarket"), QStringLiteral("shopping mall"), QStringLiteral("studio"),
        QStringLiteral("gym"),       QStringLiteral("stage"),       QStringLiteral("temple"),
        QStringLiteral("church"),    QStringLiteral("palace"),      QStringLiteral("cave")};
    return indoor.contains(place);
}

bool vehicle(const QString& place)
{
    static const QSet<QString> v{QStringLiteral("taxi"), QStringLiteral("bus"),  QStringLiteral("train"),
                                 QStringLiteral("car"),  QStringLiteral("boat"), QStringLiteral("ship"),
                                 QStringLiteral("plane")};
    return v.contains(place);
}

/// The place part of the prompt.
QString placeWords(const QString& place, const QString& templateId)
{
    if (place == QLatin1String("home") || place == QLatin1String("house"))
        return QStringLiteral("cosy living room interior of a family home");
    if (vehicle(place))
        return QStringLiteral("inside a %1, seats and windows").arg(place);
    if (place == QLatin1String("space"))
        return QStringLiteral("outer space with planets and stars");
    if (!place.isEmpty())
        return indoorPlace(place) ? QStringLiteral("%1 interior").arg(place)
                                  : QStringLiteral("%1, wide outdoor view").arg(place);
    if (templateId == QLatin1String("park"))
        return QStringLiteral("park with trees, grass and a path, wide outdoor view");
    if (templateId == QLatin1String("night"))
        return QStringLiteral("quiet street with houses, wide outdoor view");
    if (templateId == QLatin1String("beach"))
        return QStringLiteral("sandy beach by the sea, wide outdoor view");
    return QStringLiteral("cosy living room interior");
}

} // namespace

QList<DrawingModel> findDrawingModels(const QString& dir)
{
    QList<DrawingModel> models;
    if (dir.isEmpty())
        return models;
    const QDir root(dir);
    if (!root.exists())
        return models;
    addModels(root, root, models);
    for (const QString& sub : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        if (sub.compare(QLatin1String("upscale"), Qt::CaseInsensitive) != 0) // upscalers are not drawing models
            addModels(root, QDir(root.filePath(sub)), models);
    }
    return models;
}

QString findDrawingEngine(const QString& dir)
{
    if (dir.isEmpty())
        return {};
    const QDir root(dir);
    if (!root.exists())
        return {};
    QList<QDir> places{root, QDir(root.filePath(QStringLiteral("engine")))};
    for (const QString& sub : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        if (sub != QLatin1String("engine"))
            places << QDir(root.filePath(sub));
    }
    for (const QDir& d : places) {
        for (const QString& name : {QStringLiteral("sd-cli.exe"), QStringLiteral("sd.exe"), QStringLiteral("sd-cli"),
                                    QStringLiteral("sd")}) {
            const QFileInfo f(d.filePath(name));
            if (f.isFile() && f.isExecutable())
                return f.absoluteFilePath();
        }
    }
    return {};
}

QSize drawingSize(const QSizeF& videoSize, int side)
{
    const double aspect = videoSize.isEmpty() ? 16.0 / 9.0 : videoSize.width() / videoSize.height();
    const double area = double(side) * side;
    const double w = std::sqrt(area * aspect);
    return {roundTo64(w), roundTo64(w / aspect)};
}

QStringList engineArguments(const DrawingModel& model, const DrawRequest& request, const QString& outputFile)
{
    const int steps = request.steps > 0 ? request.steps : model.steps;
    const double cfg = request.cfg > 0 ? request.cfg : model.cfg;
    QStringList args{QStringLiteral("--model"),  QDir::toNativeSeparators(model.file),
                     QStringLiteral("--prompt"), request.prompt,
                     QStringLiteral("--width"),  QString::number(request.size.width()),
                     QStringLiteral("--height"), QString::number(request.size.height()),
                     QStringLiteral("--steps"),  QString::number(steps),
                     QStringLiteral("--cfg-scale"), QString::number(cfg, 'g', 3),
                     QStringLiteral("--seed"),   QString::number(request.seed),
                     QStringLiteral("--output"), QDir::toNativeSeparators(outputFile)};
    // A negative prompt only works when the words are followed (cfg > 1).
    if (!request.negative.isEmpty() && cfg > 1.0)
        args << QStringLiteral("--negative-prompt") << request.negative;
    if (!model.sampler.isEmpty())
        args << QStringLiteral("--sampling-method") << model.sampler;
    if (!model.decoder.isEmpty())
        args << QStringLiteral("--taesd") << QDir::toNativeSeparators(model.decoder);
    return args;
}

std::pair<int, int> parseProgress(const QString& line)
{
    static const QRegularExpression re(QStringLiteral("(\\d+)/(\\d+)\\s*-\\s*[\\d.]+\\s*(?:s/it|it/s)"));
    const auto m = re.match(line);
    if (!m.hasMatch())
        return {0, 0};
    const int step = m.captured(1).toInt(), steps = m.captured(2).toInt();
    if (steps <= 0 || step < 0 || step > steps)
        return {0, 0};
    return {step, steps};
}

QString colourName(const QColor& colour)
{
    const double l = colour.lightnessF(), s = colour.hslSaturationF();
    const double h = colour.hslHueF() * 360.0;
    // Near-white and near-black colours have a high HSL saturation from
    // very little colour; how far the channels differ tells better.
    const int chroma = std::max({colour.red(), colour.green(), colour.blue()}) -
                       std::min({colour.red(), colour.green(), colour.blue()});
    if (chroma < 24 || colour.hslHueF() < 0) {
        if (l > 0.85)
            return QStringLiteral("white");
        if (l < 0.15)
            return QStringLiteral("black");
        return l > 0.6 ? QStringLiteral("light grey") : l < 0.35 ? QStringLiteral("dark grey") : QStringLiteral("grey");
    }
    QString hue;
    if (h < 15 || h >= 345)
        hue = QStringLiteral("red");
    else if (h < 40)
        hue = (l < 0.45 || s < 0.45) ? QStringLiteral("brown") : QStringLiteral("orange");
    else if (h < 65)
        hue = (s < 0.45 && l > 0.6) ? QStringLiteral("beige") : QStringLiteral("yellow");
    else if (h < 160)
        hue = QStringLiteral("green");
    else if (h < 195)
        hue = QStringLiteral("teal");
    else if (h < 255)
        hue = QStringLiteral("blue");
    else if (h < 290)
        hue = QStringLiteral("purple");
    else
        hue = QStringLiteral("pink");
    if (hue == QLatin1String("brown") || hue == QLatin1String("beige"))
        return hue;
    if (l < 0.3)
        return QStringLiteral("dark ") + hue;
    if (l > 0.75)
        return QStringLiteral("light ") + hue;
    return hue;
}

DrawRequest backgroundRequest(const QString& place, const QString& templateId, const QString& light,
                              const style::VideoStyle& style, const QSizeF& videoSize, int side)
{
    QStringList words{placeWords(place, templateId),
                      QStringLiteral("empty background for a 2D cartoon"),
                      QStringLiteral("flat colours, simple clean shapes, clear outlines, children's cartoon style")};
    if (const QString l = lightWords(light); !l.isEmpty())
        words << l;
    if (!style.isEmpty()) {
        if (style.saturation < 0.15)
            words << QStringLiteral("muted soft colours");
        else if (style.saturation > 0.35)
            words << QStringLiteral("bright vivid colours");
        else
            words << QStringLiteral("soft pastel colours");
        if (style.brightness > 0.62)
            words << QStringLiteral("light and airy");
        else if (style.brightness < 0.35)
            words << QStringLiteral("dark and moody");
        QStringList names;
        for (const QColor& c : style.palette) {
            const QString n = colourName(c);
            if (!names.contains(n))
                names << n;
            if (names.size() == 3)
                break;
        }
        if (!names.isEmpty())
            words << QStringLiteral("colour palette of %1").arg(names.join(QStringLiteral(", ")));
    }
    DrawRequest r;
    r.prompt = words.join(QStringLiteral(", "));
    r.negative = QStringLiteral("people, person, character, animal, face, text, letters, logo, watermark, signature, "
                                "photo, realistic, blurry, dark, messy");
    r.size = drawingSize(videoSize, side);
    const QByteArray hash =
        QCryptographicHash::hash((place + QLatin1Char('|') + templateId).toUtf8(), QCryptographicHash::Md5);
    r.seed = (quint32(quint8(hash[0])) << 24 | quint32(quint8(hash[1])) << 16 | quint32(quint8(hash[2])) << 8 |
              quint32(quint8(hash[3]))) &
             0x7fffffff;
    return r;
}

namespace {

QStringList styleWords(const style::VideoStyle& style)
{
    QStringList words;
    if (style.isEmpty())
        return words;
    if (style.saturation < 0.15)
        words << QStringLiteral("muted soft colours");
    else if (style.saturation > 0.35)
        words << QStringLiteral("bright vivid colours");
    else
        words << QStringLiteral("soft pastel colours");
    return words;
}

quint32 seedFor(const QString& text)
{
    const QByteArray hash = QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Md5);
    return (quint32(quint8(hash[0])) << 24 | quint32(quint8(hash[1])) << 16 | quint32(quint8(hash[2])) << 8 |
            quint32(quint8(hash[3]))) &
           0x7fffffff;
}

} // namespace

DrawRequest thingRequest(const QString& thing, const style::VideoStyle& style, int side)
{
    const QString name = thing.simplified().toLower();
    QStringList words{QStringLiteral("a single %1").arg(name),
                      QStringLiteral("one object alone in the middle, whole object in view"),
                      QStringLiteral("2D cartoon prop, flat colours, simple clean shapes, clear dark outlines"),
                      QStringLiteral("isolated on a plain pure white background")};
    words << styleWords(style);
    DrawRequest r;
    r.prompt = words.join(QStringLiteral(", "));
    r.negative = QStringLiteral("people, person, hand, hands, character, face, animal, scenery, room, table, floor, "
                                "shadow, several objects, text, letters, logo, watermark, frame, border, photo, "
                                "realistic, blurry, cropped");
    const int s = std::clamp((side + 32) / 64 * 64, 256, 1024);
    r.size = QSize(s, s);
    r.seed = seedFor(QStringLiteral("thing|") + name);
    return r;
}

QImage thingPicture(const QImage& drawn)
{
    if (drawn.isNull())
        return {};
    const QImage img = drawn.convertToFormat(QImage::Format_ARGB32);
    const int w = img.width(), h = img.height();
    if (w < 8 || h < 8)
        return {};

    // Decisions are made on a blurred copy, so the paper-like speckles
    // models put in a "white" background do not stop the cut.
    const QImage soft = img.scaled(std::max(1, w / 3), std::max(1, h / 3), Qt::IgnoreAspectRatio,
                                   Qt::SmoothTransformation)
                            .scaled(w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    std::vector<int> rs, gs, bs;
    auto addEdge = [&](int x, int y) {
        const QRgb px = soft.pixel(x, y);
        rs.push_back(qRed(px));
        gs.push_back(qGreen(px));
        bs.push_back(qBlue(px));
    };
    for (int x = 0; x < w; ++x) {
        addEdge(x, 0);
        addEdge(x, h - 1);
    }
    for (int y = 0; y < h; ++y) {
        addEdge(0, y);
        addEdge(w - 1, y);
    }
    auto middle = [](std::vector<int>& v) {
        std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
        return v[v.size() / 2];
    };
    const int br = middle(rs), bg = middle(gs), bb = middle(bs);
    constexpr int kTolerance = 40;
    auto isBackground = [&](int x, int y) {
        const QRgb px = soft.pixel(x, y);
        const QRgb raw = img.pixel(x, y);
        auto far = [&](QRgb c) {
            return std::max({std::abs(qRed(c) - br), std::abs(qGreen(c) - bg), std::abs(qBlue(c) - bb)});
        };
        // Outlines are dark and thin: the blurred copy loses them, the
        // picture keeps them.
        return far(px) <= kTolerance && far(raw) <= kTolerance * 3;
    };

    // Follow the background inward from the edges.
    std::vector<quint8> removed(size_t(w) * h, 0);
    std::vector<int> stack;
    auto push = [&](int x, int y) {
        const size_t i = size_t(y) * w + x;
        if (removed[i] || !isBackground(x, y))
            return;
        removed[i] = 1;
        stack.push_back(int(i));
    };
    for (int x = 0; x < w; ++x) {
        push(x, 0);
        push(x, h - 1);
    }
    for (int y = 0; y < h; ++y) {
        push(0, y);
        push(w - 1, y);
    }
    while (!stack.empty()) {
        const int i = stack.back();
        stack.pop_back();
        const int x = i % w, y = i / w;
        if (x > 0)
            push(x - 1, y);
        if (x + 1 < w)
            push(x + 1, y);
        if (y > 0)
            push(x, y - 1);
        if (y + 1 < h)
            push(x, y + 1);
    }

    // Keep the biggest piece that is left: the thing. Dark corners and
    // crumbs are other, smaller pieces.
    std::vector<int> label(size_t(w) * h, -1);
    int best = -1;
    qint64 bestSize = 0;
    QRect bestBox;
    int pieces = 0;
    for (int start = 0; start < w * h; ++start) {
        if (removed[size_t(start)] || label[size_t(start)] >= 0)
            continue;
        const int id = pieces++;
        qint64 size = 0;
        int left = w, top = h, right = -1, bottom = -1;
        stack.assign(1, start);
        label[size_t(start)] = id;
        while (!stack.empty()) {
            const int i = stack.back();
            stack.pop_back();
            const int x = i % w, y = i / w;
            ++size;
            left = std::min(left, x);
            right = std::max(right, x);
            top = std::min(top, y);
            bottom = std::max(bottom, y);
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const int nx = x + dx, ny = y + dy;
                    if ((dx || dy) && nx >= 0 && ny >= 0 && nx < w && ny < h) {
                        const size_t n = size_t(ny) * w + nx;
                        if (!removed[n] && label[n] < 0) {
                            label[n] = id;
                            stack.push_back(int(n));
                        }
                    }
                }
            }
        }
        if (size > bestSize) {
            bestSize = size;
            best = id;
            bestBox = QRect(QPoint(left, top), QPoint(right, bottom));
        }
    }
    // Nothing (only background), crumbs, or a whole scene from edge to edge.
    if (best < 0 || bestSize < qint64(w) * h / 100 ||
        (bestBox.left() == 0 && bestBox.top() == 0 && bestBox.right() == w - 1 && bestBox.bottom() == h - 1))
        return {};

    QImage out = img;
    for (int y = 0; y < h; ++y) {
        auto* line = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < w; ++x) {
            if (label[size_t(y) * w + x] != best)
                line[x] = qRgba(0, 0, 0, 0);
        }
    }
    return character::cropToContent(out);
}

QImage fitToStyle(const QImage& image, const style::VideoStyle& style)
{
    if (image.isNull() || style.isEmpty())
        return image;
    QImage out = image.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < out.height(); ++y) {
        auto* line = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < out.width(); ++x)
            line[x] = style::harmonize(QColor::fromRgba(line[x]), style).rgba();
    }
    return out;
}

// --------------------------------------------------------------------------

namespace {

bool isUpscalerFile(const QFileInfo& f)
{
    const QString s = f.suffix().toLower();
    return f.isFile() && f.size() > 1024 * 1024 &&
           (s == QLatin1String("pth") || s == QLatin1String("safetensors") || s == QLatin1String("gguf"));
}

/// Sharpens a little: the picture plus some of its difference from a
/// blurred copy (an unsharp mask), on colour only.
QImage sharpen(const QImage& image, double amount)
{
    const QImage src = image.convertToFormat(QImage::Format_ARGB32);
    QImage out = src;
    const int w = src.width(), h = src.height();
    for (int y = 0; y < h; ++y) {
        const auto* line = reinterpret_cast<const QRgb*>(src.constScanLine(y));
        auto* dst = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < w; ++x) {
            int sum[3] = {0, 0, 0}, n = 0;
            for (int dy = -1; dy <= 1; ++dy) {
                const int yy = std::clamp(y + dy, 0, h - 1);
                const auto* l2 = reinterpret_cast<const QRgb*>(src.constScanLine(yy));
                for (int dx = -1; dx <= 1; ++dx) {
                    const QRgb p = l2[std::clamp(x + dx, 0, w - 1)];
                    sum[0] += qRed(p);
                    sum[1] += qGreen(p);
                    sum[2] += qBlue(p);
                    ++n;
                }
            }
            const QRgb p = line[x];
            auto px = [&](int v, int s) { return std::clamp(int(std::lround(v + amount * (v - double(s) / n))), 0, 255); };
            dst[x] = qRgba(px(qRed(p), sum[0]), px(qGreen(p), sum[1]), px(qBlue(p), sum[2]), qAlpha(p));
        }
    }
    return out;
}

QSize sharpSize(const QSize& original)
{
    QSize s = original * kUpscaleFactor;
    if (s.height() > kMaxSharpHeight)
        s = s.scaled(QSize(s.width(), kMaxSharpHeight), Qt::KeepAspectRatio);
    return s.expandedTo(QSize(1, 1));
}

} // namespace

QString findUpscaler(const QString& dir)
{
    if (dir.isEmpty() || !QDir(dir).exists())
        return {};
    const QDir root(dir);
    const QStringList patterns{QStringLiteral("*.pth"), QStringLiteral("*.safetensors"), QStringLiteral("*.gguf")};
    const QDir upscale(root.filePath(QStringLiteral("upscale")));
    for (const QFileInfo& f : upscale.entryInfoList(patterns, QDir::Files, QDir::Name)) {
        if (isUpscalerFile(f))
            return f.absoluteFilePath();
    }
    QList<QDir> places{root};
    for (const QString& sub : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
        places << QDir(root.filePath(sub));
    for (const QDir& d : places) {
        for (const QFileInfo& f : d.entryInfoList(patterns, QDir::Files, QDir::Name)) {
            if (isUpscalerFile(f) && f.fileName().contains(QLatin1String("esrgan"), Qt::CaseInsensitive))
                return f.absoluteFilePath();
        }
    }
    return {};
}

QStringList upscaleArguments(const QString& upscaler, const QString& inputFile, const QString& outputFile)
{
    return {QStringLiteral("--mode"),       QStringLiteral("upscale"), QStringLiteral("--upscale-model"),
            QDir::toNativeSeparators(upscaler), QStringLiteral("--init-img"), QDir::toNativeSeparators(inputFile),
            QStringLiteral("--output"),     QDir::toNativeSeparators(outputFile)};
}

bool worthUpscaling(const QImage& image) { return !image.isNull() && image.height() < kSharpEnough; }

QImage upscaleInput(const QImage& image)
{
    if (image.isNull())
        return image;
    if (!image.hasAlphaChannel())
        return image.convertToFormat(QImage::Format_RGB888);
    // The picture's edge colours are spread a few pixels into the
    // see-through parts, so the upscaler does not mix white into the edge
    // (a light rim on dark backgrounds); further out it is white.
    const QImage src = image.convertToFormat(QImage::Format_ARGB32);
    const int w = src.width(), h = src.height();
    QImage out(src.size(), QImage::Format_RGB32);
    QList<bool> known(qsizetype(w) * h);
    for (int y = 0; y < h; ++y) {
        const auto* s = reinterpret_cast<const QRgb*>(src.constScanLine(y));
        auto* d = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < w; ++x) {
            known[qsizetype(y) * w + x] = qAlpha(s[x]) >= 128;
            d[x] = qRgb(qRed(s[x]), qGreen(s[x]), qBlue(s[x]));
        }
    }
    constexpr int kSpread = 6;
    for (int pass = 0; pass < kSpread; ++pass) {
        QList<bool> next = known;
        const QImage before = out;
        for (int y = 0; y < h; ++y) {
            auto* d = reinterpret_cast<QRgb*>(out.scanLine(y));
            for (int x = 0; x < w; ++x) {
                if (known[qsizetype(y) * w + x])
                    continue;
                int r = 0, g = 0, b = 0, n = 0;
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int xx = x + dx, yy = y + dy;
                        if (xx < 0 || yy < 0 || xx >= w || yy >= h || !known[qsizetype(yy) * w + xx])
                            continue;
                        const QRgb p = reinterpret_cast<const QRgb*>(before.constScanLine(yy))[xx];
                        r += qRed(p);
                        g += qGreen(p);
                        b += qBlue(p);
                        ++n;
                    }
                }
                if (n > 0) {
                    d[x] = qRgb(r / n, g / n, b / n);
                    next[qsizetype(y) * w + x] = true;
                }
            }
        }
        known = next;
    }
    for (int y = 0; y < h; ++y) {
        auto* d = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < w; ++x) {
            if (!known[qsizetype(y) * w + x])
                d[x] = qRgb(255, 255, 255);
        }
    }
    return out.convertToFormat(QImage::Format_RGB888);
}

QImage withAlphaOf(const QImage& upscaled, const QImage& original)
{
    if (upscaled.isNull() || original.isNull())
        return upscaled;
    const QSize size = sharpSize(original.size());
    QImage colour = upscaled.convertToFormat(QImage::Format_ARGB32);
    if (colour.size() != size)
        colour = colour.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    if (!original.hasAlphaChannel())
        return colour;
    const QImage alpha = original.convertToFormat(QImage::Format_ARGB32)
                             .scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    for (int y = 0; y < size.height(); ++y) {
        auto* c = reinterpret_cast<QRgb*>(colour.scanLine(y));
        const auto* a = reinterpret_cast<const QRgb*>(alpha.constScanLine(y));
        for (int x = 0; x < size.width(); ++x) {
            // A firmer edge than plain scaling gives: the soft band of a 4×
            // stretch is narrowed around half see-through.
            const double t = std::clamp((qAlpha(a[x]) / 255.0 - 0.55) * 1.8 + 0.5, 0.0, 1.0);
            c[x] = qRgba(qRed(c[x]), qGreen(c[x]), qBlue(c[x]), int(std::lround(t * 255)));
        }
    }
    return colour;
}

QImage simpleUpscale(const QImage& image)
{
    if (image.isNull())
        return image;
    const QSize target = sharpSize(image.size());
    // Separate colour (on white) and see-through parts, so the edges do not
    // turn dark when stretched.
    QImage colour = upscaleInput(image).convertToFormat(QImage::Format_ARGB32);
    while (colour.height() * 2 <= target.height())
        colour = sharpen(colour.scaled(colour.size() * 2, Qt::IgnoreAspectRatio, Qt::SmoothTransformation), 0.35);
    colour = colour.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    return withAlphaOf(colour, image);
}

DrawJob::DrawJob(QString engine, DrawingModel model, DrawRequest request, QString outputFile, QObject* parent)
    : QObject(parent), m_engine(std::move(engine)), m_output(std::move(outputFile))
{
    m_arguments = engineArguments(model, request, m_output);
}

DrawJob::DrawJob(QString engine, QStringList arguments, QString outputFile, QObject* parent)
    : QObject(parent), m_engine(std::move(engine)), m_arguments(std::move(arguments)), m_output(std::move(outputFile))
{
}

DrawJob::~DrawJob()
{
    if (m_process) {
        m_process->disconnect(this);
        m_process->kill();
        m_process->waitForFinished(5000);
    }
}

bool DrawJob::isRunning() const { return m_process && m_process->state() != QProcess::NotRunning; }

void DrawJob::start()
{
    if (m_process)
        return;
    QFile::remove(m_output);
    QDir().mkpath(QFileInfo(m_output).absolutePath());
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &DrawJob::readOutput);
    connect(m_process, &QProcess::finished, this, &DrawJob::done);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            done(-1, QProcess::CrashExit);
    });
    m_timeout = new QTimer(this);
    m_timeout->setSingleShot(true);
    connect(m_timeout, &QTimer::timeout, this, [this] {
        m_timedOut = true;
        if (isRunning())
            m_process->kill();
    });
    m_timeout->start(kTimeoutMinutes * 60 * 1000);
    m_process->setWorkingDirectory(QFileInfo(m_engine).absolutePath());
    m_process->start(m_engine, m_arguments);
}

void DrawJob::cancel()
{
    if (!isRunning())
        return;
    m_cancelled = true;
    m_process->kill();
}

void DrawJob::readOutput()
{
    m_buffer += m_process->readAllStandardOutput();
    // The progress bar is redrawn with "\r", other lines end with "\n".
    for (;;) {
        const qsizetype n = m_buffer.indexOf('\n'), r = m_buffer.indexOf('\r');
        const qsizetype end = (n < 0) ? r : (r < 0) ? n : std::min(n, r);
        if (end < 0)
            break;
        const QString line = QString::fromUtf8(m_buffer.left(end)).trimmed();
        m_buffer.remove(0, end + 1);
        if (line.isEmpty())
            continue;
        const auto [step, steps] = parseProgress(line);
        if (steps > 0) {
            emit progress(step, steps);
            continue;
        }
        m_lines << line.left(300);
        if (m_lines.size() > kMaxLines)
            m_lines.removeFirst();
    }
}

void DrawJob::done(int exitCode, QProcess::ExitStatus status)
{
    if (m_finished)
        return;
    m_finished = true;
    if (m_timeout)
        m_timeout->stop();
    if (m_process->bytesAvailable() > 0)
        readOutput();
    if (!m_buffer.trimmed().isEmpty())
        m_lines << QString::fromUtf8(m_buffer).trimmed().left(300);
    if (m_cancelled) {
        emit finished(Status::failure(tr("Stopped.")));
        return;
    }
    if (m_timedOut) {
        emit finished(Status::failure(tr("Drawing took longer than %1 minutes and was stopped.").arg(kTimeoutMinutes)));
        return;
    }
    if (exitCode == -1 && status == QProcess::CrashExit && m_process->error() == QProcess::FailedToStart) {
        emit finished(Status::failure(tr("The drawing program could not be started.")));
        return;
    }
    if (status == QProcess::CrashExit) {
        emit finished(Status::failure(tr("The drawing program stopped unexpectedly. The model may be damaged or need "
                                         "more memory than is free.")));
        return;
    }
    QString problem;
    for (auto it = m_lines.crbegin(); it != m_lines.crend() && problem.isEmpty(); ++it) {
        if (it->contains(QLatin1String("error"), Qt::CaseInsensitive) ||
            it->contains(QLatin1String("failed"), Qt::CaseInsensitive))
            problem = *it;
    }
    if (exitCode != 0) {
        emit finished(Status::failure(problem.isEmpty() ? tr("The drawing program failed (code %1).").arg(exitCode)
                                                        : tr("The drawing program failed: %1").arg(problem)));
        return;
    }
    if (QImage(m_output).isNull()) {
        emit finished(Status::failure(problem.isEmpty() ? tr("The drawing program made no picture.")
                                                        : tr("The drawing program made no picture: %1").arg(problem)));
        return;
    }
    emit finished(Status::success());
}

} // namespace cf::draw
