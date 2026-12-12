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

/// Moves a drawn picture's colours toward the style (as style::harmonize
/// does for shapes); without a style the picture is unchanged.
QImage fitToStyle(const QImage& image, const style::VideoStyle& style);

/// Runs the drawing program once for one picture.
class DrawJob : public QObject {
    Q_OBJECT

public:
    DrawJob(QString engine, DrawingModel model, DrawRequest request, QString outputFile, QObject* parent = nullptr);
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
    DrawingModel m_model;
    DrawRequest m_request;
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
