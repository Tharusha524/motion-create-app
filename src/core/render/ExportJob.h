#pragma once

#include "model3d/Model.h"
#include "core/audio/AudioBuffer.h"
#include "core/character/Character.h"
#include "core/render/Subtitles.h"
#include "core/scene/Scene.h"
#include "core/util/Result.h"

#include <QHash>
#include <QImage>
#include <QObject>
#include <QSize>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>

class QThread;

namespace cf::render {

class ExportLog;

/// WebM (VP9 + Opus) and ProRes (MOV for video editors) can have a
/// see-through background, like PNG sequences (TD-051).
enum class ExportFormat { Mp4, Gif, PngSequence, Wav, WebM, ProRes };

QString toString(ExportFormat format);
QString displayName(ExportFormat format);
std::optional<ExportFormat> exportFormatFromString(const QString& id);
QString fileExtension(ExportFormat format); ///< Empty for PNG sequences (a folder)
bool needsFfmpeg(ExportFormat format);
/// True for formats that can keep a see-through background.
bool supportsTransparency(ExportFormat format);
/// True for formats that can carry sound with the picture.
bool carriesSound(ExportFormat format);
/// The FFmpeg encoder the format needs ("" = none, or the H.264 choice).
QString requiredEncoder(ExportFormat format);
/// Every format, in the order they are offered.
QList<ExportFormat> exportFormats();

/// Ready-made output sizes; Custom uses ExportSettings::size.
struct ExportPreset {
    QString id;
    QString name;
    QSize size;
    int fps = 24;
};
QList<ExportPreset> exportPresets();

struct ExportSettings {
    ExportFormat format = ExportFormat::Mp4;
    QSize size{1920, 1080}; ///< Even numbers for MP4
    int fps = 24;           ///< May differ from the project frame rate
    int quality = 1;        ///< 0 = small file, 1 = normal, 2 = high
    QString encoder = QStringLiteral("h264_mf");
    bool includeAudio = true;
    bool subtitleFile = false;  ///< Write an .srt file next to the output (TD-026)
    bool burnSubtitles = false; ///< Draw the subtitles in the picture
    /// See-through background: only characters and what they hold (TD-051);
    /// for formats where supportsTransparency().
    bool transparent = false;
    QString outputPath; ///< A file, or the folder of a PNG sequence

    friend bool operator==(const ExportSettings&, const ExportSettings&) = default;
};

Status validateExportSettings(const ExportSettings& settings);

/// Bit rate in bits per second for an MP4 of this size, frame rate and quality.
qint64 videoBitrate(const QSize& size, int fps, int quality);

/// Everything an export needs, copied so it can be used on a worker thread
/// while the user keeps editing.
struct ExportInput {
    QList<scene::Scene> scenes; ///< In film order
    double projectFps = 24;
    QSizeF videoSize{1920, 1080}; ///< Project video size (camera frame)
    QHash<QString, character::Character> characters;
    QHash<QString, QImage> images;
    /// 3D models (TD-033); never changed once loaded, so shared safely.
    QHash<QString, std::shared_ptr<const model3d::Model>> models;
    QHash<QString, audio::AudioBufferPtr> sounds;
    QString ffmpegPath;
    QString title; ///< For the log
    /// Frames with a see-through background (set from the export settings).
    bool transparent = false;
};

/// Film timing: where each scene starts, in seconds.
struct FilmTiming {
    QList<double> sceneStart; ///< Seconds
    double totalSeconds = 0;
    int frameCount(int fps) const;
    /// Scene index and the scene's own (fractional) frame at a time.
    std::pair<int, double> sceneAt(double seconds, const QList<scene::Scene>& scenes, double projectFps) const;
};
FilmTiming filmTiming(const QList<scene::Scene>& scenes, double projectFps);

/// One output frame (letterboxed when the aspect ratio differs), with the
/// subtitles drawn in when given.
QImage renderFilmFrame(const ExportInput& input, const FilmTiming& timing, int frameIndex, int fps,
                       const QSize& size, const QList<SubtitleCue>* subtitles = nullptr);

/// Where the .srt file of an export goes: next to the file (same name), or
/// inside the folder of a PNG sequence.
QString subtitlePath(const ExportSettings& settings);

/// The whole film's sound (interleaved stereo at audio::kSampleRate).
/// Calls progress(0..1) now and then; stops early when cancel is set.
Status writeFilmAudio(const ExportInput& input, const FilmTiming& timing, const QString& wavPath,
                      const std::atomic_bool* cancel = nullptr, const std::function<void(double)>& progress = {});

struct ExportProgress {
    QString stage;          ///< "Rendering frames", "Mixing sound", …
    int frame = 0;          ///< Frames done
    int totalFrames = 0;
    qint64 elapsedMs = 0;
    qint64 remainingMs = -1; ///< -1 = not known yet
    double framesPerSecond = 0;
};

struct ExportResult {
    Status status;
    bool cancelled = false;
    QString outputPath;
    QString logPath;
    QString subtitlePath; ///< Set when an .srt file was written
    int frames = 0;
    qint64 elapsedMs = 0;
};

/// Renders a film on a worker thread and writes it with FFmpeg (MP4, GIF)
/// or directly (PNG sequence, WAV). Output goes to a temporary name and is
/// renamed only when complete, so a cancelled or failed export never leaves
/// a half-written file under the real name. A log is written next to it.
///
/// Destroying the job cancels it and waits for the worker.
class ExportJob : public QObject {
    Q_OBJECT

public:
    ExportJob(ExportInput input, ExportSettings settings, QString logPath, QObject* parent = nullptr);
    ~ExportJob() override;

    void start();
    void cancel();
    bool isRunning() const { return m_running; }
    const ExportSettings& settings() const { return m_settings; }
    int totalFrames() const { return m_totalFrames; }

signals:
    void progress(const cf::render::ExportProgress& progress);
    void finished(const cf::render::ExportResult& result);

private:
    ExportResult run();
    Status runVideo(ExportLog& log, const QString& tempOut, const QString& wavPath);
    Status runPngSequence(ExportLog& log, const QString& tempDir);
    void report(const QString& stage, int frame, qint64 elapsedMs);

    ExportInput m_input;
    ExportSettings m_settings;
    QString m_logPath;
    FilmTiming m_timing;
    QList<SubtitleCue> m_subtitles;
    int m_totalFrames = 0;
    std::unique_ptr<QThread> m_thread;
    std::atomic_bool m_cancel{false};
    bool m_running = false;
    qint64 m_lastReportMs = -1000;
};

} // namespace cf::render

Q_DECLARE_METATYPE(cf::render::ExportProgress)
Q_DECLARE_METATYPE(cf::render::ExportResult)
