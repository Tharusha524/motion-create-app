#include "core/draw/Drawing.h"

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
        if (isImageModel(f))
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
    for (const QString& sub : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
        addModels(root, QDir(root.filePath(sub)), models);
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

DrawJob::DrawJob(QString engine, DrawingModel model, DrawRequest request, QString outputFile, QObject* parent)
    : QObject(parent), m_engine(std::move(engine)), m_model(std::move(model)), m_request(std::move(request)),
      m_output(std::move(outputFile))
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
    m_process->start(m_engine, engineArguments(m_model, m_request, m_output));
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
