#pragma once

#include "core/scene/CharacterSpriteCache.h"
#include "core/scene/ModelSpriteCache.h"
#include "core/scene/SceneRenderer.h"

#include <QWidget>

#include <optional>

namespace cf::ui {

/// Mime type used when dragging characters, images and shapes onto the
/// canvas. Payload: "character:<id>", "image:<assetId>" or "shape:<type>".
inline const QString kSceneItemMimeType = QStringLiteral("application/x-cartoonforge-scene-item");

/// Interactive 2D view of one scene.
///
/// The canvas never changes the project itself. While the mouse is held it
/// previews the edit locally; on release it emits one objectEdited() or
/// cameraEdited(), which the workspace turns into a single undo step.
///
/// Mouse: click selects, drag moves, corner handles scale, the round handle
/// rotates (Shift snaps to 15°), dragging the camera frame's edge moves the
/// camera. Wheel zooms the view, middle button or Space+drag pans it.
/// Keys: arrows nudge (Shift = 10 px), Delete removes, Ctrl+D duplicates,
/// Escape deselects.
class SceneCanvas : public QWidget {
    Q_OBJECT

public:
    explicit SceneCanvas(QWidget* parent = nullptr);

    void setScene(const std::optional<scene::Scene>& scene);
    const std::optional<scene::Scene>& scene() const { return m_scene; }
    void setContext(const scene::SceneContext& context);
    /// Seconds into the scene: where the weather is (TD-047).
    void setTime(double seconds);
    const scene::SceneContext& context() const { return m_context; }
    void setPlaceholderText(const QString& text);

    QString selectedObjectId() const { return m_selectedId; }
    void selectObject(const QString& id);

    // View (does not change the scene)
    double viewZoom() const { return m_zoom; }
    void setViewZoom(double zoom);
    void zoomBy(double factor);
    void fitToCamera();
    QPointF mapToScene(const QPointF& widgetPoint) const;
    QPointF mapFromScene(const QPointF& scenePoint) const;
    bool isInteracting() const { return m_drag != Drag::None; }

    /// Draws the scene at a fraction of the screen resolution (1, 0.5 or
    /// 0.25) to keep playback smooth on slow machines. Handles stay sharp.
    void setRenderScale(double scale);
    double renderScale() const { return m_renderScale; }

    /// Shows the selected character's joints; dragging a hand or foot bends
    /// the arm or leg with two-bone IK (emits objectEdited on release).
    void setBoneEditing(bool on);
    bool boneEditing() const { return m_boneEditing; }
    /// Screen positions of the selected character's hands and feet (in
    /// kAllLimbs order), or empty when bone editing is off / not a character.
    QList<QPointF> limbEndHandles() const;

    scene::CharacterSpriteCache& spriteCache() { return m_sprites; }

    QSize sizeHint() const override { return {800, 520}; }
    QSize minimumSizeHint() const override { return {320, 220}; }

signals:
    void selectionChanged(const QString& objectId);
    /// mergeKey >= 0: consecutive edits with the same key form one undo step.
    void objectEdited(const cf::scene::SceneObject& after, const QString& undoText, int mergeKey);
    void cameraEdited(const cf::scene::Camera& camera, const QString& undoText);
    void deleteRequested();
    void duplicateRequested();
    void itemDropped(const QString& payload, const QPointF& scenePos);
    void viewZoomChanged(double zoom);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    enum class Drag { None, Move, Scale, Rotate, Camera, Pan, Bone };
    enum class Handle { None, Scale0, Scale1, Scale2, Scale3, Rotate };

    QTransform viewTransform() const;
    const scene::SceneObject* selected() const;
    scene::SceneObject* selectedMutable();
    Handle handleAt(const QPointF& widgetPoint) const;
    QPolygonF selectedOutlineOnScreen() const;
    QPointF rotateHandlePos() const;
    bool nearCameraEdge(const QPointF& widgetPoint) const;
    void updateCursor(const QPointF& widgetPoint);
    void finishDrag();
    const character::Character* selectedCharacter() const;
    int limbHandleAt(const QPointF& widgetPoint) const;
    void paintBones(QPainter& painter) const;

    std::optional<scene::Scene> m_scene;
    scene::SceneContext m_context;
    QString m_placeholder;
    QString m_selectedId;

    double m_zoom = 0.5;   ///< Screen pixels per scene unit
    QPointF m_viewCenter;  ///< Scene point shown at the widget centre
    bool m_fitPending = true;
    bool m_spaceDown = false;

    Drag m_drag = Drag::None;
    QPointF m_pressWidget;
    QPointF m_pressScene;
    scene::SceneObject m_before;
    scene::Camera m_cameraBefore;
    QPointF m_viewCenterBefore;
    bool m_changed = false;
    int m_boneLimb = -1;

    double m_renderScale = 1.0;
    bool m_boneEditing = false;
    scene::CharacterSpriteCache m_sprites;
    scene::ModelSpriteCache m_modelSprites;
};

} // namespace cf::ui
