#pragma once

#include "core/style/VideoStyle.h"
#include "core/util/Result.h"

#include <QImage>
#include <QList>
#include <QObject>
#include <QProcess>
#include <QSize>
#include <QSizeF>
#include <QString>
#include <QStringList>

#include <utility>

class QTimer;

/// AI drawing (TD-037): a local image model draws scene backgrounds in the
/// style taken from a video. The drawing program (stable-diffusion.cpp's
/// sd-cli) runs as a separate process, like FFmpeg, so it can be stopped at
/// any time and the app works the same without it.
namespace cf::draw {

/// One image model file, with what the app shows about it.
struct DrawingModel {
    QString id;   ///< "draw:<path relative to the drawing folder>"
    QString name; ///< From model.json, else the file name
    QString file;
    QString licence;
    qint64 sizeBytes = 0;
    int steps = 20;     ///< Drawing steps (turbo models need only 1–4)
    double cfg = 7.0;   ///< How closely the words are followed (turbo: 1)
    QString sampler;    ///< Engine sampling method; "" = its default
    int side = 512;     ///< Pictures are drawn at about side × side pixels
    /// A small fast decoder (TAESD) for the last step; "" = the model's own.
    QString decoder;

    friend bool operator==(const DrawingModel&, const DrawingModel&) = default;
};

/// Image models in a folder: `*.gguf`, `*.safetensors` and `*.ckpt` files
/// there and in its sub-folders (one level). A `model.json` beside a file
/// can give "name", "licence", "steps", "cfg", "sampler", "size" and
/// "taesd" (a fast decoder file in the folder; else a `taesd*.safetensors`
/// file beside the model is used). A model whose name says "turbo" draws in
/// 2 steps unless model.json says otherwise. Language models are left out.
QList<DrawingModel> findDrawingModels(const QString& dir);

/// The drawing program: sd-cli.exe (or sd.exe) in the folder, its "engine"
/// sub-folder or another sub-folder; "" when there is none.
QString findDrawingEngine(const QString& dir);

/// One picture to draw.
struct DrawRequest {
    QString prompt;
    QString negative;
    QSize size{512, 512};
    int steps = 0;    ///< 0 = the model's
    double cfg = 0;   ///< 0 = the model's
    quint32 seed = 1;

    friend bool operator==(const DrawRequest&, const DrawRequest&) = default;
};

/// Picture size for a video: about side × side pixels in the video's shape,
/// each side a multiple of 64 (what image models need), 256–1024.
QSize drawingSize(const QSizeF& videoSize, int side);

/// Arguments for the drawing program.
QStringList engineArguments(const DrawingModel& model, const DrawRequest& request, const QString& outputFile);

/// Progress in one line the program prints ("|====|  3/4 - 2.10s/it"):
/// step and steps, or {0, 0}.
std::pair<int, int> parseProgress(const QString& line);

/// A plain colour name for a prompt ("blue", "dark green", "beige" …).
QString colourName(const QColor& colour);

/// What to ask for a scene background: place is a plain English place
/// ("office"; "" = taken from the scene template id), light a lighting
/// preset id. The words ask for an empty, flat 2D cartoon background with
/// the style's light and colours; nothing is taken from the video's own
/// pictures. The seed comes from the place, so a rebuild draws the same.
DrawRequest backgroundRequest(const QString& place, const QString& templateId, const QString& light,
                              const style::VideoStyle& style, const QSizeF& videoSize, int side);

/// What to ask for one thing a story names ("biscuit packet"), drawn alone
/// on a plain white background so it can be cut out (TD-049): a flat 2D
/// cartoon object in the style's colours, about side × side pixels. The
/// seed comes from the thing, so drawing it again gives the same picture.
DrawRequest thingRequest(const QString& thing, const style::VideoStyle& style, int side);

/// A drawn thing made ready for a scene: the plain background cut away and
/// the picture cropped to the thing. Null when nothing is left (the model
/// drew only background) or the thing fills the whole picture edge to edge
/// (it could not be cut out).
QImage thingPicture(const QImage& drawn);

/// Moves a drawn picture's colours toward the style (as style::harmonize
/// does for shapes); without a style the picture is unchanged.
QImage fitToStyle(const QImage& image, const style::VideoStyle& style);

// --- Making pictures sharper (TD-039) -------------------------------------

/// The upscaler model (an ESRGAN file such as RealESRGAN_x4plus_anime_6B.pth)
/// for the drawing program's upscale mode: a `*.pth`, `*.safetensors` or
/// `*.gguf` file in the folder's "upscale" sub-folder, or one with "esrgan"
/// in its name in the folder or a sub-folder; "" when there is none.
QString findUpscaler(const QString& dir);

/// Arguments for the drawing program to make one picture 4× bigger.
QStringList upscaleArguments(const QString& upscaler, const QString& inputFile, const QString& outputFile);

/// How much bigger the upscaler makes a picture.
constexpr int kUpscaleFactor = 4;
/// A sharper picture is at most this tall (taller ones are scaled down).
constexpr int kMaxSharpHeight = 1600;
/// Pictures this tall or taller are sharp enough already.
constexpr int kSharpEnough = 1000;

/// True when a picture is small enough to gain from being made sharper.
bool worthUpscaling(const QImage& image);

/// The picture the upscaler gets: see-through parts filled with white
/// (upscalers work on plain colour pictures).
QImage upscaleInput(const QImage& image);

/// The upscaler's picture with the original's see-through parts, scaled
/// down to kMaxSharpHeight when taller.
QImage withAlphaOf(const QImage& upscaled, const QImage& original);

/// Without an upscaler: kUpscaleFactor× bigger (at most kMaxSharpHeight)
/// with smooth steps and a light sharpen, keeping see-through parts. Not as
/// sharp as the AI upscaler, but cleaner than plain stretching.
QImage simpleUpscale(const QImage& image);

/// Runs the drawing program once for one picture.
class DrawJob : public QObject {
    Q_OBJECT

public:
    DrawJob(QString engine, DrawingModel model, DrawRequest request, QString outputFile, QObject* parent = nullptr);
    /// Runs the program with ready arguments (for example upscaleArguments).
    DrawJob(QString engine, QStringList arguments, QString outputFile, QObject* parent = nullptr);
    ~DrawJob() override;

    void start();
    void cancel();
    bool isRunning() const;
    bool wasCancelled() const { return m_cancelled; }
    QString outputFile() const { return m_output; }
    /// The last lines the program printed (for the log when it fails).
    QStringList lastLines() const { return m_lines; }

    static constexpr int kTimeoutMinutes = 20;

signals:
    void progress(int step, int steps);
    /// Success, or why there is no picture.
    void finished(const cf::Status& result);

private:
    void readOutput();
    void done(int exitCode, QProcess::ExitStatus status);

    QString m_engine;
    QStringList m_arguments;
    QString m_output;
    QProcess* m_process = nullptr;
    QTimer* m_timeout = nullptr;
    QByteArray m_buffer;
    QStringList m_lines;
    bool m_cancelled = false;
    bool m_timedOut = false;
    bool m_finished = false;
};

} // namespace cf::draw
