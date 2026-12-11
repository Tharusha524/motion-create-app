#pragma once

#include "core/scene/Scene.h"

#include <QSet>
#include <QWidget>

#include <optional>

class QScrollBar;

namespace cf::ui {

/// One keyframe on one track.
struct KeyRef {
    QString targetId;
    anim::Property property = anim::Property::PositionX;
    int frame = 0;
    friend bool operator==(const KeyRef&, const KeyRef&) = default;
};
size_t qHash(const KeyRef& key, size_t seed = 0);

/// Frame-based timeline of one scene's animation.
///
/// A row per animated object (its summary keys) with a row per track below
/// it when expanded; the selected object is always expanded. The widget only
/// shows the animation and reports requests; the workspace changes the
/// project and calls setScene() again.
///
/// Mouse: click or drag in the ruler moves the playhead. Click a key to
/// select it (Ctrl adds), drag empty space to box-select, drag keys to move
/// them (whole frames; snaps to the playhead), right-click for curve types.
/// Ctrl+wheel zooms, Shift+wheel scrolls sideways.
/// Keys: Delete, Ctrl+C, Ctrl+V (at the playhead), Ctrl+A, Left/Right
/// (one frame; Shift: ten), Home/End, Space (play/pause).
class TimelineWidget : public QWidget {
    Q_OBJECT

public:
    struct Row {
        QString targetId;
        std::optional<anim::Property> property; ///< Empty = object summary row
        QString label;
    };

    static constexpr int kLabelWidth = 180;
    static constexpr int kRulerHeight = 26;
    static constexpr int kRowHeight = 22;

    explicit TimelineWidget(QWidget* parent = nullptr);

    void setScene(const std::optional<scene::Scene>& scene);
    void setFps(double fps);
    void setCurrentFrame(int frame);
    int currentFrame() const { return m_frame; }
    void setSelectedObject(const QString& targetId);
    QString selectedObject() const { return m_selectedObject; }

    QList<KeyRef> selectedKeys() const;
    void setSelectedKeys(const QList<KeyRef>& keys);
    void selectAll();

    double pixelsPerFrame() const { return m_ppf; }
    void setPixelsPerFrame(double ppf);
    void zoomToFit();

    // Geometry (widget coordinates); used by the workspace and tests.
    const QList<Row>& rows() const { return m_rows; }
    int rowIndexOf(const QString& targetId, std::optional<anim::Property> property) const;
    double xForFrame(double frame) const;
    int frameAtX(double x) const;
    QPointF keyPosition(const KeyRef& key) const; ///< Centre of the key on its track row

    QSize sizeHint() const override { return {800, 220}; }
    QSize minimumSizeHint() const override { return {300, 120}; }

signals:
    void currentFrameChanged(int frame);
    void objectClicked(const QString& targetId);
    void selectionChanged();
    void keysMoved(const QList<cf::ui::KeyRef>& keys, int frameDelta);
    void deleteRequested(const QList<cf::ui::KeyRef>& keys);
    void interpolationRequested(const QList<cf::ui::KeyRef>& keys, cf::anim::Interpolation interpolation);
    void copyRequested(const QList<cf::ui::KeyRef>& keys);
    void pasteRequested(int frame);
    void playToggleRequested(); ///< Space

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    enum class Drag { None, Scrub, Keys, Band };

    void rebuildRows();
    void updateScrollBars();
    QRect keyArea() const;
    int rowAtY(double y) const;
    double rowCenterY(int row) const;
    /// Keys shown on a row (a summary row shows every frame of its target).
    QList<int> rowFrames(const Row& row) const;
    /// Track keys behind one mark on a row.
    QList<KeyRef> keysAt(const Row& row, int frame) const;
    /// The key mark under a point, as (row, frame).
    std::optional<std::pair<int, int>> markAt(const QPointF& point) const;
    bool isSelected(const Row& row, int frame) const;
    void pruneSelection();
    void setFrameFromX(double x);

    std::optional<scene::Scene> m_scene;
    double m_fps = 24;
    int m_frame = 0;
    QString m_selectedObject;
    QSet<QString> m_expanded;
    QList<Row> m_rows;
    QSet<KeyRef> m_selection;

    double m_ppf = 8.0; ///< Pixels per frame
    QScrollBar* m_hBar = nullptr;
    QScrollBar* m_vBar = nullptr;

    Drag m_drag = Drag::None;
    QPointF m_pressPos;
    int m_pressFrame = 0;
    int m_dragDelta = 0;
    QRectF m_band;
};

} // namespace cf::ui
