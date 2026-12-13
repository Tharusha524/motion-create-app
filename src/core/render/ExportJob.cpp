#include "core/render/ExportJob.h"

#include "core/Version.h"
#include "core/audio/AudioMixer.h"
#include "core/render/Ffmpeg.h"
#include "core/scene/SceneAnimation.h"
#include "core/scene/SceneRenderer.h"
#include "core/util/FileUtils.h"

#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QPainter>
#include <QProcess>
#include <QThread>

#include <cmath>

namespace cf::render {

// --------------------------------------------------------------------------
// Formats and settings
// --------------------------------------------------------------------------

QString toString(ExportFormat format)
{
    switch (format) {
    case ExportFormat::Mp4: return QStringLiteral("mp4");
    case ExportFormat::Gif: return QStringLiteral("gif");
    case ExportFormat::PngSequence: return QStringLiteral("png");
    case ExportFormat::Wav: return QStringLiteral("wav");
    case ExportFormat::WebM: return QStringLiteral("webm");
    case ExportFormat::ProRes: return QStringLiteral("prores");
    }
    return {};
}

QString displayName(ExportFormat format)
{
    switch (format) {
    case ExportFormat::Mp4: return QStringLiteral("MP4 video (H.264)");
    case ExportFormat::Gif: return QStringLiteral("Animated GIF");
    case ExportFormat::PngSequence: return QStringLiteral("PNG image sequence");
    case ExportFormat::Wav: return QStringLiteral("WAV sound only");
    case ExportFormat::WebM: return QStringLiteral("WebM video (VP9)");
    case ExportFormat::ProRes: return QStringLiteral("MOV for video editors (ProRes)");
    }
    return {};
}

std::optional<ExportFormat> exportFormatFromString(const QString& id)
{
    for (ExportFormat f : exportFormats()) {
        if (toString(f) == id)
            return f;
    }
    return std::nullopt;
}

QString fileExtension(ExportFormat format)
{
    switch (format) {
    case ExportFormat::Mp4: return QStringLiteral("mp4");
    case ExportFormat::Gif: return QStringLiteral("gif");
    case ExportFormat::Wav: return QStringLiteral("wav");
    case ExportFormat::PngSequence: return {};
    case ExportFormat::WebM: return QStringLiteral("webm");
    case ExportFormat::ProRes: return QStringLiteral("mov");
    }
    return {};
}

bool needsFfmpeg(ExportFormat format)
{
    return format != ExportFormat::PngSequence && format != ExportFormat::Wav;
}

bool supportsTransparency(ExportFormat format)
{
    return format == ExportFormat::WebM || format == ExportFormat::ProRes || format == ExportFormat::PngSequence;
}

bool carriesSound(ExportFormat format)
{
    return format == ExportFormat::Mp4 || format == ExportFormat::WebM || format == ExportFormat::ProRes;
}

QString requiredEncoder(ExportFormat format)
{
    switch (format) {
    case ExportFormat::WebM: return QStringLiteral("libvpx-vp9");
    case ExportFormat::ProRes: return QStringLiteral("prores_ks");
    case ExportFormat::Gif: return QStringLiteral("gif");
    default: return {};
    }
}

QList<ExportFormat> exportFormats()
{
    return {ExportFormat::Mp4,         ExportFormat::WebM, ExportFormat::ProRes, ExportFormat::Gif,
            ExportFormat::PngSequence, ExportFormat::Wav};
}

QList<ExportPreset> exportPresets()
{
    return {
        {QStringLiteral("720p24"), QStringLiteral("720p, 24 fps"), {1280, 720}, 24},
        {QStringLiteral("1080p24"), QStringLiteral("1080p, 24 fps"), {1920, 1080}, 24},
        {QStringLiteral("1080p30"), QStringLiteral("1080p, 30 fps"), {1920, 1080}, 30},
        {QStringLiteral("gif"), QStringLiteral("GIF, 480p, 12 fps"), {854, 480}, 12},
    };
}

Status validateExportSettings(const ExportSettings& s)
{
    if (s.size.width() < 16 || s.size.height() < 16 || s.size.width() > 8192 || s.size.height() > 8192)
        return Status::failure(QStringLiteral("The size must be between 16 and 8192 pixels."));
    if ((s.format == ExportFormat::Mp4 || s.format == ExportFormat::WebM || s.format == ExportFormat::ProRes) &&
        (s.size.width() % 2 || s.size.height() % 2))
        return Status::failure(QStringLiteral("%1 needs an even width and height.").arg(displayName(s.format)));
    if (s.transparent && !supportsTransparency(s.format))
        return Status::failure(QStringLiteral("%1 cannot have a see-through background: choose WebM, ProRes or "
                                              "PNG images.")
                                   .arg(displayName(s.format)));
    if (s.fps < 1 || s.fps > 120)
        return Status::failure(QStringLiteral("The frame rate must be 1–120."));
    if (s.outputPath.trimmed().isEmpty())
        return Status::failure(QStringLiteral("Choose where to save the export."));
    if (s.format == ExportFormat::PngSequence) {
        const QDir dir(s.outputPath);
        if (dir.exists() && !dir.isEmpty())
            return Status::failure(QStringLiteral("The folder for the PNG images must be new or empty."));
    }
    return Status::success();
}

qint64 videoBitrate(const QSize& size, int fps, int quality)
{
    // About 0.1 bits per pixel per frame at "normal" (8 Mbit/s at 1080p24).
    static const double bitsPerPixel[] = {0.05, 0.16, 0.30};
    const double bpp = bitsPerPixel[std::clamp(quality, 0, 2)];
    const double bits = double(size.width()) * size.height() * std::max(1, fps) * bpp;
    return std::clamp<qint64>(qint64(bits), 500'000, 80'000'000);
}

// --------------------------------------------------------------------------
// Film timing and frames
// --------------------------------------------------------------------------

FilmTiming filmTiming(const QList<scene::Scene>& scenes, double projectFps)
{
    FilmTiming t;
    const double fps = std::max(1.0, projectFps);
    for (const scene::Scene& s : scenes) {
        t.sceneStart << t.totalSeconds;
        t.totalSeconds += std::max(1, s.animation.durationFrames) / fps;
    }
    return t;
}

int FilmTiming::frameCount(int fps) const
{
    if (totalSeconds <= 0)
        return 0;
    return std::max(1, int(std::ceil(totalSeconds * fps - 1e-6)));
}

std::pair<int, double> FilmTiming::sceneAt(double seconds, const QList<scene::Scene>& scenes, double projectFps) const
{
    int k = 0;
    while (k + 1 < sceneStart.size() && sceneStart.at(k + 1) <= seconds + 1e-9)
        ++k;
    if (k >= scenes.size())
        return {-1, 0.0};
    double local = (seconds - sceneStart.value(k)) * projectFps;
    if (std::abs(local - std::round(local)) < 1e-6)
        local = std::round(local);
    const int last = std::max(0, scenes.at(k).animation.durationFrames - 1);
    return {k, std::clamp(local, 0.0, double(last))};
}

namespace {
QImage renderPicture(const ExportInput& input, const FilmTiming& timing, int frameIndex, int fps, const QSize& size);
}

QString subtitlePath(const ExportSettings& settings)
{
    const QString out = QDir::cleanPath(settings.outputPath);
    if (settings.format == ExportFormat::PngSequence)
        return QDir(out).filePath(QFileInfo(out).fileName() + QStringLiteral(".srt"));
    const QFileInfo info(out);
    return info.dir().filePath(info.completeBaseName() + QStringLiteral(".srt"));
}

QImage renderFilmFrame(const ExportInput& input, const FilmTiming& timing, int frameIndex, int fps, const QSize& size,
                       const QList<SubtitleCue>* subtitles)
{
    QImage frame = renderPicture(input, timing, frameIndex, fps, size);
    if (subtitles && !subtitles->isEmpty()) {
        const QString text = subtitleAt(*subtitles, qint64(std::llround(frameIndex * 1000.0 / std::max(1, fps))));
        if (!text.isEmpty()) {
            if (frame.format() != QImage::Format_ARGB32_Premultiplied && frame.format() != QImage::Format_RGB32)
                frame = frame.convertToFormat(QImage::Format_ARGB32_Premultiplied);
            QPainter p(&frame);
            drawSubtitle(p, frame.rect(), text);
        }
    }
    return frame;
}

namespace {
QImage renderPicture(const ExportInput& input, const FilmTiming& timing, int frameIndex, int fps, const QSize& size)
{
    const auto [k, local] = timing.sceneAt(double(frameIndex) / std::max(1, fps), input.scenes, input.projectFps);
    QImage frame(size, QImage::Format_ARGB32_Premultiplied);
    frame.fill(input.transparent ? QColor(Qt::transparent) : QColor(Qt::black));
    if (k < 0)
        return frame;

    scene::SceneContext ctx;
    ctx.videoSize = input.videoSize;
    ctx.characters = [&input](const QString& id) -> const character::Character* {
        auto it = input.characters.constFind(id);
        return it == input.characters.constEnd() ? nullptr : &it.value();
    };
    ctx.images = [&input](const QString& id) { return input.images.value(id); };
    ctx.models = [&input](const QString& id) { return input.models.value(id); };
    ctx.fps = input.projectFps;

    // Keep the camera's aspect ratio: letterbox (or pillarbox) if needed.
    const QSizeF video = input.videoSize;
    QSize inner = size;
    if (video.width() > 0 && video.height() > 0) {
        const double scale = std::min(size.width() / video.width(), size.height() / video.height());
        inner = QSize(std::max(1, int(std::lround(video.width() * scale))),
                      std::max(1, int(std::lround(video.height() * scale))));
        if (std::abs(inner.width() - size.width()) <= 1 && std::abs(inner.height() - size.height()) <= 1)
            inner = size;
    }
    auto draw = [&](int index, double at) {
        ctx.time = at / std::max(1.0, input.projectFps);
        return scene::renderCameraFrame(scene::sceneToDraw(input.scenes.at(index), at), ctx, inner,
                                        input.transparent);
    };
    QImage image = draw(k, local);
    // The start of a scene: mixed with the end of the one before (TD-047).
    const scene::Transition& tr = input.scenes.at(k).transitionIn;
    const double into = local / std::max(1.0, input.projectFps);
    if (!tr.isCut() && into < tr.seconds) {
        QImage before(inner, QImage::Format_ARGB32_Premultiplied);
        before.fill(input.transparent ? QColor(Qt::transparent) : QColor(Qt::black));
        if (k > 0)
            before = draw(k - 1, double(std::max(0, input.scenes.at(k - 1).animation.durationFrames - 1)));
        // See-through: a fade through black would darken the characters;
        // they fade in and out of nothing instead.
        const scene::TransitionKind kind =
            input.transparent && tr.kind == scene::TransitionKind::Fade ? scene::TransitionKind::Dissolve : tr.kind;
        image = scene::blendTransition(before, image, kind, into / tr.seconds);
    }
    if (inner == size)
        return image;
    QPainter p(&frame);
    p.drawImage(QPoint((size.width() - inner.width()) / 2, (size.height() - inner.height()) / 2), image);
    return frame;
}
} // namespace

Status writeFilmAudio(const ExportInput& input, const FilmTiming& timing, const QString& wavPath,
                      const std::atomic_bool* cancel, const std::function<void(double)>& progress)
{
    using namespace audio;
    const qint64 total = qint64(std::llround(timing.totalSeconds * kSampleRate));
    WavWriter writer(wavPath);
    if (auto st = writer.open(); !st.ok())
        return st;
    const BufferLookup lookup = [&input](const QString& id) { return input.sounds.value(id); };
    constexpr qint64 kChunk = kSampleRate; // one second
    std::vector<float> buffer(size_t(kChunk) * kChannels);
    for (qint64 start = 0; start < total; start += kChunk) {
        if (cancel && *cancel)
            return Status::failure(QStringLiteral("Cancelled."));
        const qint64 n = std::min(kChunk, total - start);
        std::fill(buffer.begin(), buffer.end(), 0.0f);
        for (int k = 0; k < input.scenes.size(); ++k) {
            const scene::Scene& s = input.scenes.at(k);
            if (s.audio.isEmpty())
                continue;
            const qint64 sceneFrom = qint64(std::llround(timing.sceneStart.at(k) * kSampleRate));
            const qint64 sceneTo =
                qint64(std::llround((timing.sceneStart.at(k) + s.animation.durationFrames / input.projectFps) *
                                    kSampleRate));
            const qint64 from = std::max(start, sceneFrom);
            const qint64 to = std::min(start + n, sceneTo);
            if (from < to)
                mixScene(s.audio, input.projectFps, lookup, from - sceneFrom,
                         buffer.data() + (from - start) * kChannels, to - from);
        }
        limit(buffer.data(), n * kChannels);
        if (auto st = writer.write(buffer.data(), n); !st.ok())
            return st;
        if (progress)
            progress(double(start + n) / double(std::max<qint64>(1, total)));
    }
    return writer.finish();
}

// --------------------------------------------------------------------------
// Log
// --------------------------------------------------------------------------

class ExportLog {
public:
    explicit ExportLog(const QString& path)
        : m_file(path)
    {
        if (!path.isEmpty()) {
            QDir().mkpath(QFileInfo(path).absolutePath());
            m_open = m_file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate);
        }
    }
    void line(const QString& text)
    {
        if (!m_open)
            return;
        m_file.write(QStringLiteral("[%1] %2\n")
                         .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz")), text)
                         .toUtf8());
        m_file.flush();
    }
    void raw(const QByteArray& bytes)
    {
        if (m_open && !bytes.isEmpty()) {
            m_file.write(bytes);
            m_file.flush();
        }
    }

private:
    QFile m_file;
    bool m_open = false;
};

// --------------------------------------------------------------------------
// Job
// --------------------------------------------------------------------------

ExportJob::ExportJob(ExportInput input, ExportSettings settings, QString logPath, QObject* parent)
    : QObject(parent)
    , m_input(std::move(input))
    , m_settings(std::move(settings))
    , m_logPath(std::move(logPath))
{
    m_timing = filmTiming(m_input.scenes, m_input.projectFps);
    m_subtitles = filmSubtitles(m_input.scenes, m_timing, m_input.projectFps);
    m_totalFrames = m_settings.format == ExportFormat::Wav ? 0 : m_timing.frameCount(m_settings.fps);
    m_input.transparent = m_settings.transparent && supportsTransparency(m_settings.format);
}

ExportJob::~ExportJob()
{
    m_cancel = true;
    if (m_thread) {
        m_thread->wait();
        m_thread.reset();
    }
}

void ExportJob::start()
{
    if (m_running || m_thread)
        return;
    m_running = true;
    m_cancel = false;
    m_thread.reset(QThread::create([this] {
        ExportResult result = run();
        QMetaObject::invokeMethod(
            this,
            [this, result] {
                m_running = false;
                emit finished(result);
            },
            Qt::QueuedConnection);
    }));
    m_thread->setObjectName(QStringLiteral("Export"));
    m_thread->start(QThread::LowPriority);
}

void ExportJob::cancel() { m_cancel = true; }

void ExportJob::report(const QString& stage, int frame, qint64 elapsedMs)
{
    if (elapsedMs - m_lastReportMs < 150 && frame < m_totalFrames)
        return;
    m_lastReportMs = elapsedMs;
    ExportProgress p;
    p.stage = stage;
    p.frame = frame;
    p.totalFrames = m_totalFrames;
    p.elapsedMs = elapsedMs;
    if (frame > 0 && m_totalFrames > 0) {
        p.framesPerSecond = frame * 1000.0 / std::max<qint64>(1, elapsedMs);
        p.remainingMs = qint64((m_totalFrames - frame) / std::max(0.001, p.framesPerSecond) * 1000.0);
    }
    QMetaObject::invokeMethod(this, [this, p] { emit progress(p); }, Qt::QueuedConnection);
}

namespace {

bool replaceFile(const QString& from, const QString& to)
{
    if (QFileInfo::exists(to) && !QFile::remove(to))
        return false;
    return QFile::rename(from, to);
}

bool anySound(const ExportInput& input)
{
    for (const scene::Scene& s : input.scenes) {
        for (const audio::AudioTrack& t : s.audio.tracks) {
            for (const audio::AudioClip& c : t.clips) {
                if (!c.muted && !t.muted && input.sounds.value(c.assetId))
                    return true;
            }
        }
    }
    return false;
}

} // namespace

ExportResult ExportJob::run()
{
    QElapsedTimer clock;
    clock.start();
    ExportResult result;
    result.outputPath = m_settings.outputPath;
    result.logPath = m_logPath;
    ExportLog log(m_logPath);
    log.line(QStringLiteral("%1 %2 export: %3").arg(app::name(), app::version(), m_input.title));
    log.line(QStringLiteral("Format %1, %2x%3, %4 fps, quality %5, encoder %6, sound %7")
                 .arg(displayName(m_settings.format))
                 .arg(m_settings.size.width())
                 .arg(m_settings.size.height())
                 .arg(m_settings.fps)
                 .arg(m_settings.quality)
                 .arg(m_settings.encoder)
                 .arg(m_settings.includeAudio ? QStringLiteral("on") : QStringLiteral("off")));
    if (m_input.transparent)
        log.line(QStringLiteral("See-through background: characters and what they hold only."));
    log.line(QStringLiteral("%1 scene(s), %2 s, %3 frames, output %4")
                 .arg(m_input.scenes.size())
                 .arg(m_timing.totalSeconds, 0, 'f', 2)
                 .arg(m_totalFrames)
                 .arg(m_settings.outputPath));

    auto done = [&](Status st) {
        result.status = st;
        result.cancelled = m_cancel;
        result.elapsedMs = clock.elapsed();
        log.line(st.ok() ? QStringLiteral("Finished in %1 s.").arg(result.elapsedMs / 1000.0, 0, 'f', 1)
                         : (m_cancel ? QStringLiteral("Cancelled.") : QStringLiteral("FAILED: ") + st.error()));
        return result;
    };

    if (auto st = validateExportSettings(m_settings); !st.ok())
        return done(st);
    if (m_input.scenes.isEmpty())
        return done(Status::failure(QStringLiteral("There is nothing to export: choose at least one scene.")));
    if (needsFfmpeg(m_settings.format)) {
        auto v = ffmpeg::version(m_input.ffmpegPath);
        if (!v.ok())
            return done(Status::failure(m_input.ffmpegPath.isEmpty()
                                            ? QStringLiteral("FFmpeg was not found. Video and GIF export need "
                                                             "ffmpeg.exe; set its location in Settings.")
                                            : v.error()));
        log.line(QStringLiteral("FFmpeg: %1 (%2)").arg(v.value(), m_input.ffmpegPath));
    }

    const QString out = m_settings.outputPath;
    QDir().mkpath(QFileInfo(out).absolutePath());

    // Sound first (it is quick), so the video can be muxed in one pass.
    QString wavPath;
    const bool wantSound = m_settings.format == ExportFormat::Wav ||
                           (carriesSound(m_settings.format) && m_settings.includeAudio && anySound(m_input));
    if (wantSound) {
        wavPath = m_settings.format == ExportFormat::Wav ? out + QStringLiteral(".part.wav")
                                                         : out + QStringLiteral(".sound.wav");
        report(QStringLiteral("Mixing sound"), 0, clock.elapsed());
        auto st = writeFilmAudio(m_input, m_timing, wavPath, &m_cancel, [&](double) {
            report(QStringLiteral("Mixing sound"), 0, clock.elapsed());
        });
        if (!st.ok()) {
            QFile::remove(wavPath);
            return done(st);
        }
        log.line(QStringLiteral("Sound mixed (%1 ms).").arg(clock.elapsed()));
    }

    Status st;
    switch (m_settings.format) {
    case ExportFormat::Wav:
        st = replaceFile(wavPath, out) ? Status::success()
                                       : Status::failure(QStringLiteral("Cannot create \"%1\".").arg(out));
        break;
    case ExportFormat::PngSequence: {
        const QString temp = QDir::cleanPath(out) + QStringLiteral(".part");
        QDir(temp).removeRecursively();
        st = runPngSequence(log, temp);
        if (st.ok()) {
            QDir().rmdir(out); // validated: missing or empty
            if (!QDir().rename(temp, out))
                st = Status::failure(QStringLiteral("Cannot create the folder \"%1\".").arg(out));
        }
        if (!st.ok())
            QDir(temp).removeRecursively();
        break;
    }
    case ExportFormat::Mp4:
    case ExportFormat::Gif:
    case ExportFormat::WebM:
    case ExportFormat::ProRes: {
        const QString temp = out + QStringLiteral(".part");
        st = runVideo(log, temp, wavPath);
        if (st.ok() && !replaceFile(temp, out))
            st = Status::failure(QStringLiteral("Cannot create \"%1\". Is it open in another program?").arg(out));
        if (!st.ok())
            QFile::remove(temp);
        if (!wavPath.isEmpty())
            QFile::remove(wavPath);
        break;
    }
    }
    result.frames = m_totalFrames;
    if (st.ok() && m_settings.subtitleFile) {
        if (m_subtitles.isEmpty()) {
            log.line(QStringLiteral("No spoken lines with text: no subtitle file."));
        } else {
            const QString srt = subtitlePath(m_settings);
            if (auto w = fs::writeFileAtomic(srt, toSrt(m_subtitles).toUtf8()); w.ok()) {
                result.subtitlePath = srt;
                log.line(QStringLiteral("Subtitles: %1 (%2 cues)").arg(srt).arg(m_subtitles.size()));
            } else {
                st = w;
            }
        }
    }
    if (st.ok())
        report(QStringLiteral("Done"), m_totalFrames, clock.elapsed());
    return done(st);
}

Status ExportJob::runPngSequence(ExportLog& log, const QString& tempDir)
{
    if (!QDir().mkpath(tempDir))
        return Status::failure(QStringLiteral("Cannot create the folder \"%1\".").arg(tempDir));
    const QString base = QFileInfo(QDir::cleanPath(m_settings.outputPath)).fileName();
    const int digits = std::max(5, int(QString::number(m_totalFrames).size()));
    QElapsedTimer clock;
    clock.start();
    for (int i = 0; i < m_totalFrames; ++i) {
        if (m_cancel)
            return Status::failure(QStringLiteral("Cancelled."));
        const QImage frame = renderFilmFrame(m_input, m_timing, i, m_settings.fps, m_settings.size,
                                             m_settings.burnSubtitles ? &m_subtitles : nullptr);
        const QString name = QStringLiteral("%1_%2.png").arg(base).arg(i + 1, digits, 10, QLatin1Char('0'));
        if (!frame.convertToFormat(m_input.transparent ? QImage::Format_ARGB32 : QImage::Format_RGB32)
                 .save(QDir(tempDir).filePath(name), "PNG"))
            return Status::failure(QStringLiteral("Cannot write \"%1\". Is the disk full?").arg(name));
        report(QStringLiteral("Rendering frames"), i + 1, clock.elapsed());
    }
    log.line(QStringLiteral("%1 PNG files written.").arg(m_totalFrames));
    return Status::success();
}

Status ExportJob::runVideo(ExportLog& log, const QString& tempOut, const QString& wavPath)
{
    const QSize size = m_settings.size;
    QStringList args = {QStringLiteral("-hide_banner"), QStringLiteral("-nostdin"),      QStringLiteral("-nostats"),
                        QStringLiteral("-y"),           QStringLiteral("-loglevel"),     QStringLiteral("warning"),
                        QStringLiteral("-f"),           QStringLiteral("rawvideo"),      QStringLiteral("-pix_fmt"),
                        QStringLiteral("bgra"),         QStringLiteral("-s"),
                        QStringLiteral("%1x%2").arg(size.width()).arg(size.height()),
                        QStringLiteral("-framerate"),   QString::number(m_settings.fps), QStringLiteral("-i"),
                        QStringLiteral("pipe:0")};
    if (!wavPath.isEmpty())
        args << QStringLiteral("-i") << QDir::toNativeSeparators(wavPath);

    const bool alpha = m_input.transparent;
    if (m_settings.format == ExportFormat::WebM) {
        // VP9 (libvpx) with Opus sound; yuva420p keeps the see-through parts.
        args << QStringLiteral("-map") << QStringLiteral("0:v");
        if (!wavPath.isEmpty())
            args << QStringLiteral("-map") << QStringLiteral("1:a");
        args << QStringLiteral("-c:v") << QStringLiteral("libvpx-vp9") << QStringLiteral("-b:v")
             << QString::number(videoBitrate(size, m_settings.fps, m_settings.quality) * 7 / 10)
             << QStringLiteral("-deadline") << QStringLiteral("good") << QStringLiteral("-cpu-used")
             << QStringLiteral("4") << QStringLiteral("-row-mt") << QStringLiteral("1") << QStringLiteral("-pix_fmt")
             << (alpha ? QStringLiteral("yuva420p") : QStringLiteral("yuv420p"));
        if (alpha)
            args << QStringLiteral("-auto-alt-ref") << QStringLiteral("0");
        if (!wavPath.isEmpty())
            args << QStringLiteral("-c:a") << QStringLiteral("libopus") << QStringLiteral("-b:a")
                 << QStringLiteral("160k");
        args << QStringLiteral("-f") << QStringLiteral("webm");
    } else if (m_settings.format == ExportFormat::ProRes) {
        // ProRes 4444 (with alpha) or 422 HQ, with plain 16-bit sound: what
        // video editors take in best.
        args << QStringLiteral("-map") << QStringLiteral("0:v");
        if (!wavPath.isEmpty())
            args << QStringLiteral("-map") << QStringLiteral("1:a");
        args << QStringLiteral("-c:v") << QStringLiteral("prores_ks") << QStringLiteral("-profile:v")
             << (alpha ? QStringLiteral("4") : QStringLiteral("3")) << QStringLiteral("-vendor")
             << QStringLiteral("apl0") << QStringLiteral("-pix_fmt")
             << (alpha ? QStringLiteral("yuva444p10le") : QStringLiteral("yuv422p10le"));
        if (alpha)
            args << QStringLiteral("-alpha_bits") << QStringLiteral("16");
        if (!wavPath.isEmpty())
            args << QStringLiteral("-c:a") << QStringLiteral("pcm_s16le");
        args << QStringLiteral("-f") << QStringLiteral("mov");
    } else if (m_settings.format == ExportFormat::Gif) {
        // One palette per frame: streams without keeping every frame in memory.
        args << QStringLiteral("-vf")
             << QStringLiteral("split[a][b];[a]palettegen=stats_mode=single[p];[b][p]paletteuse=new=1:dither=bayer")
             << QStringLiteral("-loop") << QStringLiteral("0") << QStringLiteral("-f") << QStringLiteral("gif");
    } else {
        const QString encoder = m_settings.encoder.isEmpty() ? QStringLiteral("h264_mf") : m_settings.encoder;
        args << QStringLiteral("-map") << QStringLiteral("0:v");
        if (!wavPath.isEmpty())
            args << QStringLiteral("-map") << QStringLiteral("1:a");
        args << QStringLiteral("-c:v") << encoder << QStringLiteral("-b:v")
             << QString::number(videoBitrate(size, m_settings.fps, m_settings.quality)) << QStringLiteral("-pix_fmt")
             << (encoder == QLatin1String("h264_qsv") ? QStringLiteral("nv12") : QStringLiteral("yuv420p"));
        if (!wavPath.isEmpty())
            args << QStringLiteral("-c:a") << QStringLiteral("aac") << QStringLiteral("-b:a") << QStringLiteral("192k");
        args << QStringLiteral("-movflags") << QStringLiteral("+faststart") << QStringLiteral("-f")
             << QStringLiteral("mp4");
    }
    args << QDir::toNativeSeparators(tempOut);
    log.line(QStringLiteral("ffmpeg %1").arg(args.join(QLatin1Char(' '))));

    QProcess ffmpeg;
    ffmpeg.setProgram(m_input.ffmpegPath);
    ffmpeg.setArguments(args);
    ffmpeg.start();
    if (!ffmpeg.waitForStarted(15000))
        return Status::failure(QStringLiteral("FFmpeg could not be started: %1").arg(ffmpeg.errorString()));

    QByteArray errors;
    auto drain = [&] {
        const QByteArray bytes = ffmpeg.readAllStandardError();
        if (!bytes.isEmpty()) {
            errors += bytes;
            log.raw(bytes);
        }
        ffmpeg.readAllStandardOutput();
    };
    auto stop = [&] {
        ffmpeg.kill();
        ffmpeg.waitForFinished(5000);
    };
    auto failure = [&](const QString& what) {
        drain();
        const QString detail = ffmpeg::tail(errors);
        return Status::failure(detail.isEmpty() ? what : what + QStringLiteral("\n") + detail);
    };

    QElapsedTimer clock;
    clock.start();
    constexpr qint64 kMaxPending = 32LL * 1024 * 1024;
    for (int i = 0; i < m_totalFrames; ++i) {
        if (m_cancel) {
            stop();
            return Status::failure(QStringLiteral("Cancelled."));
        }
        QImage frame = renderFilmFrame(m_input, m_timing, i, m_settings.fps, size,
                                       m_settings.burnSubtitles ? &m_subtitles : nullptr);
        // FFmpeg reads straight (not premultiplied) colours.
        if (alpha)
            frame = frame.convertToFormat(QImage::Format_ARGB32);
        const qint64 bytes = qint64(frame.width()) * 4;
        for (int y = 0; y < frame.height(); ++y)
            ffmpeg.write(reinterpret_cast<const char*>(frame.constScanLine(y)), bytes);
        while (ffmpeg.bytesToWrite() > kMaxPending) {
            ffmpeg.waitForBytesWritten(200);
            drain();
            if (ffmpeg.state() == QProcess::NotRunning)
                return failure(QStringLiteral("FFmpeg stopped while the video was being written."));
            if (m_cancel) {
                stop();
                return Status::failure(QStringLiteral("Cancelled."));
            }
        }
        if (ffmpeg.state() == QProcess::NotRunning)
            return failure(QStringLiteral("FFmpeg stopped while the video was being written."));
        drain();
        report(QStringLiteral("Rendering frames"), i + 1, clock.elapsed());
    }
    while (ffmpeg.bytesToWrite() > 0 && ffmpeg.state() != QProcess::NotRunning) {
        ffmpeg.waitForBytesWritten(200);
        if (m_cancel) {
            stop();
            return Status::failure(QStringLiteral("Cancelled."));
        }
    }
    ffmpeg.closeWriteChannel();
    report(QStringLiteral("Finishing the file"), m_totalFrames, clock.elapsed());
    while (ffmpeg.state() != QProcess::NotRunning) {
        ffmpeg.waitForFinished(200);
        drain();
        if (m_cancel) {
            stop();
            return Status::failure(QStringLiteral("Cancelled."));
        }
    }
    drain();
    if (ffmpeg.exitStatus() != QProcess::NormalExit || ffmpeg.exitCode() != 0)
        return failure(QStringLiteral("FFmpeg could not write the video (exit code %1).").arg(ffmpeg.exitCode()));
    if (!QFileInfo(tempOut).exists() || QFileInfo(tempOut).size() == 0)
        return failure(QStringLiteral("FFmpeg did not write a file."));
    log.line(QStringLiteral("Video written: %1 bytes.").arg(QFileInfo(tempOut).size()));
    return Status::success();
}

} // namespace cf::render
