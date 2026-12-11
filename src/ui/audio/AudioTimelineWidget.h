#pragma once

#include "core/scene/Scene.h"

#include <QWidget>

#include <functional>
#include <optional>
#include <vector>

class QScrollBar;

namespace cf::ui {

/// The audio tracks of one scene on a frame timeline.
///
/// One row per track with its clips drawn as waveforms (fades and volume
/// shape the drawing). The widget only reports requests; the Audio Studio
/// changes the project and calls setScene() again.
///
/// Mouse: click the ruler to move the playhead; click a clip to select it;
/// drag it to move it (also to another track); drag its left or right edge
/// to trim. Ctrl+wheel zooms. Keys: Delete, Space (play), Home, Left/Right.
class AudioTimelineWidget : public QWidget {
    Q_OBJECT

public:
    static constexpr int kHeaderWidth = 150;
    static constexpr int kRulerHeight = 24;
    static constexpr int kTrackHeight = 64;
    static constexpr int kEdgeGrip = 6; ///< Pixels at a clip edge that trim

    /// Waveform peaks of an asset (min/max pairs, 100 per second), or null.
    using PeaksProvider = std::function<const std::vector<float>*(const QString& assetId)>;

    explicit AudioTimelineWidget(QWidget* parent = nullptr);

    void setScene(const std::optional<scene::Scene>& scene);
    void setFps(double fps);
    void setPeaksProvider(PeaksProvider provider) { m_peaks = std::move(provider); }
    void setCurrentFrame(int frame);
    int currentFrame() const { return m_frame; }
    void setSelection(const QString& trackId, const QString& clipId);
    QString selectedTrack() const { return m_track; }
    QString selectedClip() const { return m_clip; }

    double pixelsPerFrame() const { return m_ppf; }
    void setPixelsPerFrame(double ppf);
    void zoomToFit();

    // Geometry (widget coordinates), used by the Audio Studio and tests.
    double xForFrame(double frame) const;
    double frameAtX(double x) const;
    QRectF clipRect(const QString& clipId) const;
    int trackAtY(double y) const;
    double trackCenterY(int track) const;

    QSize sizeHint() const override { return {800, 260}; }

signals:
    void currentFrameChanged(int frame);
    void selectionChanged(const QString& trackId, const QString& clipId);
    void clipMoved(const QString& clipId, const QString& trackId, int startFrame);
    void clipTrimmed(const QString& clipId, int startFrame, qint64 inMs, qint64 lengthMs);
    void deleteRequested(const QString& clipId);
    void playToggleRequested();

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    enum class Drag { None, Scrub, Move, TrimStart, TrimEnd };

    int timelineFrames() const; ///< Scene length or the end of the last clip
    void updateScrollBar();
    void drawClip(QPainter& p, const audio::AudioClip& clip, const QRectF& rect, bool selected) const;
    /// Clip under a point and whether an edge was hit (-1 left, 1 right, 0 body).
    std::optional<std::pair<const audio::AudioClip*, int>> clipAt(const QPointF& pos, QString* trackId) const;

    std::optional<scene::Scene> m_scene;
    double m_fps = 24;
    int m_frame = 0;
    QString m_track;
    QString m_clip;
    double m_ppf = 6.0;
    QScrollBar* m_hBar = nullptr;
    PeaksProvider m_peaks;

    Drag m_drag = Drag::None;
    QPointF m_pressPos;
    audio::AudioClip m_dragOriginal;
    QString m_dragTrack;
    audio::AudioClip m_dragPreview; ///< Clip as it looks during a drag
    QString m_dragPreviewTrack;
};

} // namespace cf::ui
