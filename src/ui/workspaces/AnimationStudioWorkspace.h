#pragma once

#include "core/audio/AudioBuffer.h"
#include "core/scene/SceneRenderer.h"
#include "ui/animation/TimelineWidget.h"
#include "ui/workspaces/Workspace.h"

#include <QElapsedTimer>
#include <QHash>
#include <QPointer>

#include <functional>
#include <memory>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QListWidget;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QTabWidget;
class QTimer;
class QToolButton;

namespace cf::audio {
class AudioPlayer;
}

namespace cf::ui {

class CurveEditor;
class SceneCanvas;

/// Animation Studio: animate objects, characters and the camera of a scene.
///
/// Centre: the scene as it looks at the playhead (drag to move / rotate /
/// scale; with Bones on, drag a hand or foot to pose the limb with IK).
/// Right: values of the selected object (transform, joints, expression),
/// motion presets and the curve of the selected keys. Bottom: the timeline.
///
/// Editing rule: a value that already has a track gets a key at the
/// playhead. A value without a track gets a new track when Auto-key is on;
/// otherwise its base value (used at every frame) changes. Every change is
/// one undo step and is saved inside the scene file.
class AnimationStudioWorkspace : public Workspace {
    Q_OBJECT

public:
    explicit AnimationStudioWorkspace(QWidget* parent = nullptr);
    ~AnimationStudioWorkspace() override;

    void setProject(Project* project) override;
    void activated() override;

    // Scene and playhead
    QString currentSceneId() const;
    void selectScene(const QString& id);
    int currentFrame() const { return m_frame; }
    void setCurrentFrame(int frame);
    double fps() const;
    bool setDuration(int frames);

    // Playback
    void play();
    void pause();
    bool isPlaying() const;
    void setLooping(bool loop);
    void setQuality(int index); ///< 0 = full, 1 = half, 2 = quarter resolution
    int droppedFrames() const { return m_droppedFrames; }
    /// True while the sound card drives playback (the scene has sound).
    bool isPlayingSound() const;

    // Editing
    void setAutoKey(bool on);
    bool autoKey() const { return m_autoKey; }
    QString selectedObjectId() const;
    void selectObject(const QString& id);
    /// Changes the selected object as seen at the playhead (rule above).
    bool editSelected(const std::function<void(scene::SceneObject&)>& change, const QString& undoText,
                      int mergeKey = -1);
    bool setKeyForSelected();      ///< Keys the selected object's main values at the playhead
    bool deleteKeysForSelected();  ///< Removes the selected object's keys at the playhead
    bool applyPreset(const QString& presetId, double seconds);
    bool applyCameraPreset(const QString& moveId, double seconds);
    bool applyLightPreset(const QString& changeId, double seconds);

    // Keyframes
    bool moveKeys(const QList<KeyRef>& keys, int frameDelta);
    bool deleteKeys(const QList<KeyRef>& keys);
    void copyKeys(const QList<KeyRef>& keys);
    bool pasteKeys(int frame);
    bool setInterpolation(const QList<KeyRef>& keys, anim::Interpolation interpolation);
    bool setBezier(const QList<KeyRef>& keys, const QPointF& out, const QPointF& in);
    bool jumpToKey(int direction); ///< -1 previous, +1 next key of the selection (or any key)

    SceneCanvas* canvas() const { return m_canvas; }
    TimelineWidget* timeline() const { return m_timeline; }
    QComboBox* sceneCombo() const { return m_sceneCombo; }

signals:
    void statusMessage(const QString& text);

private:
    QWidget* buildToolbar(QWidget* parent);
    QWidget* buildRightPanel(QWidget* parent);
    QWidget* buildObjectPage(QWidget* parent);
    QWidget* buildPresetPage(QWidget* parent);
    QWidget* buildKeyPage(QWidget* parent);

    scene::SceneContext makeContext() const;
    const scene::Scene* current() const;
    const scene::Scene& shown() const { return m_shown; }
    bool applyScene(const scene::Scene& after, const QString& undoText, int mergeKey = -1);

    void reloadScenes();
    void refreshAll();
    void refreshFrame();
    void refreshObjectPanel();
    void refreshKeyPanel();
    void refreshTransport();
    void onTick();
    bool startSound(int frame);
    void preloadSounds();

    QPointer<Project> m_project;
    QString m_currentId;
    int m_frame = 0;
    bool m_autoKey = false;
    bool m_updating = false;
    scene::Scene m_shown; ///< current() at the playhead

    struct ClipKey {
        QString targetId;
        anim::Property property;
        int offset;
        anim::Keyframe key;
    };
    QList<ClipKey> m_clipboard;

    QTimer* m_timer = nullptr;
    QElapsedTimer m_clock;
    int m_playStartFrame = 0;
    int m_droppedFrames = 0;
    bool m_loop = true;
    std::unique_ptr<audio::AudioPlayer> m_player;
    QHash<QString, audio::AudioBufferPtr> m_playSounds;
    bool m_soundClock = false;

    QStackedWidget* m_stack = nullptr;
    QComboBox* m_sceneCombo = nullptr;
    QToolButton* m_playButton = nullptr;
    QToolButton* m_loopButton = nullptr;
    QToolButton* m_autoKeyButton = nullptr;
    QToolButton* m_bonesButton = nullptr;
    QSpinBox* m_frameSpin = nullptr;
    QLabel* m_timeLabel = nullptr;
    QComboBox* m_quality = nullptr;
    QSpinBox* m_durationSpin = nullptr;

    SceneCanvas* m_canvas = nullptr;
    TimelineWidget* m_timeline = nullptr;
    QTabWidget* m_tabs = nullptr;

    // Object page
    QLabel* m_objectTitle = nullptr;
    QWidget* m_objectForm = nullptr;
    QWidget* m_poseGroup = nullptr;
    QWidget* m_modelGroup = nullptr;
    QComboBox* m_modelClip = nullptr;
    QHash<int, QDoubleSpinBox*> m_valueSpins; ///< key: int(anim::Property)
    QComboBox* m_expression = nullptr;
    QComboBox* m_mouthShape = nullptr;
    QCheckBox* m_facing = nullptr;
    QPushButton* m_setKey = nullptr;
    QPushButton* m_deleteKey = nullptr;
    QPushButton* m_resetPose = nullptr;

    // Preset page
    QListWidget* m_presetList = nullptr;
    QDoubleSpinBox* m_presetSeconds = nullptr;
    QPushButton* m_applyPreset = nullptr;
    QLabel* m_presetHint = nullptr;

    // Key page
    QLabel* m_keyInfo = nullptr;
    QComboBox* m_interpolation = nullptr;
    CurveEditor* m_curve = nullptr;
};

} // namespace cf::ui
