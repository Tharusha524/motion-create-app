#pragma once

#include "core/scene/SceneRenderer.h"
#include "ui/workspaces/Workspace.h"

#include <QHash>
#include <QIcon>
#include <QPointer>
#include <QSet>
#include <QThreadPool>

#include <functional>
#include <optional>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QStackedWidget;
class QTabWidget;
class QToolButton;

namespace cf::ui {

class SceneCanvas;

/// Scene Studio: compose scenes from characters, images and shapes.
///
/// Left: the project's scenes and a palette of things to add (drag onto the
/// canvas or double-click). Centre: the interactive canvas with the camera
/// frame. Right: layers and the properties of the selected object (or of
/// the scene when nothing is selected). Every change is one undo step on the
/// project's undo stack and is written to scenes/<id>.json on Save.
class SceneStudioWorkspace : public Workspace {
    Q_OBJECT

public:
    explicit SceneStudioWorkspace(QWidget* parent = nullptr);
    ~SceneStudioWorkspace() override;

    void setProject(Project* project) override;
    void activated() override;

    // Scenes
    QString createScene(const QString& templateId, const QString& name = {});
    QString currentSceneId() const;
    void selectScene(const QString& id);
    bool duplicateCurrentScene();
    bool deleteCurrentScene(bool confirm = true);
    bool renameCurrentScene(const QString& name);

    // Objects (payload as in kSceneItemMimeType: "character:<id>", ...)
    QString addItem(const QString& payload, std::optional<QPointF> scenePos = std::nullopt);
    QString selectedObjectId() const;
    void selectObject(const QString& id);
    bool deleteSelectedObject();
    bool duplicateSelectedObject();
    bool moveSelectedObject(int steps); ///< +1 = towards the front
    bool setSelectedVisible(bool visible);
    bool setSelectedLocked(bool locked);
    bool alignSelected(const QString& how); ///< "center-h", "center-v", "fill"

    /// Build tour (TD-034): these objects are left out of the canvas (not out
    /// of the scene) until they are "dragged in". Empty = show everything.
    void setTourHidden(const QSet<QString>& objectIds);

    SceneCanvas* canvas() const { return m_canvas; }
    QListWidget* sceneList() const { return m_sceneList; }
    QListWidget* layerList() const { return m_layerList; }
    QListWidget* characterPalette() const { return m_characterPalette; }
    QListWidget* imagePalette() const { return m_imagePalette; }
    QListWidget* shapePalette() const { return m_shapePalette; }
    QListWidget* modelPalette() const { return m_modelPalette; }
    QStackedWidget* propertiesStack() const { return m_propsStack; }

signals:
    void statusMessage(const QString& text);

private:
    QWidget* buildLeftPanel(QWidget* parent);
    QWidget* buildCenter(QWidget* parent);
    QWidget* buildRightPanel(QWidget* parent);
    QWidget* buildObjectProperties(QWidget* parent);
    QWidget* buildSceneProperties(QWidget* parent);

    scene::SceneContext makeContext() const;
    const scene::Scene* current() const;
    const scene::Scene* shownScene() const; ///< current() at frame 0
    const scene::SceneObject* selectedObject() const;

    void reloadScenes();
    void reloadPalettes();
    void refreshCurrent();
    void refreshLayers();
    void updateLayerButtons();
    void refreshProperties();
    QIcon sceneThumbnail(const scene::Scene& scene);

    bool applyScene(const scene::Scene& after, const QString& undoText, int mergeKey = -1);
    bool applyObject(const scene::SceneObject& after, const QString& undoText, int mergeKey = -1);
    void editSelected(const std::function<void(scene::SceneObject&)>& change, const QString& undoText,
                      int mergeKey = -1);
    void chooseColor(bool second);
    /// Imports a built-in sample model into the project; returns its asset id.
    QString importSampleModel(const QString& sampleId);

    QPointer<Project> m_project;
    QString m_currentId;
    bool m_updating = false;
    mutable scene::Scene m_shown;
    QHash<QString, QIcon> m_thumbnails; ///< key: id + modified time
    QThreadPool m_thumbPool;            ///< Image palette thumbnails (one thread)
    quint64 m_generation = 0;           ///< Bumped on project change; stale jobs are ignored
    QSet<QString> m_tourHidden;

    QStackedWidget* m_stack = nullptr;

    // Left
    QPushButton* m_newScene = nullptr;
    QListWidget* m_sceneList = nullptr;
    QPushButton* m_duplicateScene = nullptr;
    QPushButton* m_deleteScene = nullptr;
    QTabWidget* m_paletteTabs = nullptr;
    QListWidget* m_characterPalette = nullptr;
    QListWidget* m_imagePalette = nullptr;
    QListWidget* m_shapePalette = nullptr;
    QListWidget* m_modelPalette = nullptr;

    // Centre
    SceneCanvas* m_canvas = nullptr;
    QLabel* m_zoomLabel = nullptr;
    QLabel* m_missingLabel = nullptr;

    // Right: layers
    QListWidget* m_layerList = nullptr;
    QPushButton* m_layerUp = nullptr;
    QPushButton* m_layerDown = nullptr;
    QPushButton* m_layerLock = nullptr;
    QPushButton* m_layerDuplicate = nullptr;
    QPushButton* m_layerDelete = nullptr;

    // Right: properties
    QStackedWidget* m_propsStack = nullptr;
    QLineEdit* m_objName = nullptr;
    QLabel* m_objKind = nullptr;
    QDoubleSpinBox* m_objX = nullptr;
    QDoubleSpinBox* m_objY = nullptr;
    QDoubleSpinBox* m_objRotation = nullptr;
    QDoubleSpinBox* m_objScale = nullptr;
    QDoubleSpinBox* m_objOpacity = nullptr;
    QDoubleSpinBox* m_objDepth = nullptr;
    QCheckBox* m_objShadow = nullptr;
    QDoubleSpinBox* m_objGlow = nullptr;
    QCheckBox* m_objFlip = nullptr;
    QWidget* m_characterRow = nullptr;
    QComboBox* m_objExpression = nullptr;
    QWidget* m_sizeRow = nullptr;
    QDoubleSpinBox* m_objWidth = nullptr;
    QDoubleSpinBox* m_objHeight = nullptr;
    QWidget* m_shapeRow = nullptr;
    QComboBox* m_objShape = nullptr;
    QPushButton* m_objFill = nullptr;
    QPushButton* m_objFill2 = nullptr;
    QPushButton* m_objFill2Clear = nullptr;
    QWidget* m_modelRow = nullptr;
    QDoubleSpinBox* m_modelYaw = nullptr;
    QDoubleSpinBox* m_modelPitch = nullptr;
    QComboBox* m_modelClip = nullptr;
    QComboBox* m_modelStyle = nullptr;
    QCheckBox* m_modelOutline = nullptr;
    QLabel* m_modelInfo = nullptr;

    QLineEdit* m_sceneName = nullptr;
    QPushButton* m_sceneBackground = nullptr;
    QComboBox* m_lightPreset = nullptr;
    QLabel* m_lightAnimated = nullptr;
    QPushButton* m_lightTint = nullptr;
    QDoubleSpinBox* m_lightAmount = nullptr;
    QDoubleSpinBox* m_lightBrightness = nullptr;
    QCheckBox* m_shadows = nullptr;
    QDoubleSpinBox* m_shadowAngle = nullptr;
    QDoubleSpinBox* m_shadowLength = nullptr;
    QDoubleSpinBox* m_shadowStrength = nullptr;
    QComboBox* m_weather = nullptr;
    QDoubleSpinBox* m_weatherAmount = nullptr;
    QDoubleSpinBox* m_wind = nullptr;
    QDoubleSpinBox* m_glow = nullptr;
    QDoubleSpinBox* m_blur = nullptr;
    QComboBox* m_transition = nullptr;
    QDoubleSpinBox* m_transitionSeconds = nullptr;
    QDoubleSpinBox* m_cameraX = nullptr;
    QDoubleSpinBox* m_cameraY = nullptr;
    QDoubleSpinBox* m_cameraZoom = nullptr;
};

} // namespace cf::ui
