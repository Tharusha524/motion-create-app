#include "ui/workspaces/SceneStudioWorkspace.h"

#include "core/scene/SceneAnimation.h"

#include "core/assets/AssetImageCache.h"
#include "core/assets/AssetManager.h"
#include "core/assets/AssetModelCache.h"
#include "core/util/FileUtils.h"
#include "model3d/ModelBuilder.h"
#include "model3d/ModelRenderer.h"
#include "core/assets/ThumbnailCache.h"
#include "core/character/CharacterLibrary.h"
#include "core/project/Project.h"
#include "core/scene/SceneLibrary.h"
#include "core/scene/SceneTemplates.h"
#include "ui/Icons.h"
#include "ui/scene/SceneCanvas.h"

#include <QAction>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

namespace cf::ui {

using namespace scene;

namespace {

constexpr int kIdRole = Qt::UserRole + 1;
constexpr int kPayloadRole = Qt::UserRole + 2;
const QSize kSceneThumb(96, 54);
const QSize kPaletteIcon(56, 56);

// Merge keys: consecutive edits of the same field of the same object form
// one undo step (e.g. holding a spin box arrow).
enum Field { FieldX = 1, FieldY, FieldRotation, FieldScale, FieldOpacity, FieldWidth, FieldHeight, FieldCamX,
             FieldCamY, FieldCamZoom, FieldDepth, FieldGlow, FieldLightAmount, FieldBrightness,
             FieldShadowAngle, FieldShadowLength, FieldShadowStrength, FieldModelYaw, FieldModelPitch,
             FieldWeatherAmount, FieldWind, FieldPictureGlow, FieldBlur, FieldTransitionSeconds };

int mergeKeyFor(const QString& objectId, Field field)
{
    return int((qHash(objectId) & 0xFFFF) * 32 + field);
}

/// List that drags its items as scene items onto the canvas.
class PaletteList : public QListWidget {
public:
    using QListWidget::QListWidget;

protected:
    QStringList mimeTypes() const override { return {kSceneItemMimeType}; }
    QMimeData* mimeData(const QList<QListWidgetItem*>& items) const override
    {
        if (items.isEmpty())
            return nullptr;
        auto* mime = new QMimeData;
        mime->setData(kSceneItemMimeType, items.first()->data(kPayloadRole).toString().toUtf8());
        return mime;
    }
};

PaletteList* makePalette(const QString& objectName, QWidget* parent)
{
    auto* list = new PaletteList(parent);
    list->setObjectName(objectName);
    list->setViewMode(QListView::IconMode);
    list->setIconSize(kPaletteIcon);
    list->setGridSize(QSize(kPaletteIcon.width() + 28, kPaletteIcon.height() + 34));
    list->setResizeMode(QListView::Adjust);
    list->setMovement(QListView::Static);
    list->setWordWrap(true);
    list->setUniformItemSizes(true);
    list->setDragEnabled(true);
    list->setDragDropMode(QAbstractItemView::DragOnly);
    list->setSelectionMode(QAbstractItemView::SingleSelection);
    return list;
}

QIcon shapeIcon(ShapeType shape)
{
    QImage img(kPaletteIcon * 2, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    SceneObject o = makeShapeObject(shape, {}, QRectF(16, 16, img.width() - 32, img.height() - 32),
                                    QColor(0x4F, 0x8C, 0xFF));
    paintObject(p, o, SceneContext{});
    p.end();
    return QIcon(QPixmap::fromImage(img));
}

void setSwatch(QPushButton* button, const QColor& color)
{
    if (!color.isValid()) {
        button->setText(QObject::tr("None"));
        button->setStyleSheet(QString());
        return;
    }
    button->setText(color.name(QColor::HexRgb).toUpper());
    const QColor text = color.lightness() > 140 ? Qt::black : Qt::white;
    button->setStyleSheet(QStringLiteral("QPushButton { background-color: %1; color: %2; }")
                              .arg(color.name(QColor::HexArgb), text.name()));
}

QDoubleSpinBox* makeSpin(QWidget* parent, double min, double max, int decimals, const QString& suffix,
                         const QString& objectName)
{
    auto* spin = new QDoubleSpinBox(parent);
    spin->setObjectName(objectName);
    spin->setRange(min, max);
    spin->setDecimals(decimals);
    spin->setSuffix(suffix);
    spin->setKeyboardTracking(false);
    spin->setAccelerated(true);
    return spin;
}

QToolButton* makeToolButton(const QString& text, const QString& tip, const QString& objectName, QWidget* parent)
{
    auto* b = new QToolButton(parent);
    b->setObjectName(objectName);
    b->setText(text);
    b->setToolTip(tip);
    b->setToolButtonStyle(Qt::ToolButtonTextOnly);
    return b;
}

} // namespace

SceneStudioWorkspace::SceneStudioWorkspace(QWidget* parent)
    : Workspace(QStringLiteral("scene"), tr("Scene Studio"), loadIcon(QStringLiteral("scene")), parent)
{
    m_thumbPool.setMaxThreadCount(1);
    m_stack = new QStackedWidget(this);

    auto* emptyPage = new QWidget(m_stack);
    {
        auto* l = new QVBoxLayout(emptyPage);
        l->setContentsMargins(40, 32, 40, 32);
        auto* title = new QLabel(tr("Scene Studio"), emptyPage);
        title->setObjectName(QStringLiteral("Heading"));
        l->addWidget(title);
        auto* text = new QLabel(tr("Open or create a project to compose scenes from your characters, images and "
                                   "simple shapes, and to set up the camera."),
                                emptyPage);
        text->setObjectName(QStringLiteral("Muted"));
        text->setWordWrap(true);
        l->addWidget(text);
        l->addStretch();
    }
    m_stack->addWidget(emptyPage);

    auto* studio = new QWidget(m_stack);
    auto* studioLayout = new QHBoxLayout(studio);
    studioLayout->setContentsMargins(12, 12, 12, 12);
    auto* splitter = new QSplitter(Qt::Horizontal, studio);
    splitter->addWidget(buildLeftPanel(splitter));
    splitter->addWidget(buildCenter(splitter));
    splitter->addWidget(buildRightPanel(splitter));
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setStretchFactor(2, 0);
    splitter->setSizes({270, 700, 330});
    studioLayout->addWidget(splitter);
    m_stack->addWidget(studio);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(m_stack);

    auto* duplicateAction = new QAction(tr("Duplicate object"), this);
    duplicateAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_D));
    duplicateAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    connect(duplicateAction, &QAction::triggered, this, [this] { duplicateSelectedObject(); });
    addAction(duplicateAction);

    setProject(nullptr);
}

SceneStudioWorkspace::~SceneStudioWorkspace()
{
    ++m_generation;
    m_thumbPool.clear();
    m_thumbPool.waitForDone();
}

// --------------------------------------------------------------------------
// Layout
// --------------------------------------------------------------------------

QWidget* SceneStudioWorkspace::buildLeftPanel(QWidget* parent)
{
    auto* panel = new QWidget(parent);
    panel->setMinimumWidth(240);
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 8, 0);

    m_newScene = new QPushButton(loadIcon(QStringLiteral("plus")), tr("New Scene"), panel);
    m_newScene->setObjectName(QStringLiteral("NewSceneButton"));
    m_newScene->setProperty("accent", true);
    m_newScene->setToolTip(tr("Start an empty scene or one of the built-in templates"));
    auto* menu = new QMenu(m_newScene);
    for (const SceneTemplate& t : sceneTemplates()) {
        QAction* a = menu->addAction(t.name);
        a->setToolTip(t.description);
        a->setData(t.id);
        connect(a, &QAction::triggered, this, [this, id = t.id] { createScene(id); });
    }
    m_newScene->setMenu(menu);
    layout->addWidget(m_newScene);

    m_sceneList = new QListWidget(panel);
    m_sceneList->setObjectName(QStringLiteral("SceneList"));
    m_sceneList->setIconSize(kSceneThumb);
    m_sceneList->setSpacing(2);
    m_sceneList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    connect(m_sceneList, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* item) {
        if (m_updating)
            return;
        m_currentId = item ? item->data(kIdRole).toString() : QString();
        refreshCurrent();
    });
    layout->addWidget(m_sceneList, 2);

    auto* sceneButtons = new QHBoxLayout();
    m_duplicateScene = new QPushButton(tr("Duplicate"), panel);
    m_duplicateScene->setObjectName(QStringLiteral("DuplicateSceneButton"));
    connect(m_duplicateScene, &QPushButton::clicked, this, [this] { duplicateCurrentScene(); });
    m_deleteScene = new QPushButton(loadIcon(QStringLiteral("trash")), tr("Delete"), panel);
    m_deleteScene->setObjectName(QStringLiteral("DeleteSceneButton"));
    connect(m_deleteScene, &QPushButton::clicked, this, [this] { deleteCurrentScene(true); });
    sceneButtons->addWidget(m_duplicateScene);
    sceneButtons->addWidget(m_deleteScene);
    layout->addLayout(sceneButtons);

    auto* addTitle = new QLabel(tr("Add to scene"), panel);
    addTitle->setObjectName(QStringLiteral("SectionTitle"));
    layout->addSpacing(6);
    layout->addWidget(addTitle);

    m_paletteTabs = new QTabWidget(panel);
    m_paletteTabs->setObjectName(QStringLiteral("AddPalette"));
    m_paletteTabs->setUsesScrollButtons(false);
    m_characterPalette = makePalette(QStringLiteral("CharacterPalette"), m_paletteTabs);
    m_imagePalette = makePalette(QStringLiteral("ImagePalette"), m_paletteTabs);
    m_shapePalette = makePalette(QStringLiteral("ShapePalette"), m_paletteTabs);
    m_modelPalette = makePalette(QStringLiteral("ModelPalette"), m_paletteTabs);
    m_paletteTabs->addTab(m_characterPalette, tr("Characters"));
    m_paletteTabs->addTab(m_imagePalette, tr("Images"));
    m_paletteTabs->addTab(m_shapePalette, tr("Shapes"));
    m_paletteTabs->addTab(m_modelPalette, tr("3D"));
    m_paletteTabs->setTabToolTip(3, tr("3D models (glTF / GLB), drawn as cartoons that can turn and move"));
    for (QListWidget* list : {m_characterPalette, m_imagePalette, m_shapePalette, m_modelPalette}) {
        connect(list, &QListWidget::itemDoubleClicked, this,
                [this](QListWidgetItem* item) { addItem(item->data(kPayloadRole).toString()); });
    }
    for (ShapeType shape : allShapeTypes()) {
        auto* item = new QListWidgetItem(shapeIcon(shape), displayName(shape), m_shapePalette);
        item->setData(kPayloadRole, QStringLiteral("shape:") + toString(shape));
        item->setToolTip(tr("Drag onto the canvas or double-click to add"));
    }
    layout->addWidget(m_paletteTabs, 3);

    auto* hint = new QLabel(tr("Drag onto the canvas, or double-click to add at the camera centre."), panel);
    hint->setObjectName(QStringLiteral("Muted"));
    hint->setWordWrap(true);
    layout->addWidget(hint);
    return panel;
}

QWidget* SceneStudioWorkspace::buildCenter(QWidget* parent)
{
    auto* center = new QWidget(parent);
    auto* layout = new QVBoxLayout(center);
    layout->setContentsMargins(8, 0, 8, 0);

    auto* bar = new QHBoxLayout();
    auto* zoomOut = makeToolButton(QStringLiteral("−"), tr("Zoom out (mouse wheel)"), QStringLiteral("ZoomOut"), center);
    auto* zoomIn = makeToolButton(QStringLiteral("+"), tr("Zoom in (mouse wheel)"), QStringLiteral("ZoomIn"), center);
    m_zoomLabel = new QLabel(center);
    m_zoomLabel->setObjectName(QStringLiteral("ZoomLabel"));
    m_zoomLabel->setMinimumWidth(48);
    m_zoomLabel->setAlignment(Qt::AlignCenter);
    auto* fit = new QPushButton(tr("Fit Camera"), center);
    fit->setObjectName(QStringLiteral("FitCameraButton"));
    fit->setToolTip(tr("Zoom the view so the whole camera frame is visible"));
    bar->addWidget(zoomOut);
    bar->addWidget(m_zoomLabel);
    bar->addWidget(zoomIn);
    bar->addWidget(fit);
    bar->addSpacing(12);
    auto* hint = new QLabel(tr("Drag the white frame's edge to move the camera"), center);
    hint->setObjectName(QStringLiteral("Muted"));
    hint->setToolTip(tr("Mouse wheel zooms the view. Space+drag or the middle mouse button pans it. Arrow keys "
                        "nudge the selected object (Shift = 10 px)."));
    bar->addWidget(hint, 1);
    layout->addLayout(bar);

    m_canvas = new SceneCanvas(center);
    m_canvas->setToolTip(tr("Click to select · drag to move · corner handles resize · round handle rotates (Shift "
                            "snaps to 15°)"));
    m_canvas->setPlaceholderText(tr("No scene selected.\n\nClick \"New Scene\" to start an empty scene or a "
                                    "template (park, night, room, beach)."));
    layout->addWidget(m_canvas, 1);

    m_missingLabel = new QLabel(center);
    m_missingLabel->setObjectName(QStringLiteral("ErrorText"));
    m_missingLabel->setWordWrap(true);
    m_missingLabel->hide();
    layout->addWidget(m_missingLabel);

    connect(zoomOut, &QToolButton::clicked, m_canvas, [this] { m_canvas->zoomBy(1 / 1.25); });
    connect(zoomIn, &QToolButton::clicked, m_canvas, [this] { m_canvas->zoomBy(1.25); });
    connect(fit, &QPushButton::clicked, m_canvas, &SceneCanvas::fitToCamera);
    connect(m_canvas, &SceneCanvas::viewZoomChanged, this,
            [this](double z) { m_zoomLabel->setText(QStringLiteral("%1 %").arg(qRound(z * 100))); });
    connect(m_canvas, &SceneCanvas::selectionChanged, this, [this] {
        if (m_updating)
            return;
        refreshLayers();
        refreshProperties();
    });
    connect(m_canvas, &SceneCanvas::objectEdited, this,
            [this](const SceneObject& o, const QString& text, int mergeKey) { applyObject(o, text, mergeKey); });
    connect(m_canvas, &SceneCanvas::cameraEdited, this, [this](const Camera& camera, const QString& text) {
        if (const Scene* s = current())
            applyScene(applyCameraEdit(*s, camera, 0, false), text);
    });
    connect(m_canvas, &SceneCanvas::deleteRequested, this, [this] { deleteSelectedObject(); });
    connect(m_canvas, &SceneCanvas::duplicateRequested, this, [this] { duplicateSelectedObject(); });
    connect(m_canvas, &SceneCanvas::itemDropped, this,
            [this](const QString& payload, const QPointF& pos) { addItem(payload, pos); });
    return center;
}

QWidget* SceneStudioWorkspace::buildRightPanel(QWidget* parent)
{
    auto* panel = new QWidget(parent);
    panel->setMinimumWidth(300);
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(8, 0, 0, 0);

    auto* layersTitle = new QLabel(tr("Layers (front at top)"), panel);
    layersTitle->setObjectName(QStringLiteral("SectionTitle"));
    layout->addWidget(layersTitle);

    m_layerList = new QListWidget(panel);
    m_layerList->setObjectName(QStringLiteral("LayerList"));
    m_layerList->setToolTip(tr("Tick to show or hide. Locked layers cannot be clicked on the canvas."));
    connect(m_layerList, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* item) {
        if (m_updating)
            return;
        // Do not rebuild the list from inside its own signal.
        m_updating = true;
        m_canvas->selectObject(item ? item->data(kIdRole).toString() : QString());
        m_updating = false;
        updateLayerButtons();
        refreshProperties();
    });
    connect(m_layerList, &QListWidget::itemChanged, this, [this](QListWidgetItem* item) {
        if (m_updating || !current())
            return;
        const QString id = item->data(kIdRole).toString();
        const bool visible = item->checkState() == Qt::Checked;
        // Applied after the signal returns: the edit rebuilds this list.
        QMetaObject::invokeMethod(
            this,
            [this, id, visible] {
                const SceneObject* o = current() ? current()->object(id) : nullptr;
                if (!o || o->visible == visible)
                    return;
                SceneObject after = *o;
                after.visible = visible;
                applyObject(after, visible ? tr("Show \"%1\"").arg(o->name) : tr("Hide \"%1\"").arg(o->name));
            },
            Qt::QueuedConnection);
    });
    layout->addWidget(m_layerList, 2);

    auto makeLayerButton = [panel](const QString& text, const QString& tip, const QString& name) {
        auto* b = new QPushButton(text, panel);
        b->setObjectName(name);
        b->setToolTip(tip);
        return b;
    };
    m_layerUp = makeLayerButton(tr("Forward"), tr("Move the layer towards the front"), QStringLiteral("LayerUp"));
    m_layerDown = makeLayerButton(tr("Back"), tr("Move the layer towards the back"), QStringLiteral("LayerDown"));
    m_layerLock = makeLayerButton(tr("Lock"), tr("Lock or unlock the layer. Locked layers cannot be clicked or "
                                                 "dragged on the canvas."),
                                  QStringLiteral("LayerLock"));
    m_layerLock->setCheckable(true);
    m_layerDuplicate =
        makeLayerButton(tr("Duplicate"), tr("Duplicate the object (Ctrl+D)"), QStringLiteral("LayerDuplicate"));
    m_layerDelete = makeLayerButton(tr("Delete"), tr("Delete the object (Delete)"), QStringLiteral("LayerDelete"));
    connect(m_layerUp, &QPushButton::clicked, this, [this] { moveSelectedObject(+1); });
    connect(m_layerDown, &QPushButton::clicked, this, [this] { moveSelectedObject(-1); });
    connect(m_layerLock, &QPushButton::clicked, this, [this](bool on) { setSelectedLocked(on); });
    connect(m_layerDuplicate, &QPushButton::clicked, this, [this] { duplicateSelectedObject(); });
    connect(m_layerDelete, &QPushButton::clicked, this, [this] { deleteSelectedObject(); });
    auto* layerRow1 = new QHBoxLayout();
    layerRow1->addWidget(m_layerUp);
    layerRow1->addWidget(m_layerDown);
    layerRow1->addWidget(m_layerLock);
    auto* layerRow2 = new QHBoxLayout();
    layerRow2->addWidget(m_layerDuplicate);
    layerRow2->addWidget(m_layerDelete);
    layout->addLayout(layerRow1);
    layout->addLayout(layerRow2);

    auto* propsTitle = new QLabel(tr("Properties"), panel);
    propsTitle->setObjectName(QStringLiteral("SectionTitle"));
    layout->addSpacing(6);
    layout->addWidget(propsTitle);

    m_propsStack = new QStackedWidget(panel);
    m_propsStack->setObjectName(QStringLiteral("PropertiesStack"));
    m_propsStack->addWidget(buildSceneProperties(m_propsStack));
    m_propsStack->addWidget(buildObjectProperties(m_propsStack));

    auto* scroll = new QScrollArea(panel);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(m_propsStack);
    layout->addWidget(scroll, 3);
    return panel;
}

QWidget* SceneStudioWorkspace::buildSceneProperties(QWidget* parent)
{
    auto* page = new QWidget(parent);
    auto* form = new QFormLayout(page);
    form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);

    m_sceneName = new QLineEdit(page);
    m_sceneName->setObjectName(QStringLiteral("SceneName"));
    m_sceneName->setMaxLength(kMaxSceneNameLength);
    connect(m_sceneName, &QLineEdit::editingFinished, this, [this] {
        if (m_updating || !current())
            return;
        if (!renameCurrentScene(m_sceneName->text()))
            m_sceneName->setText(current() ? current()->name : QString());
    });
    form->addRow(tr("Name"), m_sceneName);

    m_sceneBackground = new QPushButton(page);
    m_sceneBackground->setObjectName(QStringLiteral("SceneBackground"));
    m_sceneBackground->setToolTip(tr("Colour behind everything in the scene"));
    connect(m_sceneBackground, &QPushButton::clicked, this, [this] {
        const Scene* s = current();
        if (!s)
            return;
        const QColor c = QColorDialog::getColor(s->background, this, tr("Background Colour"));
        if (!c.isValid() || !current())
            return;
        Scene after = *current();
        after.background = c;
        applyScene(after, tr("Change background colour"));
    });
    form->addRow(tr("Background"), m_sceneBackground);

    // Lighting (TD-030)
    auto* lightTitle = new QLabel(tr("Lighting"), page);
    lightTitle->setObjectName(QStringLiteral("SectionTitle"));
    form->addRow(lightTitle);
    m_lightAnimated = new QLabel(tr("The light changes during this scene (see the Light row in the Animation "
                                    "Studio). These are its values at the start."),
                                 page);
    m_lightAnimated->setObjectName(QStringLiteral("LightIsAnimated"));
    m_lightAnimated->setWordWrap(true);
    m_lightAnimated->hide();
    form->addRow(m_lightAnimated);
    // Edits the light as it is at the start (frame 0, what this studio
    // shows): keyed values get a key there, the rest change the scene's light.
    auto editLight = [this](const std::function<void(Lighting&)>& change, const QString& text, int mergeKey = -1) {
        if (m_updating || !current())
            return;
        Lighting light = shownScene()->lighting;
        change(light);
        if (light == shownScene()->lighting)
            return;
        applyScene(applyLightingEdit(*current(), light, 0, false), text, mergeKey);
    };
    m_lightPreset = new QComboBox(page);
    m_lightPreset->setObjectName(QStringLiteral("LightingPreset"));
    m_lightPreset->setToolTip(tr("The time of day and kind of light. Changes the colours and the shadows."));
    for (const LightingPreset& lp : lightingPresets()) {
        m_lightPreset->addItem(lp.name, lp.id);
        m_lightPreset->setItemData(m_lightPreset->count() - 1, lp.description, Qt::ToolTipRole);
    }
    m_lightPreset->addItem(tr("Custom"), QString());
    connect(m_lightPreset, &QComboBox::activated, this, [this, editLight] {
        const QString id = m_lightPreset->currentData().toString();
        if (id.isEmpty())
            return; // "Custom" is shown, not chosen
        editLight(
            [id](Lighting& l) {
                const double angle = l.shadowAngle;
                l = lightingPreset(id);
                l.shadowAngle = angle; // keep the direction the user chose
            },
            tr("Change lighting"));
    });
    form->addRow(tr("Light"), m_lightPreset);

    m_lightTint = new QPushButton(page);
    m_lightTint->setObjectName(QStringLiteral("LightTint"));
    m_lightTint->setToolTip(tr("Colour of the light"));
    connect(m_lightTint, &QPushButton::clicked, this, [this, editLight] {
        if (!current())
            return;
        const QColor start = current()->lighting.tint.isValid() ? current()->lighting.tint : QColor(Qt::white);
        const QColor c = QColorDialog::getColor(start, this, tr("Light Colour"));
        if (c.isValid())
            editLight([c](Lighting& l) { l.tint = c; }, tr("Change light colour"));
    });
    form->addRow(tr("Light colour"), m_lightTint);
    m_lightAmount = makeSpin(page, 0, 100, 0, QStringLiteral(" %"), QStringLiteral("LightAmount"));
    m_lightAmount->setSingleStep(5);
    m_lightAmount->setToolTip(tr("How strongly the light colours the picture"));
    connect(m_lightAmount, &QDoubleSpinBox::valueChanged, this, [this, editLight](double v) {
        editLight([v](Lighting& l) { l.tintAmount = v / 100.0; }, tr("Change light"), mergeKeyFor(m_currentId, FieldLightAmount));
    });
    form->addRow(tr("Colour strength"), m_lightAmount);
    m_lightBrightness = makeSpin(page, kMinBrightness * 100, kMaxBrightness * 100, 0, QStringLiteral(" %"),
                                 QStringLiteral("LightBrightness"));
    m_lightBrightness->setSingleStep(5);
    connect(m_lightBrightness, &QDoubleSpinBox::valueChanged, this, [this, editLight](double v) {
        editLight([v](Lighting& l) { l.brightness = v / 100.0; }, tr("Change brightness"),
                  mergeKeyFor(m_currentId, FieldBrightness));
    });
    form->addRow(tr("Brightness"), m_lightBrightness);

    m_shadows = new QCheckBox(tr("Shadows"), page);
    m_shadows->setObjectName(QStringLiteral("ShadowsCheck"));
    m_shadows->setToolTip(tr("Characters and objects marked \"Casts a shadow\" draw a shadow on the ground"));
    connect(m_shadows, &QCheckBox::toggled, this, [editLight](bool on) {
        editLight([on](Lighting& l) { l.shadows = on; }, on ? tr("Turn shadows on") : tr("Turn shadows off"));
    });
    form->addRow(QString(), m_shadows);
    m_shadowAngle = makeSpin(page, -kMaxShadowAngle, kMaxShadowAngle, 0, QStringLiteral("°"),
                             QStringLiteral("ShadowAngle"));
    m_shadowAngle->setSingleStep(5);
    m_shadowAngle->setToolTip(tr("Where shadows fall: 0° = straight back, negative = to the left, positive = to the "
                                 "right (put the light on the other side)"));
    connect(m_shadowAngle, &QDoubleSpinBox::valueChanged, this, [this, editLight](double v) {
        editLight([v](Lighting& l) { l.shadowAngle = v; }, tr("Change shadow direction"),
                  mergeKeyFor(m_currentId, FieldShadowAngle));
    });
    form->addRow(tr("Shadow direction"), m_shadowAngle);
    m_shadowLength = makeSpin(page, kMinShadowLength * 100, kMaxShadowLength * 100, 0, QStringLiteral(" %"),
                              QStringLiteral("ShadowLength"));
    m_shadowLength->setSingleStep(10);
    m_shadowLength->setToolTip(tr("Long shadows for a low sun (morning, evening), short for midday or a lamp above"));
    connect(m_shadowLength, &QDoubleSpinBox::valueChanged, this, [this, editLight](double v) {
        editLight([v](Lighting& l) { l.shadowLength = v / 100.0; }, tr("Change shadow length"),
                  mergeKeyFor(m_currentId, FieldShadowLength));
    });
    form->addRow(tr("Shadow length"), m_shadowLength);
    m_shadowStrength = makeSpin(page, 0, 100, 0, QStringLiteral(" %"), QStringLiteral("ShadowStrength"));
    m_shadowStrength->setSingleStep(5);
    connect(m_shadowStrength, &QDoubleSpinBox::valueChanged, this, [this, editLight](double v) {
        editLight([v](Lighting& l) { l.shadowOpacity = v / 100.0; }, tr("Change shadow darkness"),
                  mergeKeyFor(m_currentId, FieldShadowStrength));
    });
    form->addRow(tr("Shadow darkness"), m_shadowStrength);

    // Effects (TD-047)
    auto* fxTitle = new QLabel(tr("Effects"), page);
    fxTitle->setObjectName(QStringLiteral("SectionTitle"));
    form->addRow(fxTitle);
    auto editScene = [this](const std::function<void(Scene&)>& change, const QString& text, int mergeKey = -1) {
        if (m_updating || !current())
            return;
        Scene after = *current();
        change(after);
        if (after == *current())
            return;
        applyScene(after, text, mergeKey);
    };
    m_weather = new QComboBox(page);
    m_weather->setObjectName(QStringLiteral("WeatherKind"));
    m_weather->setToolTip(tr("Rain, snow, falling leaves … drawn over the whole scene"));
    for (WeatherKind k : allWeatherKinds())
        m_weather->addItem(displayName(k), toString(k));
    connect(m_weather, &QComboBox::activated, this, [this, editScene] {
        const WeatherKind k = weatherFromString(m_weather->currentData().toString());
        editScene([k](Scene& s) { s.weather.kind = k; }, tr("Change weather"));
    });
    form->addRow(tr("Weather"), m_weather);
    m_weatherAmount = makeSpin(page, 0, 100, 0, QStringLiteral(" %"), QStringLiteral("WeatherAmount"));
    m_weatherAmount->setSingleStep(10);
    m_weatherAmount->setToolTip(tr("How much rain, snow …"));
    connect(m_weatherAmount, &QDoubleSpinBox::valueChanged, this, [this, editScene](double v) {
        editScene([v](Scene& s) { s.weather.amount = v / 100.0; }, tr("Change weather"),
                  mergeKeyFor(m_currentId, FieldWeatherAmount));
    });
    form->addRow(tr("Amount"), m_weatherAmount);
    m_wind = makeSpin(page, -100, 100, 0, QStringLiteral(" %"), QStringLiteral("WeatherWind"));
    m_wind->setSingleStep(10);
    m_wind->setToolTip(tr("Wind: negative blows to the left, positive to the right"));
    connect(m_wind, &QDoubleSpinBox::valueChanged, this, [this, editScene](double v) {
        editScene([v](Scene& s) { s.weather.wind = v / 100.0; }, tr("Change wind"), mergeKeyFor(m_currentId, FieldWind));
    });
    form->addRow(tr("Wind"), m_wind);
    m_glow = makeSpin(page, 0, 100, 0, QStringLiteral(" %"), QStringLiteral("PictureGlow"));
    m_glow->setSingleStep(10);
    m_glow->setToolTip(tr("Bright parts shine softly (magic, dreams, sunny days)"));
    connect(m_glow, &QDoubleSpinBox::valueChanged, this, [this, editScene](double v) {
        editScene([v](Scene& s) { s.effects.glow = v / 100.0; }, tr("Change glow"), mergeKeyFor(m_currentId, FieldPictureGlow));
    });
    form->addRow(tr("Glow"), m_glow);
    m_blur = makeSpin(page, 0, 100, 0, QStringLiteral(" %"), QStringLiteral("PictureBlur"));
    m_blur->setSingleStep(10);
    m_blur->setToolTip(tr("A soft, dreamy picture (memories, waking up)"));
    connect(m_blur, &QDoubleSpinBox::valueChanged, this, [this, editScene](double v) {
        editScene([v](Scene& s) { s.effects.blur = v / 100.0; }, tr("Change blur"), mergeKeyFor(m_currentId, FieldBlur));
    });
    form->addRow(tr("Blur"), m_blur);
    m_transition = new QComboBox(page);
    m_transition->setObjectName(QStringLiteral("TransitionKind"));
    m_transition->setToolTip(tr("How this scene starts after the scene before it in the film"));
    for (TransitionKind k : allTransitionKinds())
        m_transition->addItem(displayName(k), toString(k));
    connect(m_transition, &QComboBox::activated, this, [this, editScene] {
        const TransitionKind k = transitionFromString(m_transition->currentData().toString());
        editScene([k](Scene& s) { s.transitionIn.kind = k; }, tr("Change transition"));
    });
    form->addRow(tr("Starts with"), m_transition);
    m_transitionSeconds = makeSpin(page, 0.1, kMaxTransitionSeconds, 1, QStringLiteral(" s"),
                                   QStringLiteral("TransitionSeconds"));
    m_transitionSeconds->setSingleStep(0.1);
    connect(m_transitionSeconds, &QDoubleSpinBox::valueChanged, this, [this, editScene](double v) {
        editScene([v](Scene& s) { s.transitionIn.seconds = v; }, tr("Change transition"),
                  mergeKeyFor(m_currentId, FieldTransitionSeconds));
    });
    form->addRow(tr("Transition time"), m_transitionSeconds);

    auto* camTitle = new QLabel(tr("Camera"), page);
    camTitle->setObjectName(QStringLiteral("SectionTitle"));
    form->addRow(camTitle);
    m_cameraX = makeSpin(page, -kMaxCoordinate, kMaxCoordinate, 0, QStringLiteral(" px"), QStringLiteral("CameraX"));
    m_cameraY = makeSpin(page, -kMaxCoordinate, kMaxCoordinate, 0, QStringLiteral(" px"), QStringLiteral("CameraY"));
    m_cameraZoom = makeSpin(page, kMinCameraZoom * 100, kMaxCameraZoom * 100, 0, QStringLiteral(" %"),
                            QStringLiteral("CameraZoom"));
    m_cameraZoom->setSingleStep(5);
    m_cameraX->setToolTip(tr("Centre of the camera frame"));
    m_cameraZoom->setToolTip(tr("Higher zoom shows less of the scene, larger"));
    auto cameraEdit = [this](Field field) {
        if (m_updating || !current())
            return;
        Camera camera = shownScene()->camera;
        camera.center = QPointF(m_cameraX->value(), m_cameraY->value());
        camera.zoom = m_cameraZoom->value() / 100.0;
        applyScene(applyCameraEdit(*current(), camera, 0, false),
                   field == FieldCamZoom ? tr("Zoom camera") : tr("Move camera"), mergeKeyFor(m_currentId, field));
    };
    connect(m_cameraX, &QDoubleSpinBox::valueChanged, this, [cameraEdit] { cameraEdit(FieldCamX); });
    connect(m_cameraY, &QDoubleSpinBox::valueChanged, this, [cameraEdit] { cameraEdit(FieldCamY); });
    connect(m_cameraZoom, &QDoubleSpinBox::valueChanged, this, [cameraEdit] { cameraEdit(FieldCamZoom); });
    form->addRow(tr("Centre X"), m_cameraX);
    form->addRow(tr("Centre Y"), m_cameraY);
    form->addRow(tr("Zoom"), m_cameraZoom);

    auto* reset = new QPushButton(tr("Reset Camera"), page);
    reset->setObjectName(QStringLiteral("ResetCameraButton"));
    reset->setToolTip(tr("Frame the video area at 100 % zoom"));
    connect(reset, &QPushButton::clicked, this, [this] {
        if (!current() || !m_project)
            return;
        Camera camera = shownScene()->camera;
        camera.center = QPointF(m_project->manifest().video.width / 2.0, m_project->manifest().video.height / 2.0);
        camera.zoom = 1.0;
        if (applyScene(applyCameraEdit(*current(), camera, 0, false), tr("Reset camera")))
            m_canvas->fitToCamera();
    });
    form->addRow(QString(), reset);

    auto* tip = new QLabel(tr("Select an object on the canvas or in the layer list to edit it."), page);
    tip->setObjectName(QStringLiteral("Muted"));
    tip->setWordWrap(true);
    form->addRow(tip);
    return page;
}

QWidget* SceneStudioWorkspace::buildObjectProperties(QWidget* parent)
{
    auto* page = new QWidget(parent);
    auto* form = new QFormLayout(page);
    form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);

    m_objKind = new QLabel(page);
    m_objKind->setObjectName(QStringLiteral("Muted"));
    form->addRow(m_objKind);

    m_objName = new QLineEdit(page);
    m_objName->setObjectName(QStringLiteral("ObjectName"));
    m_objName->setMaxLength(100);
    connect(m_objName, &QLineEdit::editingFinished, this, [this] {
        const SceneObject* o = selectedObject();
        if (m_updating || !o)
            return;
        const QString name = m_objName->text().trimmed();
        if (name.isEmpty() || name == o->name) {
            m_objName->setText(o->name);
            return;
        }
        editSelected([name](SceneObject& x) { x.name = name; }, tr("Rename object"));
    });
    form->addRow(tr("Name"), m_objName);

    m_objX = makeSpin(page, -kMaxCoordinate, kMaxCoordinate, 0, QStringLiteral(" px"), QStringLiteral("ObjectX"));
    m_objY = makeSpin(page, -kMaxCoordinate, kMaxCoordinate, 0, QStringLiteral(" px"), QStringLiteral("ObjectY"));
    m_objRotation = makeSpin(page, -180, 180, 1, QStringLiteral("°"), QStringLiteral("ObjectRotation"));
    m_objRotation->setWrapping(true);
    m_objScale = makeSpin(page, kMinObjectScale * 100, kMaxObjectScale * 100, 0, QStringLiteral(" %"),
                          QStringLiteral("ObjectScale"));
    m_objScale->setSingleStep(5);
    m_objOpacity = makeSpin(page, 0, 100, 0, QStringLiteral(" %"), QStringLiteral("ObjectOpacity"));
    m_objOpacity->setSingleStep(5);
    m_objDepth = makeSpin(page, kMinDepth, kMaxDepth, 2, QString(), QStringLiteral("ObjectDepth"));
    m_objDepth->setSingleStep(0.1);
    m_objDepth->setToolTip(tr("Parallax: how much the object follows the camera when it moves during the "
                              "animation.\n1 = normal, 0 = stays put (sky), 0.2–0.8 = far away (moves less), "
                              "above 1 = close in front (moves more)."));

    auto numeric = [this](QDoubleSpinBox* spin, Field field, const QString& text,
                          std::function<void(SceneObject&, double)> apply) {
        connect(spin, &QDoubleSpinBox::valueChanged, this, [this, field, text, apply](double v) {
            const SceneObject* o = selectedObject();
            if (m_updating || !o)
                return;
            editSelected([apply, v](SceneObject& x) { apply(x, v); }, text, mergeKeyFor(o->id, field));
        });
    };
    numeric(m_objX, FieldX, tr("Move object"), [](SceneObject& o, double v) { o.position.setX(v); });
    numeric(m_objY, FieldY, tr("Move object"), [](SceneObject& o, double v) { o.position.setY(v); });
    numeric(m_objRotation, FieldRotation, tr("Rotate object"), [](SceneObject& o, double v) { o.rotation = v; });
    numeric(m_objScale, FieldScale, tr("Resize object"), [](SceneObject& o, double v) { o.scale = v / 100.0; });
    numeric(m_objOpacity, FieldOpacity, tr("Change opacity"), [](SceneObject& o, double v) { o.opacity = v / 100.0; });
    numeric(m_objDepth, FieldDepth, tr("Change depth"), [](SceneObject& o, double v) { o.depth = v; });

    auto* posRow = new QHBoxLayout();
    posRow->addWidget(m_objX);
    posRow->addWidget(m_objY);
    form->addRow(tr("Position"), posRow);
    form->addRow(tr("Rotation"), m_objRotation);
    form->addRow(tr("Scale"), m_objScale);
    form->addRow(tr("Opacity"), m_objOpacity);
    form->addRow(tr("Depth"), m_objDepth);

    m_objShadow = new QCheckBox(tr("Casts a shadow"), page);
    m_objShadow->setObjectName(QStringLiteral("ObjectShadow"));
    m_objShadow->setToolTip(tr("Draws a shadow on the ground when the scene's lighting has shadows. Best for things "
                               "standing on the ground."));
    connect(m_objShadow, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_updating)
            editSelected([on](SceneObject& o) { o.castShadow = on; }, tr("Change shadow"));
    });
    form->addRow(QString(), m_objShadow);
    m_objGlow = makeSpin(page, 0, 100, 0, QStringLiteral(" %"), QStringLiteral("ObjectGlow"));
    m_objGlow->setSingleStep(10);
    m_objGlow->setToolTip(tr("Makes the object a light (lamp, moon, sun): it glows and lights up what is around it"));
    numeric(m_objGlow, FieldGlow, tr("Change glow"), [](SceneObject& o, double v) { o.glow = v / 100.0; });
    form->addRow(tr("Glow"), m_objGlow);

    m_objFlip = new QCheckBox(tr("Mirror horizontally"), page);
    m_objFlip->setObjectName(QStringLiteral("ObjectFlip"));
    connect(m_objFlip, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_updating)
            editSelected([on](SceneObject& o) { o.flipped = on; }, tr("Flip object"));
    });
    form->addRow(QString(), m_objFlip);

    // Character
    m_characterRow = new QWidget(page);
    {
        auto* l = new QFormLayout(m_characterRow);
        l->setContentsMargins(0, 0, 0, 0);
        m_objExpression = new QComboBox(m_characterRow);
        m_objExpression->setObjectName(QStringLiteral("ObjectExpression"));
        connect(m_objExpression, &QComboBox::activated, this, [this] {
            const QString id = m_objExpression->currentData().toString();
            editSelected([id](SceneObject& o) { o.expressionId = id; }, tr("Change expression"));
        });
        l->addRow(tr("Expression"), m_objExpression);
    }
    form->addRow(m_characterRow);

    // Image and shape size
    m_sizeRow = new QWidget(page);
    {
        auto* l = new QFormLayout(m_sizeRow);
        l->setContentsMargins(0, 0, 0, 0);
        m_objWidth = makeSpin(m_sizeRow, 1, kMaxObjectSize, 0, QStringLiteral(" px"), QStringLiteral("ObjectWidth"));
        m_objHeight = makeSpin(m_sizeRow, 1, kMaxObjectSize, 0, QStringLiteral(" px"), QStringLiteral("ObjectHeight"));
        numeric(m_objWidth, FieldWidth, tr("Resize object"), [](SceneObject& o, double v) { o.size.setWidth(v); });
        numeric(m_objHeight, FieldHeight, tr("Resize object"), [](SceneObject& o, double v) { o.size.setHeight(v); });
        auto* row = new QHBoxLayout();
        row->addWidget(m_objWidth);
        row->addWidget(m_objHeight);
        l->addRow(tr("Size"), row);
    }
    form->addRow(m_sizeRow);

    // Shape
    m_shapeRow = new QWidget(page);
    {
        auto* l = new QFormLayout(m_shapeRow);
        l->setContentsMargins(0, 0, 0, 0);
        m_objShape = new QComboBox(m_shapeRow);
        m_objShape->setObjectName(QStringLiteral("ObjectShape"));
        for (ShapeType s : allShapeTypes())
            m_objShape->addItem(displayName(s), toString(s));
        connect(m_objShape, &QComboBox::activated, this, [this] {
            const ShapeType shape = allShapeTypes().value(m_objShape->currentIndex(), ShapeType::Rectangle);
            editSelected([shape](SceneObject& o) { o.shape = shape; }, tr("Change shape"));
        });
        l->addRow(tr("Shape"), m_objShape);

        m_objFill = new QPushButton(m_shapeRow);
        m_objFill->setObjectName(QStringLiteral("ObjectFill"));
        connect(m_objFill, &QPushButton::clicked, this, [this] { chooseColor(false); });
        l->addRow(tr("Colour"), m_objFill);

        auto* gradRow = new QHBoxLayout();
        m_objFill2 = new QPushButton(m_shapeRow);
        m_objFill2->setObjectName(QStringLiteral("ObjectFill2"));
        m_objFill2->setToolTip(tr("Bottom colour of a top-to-bottom gradient"));
        connect(m_objFill2, &QPushButton::clicked, this, [this] { chooseColor(true); });
        m_objFill2Clear = new QPushButton(tr("Solid"), m_shapeRow);
        m_objFill2Clear->setObjectName(QStringLiteral("ObjectFill2Clear"));
        m_objFill2Clear->setToolTip(tr("Remove the gradient"));
        connect(m_objFill2Clear, &QPushButton::clicked, this,
                [this] { editSelected([](SceneObject& o) { o.fill2 = QColor(); }, tr("Remove gradient")); });
        gradRow->addWidget(m_objFill2, 1);
        gradRow->addWidget(m_objFill2Clear);
        l->addRow(tr("Gradient"), gradRow);
    }
    form->addRow(m_shapeRow);

    // 3D model (TD-033)
    m_modelRow = new QWidget(page);
    {
        auto* l = new QFormLayout(m_modelRow);
        l->setContentsMargins(0, 0, 0, 0);
        m_modelYaw = makeSpin(m_modelRow, -360, 360, 0, QStringLiteral("°"), QStringLiteral("ModelYaw"));
        m_modelYaw->setWrapping(true);
        m_modelYaw->setSingleStep(15);
        m_modelYaw->setToolTip(tr("Turns the model round: 0° shows its front, 90° its side, 180° its back"));
        numeric(m_modelYaw, FieldModelYaw, tr("Turn 3D model"), [](SceneObject& o, double v) { o.modelYaw = v; });
        l->addRow(tr("Turn"), m_modelYaw);
        m_modelPitch = makeSpin(m_modelRow, -kMaxModelPitch, kMaxModelPitch, 0, QStringLiteral("°"),
                                QStringLiteral("ModelPitch"));
        m_modelPitch->setSingleStep(5);
        m_modelPitch->setToolTip(tr("Seen from above (more) or from below (less)"));
        numeric(m_modelPitch, FieldModelPitch, tr("Tilt 3D model"), [](SceneObject& o, double v) { o.modelPitch = v; });
        l->addRow(tr("Tilt"), m_modelPitch);
        m_modelClip = new QComboBox(m_modelRow);
        m_modelClip->setObjectName(QStringLiteral("ModelClip"));
        m_modelClip->setToolTip(tr("A motion stored in the model file; it plays (and repeats) along the timeline"));
        connect(m_modelClip, &QComboBox::activated, this, [this] {
            const QString clip = m_modelClip->currentData().toString();
            editSelected([clip](SceneObject& o) { o.modelClip = clip; }, tr("Change 3D motion"));
        });
        l->addRow(tr("Motion"), m_modelClip);
        m_modelStyle = new QComboBox(m_modelRow);
        m_modelStyle->setObjectName(QStringLiteral("ModelStyle"));
        for (model3d::Style st : model3d::allStyles())
            m_modelStyle->addItem(model3d::displayName(st), st == model3d::Style::Toon ? QString() : model3d::toString(st));
        connect(m_modelStyle, &QComboBox::activated, this, [this] {
            const QString style = m_modelStyle->currentData().toString();
            editSelected([style](SceneObject& o) { o.modelStyle = style; }, tr("Change 3D look"));
        });
        l->addRow(tr("Look"), m_modelStyle);
        m_modelOutline = new QCheckBox(tr("Cartoon outline"), m_modelRow);
        m_modelOutline->setObjectName(QStringLiteral("ModelOutline"));
        connect(m_modelOutline, &QCheckBox::toggled, this, [this](bool on) {
            if (!m_updating)
                editSelected([on](SceneObject& o) { o.modelOutline = on; }, tr("Change outline"));
        });
        l->addRow(QString(), m_modelOutline);
        m_modelInfo = new QLabel(m_modelRow);
        m_modelInfo->setObjectName(QStringLiteral("ModelInfo"));
        m_modelInfo->setWordWrap(true);
        l->addRow(m_modelInfo);
    }
    form->addRow(m_modelRow);

    auto* alignTitle = new QLabel(tr("Align to camera"), page);
    alignTitle->setObjectName(QStringLiteral("SectionTitle"));
    form->addRow(alignTitle);
    auto* alignRow = new QHBoxLayout();
    auto* centerH = new QPushButton(tr("Centre ↔"), page);
    centerH->setObjectName(QStringLiteral("AlignCenterH"));
    centerH->setToolTip(tr("Centre horizontally in the camera frame"));
    auto* centerV = new QPushButton(tr("Centre ↕"), page);
    centerV->setObjectName(QStringLiteral("AlignCenterV"));
    centerV->setToolTip(tr("Centre vertically in the camera frame"));
    auto* fill = new QPushButton(tr("Fill"), page);
    fill->setObjectName(QStringLiteral("AlignFill"));
    fill->setToolTip(tr("Cover the whole camera frame (images and shapes), e.g. for a background"));
    connect(centerH, &QPushButton::clicked, this, [this] { alignSelected(QStringLiteral("center-h")); });
    connect(centerV, &QPushButton::clicked, this, [this] { alignSelected(QStringLiteral("center-v")); });
    connect(fill, &QPushButton::clicked, this, [this] { alignSelected(QStringLiteral("fill")); });
    alignRow->addWidget(centerH);
    alignRow->addWidget(centerV);
    alignRow->addWidget(fill);
    form->addRow(alignRow);
    return page;
}

// --------------------------------------------------------------------------
// Project
// --------------------------------------------------------------------------

void SceneStudioWorkspace::setProject(Project* project)
{
    if (m_project) {
        disconnect(&m_project->scenes(), nullptr, this, nullptr);
        disconnect(&m_project->characters(), nullptr, this, nullptr);
        disconnect(m_project, nullptr, this, nullptr);
    }
    ++m_generation;
    m_thumbPool.clear();
    m_project = project;
    m_currentId.clear();
    m_thumbnails.clear();
    m_stack->setCurrentIndex(project ? 1 : 0);
    m_canvas->setScene(std::nullopt);
    m_canvas->setContext(makeContext());

    if (project) {
        SceneLibrary& lib = project->scenes();
        connect(&lib, &SceneLibrary::sceneAdded, this, [this] { reloadScenes(); });
        connect(&lib, &SceneLibrary::sceneRemoved, this, [this] { reloadScenes(); });
        connect(&lib, &SceneLibrary::libraryReset, this, [this] { reloadScenes(); });
        connect(&lib, &SceneLibrary::sceneChanged, this, [this] { reloadScenes(); });

        auto charactersChanged = [this] {
            reloadPalettes();
            refreshCurrent();
        };
        character::CharacterLibrary& chars = project->characters();
        connect(&chars, &character::CharacterLibrary::characterAdded, this, charactersChanged);
        connect(&chars, &character::CharacterLibrary::characterRemoved, this, charactersChanged);
        connect(&chars, &character::CharacterLibrary::characterChanged, this, charactersChanged);
        connect(&chars, &character::CharacterLibrary::libraryReset, this, charactersChanged);
        connect(project, &Project::metadataChanged, this, [this] {
            m_canvas->setContext(makeContext());
            m_thumbnails.clear();
            reloadScenes();
        });
    }
    reloadPalettes();
    reloadScenes();
}

void SceneStudioWorkspace::activated()
{
    if (!m_project)
        return;
    // Characters or images may have been added or removed elsewhere.
    reloadPalettes();
    refreshCurrent();
}

SceneContext SceneStudioWorkspace::makeContext() const
{
    SceneContext ctx;
    QPointer<Project> project = m_project;
    if (project)
        ctx.videoSize = QSizeF(project->manifest().video.width, project->manifest().video.height);
    ctx.characters = [project](const QString& id) -> const character::Character* {
        return project ? project->characters().find(id) : nullptr;
    };
    ctx.images = [project](const QString& id) { return project ? project->assetImages().image(id) : QImage(); };
    ctx.models = [project](const QString& id) -> std::shared_ptr<const model3d::Model> {
        return project ? project->assetModels().model(id) : nullptr;
    };
    if (project)
        ctx.fps = project->manifest().video.fps;
    return ctx;
}

const Scene* SceneStudioWorkspace::current() const
{
    return (m_project && !m_currentId.isEmpty()) ? m_project->scenes().find(m_currentId) : nullptr;
}

QString SceneStudioWorkspace::currentSceneId() const { return current() ? m_currentId : QString(); }

const Scene* SceneStudioWorkspace::shownScene() const
{
    const Scene* s = current();
    if (!s || s->animation.isEmpty())
        return s;
    // Scene Studio shows (and edits) the first frame of the animation.
    m_shown = sceneAtFrame(*s, 0);
    return &m_shown;
}

const SceneObject* SceneStudioWorkspace::selectedObject() const
{
    const Scene* s = shownScene();
    return s ? s->object(m_canvas->selectedObjectId()) : nullptr;
}

QString SceneStudioWorkspace::selectedObjectId() const
{
    return selectedObject() ? m_canvas->selectedObjectId() : QString();
}

void SceneStudioWorkspace::selectObject(const QString& id) { m_canvas->selectObject(id); }

void SceneStudioWorkspace::selectScene(const QString& id)
{
    for (int i = 0; i < m_sceneList->count(); ++i) {
        if (m_sceneList->item(i)->data(kIdRole).toString() == id) {
            m_sceneList->setCurrentRow(i);
            return;
        }
    }
}

// --------------------------------------------------------------------------
// Lists
// --------------------------------------------------------------------------

QIcon SceneStudioWorkspace::sceneThumbnail(const Scene& s)
{
    const QString key = s.id + s.modifiedUtc.toString(Qt::ISODateWithMs);
    auto it = m_thumbnails.find(key);
    if (it != m_thumbnails.end())
        return it.value();
    const SceneContext ctx = makeContext();
    QSize size = kSceneThumb;
    if (ctx.videoSize.width() > 0 && ctx.videoSize.height() > 0) {
        const QSizeF fitted = ctx.videoSize.scaled(QSizeF(kSceneThumb), Qt::KeepAspectRatio);
        size = fitted.toSize().expandedTo(QSize(8, 8));
    }
    const qreal dpr = devicePixelRatioF();
    QImage img = renderCameraFrame(s, ctx, size * dpr);
    img.setDevicePixelRatio(dpr);
    const QIcon icon(QPixmap::fromImage(img));
    if (m_thumbnails.size() > 256)
        m_thumbnails.clear();
    m_thumbnails.insert(key, icon);
    return icon;
}

void SceneStudioWorkspace::reloadScenes()
{
    if (m_updating)
        return;
    m_updating = true;
    m_sceneList->clear();
    QListWidgetItem* toSelect = nullptr;
    if (m_project) {
        for (const Scene& s : m_project->scenes().scenes()) {
            auto* item = new QListWidgetItem(sceneThumbnail(s), s.name, m_sceneList);
            item->setData(kIdRole, s.id);
            item->setToolTip(tr("%1 · %n object(s)", nullptr, int(s.objects.size())).arg(s.name));
            if (s.id == m_currentId)
                toSelect = item;
        }
    }
    if (!toSelect && m_sceneList->count() > 0)
        toSelect = m_sceneList->item(0);
    if (toSelect) {
        m_sceneList->setCurrentItem(toSelect);
        m_currentId = toSelect->data(kIdRole).toString();
    } else {
        m_currentId.clear();
    }
    m_updating = false;
    refreshCurrent();
}

void SceneStudioWorkspace::reloadPalettes()
{
    m_characterPalette->clear();
    m_imagePalette->clear();
    m_modelPalette->clear();
    if (!m_project)
        return;

    const character::ImageResolver images = [p = QPointer<Project>(m_project)](const QString& id) {
        return p ? p->assetImages().image(id) : QImage();
    };
    const qreal dpr = devicePixelRatioF();
    for (const character::Character& c : m_project->characters().characters()) {
        QImage img = character::renderCharacter(c, kPaletteIcon * dpr, c.defaultExpression(), {}, images);
        img.setDevicePixelRatio(dpr);
        auto* item = new QListWidgetItem(QIcon(QPixmap::fromImage(img)), c.name, m_characterPalette);
        item->setData(kPayloadRole, QStringLiteral("character:") + c.id);
        item->setToolTip(tr("Drag onto the canvas or double-click to add \"%1\"").arg(c.name));
    }
    if (m_characterPalette->count() == 0) {
        auto* item = new QListWidgetItem(tr("No characters yet.\nCreate them in Character Studio."), m_characterPalette);
        item->setFlags(Qt::NoItemFlags);
    }

    const ThumbnailCache cache(m_project->thumbnails().cacheDir(), 192);
    auto addAssets = [&](QListWidget* list, const QList<AssetCategory>& categories, const QString& prefix,
                         const QIcon& placeholder) {
        QList<AssetRecord> records;
        for (AssetCategory category : categories) {
            AssetFilter filter;
            filter.category = category;
            if (auto found = m_project->assets().list(filter); found.ok())
                records << found.value();
        }
        for (const AssetRecord& r : records) {
            if (m_project->assets().isMissing(r))
                continue;
            const auto cached = cache.loadCached(r.sha256);
            auto* item = new QListWidgetItem(cached ? QIcon(QPixmap::fromImage(*cached)) : placeholder, r.name, list);
            item->setData(kPayloadRole, prefix + r.id);
            item->setData(kIdRole, r.id);
            item->setToolTip(tr("Drag onto the canvas or double-click to add \"%1\"").arg(r.name));
            if (cached)
                continue;
            // Make the thumbnail in the background; the job only gets copies.
            const QString source = m_project->assets().absolutePath(r);
            const QString key = r.sha256;
            const QString id = r.id;
            const quint64 generation = m_generation;
            auto* watcher = new QFutureWatcher<QImage>(this);
            connect(watcher, &QFutureWatcher<QImage>::finished, this, [this, watcher, generation, id, list] {
                const QImage img = watcher->result();
                watcher->deleteLater();
                if (generation != m_generation || img.isNull())
                    return;
                for (int i = 0; i < list->count(); ++i) {
                    if (list->item(i)->data(kIdRole).toString() == id)
                        list->item(i)->setIcon(QIcon(QPixmap::fromImage(img)));
                }
            });
            watcher->setFuture(QtConcurrent::run(&m_thumbPool, [cache, key, source] {
                auto result = cache.getOrCreate(key, source);
                return result.ok() ? result.value() : QImage();
            }));
        }
    };
    addAssets(m_imagePalette, {AssetCategory::Image, AssetCategory::Vector}, QStringLiteral("image:"),
              loadIcon(QStringLiteral("file-image")));
    if (m_imagePalette->count() == 0) {
        auto* item = new QListWidgetItem(tr("No images yet.\nImport PNG, JPG or SVG files in the Asset Library."),
                                         m_imagePalette);
        item->setFlags(Qt::NoItemFlags);
    }

    addAssets(m_modelPalette, {AssetCategory::Model}, QStringLiteral("model:"), loadIcon(QStringLiteral("file-image")));
    // Built-in samples, so 3D can be tried without a model file.
    QStringList imported;
    for (int i = 0; i < m_modelPalette->count(); ++i)
        imported << m_modelPalette->item(i)->text();
    for (const model3d::SampleModel& sm : model3d::sampleModels()) {
        if (imported.contains(QFileInfo(sm.fileName).completeBaseName()))
            continue;
        auto* item = new QListWidgetItem(tr("%1 (sample)").arg(sm.name), m_modelPalette);
        item->setData(kPayloadRole, QStringLiteral("sample-model:") + sm.id);
        item->setToolTip(tr("A ready-made 3D model. Adding it copies it into this project."));
        auto model = model3d::loadModel(model3d::sampleModelGlb(sm.id));
        if (model.ok()) {
            model3d::RenderOptions view;
            view.yaw = 30;
            view.pitch = 12;
            const int h = kPaletteIcon.height();
            item->setIcon(QIcon(QPixmap::fromImage(
                model3d::renderModel(model.value(), view, QSize(std::max(8, int(h * model.value().aspectRatio())), h)))));
        }
    }
    auto* hint = new QListWidgetItem(tr("Import your own .glb or .gltf models in the Asset Library."), m_modelPalette);
    hint->setFlags(Qt::NoItemFlags);
}

void SceneStudioWorkspace::refreshCurrent()
{
    const Scene* s = current();
    m_duplicateScene->setEnabled(s);
    m_deleteScene->setEnabled(s);
    m_paletteTabs->setEnabled(s);
    if (!m_canvas->isInteracting()) {
        std::optional<Scene> shown = s ? std::optional<Scene>(*shownScene()) : std::nullopt;
        if (shown && !m_tourHidden.isEmpty())
            shown->objects.removeIf([this](const SceneObject& o) { return m_tourHidden.contains(o.id); });
        m_canvas->setScene(shown);
    }

    int missing = 0;
    if (s) {
        const SceneContext& ctx = m_canvas->context();
        for (const SceneObject& o : s->objects)
            missing += isObjectMissing(o, ctx) ? 1 : 0;
    }
    m_missingLabel->setText(tr("%n object(s) refer to a character or image that no longer exists. They are shown as "
                               "red placeholders; delete them or restore the missing item.",
                               nullptr, missing));
    m_missingLabel->setVisible(missing > 0);
    refreshLayers();
    refreshProperties();
}

void SceneStudioWorkspace::refreshLayers()
{
    const Scene* s = current();
    const bool wasUpdating = m_updating;
    m_updating = true;
    m_layerList->clear();
    const QString selectedId = m_canvas->selectedObjectId();
    if (s) {
        for (int i = int(s->objects.size()) - 1; i >= 0; --i) {
            const SceneObject& o = s->objects.at(i);
            QString text = o.name.isEmpty() ? tr("(unnamed)") : o.name;
            if (o.locked)
                text += tr("  (locked)");
            auto* item = new QListWidgetItem(text, m_layerList);
            item->setData(kIdRole, o.id);
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
            item->setCheckState(o.visible ? Qt::Checked : Qt::Unchecked);
            if (o.id == selectedId)
                m_layerList->setCurrentItem(item);
        }
    }
    m_updating = wasUpdating;
    updateLayerButtons();
}

void SceneStudioWorkspace::updateLayerButtons()
{
    const Scene* s = current();
    const SceneObject* o = selectedObject();
    const int index = (s && o) ? s->indexOf(o->id) : -1;
    m_layerUp->setEnabled(o && index < int(s->objects.size()) - 1);
    m_layerDown->setEnabled(o && index > 0);
    m_layerLock->setEnabled(o);
    m_layerLock->setChecked(o && o->locked);
    m_layerLock->setText(o && o->locked ? tr("Unlock") : tr("Lock"));
    m_layerDuplicate->setEnabled(o);
    m_layerDelete->setEnabled(o);
}

void SceneStudioWorkspace::refreshProperties()
{
    const Scene* s = current();
    const SceneObject* o = selectedObject();
    const bool wasUpdating = m_updating;
    m_updating = true;
    m_propsStack->setEnabled(s);
    m_propsStack->setCurrentIndex(o ? 1 : 0);

    if (s && !o) {
        if (!m_sceneName->hasFocus())
            m_sceneName->setText(s->name);
        setSwatch(m_sceneBackground, s->background);
        const Lighting& light = shownScene()->lighting;
        m_lightAnimated->setVisible(!s->animation.tracksFor(anim::kLightTarget).isEmpty());
        const QString preset = matchingLightingPreset(light);
        m_lightPreset->setCurrentIndex(std::max(0, m_lightPreset->findData(preset)));
        setSwatch(m_lightTint, light.tint.isValid() ? light.tint : QColor(Qt::white));
        m_lightAmount->setValue(light.tintAmount * 100);
        m_lightBrightness->setValue(light.brightness * 100);
        m_shadows->setChecked(light.shadows);
        m_shadowAngle->setValue(light.shadowAngle);
        m_shadowLength->setValue(light.shadowLength * 100);
        m_shadowStrength->setValue(light.shadowOpacity * 100);
        for (QWidget* w : {static_cast<QWidget*>(m_shadowAngle), static_cast<QWidget*>(m_shadowLength),
                           static_cast<QWidget*>(m_shadowStrength)})
            w->setEnabled(light.shadows);
        m_weather->setCurrentIndex(std::max(0, m_weather->findData(toString(s->weather.kind))));
        m_weatherAmount->setValue(s->weather.amount * 100);
        m_wind->setValue(s->weather.wind * 100);
        m_weatherAmount->setEnabled(!s->weather.isNone());
        m_wind->setEnabled(!s->weather.isNone());
        m_glow->setValue(s->effects.glow * 100);
        m_blur->setValue(s->effects.blur * 100);
        m_transition->setCurrentIndex(std::max(0, m_transition->findData(toString(s->transitionIn.kind))));
        m_transitionSeconds->setValue(s->transitionIn.seconds);
        m_transitionSeconds->setEnabled(s->transitionIn.kind != TransitionKind::Cut);
        const Camera& camera = shownScene()->camera;
        m_cameraX->setValue(camera.center.x());
        m_cameraY->setValue(camera.center.y());
        m_cameraZoom->setValue(camera.zoom * 100);
    } else if (!s) {
        m_sceneName->clear();
    }

    if (o) {
        QString kind;
        switch (o->kind) {
        case SceneObjectKind::Character: kind = tr("Character"); break;
        case SceneObjectKind::Image: kind = tr("Image"); break;
        case SceneObjectKind::Shape: kind = tr("Shape · %1").arg(displayName(o->shape)); break;
        case SceneObjectKind::Model: kind = tr("3D model"); break;
        }
        if (o->locked)
            kind += tr(" · locked");
        m_objKind->setText(kind);
        if (!m_objName->hasFocus())
            m_objName->setText(o->name);
        m_objX->setValue(o->position.x());
        m_objY->setValue(o->position.y());
        m_objRotation->setValue(o->rotation);
        m_objScale->setValue(o->scale * 100);
        m_objOpacity->setValue(o->opacity * 100);
        m_objDepth->setValue(o->depth);
        m_objShadow->setChecked(o->castShadow);
        m_objGlow->setValue(o->glow * 100);
        m_objFlip->setChecked(o->flipped);

        const bool isCharacter = o->kind == SceneObjectKind::Character;
        m_characterRow->setVisible(isCharacter);
        if (isCharacter) {
            m_objExpression->clear();
            m_objExpression->addItem(tr("Default"), QString());
            if (const character::Character* c = m_project->characters().find(o->refId)) {
                for (const character::Expression& e : c->allExpressions())
                    m_objExpression->addItem(e.name, e.id);
            }
            const int idx = m_objExpression->findData(o->expressionId);
            m_objExpression->setCurrentIndex(idx >= 0 ? idx : 0);
        }
        m_sizeRow->setVisible(!isCharacter);
        if (!isCharacter) {
            m_objWidth->setValue(o->size.width());
            m_objHeight->setValue(o->size.height());
        }
        const bool isShape = o->kind == SceneObjectKind::Shape;
        m_shapeRow->setVisible(isShape);
        if (isShape) {
            m_objShape->setCurrentIndex(int(allShapeTypes().indexOf(o->shape)));
            setSwatch(m_objFill, o->fill);
            setSwatch(m_objFill2, o->fill2);
            m_objFill2Clear->setEnabled(o->fill2.isValid());
        }
        const bool isModel = o->kind == SceneObjectKind::Model;
        m_modelRow->setVisible(isModel);
        if (isModel) {
            m_modelYaw->setValue(o->modelYaw);
            m_modelPitch->setValue(o->modelPitch);
            m_modelStyle->setCurrentIndex(std::max(0, m_modelStyle->findData(o->modelStyle)));
            m_modelOutline->setChecked(o->modelOutline);
            m_modelClip->clear();
            m_modelClip->addItem(tr("Standing still"), QString());
            const auto model = m_project->assetModels().model(o->refId);
            if (model) {
                for (const QString& name : model->clipNames())
                    m_modelClip->addItem(name, name);
                m_modelInfo->setText(model->clips.empty()
                                         ? tr("This model has no motions of its own. Turn and move it on the timeline.")
                                         : QString());
            } else {
                m_modelInfo->setText(tr("The model cannot be shown: %1").arg(m_project->assetModels().error(o->refId)));
            }
            if (!o->modelClip.isEmpty() && m_modelClip->findData(o->modelClip) < 0)
                m_modelClip->addItem(tr("%1 (not in the model)").arg(o->modelClip), o->modelClip);
            m_modelClip->setCurrentIndex(std::max(0, m_modelClip->findData(o->modelClip)));
            m_modelInfo->setVisible(!m_modelInfo->text().isEmpty());
        }
        // Locked objects can still be edited here, just not dragged by accident.
    }
    m_updating = wasUpdating;
}

// --------------------------------------------------------------------------
// Edits
// --------------------------------------------------------------------------

bool SceneStudioWorkspace::applyScene(const Scene& after, const QString& undoText, int mergeKey)
{
    if (!m_project)
        return false;
    if (auto st = m_project->scenes().update(after, undoText, mergeKey); !st.ok()) {
        QMessageBox::warning(this, tr("Scene Studio"), st.error());
        refreshCurrent(); // show the unchanged values again
        return false;
    }
    return true;
}

bool SceneStudioWorkspace::applyObject(const SceneObject& after, const QString& undoText, int mergeKey)
{
    const Scene* s = current();
    if (!s)
        return false;
    if (s->indexOf(after.id) < 0)
        return false;
    return applyScene(applyObjectEdit(*s, after, 0, false), undoText, mergeKey);
}

void SceneStudioWorkspace::editSelected(const std::function<void(SceneObject&)>& change, const QString& undoText,
                                        int mergeKey)
{
    const SceneObject* o = selectedObject();
    if (!o || m_updating)
        return;
    SceneObject after = *o;
    change(after);
    applyObject(after, undoText, mergeKey);
}

void SceneStudioWorkspace::chooseColor(bool second)
{
    const SceneObject* o = selectedObject();
    if (!o)
        return;
    const QColor initial = second ? (o->fill2.isValid() ? o->fill2 : o->fill.darker(130)) : o->fill;
    const QColor c = QColorDialog::getColor(initial, this, second ? tr("Gradient Colour") : tr("Shape Colour"),
                                            QColorDialog::ShowAlphaChannel);
    if (!c.isValid())
        return;
    editSelected([c, second](SceneObject& x) { (second ? x.fill2 : x.fill) = c; },
                 second ? tr("Change gradient") : tr("Change colour"));
}

QString SceneStudioWorkspace::createScene(const QString& templateId, const QString& name)
{
    if (!m_project)
        return {};
    QString base = name;
    if (base.isEmpty()) {
        base = tr("Scene");
        for (const SceneTemplate& t : sceneTemplates()) {
            if (t.id == templateId && templateId != QLatin1String("blank"))
                base = t.name;
        }
    }
    const VideoSettings& video = m_project->manifest().video;
    Scene s = makeSceneFromTemplate(templateId, m_project->scenes().uniqueName(base), QSizeF(video.width, video.height));
    auto id = m_project->scenes().add(s, tr("New scene"));
    if (!id.ok()) {
        QMessageBox::warning(this, tr("New Scene"), id.error());
        return {};
    }
    selectScene(id.value());
    emit statusMessage(tr("Created \"%1\". Drag characters, images or shapes onto the canvas.").arg(s.name));
    return id.value();
}

bool SceneStudioWorkspace::duplicateCurrentScene()
{
    const Scene* s = current();
    if (!s)
        return false;
    auto id = m_project->scenes().duplicate(s->id);
    if (!id.ok()) {
        QMessageBox::warning(this, tr("Duplicate Scene"), id.error());
        return false;
    }
    selectScene(id.value());
    return true;
}

bool SceneStudioWorkspace::deleteCurrentScene(bool confirm)
{
    const Scene* s = current();
    if (!s)
        return false;
    const QString name = s->name;
    if (confirm) {
        const auto answer = QMessageBox::question(
            this, tr("Delete Scene"),
            tr("Delete \"%1\"?\n\nYou can undo this with Edit → Undo (Ctrl+Z). The scene file is removed from the "
               "project folder when you save.")
                .arg(name),
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
        if (answer != QMessageBox::Yes)
            return false;
    }
    if (auto st = m_project->scenes().remove(m_currentId); !st.ok()) {
        QMessageBox::warning(this, tr("Delete Scene"), st.error());
        return false;
    }
    emit statusMessage(tr("Deleted \"%1\"").arg(name));
    return true;
}

bool SceneStudioWorkspace::renameCurrentScene(const QString& name)
{
    const Scene* s = current();
    const QString trimmed = name.trimmed();
    if (!s || trimmed.isEmpty())
        return false;
    if (trimmed == s->name)
        return true;
    Scene after = *s;
    after.name = trimmed;
    return applyScene(after, tr("Rename scene"));
}

QString SceneStudioWorkspace::addItem(const QString& payload, std::optional<QPointF> scenePos)
{
    const Scene* s = current();
    if (!s || !m_project)
        return {};
    const QString kind = payload.section(QLatin1Char(':'), 0, 0);
    const QString ref = payload.section(QLatin1Char(':'), 1);
    const SceneContext& ctx = m_canvas->context();
    const QRectF cam = cameraRect(s->camera, ctx.videoSize);

    SceneObject object;
    if (kind == QLatin1String("character")) {
        const character::Character* c = m_project->characters().find(ref);
        if (!c)
            return {};
        const QPointF feet = scenePos.value_or(QPointF(cam.center().x(), cam.bottom() - cam.height() * 0.08));
        object = makeCharacterObject(*c, feet, cam.height());
    } else if (kind == QLatin1String("image")) {
        auto record = m_project->assets().find(ref);
        if (!record.ok() || !record.value())
            return {};
        const QImage img = m_project->assetImages().image(ref);
        if (img.isNull()) {
            QMessageBox::warning(this, tr("Add Image"),
                                 tr("\"%1\" could not be loaded. Check the file in the Asset Library.")
                                     .arg(record.value()->name));
            return {};
        }
        object = makeImageObject(ref, record.value()->name, QSizeF(img.size()), scenePos.value_or(cam.center()),
                                 cam.size());
    } else if (kind == QLatin1String("model") || kind == QLatin1String("sample-model")) {
        const QString assetId = kind == QLatin1String("model") ? ref : importSampleModel(ref);
        if (assetId.isEmpty())
            return {};
        auto record = m_project->assets().find(assetId);
        if (!record.ok() || !record.value())
            return {};
        const auto model = m_project->assetModels().model(assetId);
        if (!model) {
            QMessageBox::warning(this, tr("Add 3D Model"),
                                 tr("\"%1\" cannot be shown: %2")
                                     .arg(record.value()->name, m_project->assetModels().error(assetId)));
            return {};
        }
        const QPointF ground = scenePos.value_or(QPointF(cam.center().x(), cam.bottom() - cam.height() * 0.08));
        object = makeModelObject(assetId, record.value()->name, model->aspectRatio(), ground, cam.size());
        if (kind == QLatin1String("sample-model"))
            reloadPalettes(); // the sample is now one of the project's models
    } else if (kind == QLatin1String("shape")) {
        ShapeType shape = ShapeType::Rectangle;
        for (ShapeType t : allShapeTypes()) {
            if (toString(t) == ref)
                shape = t;
        }
        const double edge = cam.height() * 0.25;
        const QPointF c = scenePos.value_or(cam.center());
        object = makeShapeObject(shape, displayName(shape), QRectF(c.x() - edge / 2, c.y() - edge / 2, edge, edge),
                                 QColor(0x4F, 0x8C, 0xFF));
    } else {
        return {};
    }

    Scene after = *s;
    after.objects << object;
    if (!applyScene(after, tr("Add \"%1\"").arg(object.name)))
        return {};
    m_canvas->selectObject(object.id);
    m_canvas->setFocus();
    return object.id;
}

void SceneStudioWorkspace::setTourHidden(const QSet<QString>& objectIds)
{
    m_tourHidden = objectIds;
    m_canvas->selectObject(QString());
    refreshCurrent();
}

QString SceneStudioWorkspace::importSampleModel(const QString& sampleId)
{
    if (!m_project)
        return {};
    QString fileName;
    for (const model3d::SampleModel& sm : model3d::sampleModels()) {
        if (sm.id == sampleId)
            fileName = sm.fileName;
    }
    const QByteArray glb = model3d::sampleModelGlb(sampleId);
    if (glb.isEmpty() || fileName.isEmpty())
        return {};
    // Written to the project's cache, then imported like any file (the same
    // sample is only added once: imports skip identical files).
    const QString dir = QDir(m_project->rootPath()).filePath(QStringLiteral(".cache/samples"));
    if (auto st = fs::ensureDir(dir); !st.ok()) {
        QMessageBox::warning(this, tr("Add 3D Model"), st.error());
        return {};
    }
    const QString path = QDir(dir).filePath(fileName);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(glb) != glb.size()) {
        QMessageBox::warning(this, tr("Add 3D Model"), tr("Could not write the sample model: %1").arg(f.errorString()));
        return {};
    }
    f.close();
    auto imported = m_project->assets().importFile(path);
    QFile::remove(path);
    if (!imported.ok()) {
        QMessageBox::warning(this, tr("Add 3D Model"), imported.error());
        return {};
    }
    m_project->assetModels().invalidate(imported.value().record.id);
    return imported.value().record.id;
}

bool SceneStudioWorkspace::deleteSelectedObject()
{
    const Scene* s = current();
    const SceneObject* o = selectedObject();
    if (!s || !o)
        return false;
    const QString name = o->name;
    return applyScene(removeObjectAndTracks(*s, o->id), tr("Delete \"%1\"").arg(name));
}

bool SceneStudioWorkspace::duplicateSelectedObject()
{
    const Scene* s = current();
    const SceneObject* o = selectedObject();
    if (!s || !o)
        return false;
    const QString name = o->name;
    const SceneObject copy = duplicateObject(*s->object(o->id)); // from the base values
    if (!applyScene(insertDuplicate(*s, o->id, copy), tr("Duplicate \"%1\"").arg(name)))
        return false;
    m_canvas->selectObject(copy.id);
    return true;
}

bool SceneStudioWorkspace::moveSelectedObject(int steps)
{
    const Scene* s = current();
    const SceneObject* o = selectedObject();
    if (!s || !o || steps == 0)
        return false;
    const int from = s->indexOf(o->id);
    const int to = std::clamp(from + steps, 0, int(s->objects.size()) - 1);
    if (to == from)
        return false;
    Scene after = *s;
    after.objects.move(from, to);
    return applyScene(after, steps > 0 ? tr("Bring \"%1\" forward").arg(o->name) : tr("Send \"%1\" back").arg(o->name));
}

bool SceneStudioWorkspace::setSelectedVisible(bool visible)
{
    const SceneObject* o = selectedObject();
    if (!o || o->visible == visible)
        return false;
    SceneObject after = *o;
    after.visible = visible;
    return applyObject(after, visible ? tr("Show \"%1\"").arg(o->name) : tr("Hide \"%1\"").arg(o->name));
}

bool SceneStudioWorkspace::setSelectedLocked(bool locked)
{
    const SceneObject* o = selectedObject();
    if (!o || o->locked == locked) {
        refreshLayers();
        return false;
    }
    SceneObject after = *o;
    after.locked = locked;
    return applyObject(after, locked ? tr("Lock \"%1\"").arg(o->name) : tr("Unlock \"%1\"").arg(o->name));
}

bool SceneStudioWorkspace::alignSelected(const QString& how)
{
    const Scene* s = current();
    const SceneObject* o = selectedObject();
    if (!s || !o)
        return false;
    const SceneContext& ctx = m_canvas->context();
    const QRectF cam = cameraRect(s->camera, ctx.videoSize);
    SceneObject after = *o;
    const QRectF bounds = objectBounds(*o, ctx);
    if (how == QLatin1String("center-h")) {
        after.position.rx() += cam.center().x() - bounds.center().x();
    } else if (how == QLatin1String("center-v")) {
        after.position.ry() += cam.center().y() - bounds.center().y();
    } else if (how == QLatin1String("fill")) {
        if (o->kind == SceneObjectKind::Character) {
            emit statusMessage(tr("\"Fill\" works for images and shapes. Use Scale to resize a character."));
            return false;
        }
        QSizeF size = o->size;
        if (o->kind == SceneObjectKind::Image)
            size.scale(cam.size(), Qt::KeepAspectRatioByExpanding); // cover without distortion
        else
            size = cam.size();
        after.size = size;
        after.scale = 1.0;
        after.rotation = 0;
        after.position = cam.center();
    } else {
        return false;
    }
    return applyObject(after, tr("Align \"%1\"").arg(o->name));
}

} // namespace cf::ui
