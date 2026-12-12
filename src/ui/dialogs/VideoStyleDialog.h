#pragma once

#include "core/style/VideoStyle.h"

#include <QDialog>
#include <QFutureWatcher>

#include <atomic>
#include <memory>

class QCheckBox;
class QLabel;
class QPushButton;

namespace cf::ui {

/// Style from a video (Story Studio → Style from Video…, TD-036): choose a
/// cartoon, the app studies it with FFmpeg and shows what it found (colours,
/// clothes, skin and hair, light, shots, camera, shape). Nothing changes
/// until "Use This Style".
class VideoStyleDialog : public QDialog {
    Q_OBJECT

public:
    VideoStyleDialog(const QString& ffmpegPath, const style::VideoStyle& current, const QSize& projectSize,
                     QWidget* parent = nullptr);
    ~VideoStyleDialog() override;

    /// Starts studying a video; false (with the reason shown) when it cannot.
    bool study(const QString& file);
    bool isStudying() const;
    /// The style found (or the current one when nothing was studied yet).
    const style::VideoStyle& videoStyle() const { return m_style; }
    /// Also give the project the video's shape.
    bool useVideoShape() const;
    void setUseVideoShape(bool use);
    /// The last message shown.
    QString status() const;

    void reject() override;

signals:
    /// Studying ended (ok = a style was found).
    void studied(bool ok);

private:
    void chooseFile();
    void onFinished();
    void refresh();
    void setStatus(const QString& text);

    QString m_ffmpeg;
    QSize m_projectSize;
    style::VideoStyle m_style;
    std::shared_ptr<std::atomic_bool> m_cancel;
    std::shared_ptr<std::atomic<double>> m_seconds;
    QFutureWatcher<Result<style::VideoStyle>> m_watcher;
    class QTimer* m_tick = nullptr;

    QPushButton* m_choose = nullptr;
    QLabel* m_file = nullptr;
    QLabel* m_status = nullptr;
    QWidget* m_results = nullptr;
    QLabel* m_palette = nullptr;
    QLabel* m_clothes = nullptr;
    QLabel* m_people = nullptr;
    QLabel* m_look = nullptr;
    QLabel* m_light = nullptr;
    QLabel* m_shots = nullptr;
    QLabel* m_camera = nullptr;
    QCheckBox* m_shape = nullptr;
    QPushButton* m_use = nullptr;
};

} // namespace cf::ui
