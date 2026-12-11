#pragma once

#include "core/audio/AudioBuffer.h"
#include "core/scene/Scene.h"
#include "ui/workspaces/Workspace.h"

#include <QElapsedTimer>
#include <QPointer>

#include <memory>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QTimer;
class QToolButton;

namespace cf::audio {
class AudioPlayer;
class AudioRecorder;
}

namespace cf::ui {

class AudioTimelineWidget;
class VoiceService;

/// Audio Studio: the sound of each scene — dialogue, music and effects on
/// tracks, with trimming, fades and volume, plus microphone recording.
///
/// Left: the project's sounds (audio assets) and Record. Centre: the
/// scene's audio tracks. Right: properties of the selected clip and track.
/// Every change is one undo step and is saved inside the scene; the
/// Animation Studio plays the same sound with the picture.
class AudioStudioWorkspace : public Workspace {
    Q_OBJECT

public:
    explicit AudioStudioWorkspace(QWidget* parent = nullptr);
    ~AudioStudioWorkspace() override;

    void setProject(Project* project) override;
    void activated() override;

    QString currentSceneId() const;
    void selectScene(const QString& id);
    int currentFrame() const;
    void setCurrentFrame(int frame);

    // Editing (each is one undo step)
    QString addTrack(const QString& name = {});
    bool removeTrack(const QString& trackId);
    /// Adds a sound at a frame on a track (a new track if trackId is empty).
    /// If the sound is still loading, the clip is added when it is ready.
    bool addSound(const QString& assetId, int frame, const QString& trackId = {});
    bool moveClip(const QString& clipId, const QString& trackId, int startFrame);
    bool trimClip(const QString& clipId, int startFrame, qint64 inMs, qint64 lengthMs);
    bool removeClip(const QString& clipId);
    bool setClipValues(const QString& clipId, double volume, qint64 fadeInMs, qint64 fadeOutMs, bool muted);
    bool setTrackValues(const QString& trackId, const QString& name, double volume, bool muted);
    /// Imports a sound file into the Asset Library; returns its asset id.
    QString importSound(const QString& path);

    // Selection
    QString selectedClipId() const;
    QString selectedTrackId() const;
    void selectClip(const QString& clipId);

    // Playback and recording
    void play();
    void pause();
    bool isPlaying() const;
    bool startRecording();
    /// Stops, imports the take and places it at the frame where recording
    /// began. When a placeholder line was selected at the start, the take
    /// replaces it instead (same track and start).
    QString stopRecording();
    bool isRecording() const;

    // Voices (text-to-speech)
    void setVoices(VoiceService* voices);
    /// Asks for a line and a voice (SpeakDialog), then speakLine().
    bool speak();
    /// Speaks text with a voice. When the selected clip is a line, the voice
    /// replaces it (and its text); otherwise a new line is added at the
    /// playhead on the Voice track. One undo step.
    bool speakLine(const QString& text, const QString& voiceId);
    /// Speaks every placeholder line of the scene.
    bool makeSceneVoices();
    /// Moves a character's mouth with a clip's sound (TD-025). objectId
    /// empty = the clip's speaker. The clip's speaker becomes that character.
    bool lipSync(const QString& clipId, const QString& objectId = {});

    // Words of a clip (subtitles, TD-026)
    /// Sets what is said in a clip (its subtitle). One undo step.
    bool setClipLine(const QString& clipId, const QString& text);
    /// Fills a clip's words with speech recognition.
    bool transcribeClip(const QString& clipId);
    /// Transcribes every clip of the scene that has a sound but no words
    /// (one undo step). Returns how many got words.
    int transcribeScene();

    AudioTimelineWidget* timeline() const { return m_timeline; }
    QListWidget* soundList() const { return m_sounds; }

signals:
    void statusMessage(const QString& text);

private:
    /// What speech recognition hears in a clip ("" on failure; says why).
    QString hearClip(const QString& clipId);

    QWidget* buildToolbar(QWidget* parent);
    QWidget* buildLeftPanel(QWidget* parent);
    QWidget* buildRightPanel(QWidget* parent);
    const scene::Scene* current() const;
    bool applyScene(const scene::Scene& after, const QString& undoText, int mergeKey = -1);
    double fps() const;
    void reloadScenes();
    void reloadSounds();
    void refreshAll();
    void refreshProperties();
    void refreshTransport();
    void onTick();
    void onSoundLoaded(const QString& assetId);

    QPointer<Project> m_project;
    QString m_currentId;
    bool m_updating = false;

    std::unique_ptr<audio::AudioPlayer> m_player;
    std::unique_ptr<audio::AudioRecorder> m_recorder;
    QTimer* m_timer = nullptr;
    int m_playStartFrame = 0;
    int m_recordStartFrame = 0;
    QString m_recordPlaceholder; ///< Placeholder line the take replaces (Story Studio)
    struct PendingAdd {
        QString assetId;
        QString sceneId;
        QString trackId;
        int frame = 0;
    };
    QList<PendingAdd> m_pending;

    QStackedWidget* m_stack = nullptr;
    QComboBox* m_sceneCombo = nullptr;
    QToolButton* m_playButton = nullptr;
    QLabel* m_timeLabel = nullptr;
    QPushButton* m_recordButton = nullptr;
    QPushButton* m_speakButton = nullptr;
    QComboBox* m_lipSyncWho = nullptr;
    QLineEdit* m_clipLine = nullptr;
    QPushButton* m_transcribe = nullptr;
    QPushButton* m_transcribeAll = nullptr;
    QPushButton* m_lipSyncButton = nullptr;
    QPushButton* m_sceneVoicesButton = nullptr;
    VoiceService* m_voices = nullptr;
    QProgressBar* m_level = nullptr;
    QLabel* m_recordTime = nullptr;

    QListWidget* m_sounds = nullptr;
    QPushButton* m_addSound = nullptr;
    AudioTimelineWidget* m_timeline = nullptr;

    QGroupBox* m_clipBox = nullptr;
    QLabel* m_clipInfo = nullptr;
    QSpinBox* m_clipVolume = nullptr;
    QSpinBox* m_fadeIn = nullptr;
    QSpinBox* m_fadeOut = nullptr;
    QCheckBox* m_clipMute = nullptr;
    QPushButton* m_deleteClip = nullptr;
    QGroupBox* m_trackBox = nullptr;
    QLineEdit* m_trackName = nullptr;
    QSpinBox* m_trackVolume = nullptr;
    QCheckBox* m_trackMute = nullptr;
    QPushButton* m_deleteTrack = nullptr;
};

} // namespace cf::ui
