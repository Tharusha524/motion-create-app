#include "ui/workspaces/AnimationStudioWorkspace.h"

#include "core/assets/AssetImageCache.h"
#include "core/assets/AssetModelCache.h"
#include "core/audio/AudioCache.h"
#include "core/audio/AudioDevice.h"
#include "core/character/CharacterLibrary.h"
#include "core/project/Project.h"
#include "core/scene/AnimationPresets.h"
#include "core/scene/SceneAnimation.h"
#include "core/scene/SceneLibrary.h"
#include "ui/Icons.h"
#include "ui/animation/CurveEditor.h"
#include "ui/scene/SceneCanvas.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>

namespace cf::ui {

using namespace scene;
using anim::Interpolation;
using anim::Property;

namespace {

constexpr int kPresetIdRole = Qt::UserRole + 1;

/// Same scheme as Scene Studio (fields 1..10 there); animation values use
/// 11..31 so consecutive edits of one value merge into one undo step.
int mergeKeyFor(const QString& objectId, Property property)
{
    return int((qHash(objectId) & 0xFFFF) * 32 + 11 + int(property));
}

QToolButton* makeButton(const QString& text, const QString& tip, const QString& objectName, QWidget* parent,
                        bool checkable = false)
{
    auto* b = new QToolButton(parent);
    b->setObjectName(objectName);
    b->setText(text);
    b->setToolTip(tip);
    b->setCheckable(checkable);
    b->setToolButtonStyle(Qt::ToolButtonTextOnly);
    return b;
}

QString timecode(int frame, double fps)
{
    const int f = std::max(0, frame);
    const int perSecond = std::max(1, int(std::lround(fps)));
    const int seconds = f / perSecond;
    return QStringLiteral("%1:%2.%3")
        .arg(seconds / 60)
        .arg(seconds % 60, 2, 10, QLatin1Char('0'))
        .arg(f % perSecond, 2, 10, QLatin1Char('0'));
}

struct ValueSpec {
    Property property;
    double min;
    double max;
    int decimals;
    double step;
    const char* suffix;
};

const ValueSpec kTransformSpecs[] = {
    {Property::PositionX, -kMaxCoordinate, kMaxCoordinate, 1, 1, " px"},
    {Property::PositionY, -kMaxCoordinate, kMaxCoordinate, 1, 1, " px"},
    {Property::Rotation, -3600, 3600, 1, 1, "°"},
    {Property::Scale, kMinObjectScale, kMaxObjectScale, 3, 0.01, ""},
    {Property::Opacity, 0, 1, 2, 0.05, ""},
};

const ValueSpec kModelSpecs[] = {
    {Property::ModelYaw, -3600, 3600, 0, 15, "°"},
    {Property::ModelPitch, -kMaxModelPitch, kMaxModelPitch, 0, 5, "°"},
};

const ValueSpec kPoseSpecs[] = {
    {Property::HeadTilt, -360, 360, 1, 1, "°"},      {Property::LeftShoulder, -360, 360, 1, 1, "°"},
    {Property::LeftElbow, -360, 360, 1, 1, "°"},     {Property::RightShoulder, -360, 360, 1, 1, "°"},
    {Property::RightElbow, -360, 360, 1, 1, "°"},    {Property::LeftHip, -360, 360, 1, 1, "°"},
    {Property::LeftKnee, -360, 360, 1, 1, "°"},      {Property::RightHip, -360, 360, 1, 1, "°"},
    {Property::RightKnee, -360, 360, 1, 1, "°"},     {Property::BodyX, -1000, 1000, 1, 1, ""},
    {Property::BodyY, -1000, 1000, 1, 1, ""},        {Property::MouthOpen, 0, 1, 2, 0.1, ""},
    {Property::Blink, 0, 1, 2, 0.1, ""},             {Property::LookX, -1, 1, 2, 0.1, ""},
    {Property::LookY, -1, 1, 2, 0.1, ""},
};

/// Face values that Set Key leaves alone unless they are animated already.
bool isFaceValue(Property p)
{
    return p == Property::MouthOpen || p == Property::Blink || p == Property::LookX || p == Property::LookY;
}

} // namespace

AnimationStudioWorkspace::AnimationStudioWorkspace(QWidget* parent)
    : Workspace(QStringLiteral("animation"), tr("Animation Studio"), loadIcon(QStringLiteral("animation")), parent)
{
    m_timer = new QTimer(this);
    m_timer->setTimerType(Qt::PreciseTimer);
    connect(m_timer, &QTimer::timeout, this, &AnimationStudioWorkspace::onTick);

    m_stack = new QStackedWidget(this);
    auto* emptyPage = new QWidget(m_stack);
    {
        auto* l = new QVBoxLayout(emptyPage);
        l->setContentsMargins(40, 32, 40, 32);
        auto* title = new QLabel(tr("Animation Studio"), emptyPage);
        title->setObjectName(QStringLiteral("Heading"));
        l->addWidget(title);
        auto* text = new QLabel(tr("Open or create a project to animate characters, objects and the camera of "
                                   "your scenes on a timeline."),
                                emptyPage);
        text->setObjectName(QStringLiteral("Muted"));
        text->setWordWrap(true);
        l->addWidget(text);
        l->addStretch();
    }
    m_stack->addWidget(emptyPage);

    auto* studio = new QWidget(m_stack);
    auto* layout = new QVBoxLayout(studio);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(8);
    layout->addWidget(buildToolbar(studio));

    auto* vertical = new QSplitter(Qt::Vertical, studio);
    vertical->setObjectName(QStringLiteral("AnimationSplitter"));
    auto* horizontal = new QSplitter(Qt::Horizontal, vertical);
    m_canvas = new SceneCanvas(horizontal);
    m_canvas->setBoneEditing(true);
    m_canvas->setPlaceholderText(tr("Choose a scene above, or create one in Scene Studio."));
    horizontal->addWidget(m_canvas);
    horizontal->addWidget(buildRightPanel(horizontal));
    horizontal->setStretchFactor(0, 1);
    horizontal->setStretchFactor(1, 0);
    horizontal->setSizes({900, 300});

    auto* timelineBox = new QWidget(vertical);
    auto* tl = new QVBoxLayout(timelineBox);
    tl->setContentsMargins(0, 0, 0, 0);
    tl->setSpacing(4);
    auto* timelineBar = new QHBoxLayout;
    auto* timelineTitle = new QLabel(tr("Timeline"), timelineBox);
    timelineTitle->setObjectName(QStringLiteral("SectionTitle"));
    timelineBar->addWidget(timelineTitle);
    timelineBar->addStretch();
    timelineBar->addWidget(new QLabel(tr("Length"), timelineBox));
    m_durationSpin = new QSpinBox(timelineBox);
    m_durationSpin->setObjectName(QStringLiteral("DurationSpin"));
    m_durationSpin->setRange(1, anim::kMaxDurationFrames);
    m_durationSpin->setSuffix(tr(" frames"));
    m_durationSpin->setKeyboardTracking(false);
    m_durationSpin->setToolTip(tr("Length of this scene's animation"));
    connect(m_durationSpin, &QSpinBox::valueChanged, this, [this](int v) {
        if (!m_updating)
            setDuration(v);
    });
    timelineBar->addWidget(m_durationSpin);
    auto* fit = makeButton(tr("Fit"), tr("Show the whole animation"), QStringLiteral("FitTimeline"), timelineBox);
    timelineBar->addWidget(fit);
    tl->addLayout(timelineBar);
    m_timeline = new TimelineWidget(timelineBox);
    tl->addWidget(m_timeline, 1);
    connect(fit, &QToolButton::clicked, m_timeline, &TimelineWidget::zoomToFit);

    vertical->addWidget(horizontal);
    vertical->addWidget(timelineBox);
    vertical->setStretchFactor(0, 3);
    vertical->setStretchFactor(1, 1);
    vertical->setSizes({520, 220});
    layout->addWidget(vertical, 1);
    m_stack->addWidget(studio);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(m_stack);

    // Canvas
    connect(m_canvas, &SceneCanvas::selectionChanged, this, [this](const QString& id) {
        if (m_updating)
            return;
        m_timeline->setSelectedObject(id);
        refreshObjectPanel();
    });
    connect(m_canvas, &SceneCanvas::objectEdited, this,
            [this](const SceneObject& drawn, const QString& text, int mergeKey) {
                const Scene* s = current();
                if (!s)
                    return;
                // The canvas shows objects moved for their depth (parallax);
                // edits go back to real positions. Values that only moved by
                // rounding keep their exact value, so no stray keys appear.
                SceneObject after = withoutParallax(drawn, m_shown.camera, restCamera(*s));
                if (const SceneObject* real = m_shown.object(after.id)) {
                    if (std::abs(after.position.x() - real->position.x()) < 1e-6)
                        after.position.setX(real->position.x());
                    if (std::abs(after.position.y() - real->position.y()) < 1e-6)
                        after.position.setY(real->position.y());
                    if (std::abs(after.scale - real->scale) < 1e-9)
                        after.scale = real->scale;
                }
                applyScene(applyObjectEdit(*s, after, m_frame, m_autoKey), text, mergeKey);
            });
    connect(m_canvas, &SceneCanvas::cameraEdited, this, [this](const Camera& camera, const QString& text) {
        if (const Scene* s = current())
            applyScene(applyCameraEdit(*s, camera, m_frame, m_autoKey), text);
    });

    // Timeline
    connect(m_timeline, &TimelineWidget::currentFrameChanged, this, [this](int f) { setCurrentFrame(f); });
    connect(m_timeline, &TimelineWidget::objectClicked, this, [this](const QString& id) {
        m_canvas->selectObject(isSceneTarget(id) ? QString() : id);
        if (isSceneTarget(id))
            m_timeline->setSelectedObject(id);
    });
    connect(m_timeline, &TimelineWidget::selectionChanged, this, [this] { refreshKeyPanel(); });
    connect(m_timeline, &TimelineWidget::keysMoved, this,
            [this](const QList<KeyRef>& keys, int delta) { moveKeys(keys, delta); });
    connect(m_timeline, &TimelineWidget::deleteRequested, this, [this](const QList<KeyRef>& keys) { deleteKeys(keys); });
    connect(m_timeline, &TimelineWidget::copyRequested, this, [this](const QList<KeyRef>& keys) { copyKeys(keys); });
    connect(m_timeline, &TimelineWidget::pasteRequested, this, [this](int frame) { pasteKeys(frame); });
    connect(m_timeline, &TimelineWidget::playToggleRequested, this, [this] { isPlaying() ? pause() : play(); });
    connect(m_timeline, &TimelineWidget::interpolationRequested, this,
            [this](const QList<KeyRef>& keys, Interpolation i) { setInterpolation(keys, i); });

    refreshAll();
}

AnimationStudioWorkspace::~AnimationStudioWorkspace() = default;

// --------------------------------------------------------------------------
// Layout
// --------------------------------------------------------------------------

QWidget* AnimationStudioWorkspace::buildToolbar(QWidget* parent)
{
    auto* bar = new QWidget(parent);
    auto* l = new QHBoxLayout(bar);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(6);

    l->addWidget(new QLabel(tr("Scene"), bar));
    m_sceneCombo = new QComboBox(bar);
    m_sceneCombo->setObjectName(QStringLiteral("SceneCombo"));
    m_sceneCombo->setMinimumWidth(160);
    m_sceneCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    connect(m_sceneCombo, &QComboBox::currentIndexChanged, this, [this] {
        if (!m_updating)
            selectScene(m_sceneCombo->currentData().toString());
    });
    l->addWidget(m_sceneCombo);
    l->addSpacing(12);

    auto* first = makeButton(tr("|◀"), tr("First frame (Home)"), QStringLiteral("FirstFrame"), bar);
    auto* prevKey = makeButton(tr("◀◆"), tr("Previous key"), QStringLiteral("PrevKey"), bar);
    m_playButton = makeButton(tr("▶ Play"), tr("Play / pause (Space in the timeline)"), QStringLiteral("PlayButton"),
                              bar, true);
    auto* nextKey = makeButton(tr("◆▶"), tr("Next key"), QStringLiteral("NextKey"), bar);
    auto* last = makeButton(tr("▶|"), tr("Last frame (End)"), QStringLiteral("LastFrame"), bar);
    m_loopButton = makeButton(tr("Loop"), tr("Start again at the end"), QStringLiteral("LoopButton"), bar, true);
    m_loopButton->setChecked(m_loop);
    connect(first, &QToolButton::clicked, this, [this] { setCurrentFrame(0); });
    connect(last, &QToolButton::clicked, this, [this] {
        if (const Scene* s = current())
            setCurrentFrame(s->animation.durationFrames - 1);
    });
    connect(prevKey, &QToolButton::clicked, this, [this] { jumpToKey(-1); });
    connect(nextKey, &QToolButton::clicked, this, [this] { jumpToKey(1); });
    connect(m_playButton, &QToolButton::clicked, this, [this](bool on) { on ? play() : pause(); });
    connect(m_loopButton, &QToolButton::toggled, this, [this](bool on) { m_loop = on; });
    for (QWidget* w : {static_cast<QWidget*>(first), static_cast<QWidget*>(prevKey),
                       static_cast<QWidget*>(m_playButton), static_cast<QWidget*>(nextKey),
                       static_cast<QWidget*>(last), static_cast<QWidget*>(m_loopButton)})
        l->addWidget(w);

    l->addSpacing(8);
    l->addWidget(new QLabel(tr("Frame"), bar));
    m_frameSpin = new QSpinBox(bar);
    m_frameSpin->setObjectName(QStringLiteral("FrameSpin"));
    m_frameSpin->setKeyboardTracking(false);
    connect(m_frameSpin, &QSpinBox::valueChanged, this, [this](int f) {
        if (!m_updating)
            setCurrentFrame(f);
    });
    l->addWidget(m_frameSpin);
    m_timeLabel = new QLabel(bar);
    m_timeLabel->setObjectName(QStringLiteral("TimeLabel"));
    m_timeLabel->setMinimumWidth(110);
    l->addWidget(m_timeLabel);
    l->addStretch();

    m_autoKeyButton = makeButton(tr("● Auto-key"),
                                 tr("On: changing a value records a keyframe at the playhead.\n"
                                    "Off: values without a track change for the whole animation."),
                                 QStringLiteral("AutoKeyButton"), bar, true);
    connect(m_autoKeyButton, &QToolButton::toggled, this, [this](bool on) { setAutoKey(on); });
    l->addWidget(m_autoKeyButton);
    m_bonesButton = makeButton(tr("Bones"), tr("Show joints; drag a hand or foot to bend the arm or leg (IK)"),
                               QStringLiteral("BonesButton"), bar, true);
    m_bonesButton->setChecked(true);
    connect(m_bonesButton, &QToolButton::toggled, this, [this](bool on) { m_canvas->setBoneEditing(on); });
    l->addWidget(m_bonesButton);
    l->addWidget(new QLabel(tr("Quality"), bar));
    m_quality = new QComboBox(bar);
    m_quality->setObjectName(QStringLiteral("QualityCombo"));
    m_quality->addItems({tr("Full"), tr("Half"), tr("Quarter")});
    m_quality->setToolTip(tr("Lower preview quality draws faster on slow computers. Export is not affected."));
    connect(m_quality, &QComboBox::currentIndexChanged, this, [this](int i) { setQuality(i); });
    l->addWidget(m_quality);
    return bar;
}

QWidget* AnimationStudioWorkspace::buildRightPanel(QWidget* parent)
{
    m_tabs = new QTabWidget(parent);
    m_tabs->setObjectName(QStringLiteral("AnimationTabs"));
    m_tabs->setMinimumWidth(260);
    m_tabs->addTab(buildObjectPage(m_tabs), tr("Object"));
    m_tabs->addTab(buildPresetPage(m_tabs), tr("Motions"));
    m_tabs->addTab(buildKeyPage(m_tabs), tr("Keys"));
    return m_tabs;
}

QWidget* AnimationStudioWorkspace::buildObjectPage(QWidget* parent)
{
    auto* scroll = new QScrollArea(parent);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* page = new QWidget(scroll);
    auto* l = new QVBoxLayout(page);
    l->setContentsMargins(8, 8, 8, 8);
    m_objectTitle = new QLabel(page);
    m_objectTitle->setObjectName(QStringLiteral("SectionTitle"));
    m_objectTitle->setWordWrap(true);
    l->addWidget(m_objectTitle);

    m_objectForm = new QWidget(page);
    auto* formLayout = new QVBoxLayout(m_objectForm);
    formLayout->setContentsMargins(0, 0, 0, 0);

    auto makeValueSpin = [this](const ValueSpec& spec, QWidget* owner) {
        auto* spin = new QDoubleSpinBox(owner);
        spin->setObjectName(QStringLiteral("Value_") + anim::toString(spec.property));
        spin->setRange(spec.min, spec.max);
        spin->setDecimals(spec.decimals);
        spin->setSingleStep(spec.step);
        spin->setSuffix(QString::fromUtf8(spec.suffix));
        spin->setKeyboardTracking(false);
        spin->setAccelerated(true);
        const Property p = spec.property;
        connect(spin, &QDoubleSpinBox::valueChanged, this, [this, p](double v) {
            if (m_updating)
                return;
            editSelected([p, v](SceneObject& o) { setPropertyValue(o, p, v); },
                         tr("Change %1").arg(anim::displayName(p).toLower()),
                         mergeKeyFor(selectedObjectId(), p));
        });
        m_valueSpins.insert(int(p), spin);
        return spin;
    };

    auto* transform = new QGroupBox(tr("Transform"), m_objectForm);
    auto* tf = new QFormLayout(transform);
    for (const ValueSpec& s : kTransformSpecs)
        tf->addRow(anim::displayName(s.property), makeValueSpin(s, transform));
    m_facing = new QCheckBox(tr("Facing left (mirrored)"), transform);
    m_facing->setObjectName(QStringLiteral("FacingCheck"));
    m_facing->setToolTip(tr("Turns the object round. With Auto-key on (or once it has keys) the turn happens at "
                            "the playhead."));
    connect(m_facing, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_updating)
            editSelected([on](SceneObject& o) { o.flipped = on; }, on ? tr("Turn left") : tr("Turn right"));
    });
    tf->addRow(QString(), m_facing);
    formLayout->addWidget(transform);

    m_poseGroup = new QGroupBox(tr("Pose"), m_objectForm);
    auto* pf = new QFormLayout(m_poseGroup);
    m_expression = new QComboBox(m_poseGroup);
    m_expression->setObjectName(QStringLiteral("ExpressionCombo"));
    connect(m_expression, &QComboBox::currentIndexChanged, this, [this] {
        if (m_updating)
            return;
        const QString id = m_expression->currentData().toString();
        editSelected([id](SceneObject& o) { o.expressionId = id; }, tr("Change expression"),
                     mergeKeyFor(selectedObjectId(), Property::Expression));
    });
    pf->addRow(tr("Expression"), m_expression);
    m_mouthShape = new QComboBox(m_poseGroup);
    m_mouthShape->setObjectName(QStringLiteral("MouthShapeCombo"));
    m_mouthShape->setToolTip(tr("The mouth while talking. Automatic follows the expression and Mouth open."));
    m_mouthShape->addItem(character::mouthShapeLabel({}), QString());
    for (const QString& id : character::mouthShapeIds())
        m_mouthShape->addItem(character::mouthShapeLabel(id), id);
    connect(m_mouthShape, &QComboBox::currentIndexChanged, this, [this] {
        if (m_updating)
            return;
        const QString id = m_mouthShape->currentData().toString();
        editSelected([id](SceneObject& o) { o.pose.mouthShape = id; }, tr("Change mouth shape"),
                     mergeKeyFor(selectedObjectId(), Property::MouthShape));
    });
    for (const ValueSpec& s : kPoseSpecs) {
        pf->addRow(anim::displayName(s.property), makeValueSpin(s, m_poseGroup));
        if (s.property == Property::MouthOpen)
            pf->addRow(tr("Mouth shape"), m_mouthShape);
    }
    m_valueSpins.value(int(Property::MouthOpen))->setToolTip(tr("1 = mouth open (for talking), 0 = closed"));
    m_valueSpins.value(int(Property::Blink))->setToolTip(tr("0 = eyes open, 1 = closed"));
    m_valueSpins.value(int(Property::LookX))->setToolTip(tr("Where the eyes look: -1 = left, 1 = right (swapped "
                                                            "when the character is flipped)"));
    m_valueSpins.value(int(Property::LookY))->setToolTip(tr("Where the eyes look: -1 = up, 1 = down"));
    formLayout->addWidget(m_poseGroup);

    // 3D model (TD-033): turn, tilt and the model's own motion.
    m_modelGroup = new QGroupBox(tr("3D model"), m_objectForm);
    auto* mf = new QFormLayout(m_modelGroup);
    for (const ValueSpec& s : kModelSpecs)
        mf->addRow(anim::displayName(s.property), makeValueSpin(s, m_modelGroup));
    m_valueSpins.value(int(Property::ModelYaw))
        ->setToolTip(tr("Turns the model round: 0° = its front, 180° = its back. Key 0° and 360° for a full spin."));
    m_valueSpins.value(int(Property::ModelPitch))->setToolTip(tr("Seen from above (more) or from below (less)"));
    m_modelClip = new QComboBox(m_modelGroup);
    m_modelClip->setObjectName(QStringLiteral("ModelClipCombo"));
    m_modelClip->setToolTip(tr("A motion stored in the model. It starts at the playhead and repeats."));
    connect(m_modelClip, &QComboBox::activated, this, [this] {
        if (m_updating)
            return;
        const QString clip = m_modelClip->currentData().toString();
        editSelected([clip](SceneObject& o) { o.modelClip = clip; }, tr("Change 3D motion"),
                     mergeKeyFor(selectedObjectId(), Property::ModelClip));
    });
    mf->addRow(anim::displayName(Property::ModelClip), m_modelClip);
    formLayout->addWidget(m_modelGroup);

    auto* keyRow = new QHBoxLayout;
    m_setKey = new QPushButton(tr("Set Key"), m_objectForm);
    m_setKey->setObjectName(QStringLiteral("SetKeyButton"));
    m_setKey->setToolTip(tr("Record position, rotation, scale and pose at the playhead"));
    m_deleteKey = new QPushButton(tr("Delete Key"), m_objectForm);
    m_deleteKey->setObjectName(QStringLiteral("DeleteKeyButton"));
    m_deleteKey->setToolTip(tr("Remove this object's keys at the playhead"));
    connect(m_setKey, &QPushButton::clicked, this, [this] { setKeyForSelected(); });
    connect(m_deleteKey, &QPushButton::clicked, this, [this] { deleteKeysForSelected(); });
    keyRow->addWidget(m_setKey);
    keyRow->addWidget(m_deleteKey);
    formLayout->addLayout(keyRow);
    m_resetPose = new QPushButton(tr("Reset Pose"), m_objectForm);
    m_resetPose->setObjectName(QStringLiteral("ResetPoseButton"));
    m_resetPose->setToolTip(tr("Straighten every joint (at the playhead)"));
    connect(m_resetPose, &QPushButton::clicked, this, [this] {
        editSelected(
            [](SceneObject& o) {
                const double mouth = o.pose.mouthOpen;
                o.pose = character::Pose{};
                o.pose.mouthOpen = mouth;
            },
            tr("Reset pose"));
    });
    formLayout->addWidget(m_resetPose);

    l->addWidget(m_objectForm);
    auto* tip = new QLabel(tr("Tip: select an object on the canvas. Drag a yellow hand or foot handle to bend "
                              "the limb. Turn on Auto-key to record changes at the playhead."),
                           page);
    tip->setObjectName(QStringLiteral("Muted"));
    tip->setWordWrap(true);
    l->addWidget(tip);
    l->addStretch();
    scroll->setWidget(page);
    return scroll;
}

QWidget* AnimationStudioWorkspace::buildPresetPage(QWidget* parent)
{
    auto* page = new QWidget(parent);
    auto* l = new QVBoxLayout(page);
    l->setContentsMargins(8, 8, 8, 8);
    m_presetList = new QListWidget(page);
    m_presetList->setObjectName(QStringLiteral("PresetList"));
    for (const AnimationPreset& p : animationPresets()) {
        auto* item = new QListWidgetItem(p.name, m_presetList);
        item->setData(kPresetIdRole, p.id);
        item->setToolTip(p.description);
        item->setData(Qt::UserRole + 2, p.defaultSeconds);
    }
    for (const QList<AnimationPreset>& group : {cameraMoves(), lightChanges()}) {
        for (const AnimationPreset& p : group) {
            auto* item = new QListWidgetItem(p.name, m_presetList);
            item->setData(kPresetIdRole, p.id);
            item->setToolTip(p.description);
            item->setData(Qt::UserRole + 2, p.defaultSeconds);
        }
    }
    connect(m_presetList, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* item) {
        if (item) {
            m_presetSeconds->setValue(item->data(Qt::UserRole + 2).toDouble());
            m_presetHint->setText(item->toolTip());
        }
        refreshObjectPanel();
    });
    connect(m_presetList, &QListWidget::itemDoubleClicked, this, [this] { m_applyPreset->click(); });
    l->addWidget(m_presetList, 1);
    m_presetHint = new QLabel(page);
    m_presetHint->setObjectName(QStringLiteral("Muted"));
    m_presetHint->setWordWrap(true);
    l->addWidget(m_presetHint);
    auto* form = new QFormLayout;
    m_presetSeconds = new QDoubleSpinBox(page);
    m_presetSeconds->setObjectName(QStringLiteral("PresetSeconds"));
    m_presetSeconds->setRange(0.1, 120);
    m_presetSeconds->setDecimals(2);
    m_presetSeconds->setSingleStep(0.25);
    m_presetSeconds->setSuffix(tr(" s"));
    form->addRow(tr("Length"), m_presetSeconds);
    l->addLayout(form);
    m_applyPreset = new QPushButton(tr("Apply at Playhead"), page);
    m_applyPreset->setObjectName(QStringLiteral("ApplyPresetButton"));
    m_applyPreset->setToolTip(tr("Adds the motion's keyframes to the selected character (camera moves: to the "
                                 "camera; light changes: to the scene's light), starting at the playhead"));
    connect(m_applyPreset, &QPushButton::clicked, this, [this] {
        if (QListWidgetItem* item = m_presetList->currentItem())
            applyPreset(item->data(kPresetIdRole).toString(), m_presetSeconds->value());
    });
    l->addWidget(m_applyPreset);
    auto* tip = new QLabel(tr("Motions write normal keyframes, so you can change them afterwards. They start from "
                              "the character's pose at the playhead, so you can chain them. Camera moves need no "
                              "selection; objects with a Depth below 1 (set in the Scene Studio) move less."),
                           page);
    tip->setObjectName(QStringLiteral("Muted"));
    tip->setWordWrap(true);
    l->addWidget(tip);
    m_presetList->setCurrentRow(0);
    return page;
}

QWidget* AnimationStudioWorkspace::buildKeyPage(QWidget* parent)
{
    auto* page = new QWidget(parent);
    auto* l = new QVBoxLayout(page);
    l->setContentsMargins(8, 8, 8, 8);
    m_keyInfo = new QLabel(page);
    m_keyInfo->setObjectName(QStringLiteral("KeyInfo"));
    m_keyInfo->setWordWrap(true);
    l->addWidget(m_keyInfo);
    auto* form = new QFormLayout;
    m_interpolation = new QComboBox(page);
    m_interpolation->setObjectName(QStringLiteral("InterpolationCombo"));
    for (Interpolation i : anim::allInterpolations())
        m_interpolation->addItem(anim::displayName(i), int(i));
    m_interpolation->setToolTip(tr("How the value travels from the selected key to the next key"));
    connect(m_interpolation, &QComboBox::activated, this, [this] {
        setInterpolation(m_timeline->selectedKeys(), Interpolation(m_interpolation->currentData().toInt()));
    });
    form->addRow(tr("Curve"), m_interpolation);
    l->addLayout(form);
    m_curve = new CurveEditor(page);
    m_curve->setMinimumHeight(150);
    connect(m_curve, &CurveEditor::curveEdited, this, [this](const QPointF& out, const QPointF& in) {
        setBezier(m_timeline->selectedKeys(), out, in);
    });
    l->addWidget(m_curve);
    auto* tip = new QLabel(tr("Select keys in the timeline (drag a box or Ctrl+click). Drag the handles to make a "
                              "custom Bézier curve. Right-click keys for more."),
                           page);
    tip->setObjectName(QStringLiteral("Muted"));
    tip->setWordWrap(true);
    l->addWidget(tip);
    l->addStretch();
    return page;
}

// --------------------------------------------------------------------------
// Project
// --------------------------------------------------------------------------

void AnimationStudioWorkspace::setProject(Project* project)
{
    pause();
    if (m_project) {
        disconnect(&m_project->scenes(), nullptr, this, nullptr);
        disconnect(&m_project->characters(), nullptr, this, nullptr);
        disconnect(m_project, nullptr, this, nullptr);
    }
    m_project = project;
    m_currentId.clear();
    m_clipboard.clear();
    m_frame = 0;
    m_stack->setCurrentIndex(project ? 1 : 0);
    m_canvas->setScene(std::nullopt);
    m_canvas->setContext(makeContext());

    if (project) {
        SceneLibrary& lib = project->scenes();
        connect(&lib, &SceneLibrary::sceneAdded, this, [this] { reloadScenes(); });
        connect(&lib, &SceneLibrary::sceneRemoved, this, [this] { reloadScenes(); });
        connect(&lib, &SceneLibrary::libraryReset, this, [this] { reloadScenes(); });
        connect(&lib, &SceneLibrary::sceneChanged, this, [this](const QString& id) {
            if (id == m_currentId)
                refreshAll();
            else
                reloadScenes();
        });
        auto charactersChanged = [this] { refreshAll(); };
        character::CharacterLibrary& chars = project->characters();
        connect(&chars, &character::CharacterLibrary::characterChanged, this, charactersChanged);
        connect(&chars, &character::CharacterLibrary::characterRemoved, this, charactersChanged);
        connect(&chars, &character::CharacterLibrary::libraryReset, this, charactersChanged);
        connect(project, &Project::metadataChanged, this, [this] {
            m_canvas->setContext(makeContext());
            refreshAll();
        });
    }
    reloadScenes();
}

void AnimationStudioWorkspace::activated()
{
    if (m_project)
        reloadScenes();
}

SceneContext AnimationStudioWorkspace::makeContext() const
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

const Scene* AnimationStudioWorkspace::current() const
{
    return (m_project && !m_currentId.isEmpty()) ? m_project->scenes().find(m_currentId) : nullptr;
}

QString AnimationStudioWorkspace::currentSceneId() const { return current() ? m_currentId : QString(); }

double AnimationStudioWorkspace::fps() const { return m_project ? std::max(1, m_project->manifest().video.fps) : 24.0; }

void AnimationStudioWorkspace::reloadScenes()
{
    m_updating = true;
    m_sceneCombo->clear();
    if (m_project) {
        for (const Scene& s : m_project->scenes().scenes())
            m_sceneCombo->addItem(s.name, s.id);
    }
    if (!current() && m_sceneCombo->count() > 0)
        m_currentId = m_sceneCombo->itemData(0).toString();
    else if (!current())
        m_currentId.clear();
    m_sceneCombo->setCurrentIndex(m_sceneCombo->findData(m_currentId));
    m_sceneCombo->setEnabled(m_sceneCombo->count() > 0);
    m_updating = false;
    refreshAll();
}

void AnimationStudioWorkspace::selectScene(const QString& id)
{
    if (!m_project || !m_project->scenes().find(id) || id == m_currentId)
        return;
    pause();
    m_currentId = id;
    m_frame = 0;
    m_updating = true;
    m_sceneCombo->setCurrentIndex(m_sceneCombo->findData(id));
    m_updating = false;
    refreshAll();
    m_timeline->zoomToFit();
    preloadSounds();
}

// --------------------------------------------------------------------------
// Refresh
// --------------------------------------------------------------------------

void AnimationStudioWorkspace::refreshAll()
{
    const Scene* s = current();
    if (s)
        m_frame = std::clamp(m_frame, 0, s->animation.durationFrames - 1);
    m_timeline->setFps(fps());
    m_timeline->setScene(s ? std::optional<Scene>(*s) : std::nullopt);
    m_updating = true;
    m_timeline->setCurrentFrame(m_frame);
    m_updating = false;
    refreshFrame();
    refreshKeyPanel();
}

void AnimationStudioWorkspace::refreshFrame()
{
    const Scene* s = current();
    if (s) {
        m_shown = sceneAtFrame(*s, m_frame);
        m_canvas->setTime(m_frame / fps());
        if (!m_canvas->isInteracting())
            m_canvas->setScene(withParallax(m_shown, restCamera(*s)));
    } else {
        m_shown = Scene{};
        m_canvas->setScene(std::nullopt);
    }
    refreshTransport();
    if (!isPlaying())
        refreshObjectPanel();
}

void AnimationStudioWorkspace::refreshTransport()
{
    const Scene* s = current();
    m_updating = true;
    const int duration = s ? s->animation.durationFrames : 1;
    m_frameSpin->setRange(0, duration - 1);
    m_frameSpin->setValue(m_frame);
    m_frameSpin->setEnabled(s);
    m_durationSpin->setValue(duration);
    m_durationSpin->setEnabled(s);
    m_timeLabel->setText(s ? tr("%1 / %2  ·  %3 fps")
                                 .arg(timecode(m_frame, fps()), timecode(duration, fps()))
                                 .arg(int(std::lround(fps())))
                           : QString());
    m_playButton->setEnabled(s);
    m_playButton->setChecked(isPlaying());
    m_playButton->setText(isPlaying() ? tr("❚❚ Pause") : tr("▶ Play"));
    m_updating = false;
}

void AnimationStudioWorkspace::refreshObjectPanel()
{
    const SceneObject* o = current() ? m_shown.object(m_canvas->selectedObjectId()) : nullptr;
    m_updating = true;
    m_objectForm->setEnabled(o && !o->locked);
    m_poseGroup->setVisible(o && o->kind == SceneObjectKind::Character);
    m_modelGroup->setVisible(o && o->kind == SceneObjectKind::Model);
    if (!o) {
        m_objectTitle->setText(current() ? tr("Nothing selected") : QString());
    } else {
        m_objectTitle->setText(o->locked ? tr("%1 (locked)").arg(o->name) : o->name);
        const anim::Animation& a = current()->animation;
        for (auto it = m_valueSpins.begin(); it != m_valueSpins.end(); ++it) {
            const Property p = Property(it.key());
            it.value()->setValue(propertyValue(*o, p));
            // Animated values are marked so it is clear a key will be set.
            it.value()->setStyleSheet(a.track(o->id, p) ? QStringLiteral("QDoubleSpinBox { color: #E5A23D; }")
                                                        : QString());
        }
        m_facing->setChecked(o->flipped);
        m_facing->setStyleSheet(a.track(o->id, Property::Flipped) ? QStringLiteral("QCheckBox { color: #E5A23D; }")
                                                                   : QString());
        if (o->kind == SceneObjectKind::Character) {
            m_expression->clear();
            m_expression->addItem(tr("Default"), QString());
            if (const character::Character* c = m_project->characters().find(o->refId)) {
                for (const character::Expression& e : c->allExpressions())
                    m_expression->addItem(e.name, e.id);
            }
            m_expression->setCurrentIndex(std::max(0, m_expression->findData(o->expressionId)));
            m_mouthShape->setCurrentIndex(std::max(0, m_mouthShape->findData(o->pose.mouthShape)));
        }
        if (o->kind == SceneObjectKind::Model) {
            m_modelClip->clear();
            m_modelClip->addItem(tr("Standing still"), QString());
            if (const auto model = m_project->assetModels().model(o->refId)) {
                for (const QString& name : model->clipNames())
                    m_modelClip->addItem(name, name);
            }
            if (!o->modelClip.isEmpty() && m_modelClip->findData(o->modelClip) < 0)
                m_modelClip->addItem(o->modelClip, o->modelClip);
            m_modelClip->setCurrentIndex(std::max(0, m_modelClip->findData(o->modelClip)));
            m_modelClip->setStyleSheet(a.track(o->id, Property::ModelClip)
                                           ? QStringLiteral("QComboBox { color: #E5A23D; }")
                                           : QString());
        }
    }
    const bool character = o && o->kind == SceneObjectKind::Character && !o->locked;
    const QListWidgetItem* chosen = m_presetList->currentItem();
    const bool camera = chosen && (isCameraMove(chosen->data(kPresetIdRole).toString()) ||
                                   isLightChange(chosen->data(kPresetIdRole).toString()));
    m_applyPreset->setEnabled(chosen && (camera ? current() != nullptr : character));
    m_presetHint->setVisible(true);
    if (!character && !camera && chosen)
        m_presetHint->setText(tr("Select a character to apply a motion."));
    else if (QListWidgetItem* item = m_presetList->currentItem())
        m_presetHint->setText(item->toolTip());
    m_updating = false;
}

void AnimationStudioWorkspace::refreshKeyPanel()
{
    const Scene* s = current();
    const QList<KeyRef> keys = m_timeline->selectedKeys();
    m_interpolation->setEnabled(!keys.isEmpty());
    m_curve->setEnabled(!keys.isEmpty());
    if (keys.isEmpty() || !s) {
        m_keyInfo->setText(tr("No keys selected."));
        return;
    }
    const anim::Keyframe* first = nullptr;
    QSet<int> kinds;
    for (const KeyRef& k : keys) {
        if (const anim::Track* t = s->animation.track(k.targetId, k.property)) {
            if (const anim::Keyframe* key = t->keyAt(k.frame)) {
                first = first ? first : key;
                kinds.insert(int(key->interpolation));
            }
        }
    }
    m_keyInfo->setText(keys.size() == 1 ? tr("1 key selected (frame %1).").arg(keys.first().frame)
                                        : tr("%1 keys selected.").arg(keys.size()));
    m_interpolation->setCurrentIndex(kinds.size() == 1 ? m_interpolation->findData(*kinds.begin()) : -1);
    if (first)
        m_curve->setCurve(first->bezierOut, first->bezierIn);
}

// --------------------------------------------------------------------------
// Playhead and playback
// --------------------------------------------------------------------------

void AnimationStudioWorkspace::setCurrentFrame(int frame)
{
    const Scene* s = current();
    const int f = s ? std::clamp(frame, 0, s->animation.durationFrames - 1) : 0;
    if (f == m_frame && m_frameSpin->value() == f)
        return;
    m_frame = f;
    const bool was = m_updating;
    m_updating = true;
    m_timeline->setCurrentFrame(f);
    m_updating = was;
    refreshFrame();
}

bool AnimationStudioWorkspace::setDuration(int frames)
{
    const Scene* s = current();
    if (!s || frames == s->animation.durationFrames)
        return false;
    Scene after = *s;
    after.animation.durationFrames = std::clamp(frames, 1, anim::kMaxDurationFrames);
    return applyScene(after, tr("Change animation length"));
}

void AnimationStudioWorkspace::play()
{
    const Scene* s = current();
    if (!s || isPlaying())
        return;
    if (m_frame >= s->animation.durationFrames - 1)
        m_frame = 0;
    m_playStartFrame = m_frame;
    m_droppedFrames = 0;
    m_clock.start();
    const bool sound = startSound(m_frame);
    m_timer->start(std::max(1, int(1000.0 / fps())));
    refreshTransport();
    if (sound || s->audio.isEmpty())
        emit statusMessage(tr("Playing"));
}

bool AnimationStudioWorkspace::startSound(int frame)
{
    m_soundClock = false;
    const Scene* s = current();
    if (!s || s->audio.isEmpty() || !m_project)
        return false;
    m_playSounds.clear();
    int missing = 0;
    for (const audio::AudioTrack& t : s->audio.tracks) {
        for (const audio::AudioClip& c : t.clips) {
            if (c.isPlaceholder())
                continue;
            if (auto b = m_project->sounds().buffer(c.assetId))
                m_playSounds.insert(c.assetId, b);
            else
                ++missing;
        }
    }
    if (!m_player)
        m_player = std::make_unique<audio::AudioPlayer>(audio::defaultBackend());
    if (auto st = m_player->play(s->audio, fps(), frame, m_playSounds); !st.ok()) {
        emit statusMessage(tr("Playing without sound: %1").arg(st.error()));
        return false;
    }
    m_soundClock = true;
    if (missing > 0)
        emit statusMessage(tr("Playing — %n sound(s) are still loading and stay silent this time.", nullptr, missing));
    return true;
}

bool AnimationStudioWorkspace::isPlayingSound() const { return isPlaying() && m_soundClock; }

void AnimationStudioWorkspace::preloadSounds()
{
    const Scene* s = current();
    if (!s || !m_project)
        return;
    for (const audio::AudioTrack& t : s->audio.tracks) {
        for (const audio::AudioClip& c : t.clips)
            m_project->sounds().buffer(c.assetId); // starts decoding in the background
    }
}

void AnimationStudioWorkspace::pause()
{
    if (!m_timer->isActive())
        return;
    m_timer->stop();
    if (m_player)
        m_player->stop();
    m_soundClock = false;
    refreshTransport();
    refreshObjectPanel();
}

bool AnimationStudioWorkspace::isPlaying() const { return m_timer->isActive(); }

void AnimationStudioWorkspace::setLooping(bool loop)
{
    m_loop = loop;
    m_loopButton->setChecked(loop);
}

void AnimationStudioWorkspace::onTick()
{
    const Scene* s = current();
    if (!s) {
        pause();
        return;
    }
    const int duration = s->animation.durationFrames;
    // Real-time: the frame follows the clock, so slow drawing skips frames
    // instead of slowing the animation down.
    // With sound, the sound card is the clock so picture and sound stay together.
    const double elapsed = m_soundClock ? m_player->elapsedSeconds() : m_clock.elapsed() / 1000.0;
    int frame = m_playStartFrame + int(elapsed * fps());
    if (frame >= duration) {
        if (!m_loop) {
            setCurrentFrame(duration - 1);
            pause();
            return;
        }
        frame %= duration;
        m_playStartFrame = frame;
        m_clock.restart();
        if (m_soundClock)
            startSound(frame);
    }
    if (frame > m_frame + 1)
        m_droppedFrames += frame - m_frame - 1;
    setCurrentFrame(frame);
}

void AnimationStudioWorkspace::setQuality(int index)
{
    const int i = std::clamp(index, 0, 2);
    m_canvas->setRenderScale(i == 0 ? 1.0 : i == 1 ? 0.5 : 0.25);
    if (m_quality->currentIndex() != i)
        m_quality->setCurrentIndex(i);
}

// --------------------------------------------------------------------------
// Editing
// --------------------------------------------------------------------------

bool AnimationStudioWorkspace::applyScene(const Scene& after, const QString& undoText, int mergeKey)
{
    if (!m_project)
        return false;
    if (auto st = m_project->scenes().update(after, undoText, mergeKey); !st.ok()) {
        QMessageBox::warning(this, tr("Animation Studio"), st.error());
        refreshAll();
        return false;
    }
    return true;
}

void AnimationStudioWorkspace::setAutoKey(bool on)
{
    m_autoKey = on;
    if (m_autoKeyButton->isChecked() != on)
        m_autoKeyButton->setChecked(on);
    m_autoKeyButton->setStyleSheet(on ? QStringLiteral("QToolButton { color: #FF5A5F; font-weight: bold; }")
                                      : QString());
}

QString AnimationStudioWorkspace::selectedObjectId() const { return m_canvas->selectedObjectId(); }

void AnimationStudioWorkspace::selectObject(const QString& id) { m_canvas->selectObject(id); }

bool AnimationStudioWorkspace::editSelected(const std::function<void(SceneObject&)>& change, const QString& undoText,
                                            int mergeKey)
{
    const Scene* s = current();
    const SceneObject* o = s ? m_shown.object(selectedObjectId()) : nullptr;
    if (!o || o->locked)
        return false;
    SceneObject after = *o;
    change(after);
    return applyScene(applyObjectEdit(*s, after, m_frame, m_autoKey), undoText, mergeKey);
}

bool AnimationStudioWorkspace::setKeyForSelected()
{
    const Scene* s = current();
    const SceneObject* o = s ? m_shown.object(selectedObjectId()) : nullptr;
    if (!o)
        return false;
    QList<Property> props = {Property::PositionX, Property::PositionY, Property::Rotation, Property::Scale};
    if (o->kind == SceneObjectKind::Model)
        props << Property::ModelYaw << Property::ModelPitch << Property::ModelClip;
    if (o->kind == SceneObjectKind::Character) {
        for (const ValueSpec& spec : kPoseSpecs) {
            if (!isFaceValue(spec.property))
                props << spec.property;
        }
    }
    for (const anim::Track* t : s->animation.tracksFor(o->id)) {
        if (!props.contains(t->property))
            props << t->property;
    }
    Scene after = *s;
    for (Property p : props) {
        anim::Track& t = after.animation.ensureTrack(o->id, p);
        anim::Keyframe k = t.keyAt(m_frame) ? *t.keyAt(m_frame) : anim::Keyframe{};
        k.frame = m_frame;
        if (anim::isTextProperty(p)) {
            k.text = propertyText(*o, p);
            k.interpolation = Interpolation::Step;
        } else {
            k.value = propertyValue(*o, p);
        }
        t.setKey(k);
    }
    return applyScene(after, tr("Set key for \"%1\"").arg(o->name));
}

bool AnimationStudioWorkspace::deleteKeysForSelected()
{
    const Scene* s = current();
    const QString id = selectedObjectId();
    if (!s || id.isEmpty())
        return false;
    QList<KeyRef> keys;
    for (const anim::Track* t : s->animation.tracksFor(id)) {
        if (t->keyAt(m_frame))
            keys << KeyRef{id, t->property, m_frame};
    }
    return deleteKeys(keys);
}

bool AnimationStudioWorkspace::applyPreset(const QString& presetId, double seconds)
{
    const Scene* s = current();
    if (s && isCameraMove(presetId))
        return applyCameraPreset(presetId, seconds);
    if (s && isLightChange(presetId))
        return applyLightPreset(presetId, seconds);
    const SceneObject* o = s ? s->object(selectedObjectId()) : nullptr;
    if (!o || o->kind != SceneObjectKind::Character) {
        emit statusMessage(tr("Select a character first."));
        return false;
    }
    if (o->locked) {
        emit statusMessage(tr("\"%1\" is locked.").arg(o->name));
        return false;
    }
    const int frames = std::max(1, int(std::lround(seconds * fps())));
    const character::Character* c = m_project->characters().find(o->refId);
    auto r = applyAnimationPreset(*s, o->id, presetId, m_frame, frames, fps(), c);
    if (!r.ok()) {
        QMessageBox::warning(this, tr("Animation Studio"), r.error());
        return false;
    }
    QString name = presetId;
    for (const AnimationPreset& p : animationPresets()) {
        if (p.id == presetId)
            name = p.name;
    }
    if (!applyScene(r.value(), tr("%1 motion for \"%2\"").arg(name, o->name)))
        return false;
    emit statusMessage(tr("Added \"%1\" from frame %2 to %3.").arg(name).arg(m_frame).arg(m_frame + frames));
    return true;
}

bool AnimationStudioWorkspace::applyCameraPreset(const QString& moveId, double seconds)
{
    const Scene* s = current();
    if (!s || !m_project)
        return false;
    const int frames = std::max(1, int(std::lround(seconds * fps())));
    const VideoSettings& v = m_project->manifest().video;
    auto r = applyCameraMove(*s, moveId, m_frame, frames, QSizeF(v.width, v.height));
    if (!r.ok()) {
        QMessageBox::warning(this, tr("Animation Studio"), r.error());
        return false;
    }
    QString name = moveId;
    for (const AnimationPreset& p : cameraMoves()) {
        if (p.id == moveId)
            name = p.name;
    }
    if (!applyScene(r.value(), name))
        return false;
    emit statusMessage(tr("Added \"%1\" from frame %2 to %3.").arg(name).arg(m_frame).arg(m_frame + frames));
    return true;
}

bool AnimationStudioWorkspace::applyLightPreset(const QString& changeId, double seconds)
{
    const Scene* s = current();
    if (!s)
        return false;
    const int frames = std::max(1, int(std::lround(seconds * fps())));
    auto r = applyLightChange(*s, changeId, m_frame, frames);
    if (!r.ok()) {
        QMessageBox::warning(this, tr("Animation Studio"), r.error());
        return false;
    }
    QString name = changeId;
    for (const AnimationPreset& p : lightChanges()) {
        if (p.id == changeId)
            name = p.name;
    }
    if (!applyScene(r.value(), name))
        return false;
    m_timeline->setSelectedObject(anim::kLightTarget);
    emit statusMessage(tr("Added \"%1\" from frame %2 to %3.").arg(name).arg(m_frame).arg(m_frame + frames));
    return true;
}

// --------------------------------------------------------------------------
// Keyframes
// --------------------------------------------------------------------------

bool AnimationStudioWorkspace::moveKeys(const QList<KeyRef>& keys, int delta)
{
    const Scene* s = current();
    if (!s || keys.isEmpty() || delta == 0)
        return false;
    Scene after = *s;
    QList<std::pair<KeyRef, anim::Keyframe>> moving;
    for (const KeyRef& k : keys) {
        anim::Track* t = after.animation.track(k.targetId, k.property);
        if (!t || !t->keyAt(k.frame))
            continue;
        if (k.frame + delta < 0)
            return false;
        moving << std::make_pair(k, *t->keyAt(k.frame));
    }
    for (const auto& [ref, key] : moving)
        after.animation.track(ref.targetId, ref.property)->removeKeyAt(ref.frame);
    int last = 0;
    QList<KeyRef> moved;
    for (auto [ref, key] : moving) {
        key.frame += delta;
        last = std::max(last, key.frame);
        after.animation.track(ref.targetId, ref.property)->setKey(key); // replaces a key already there
        moved << KeyRef{ref.targetId, ref.property, key.frame};
    }
    after.animation.durationFrames = std::max(after.animation.durationFrames, last + 1);
    const QString text = moving.size() == 1 ? tr("Move key") : tr("Move %1 keys").arg(moving.size());
    if (!applyScene(after, text))
        return false;
    m_timeline->setSelectedKeys(moved);
    return true;
}

bool AnimationStudioWorkspace::deleteKeys(const QList<KeyRef>& keys)
{
    const Scene* s = current();
    if (!s || keys.isEmpty())
        return false;
    Scene after = *s;
    int removed = 0;
    for (const KeyRef& k : keys) {
        anim::Track* t = after.animation.track(k.targetId, k.property);
        if (!t || !t->keyAt(k.frame))
            continue;
        const anim::Keyframe last = *t->keyAt(k.frame);
        t->removeKeyAt(k.frame);
        ++removed;
        if (t->keys.isEmpty()) {
            // Without keys the base value is used again: keep the last keyed
            // value so the object does not jump.
            setBaseValue(after, k.targetId, k.property, last);
        }
    }
    if (removed == 0)
        return false;
    after.animation.removeEmptyTracks();
    return applyScene(after, removed == 1 ? tr("Delete key") : tr("Delete %1 keys").arg(removed));
}

void AnimationStudioWorkspace::copyKeys(const QList<KeyRef>& keys)
{
    const Scene* s = current();
    if (!s || keys.isEmpty())
        return;
    m_clipboard.clear();
    int first = std::numeric_limits<int>::max();
    for (const KeyRef& k : keys)
        first = std::min(first, k.frame);
    for (const KeyRef& k : keys) {
        if (const anim::Track* t = s->animation.track(k.targetId, k.property)) {
            if (const anim::Keyframe* key = t->keyAt(k.frame))
                m_clipboard << ClipKey{k.targetId, k.property, k.frame - first, *key};
        }
    }
    emit statusMessage(tr("Copied %n key(s).", nullptr, int(m_clipboard.size())));
}

bool AnimationStudioWorkspace::pasteKeys(int frame)
{
    const Scene* s = current();
    if (!s || m_clipboard.isEmpty())
        return false;
    // Keys copied from one object can be pasted onto another selected object.
    QSet<QString> sources;
    for (const ClipKey& c : m_clipboard)
        sources.insert(c.targetId);
    const QString selected = selectedObjectId();
    const SceneObject* target = s->object(selected);
    const bool retarget = sources.size() == 1 && target && !isSceneTarget(*sources.begin());

    Scene after = *s;
    QList<KeyRef> pasted;
    int last = 0;
    for (const ClipKey& c : m_clipboard) {
        const QString id = retarget ? selected : c.targetId;
        if (!isSceneTarget(id)) {
            const SceneObject* o = after.object(id);
            if (!o || !animatableProperties(*o).contains(c.property))
                continue;
        }
        anim::Keyframe k = c.key;
        k.frame = frame + c.offset;
        last = std::max(last, k.frame);
        after.animation.ensureTrack(id, c.property).setKey(k);
        pasted << KeyRef{id, c.property, k.frame};
    }
    if (pasted.isEmpty()) {
        emit statusMessage(tr("Nothing to paste here: the copied keys do not fit this object."));
        return false;
    }
    after.animation.durationFrames = std::max(after.animation.durationFrames, last + 1);
    if (!applyScene(after, tr("Paste %n key(s)", nullptr, int(pasted.size()))))
        return false;
    m_timeline->setSelectedKeys(pasted);
    return true;
}

bool AnimationStudioWorkspace::setInterpolation(const QList<KeyRef>& keys, Interpolation interpolation)
{
    const Scene* s = current();
    if (!s || keys.isEmpty())
        return false;
    Scene after = *s;
    bool changed = false;
    for (const KeyRef& k : keys) {
        anim::Track* t = after.animation.track(k.targetId, k.property);
        if (!t || anim::isSteppedProperty(k.property))
            continue;
        const int i = t->indexOfFrame(k.frame);
        if (i < 0 || t->keys[i].interpolation == interpolation)
            continue;
        t->keys[i].interpolation = interpolation;
        changed = true;
    }
    if (!changed)
        return false;
    return applyScene(after, tr("Set curve to %1").arg(anim::displayName(interpolation)));
}

bool AnimationStudioWorkspace::setBezier(const QList<KeyRef>& keys, const QPointF& out, const QPointF& in)
{
    const Scene* s = current();
    if (!s || keys.isEmpty())
        return false;
    Scene after = *s;
    bool changed = false;
    for (const KeyRef& k : keys) {
        anim::Track* t = after.animation.track(k.targetId, k.property);
        if (!t || anim::isSteppedProperty(k.property))
            continue;
        const int i = t->indexOfFrame(k.frame);
        if (i < 0)
            continue;
        t->keys[i].interpolation = Interpolation::Bezier;
        t->keys[i].bezierOut = QPointF(std::clamp(out.x(), 0.0, 1.0), out.y());
        t->keys[i].bezierIn = QPointF(std::clamp(in.x(), 0.0, 1.0), in.y());
        changed = true;
    }
    if (!changed)
        return false;
    return applyScene(after, tr("Edit curve"));
}

bool AnimationStudioWorkspace::jumpToKey(int direction)
{
    const Scene* s = current();
    if (!s)
        return false;
    const QString id = selectedObjectId();
    QList<int> frames = s->animation.keyFrames(id);
    if (frames.isEmpty())
        frames = s->animation.keyFrames();
    if (direction < 0) {
        for (auto it = frames.rbegin(); it != frames.rend(); ++it) {
            if (*it < m_frame) {
                setCurrentFrame(*it);
                return true;
            }
        }
    } else {
        for (int f : frames) {
            if (f > m_frame) {
                setCurrentFrame(f);
                return true;
            }
        }
    }
    return false;
}

} // namespace cf::ui
