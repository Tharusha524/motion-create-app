#include "ui/workspaces/AudioStudioWorkspace.h"

#include "core/assets/AssetManager.h"
#include "core/audio/AudioCache.h"
#include "core/audio/AudioDevice.h"
#include "core/project/Project.h"
#include "core/project/ProjectFormat.h"
#include "core/scene/SceneLibrary.h"
#include "core/speech/LipSync.h"
#include "core/speech/VoiceLines.h"
#include "ui/Icons.h"
#include "ui/audio/AudioTimelineWidget.h"
#include "ui/audio/VoiceService.h"
#include "ui/dialogs/SpeakDialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QUndoStack>
#include <QUuid>
#include <QVBoxLayout>

#include <cmath>
#include <utility>

namespace cf::ui {

using audio::AudioClip;
using audio::AudioTrack;
using scene::Scene;

namespace {

constexpr int kAssetIdRole = Qt::UserRole + 1;

/// Consecutive edits of one value of one clip/track merge into one undo step.
/// Kept above the keys of the Scene and Animation Studios (below 0x200000).
int mergeKeyFor(const QString& id, int field) { return 0x200000 + int(qHash(id) & 0xFFFF) * 8 + field; }

QString timecode(double seconds)
{
    const int total = int(std::max(0.0, seconds) * 100);
    return QStringLiteral("%1:%2.%3")
        .arg(total / 6000)
        .arg((total / 100) % 60, 2, 10, QLatin1Char('0'))
        .arg(total % 100, 2, 10, QLatin1Char('0'));
}

AudioTrack* findTrack(Scene& s, const QString& id)
{
    for (AudioTrack& t : s.audio.tracks) {
        if (t.id == id)
            return &t;
    }
    return nullptr;
}

} // namespace

AudioStudioWorkspace::AudioStudioWorkspace(QWidget* parent)
    : Workspace(QStringLiteral("audio"), tr("Audio Studio"), loadIcon(QStringLiteral("audio")), parent)
{
    m_timer = new QTimer(this);
    m_timer->setTimerType(Qt::PreciseTimer);
    connect(m_timer, &QTimer::timeout, this, &AudioStudioWorkspace::onTick);

    m_stack = new QStackedWidget(this);
    auto* emptyPage = new QWidget(m_stack);
    {
        auto* l = new QVBoxLayout(emptyPage);
        l->setContentsMargins(40, 32, 40, 32);
        auto* title = new QLabel(tr("Audio Studio"), emptyPage);
        title->setObjectName(QStringLiteral("Heading"));
        l->addWidget(title);
        auto* text = new QLabel(tr("Open or create a project to add dialogue, music and sound effects to your "
                                   "scenes, or to record your own voice."),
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
    layout->addWidget(buildToolbar(studio));
    auto* split = new QSplitter(Qt::Horizontal, studio);
    split->addWidget(buildLeftPanel(split));
    m_timeline = new AudioTimelineWidget(split);
    split->addWidget(m_timeline);
    split->addWidget(buildRightPanel(split));
    split->setStretchFactor(1, 1);
    split->setSizes({220, 800, 270});
    layout->addWidget(split, 1);
    m_stack->addWidget(studio);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(m_stack);

    connect(m_timeline, &AudioTimelineWidget::currentFrameChanged, this, [this] { refreshTransport(); });
    connect(m_timeline, &AudioTimelineWidget::selectionChanged, this, [this] { refreshProperties(); });
    connect(m_timeline, &AudioTimelineWidget::clipMoved, this,
            [this](const QString& clip, const QString& track, int frame) { moveClip(clip, track, frame); });
    connect(m_timeline, &AudioTimelineWidget::clipTrimmed, this,
            [this](const QString& clip, int start, qint64 in, qint64 length) { trimClip(clip, start, in, length); });
    connect(m_timeline, &AudioTimelineWidget::deleteRequested, this, [this](const QString& clip) { removeClip(clip); });
    connect(m_timeline, &AudioTimelineWidget::playToggleRequested, this, [this] { isPlaying() ? pause() : play(); });
    refreshAll();
}

AudioStudioWorkspace::~AudioStudioWorkspace() = default;

// --------------------------------------------------------------------------
// Layout
// --------------------------------------------------------------------------

QWidget* AudioStudioWorkspace::buildToolbar(QWidget* parent)
{
    auto* bar = new QWidget(parent);
    auto* l = new QHBoxLayout(bar);
    l->setContentsMargins(0, 0, 0, 0);
    l->addWidget(new QLabel(tr("Scene"), bar));
    m_sceneCombo = new QComboBox(bar);
    m_sceneCombo->setObjectName(QStringLiteral("AudioSceneCombo"));
    m_sceneCombo->setMinimumWidth(160);
    connect(m_sceneCombo, &QComboBox::currentIndexChanged, this, [this] {
        if (!m_updating)
            selectScene(m_sceneCombo->currentData().toString());
    });
    l->addWidget(m_sceneCombo);

    auto* start = new QToolButton(bar);
    start->setText(tr("|◀"));
    start->setToolTip(tr("Back to the start (Home)"));
    connect(start, &QToolButton::clicked, this, [this] { setCurrentFrame(0); });
    l->addWidget(start);
    m_playButton = new QToolButton(bar);
    m_playButton->setObjectName(QStringLiteral("AudioPlay"));
    m_playButton->setToolTip(tr("Play / pause (Space in the tracks)"));
    connect(m_playButton, &QToolButton::clicked, this, [this] { isPlaying() ? pause() : play(); });
    l->addWidget(m_playButton);
    m_timeLabel = new QLabel(bar);
    m_timeLabel->setObjectName(QStringLiteral("AudioTime"));
    m_timeLabel->setMinimumWidth(140);
    l->addWidget(m_timeLabel);
    l->addStretch();

    m_speakButton = new QPushButton(loadIcon(QStringLiteral("audio")), tr("Speak…"), bar);
    m_speakButton->setObjectName(QStringLiteral("SpeakButton"));
    m_speakButton->setToolTip(tr("Let a voice say a line. With a line selected, the voice replaces it."));
    m_speakButton->hide();
    connect(m_speakButton, &QPushButton::clicked, this, [this] { speak(); });
    l->addWidget(m_speakButton);
    m_transcribeAll = new QPushButton(tr("Transcribe All"), bar);
    m_transcribeAll->setObjectName(QStringLiteral("TranscribeAllButton"));
    m_transcribeAll->setToolTip(tr("Write down the words of every clip in this scene that has a sound but no "
                                   "words yet, for subtitles."));
    m_transcribeAll->hide();
    connect(m_transcribeAll, &QPushButton::clicked, this, [this] { transcribeScene(); });
    l->addWidget(m_transcribeAll);
    m_sceneVoicesButton = new QPushButton(tr("Voice All Lines"), bar);
    m_sceneVoicesButton->setObjectName(QStringLiteral("SceneVoicesButton"));
    m_sceneVoicesButton->setToolTip(tr("Let the voices say every line of this scene that has no sound yet."));
    m_sceneVoicesButton->hide();
    connect(m_sceneVoicesButton, &QPushButton::clicked, this, [this] { makeSceneVoices(); });
    l->addWidget(m_sceneVoicesButton);

    m_recordButton = new QPushButton(tr("● Record"), bar);
    m_recordButton->setObjectName(QStringLiteral("RecordButton"));
    m_recordButton->setToolTip(tr("Record from the microphone. The take is placed at the playhead."));
    connect(m_recordButton, &QPushButton::clicked, this, [this] { isRecording() ? (void)stopRecording() : (void)startRecording(); });
    l->addWidget(m_recordButton);
    m_level = new QProgressBar(bar);
    m_level->setObjectName(QStringLiteral("RecordLevel"));
    m_level->setRange(0, 100);
    m_level->setTextVisible(false);
    m_level->setFixedWidth(90);
    m_level->setFixedHeight(10);
    m_level->hide();
    l->addWidget(m_level);
    m_recordTime = new QLabel(bar);
    m_recordTime->hide();
    l->addWidget(m_recordTime);
    return bar;
}

QWidget* AudioStudioWorkspace::buildLeftPanel(QWidget* parent)
{
    auto* panel = new QWidget(parent);
    auto* l = new QVBoxLayout(panel);
    l->setContentsMargins(0, 0, 6, 0);
    auto* title = new QLabel(tr("Sounds"), panel);
    title->setObjectName(QStringLiteral("SectionTitle"));
    l->addWidget(title);
    m_sounds = new QListWidget(panel);
    m_sounds->setObjectName(QStringLiteral("SoundList"));
    m_sounds->setToolTip(tr("Double-click a sound to add it at the playhead"));
    connect(m_sounds, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        addSound(item->data(kAssetIdRole).toString(), currentFrame(), selectedTrackId());
    });
    connect(m_sounds, &QListWidget::currentRowChanged, this, [this](int row) { m_addSound->setEnabled(row >= 0); });
    l->addWidget(m_sounds, 1);
    m_addSound = new QPushButton(loadIcon(QStringLiteral("plus")), tr("Add at Playhead"), panel);
    m_addSound->setObjectName(QStringLiteral("AddSound"));
    m_addSound->setEnabled(false);
    connect(m_addSound, &QPushButton::clicked, this, [this] {
        if (QListWidgetItem* item = m_sounds->currentItem())
            addSound(item->data(kAssetIdRole).toString(), currentFrame(), selectedTrackId());
    });
    l->addWidget(m_addSound);
    auto* import = new QPushButton(loadIcon(QStringLiteral("import")), tr("Import Sound…"), panel);
    connect(import, &QPushButton::clicked, this, [this] {
        const QString file = QFileDialog::getOpenFileName(
            this, tr("Import Sound"), QString(),
            tr("Sounds (*.wav *.mp3 *.ogg *.flac);;Videos with sound (*.mp4 *.mov *.webm *.mkv)"));
        if (!file.isEmpty()) {
            const QString id = importSound(file);
            for (int i = 0; i < m_sounds->count(); ++i) {
                if (m_sounds->item(i)->data(kAssetIdRole).toString() == id)
                    m_sounds->setCurrentRow(i);
            }
        }
    });
    l->addWidget(import);
    return panel;
}

QWidget* AudioStudioWorkspace::buildRightPanel(QWidget* parent)
{
    auto* scroll = new QScrollArea(parent);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setMinimumWidth(250);
    auto* page = new QWidget(scroll);
    auto* l = new QVBoxLayout(page);
    l->setContentsMargins(6, 0, 0, 0);

    m_clipBox = new QGroupBox(tr("Clip"), page);
    auto* cf = new QFormLayout(m_clipBox);
    m_clipInfo = new QLabel(m_clipBox);
    m_clipInfo->setObjectName(QStringLiteral("ClipInfo"));
    m_clipInfo->setWordWrap(true);
    cf->addRow(m_clipInfo);
    auto makeSpin = [](QWidget* owner, const QString& name, int max, const QString& suffix, int step) {
        auto* spin = new QSpinBox(owner);
        spin->setObjectName(name);
        spin->setRange(0, max);
        spin->setSuffix(suffix);
        spin->setSingleStep(step);
        spin->setKeyboardTracking(false);
        return spin;
    };
    m_clipVolume = makeSpin(m_clipBox, QStringLiteral("ClipVolume"), 200, tr(" %"), 5);
    m_fadeIn = makeSpin(m_clipBox, QStringLiteral("FadeIn"), 600000, tr(" ms"), 100);
    m_fadeOut = makeSpin(m_clipBox, QStringLiteral("FadeOut"), 600000, tr(" ms"), 100);
    m_clipMute = new QCheckBox(tr("Mute this clip"), m_clipBox);
    m_clipMute->setObjectName(QStringLiteral("ClipMute"));
    cf->addRow(tr("Volume"), m_clipVolume);
    cf->addRow(tr("Fade in"), m_fadeIn);
    cf->addRow(tr("Fade out"), m_fadeOut);
    cf->addRow(m_clipMute);
    auto applyClip = [this] {
        if (m_updating)
            return;
        setClipValues(selectedClipId(), m_clipVolume->value() / 100.0, m_fadeIn->value(), m_fadeOut->value(),
                      m_clipMute->isChecked());
    };
    for (QSpinBox* spin : {m_clipVolume, m_fadeIn, m_fadeOut})
        connect(spin, &QSpinBox::valueChanged, this, applyClip);
    connect(m_clipMute, &QCheckBox::toggled, this, applyClip);
    auto* wordsRow = new QVBoxLayout;
    m_clipLine = new QLineEdit(m_clipBox);
    m_clipLine->setObjectName(QStringLiteral("ClipLine"));
    m_clipLine->setPlaceholderText(tr("What is said (the subtitle)"));
    m_clipLine->setMaxLength(audio::kMaxLineLength);
    connect(m_clipLine, &QLineEdit::editingFinished, this, [this] {
        if (!m_updating)
            setClipLine(selectedClipId(), m_clipLine->text());
    });
    m_transcribe = new QPushButton(tr("Transcribe"), m_clipBox);
    m_transcribe->setObjectName(QStringLiteral("TranscribeButton"));
    m_transcribe->setToolTip(tr("Listen to the clip and write down what is said (speech recognition on this "
                                "computer)."));
    connect(m_transcribe, &QPushButton::clicked, this, [this] { transcribeClip(selectedClipId()); });
    wordsRow->addWidget(m_clipLine);
    wordsRow->addWidget(m_transcribe, 0, Qt::AlignRight);
    cf->addRow(tr("Words"), wordsRow);
    auto* lipRow = new QHBoxLayout;
    m_lipSyncWho = new QComboBox(m_clipBox);
    m_lipSyncWho->setObjectName(QStringLiteral("LipSyncWho"));
    m_lipSyncWho->setToolTip(tr("The character who says this clip"));
    m_lipSyncButton = new QPushButton(tr("Lip Sync"), m_clipBox);
    m_lipSyncButton->setObjectName(QStringLiteral("LipSyncButton"));
    m_lipSyncButton->setToolTip(tr("Move the character's mouth with this sound. You can undo it."));
    connect(m_lipSyncButton, &QPushButton::clicked, this,
            [this] { lipSync(selectedClipId(), m_lipSyncWho->currentData().toString()); });
    lipRow->addWidget(m_lipSyncWho, 1);
    lipRow->addWidget(m_lipSyncButton);
    cf->addRow(tr("Mouth of"), lipRow);
    m_deleteClip = new QPushButton(loadIcon(QStringLiteral("trash")), tr("Remove Clip"), m_clipBox);
    m_deleteClip->setObjectName(QStringLiteral("RemoveClip"));
    connect(m_deleteClip, &QPushButton::clicked, this, [this] { removeClip(selectedClipId()); });
    cf->addRow(m_deleteClip);
    l->addWidget(m_clipBox);

    m_trackBox = new QGroupBox(tr("Track"), page);
    auto* tf = new QFormLayout(m_trackBox);
    m_trackName = new QLineEdit(m_trackBox);
    m_trackName->setObjectName(QStringLiteral("TrackName"));
    m_trackVolume = makeSpin(m_trackBox, QStringLiteral("TrackVolume"), 200, tr(" %"), 5);
    m_trackMute = new QCheckBox(tr("Mute this track"), m_trackBox);
    m_trackMute->setObjectName(QStringLiteral("TrackMute"));
    tf->addRow(tr("Name"), m_trackName);
    tf->addRow(tr("Volume"), m_trackVolume);
    tf->addRow(m_trackMute);
    auto applyTrack = [this] {
        if (m_updating)
            return;
        setTrackValues(selectedTrackId(), m_trackName->text(), m_trackVolume->value() / 100.0,
                       m_trackMute->isChecked());
    };
    connect(m_trackName, &QLineEdit::editingFinished, this, applyTrack);
    connect(m_trackVolume, &QSpinBox::valueChanged, this, applyTrack);
    connect(m_trackMute, &QCheckBox::toggled, this, applyTrack);
    m_deleteTrack = new QPushButton(loadIcon(QStringLiteral("trash")), tr("Remove Track"), m_trackBox);
    m_deleteTrack->setObjectName(QStringLiteral("RemoveTrack"));
    connect(m_deleteTrack, &QPushButton::clicked, this, [this] { removeTrack(selectedTrackId()); });
    tf->addRow(m_deleteTrack);
    l->addWidget(m_trackBox);

    auto* addTrackButton = new QPushButton(loadIcon(QStringLiteral("plus")), tr("New Track"), page);
    addTrackButton->setObjectName(QStringLiteral("NewTrack"));
    connect(addTrackButton, &QPushButton::clicked, this, [this] { addTrack(); });
    l->addWidget(addTrackButton);
    auto* tip = new QLabel(tr("Drag a clip to move it, drag its edges to trim it. Sound after the end of the scene "
                              "(the shaded part) is not heard."),
                           page);
    tip->setObjectName(QStringLiteral("Muted"));
    tip->setWordWrap(true);
    l->addWidget(tip);
    l->addStretch();
    scroll->setWidget(page);
    return scroll;
}

// --------------------------------------------------------------------------
// Project and scenes
// --------------------------------------------------------------------------

void AudioStudioWorkspace::setProject(Project* project)
{
    pause();
    if (m_recorder)
        m_recorder->cancel();
    if (m_project) {
        disconnect(&m_project->scenes(), nullptr, this, nullptr);
        disconnect(&m_project->sounds(), nullptr, this, nullptr);
    }
    m_project = project;
    m_currentId.clear();
    m_pending.clear();
    m_stack->setCurrentIndex(project ? 1 : 0);
    if (project) {
        scene::SceneLibrary& lib = project->scenes();
        connect(&lib, &scene::SceneLibrary::sceneAdded, this, [this] { reloadScenes(); });
        connect(&lib, &scene::SceneLibrary::sceneRemoved, this, [this] { reloadScenes(); });
        connect(&lib, &scene::SceneLibrary::libraryReset, this, [this] { reloadScenes(); });
        connect(&lib, &scene::SceneLibrary::sceneChanged, this, [this](const QString& id) {
            if (id == m_currentId)
                refreshAll();
            else
                reloadScenes();
        });
        connect(&project->sounds(), &audio::AudioCache::loaded, this, &AudioStudioWorkspace::onSoundLoaded);
        connect(&project->sounds(), &audio::AudioCache::failed, this, [this](const QString& id, const QString& error) {
            for (int i = m_pending.size() - 1; i >= 0; --i) {
                if (m_pending.at(i).assetId == id) {
                    m_pending.removeAt(i);
                    emit statusMessage(tr("The sound cannot be used: %1").arg(error));
                }
            }
            m_timeline->update();
        });
        m_timeline->setPeaksProvider([this](const QString& assetId) -> const std::vector<float>* {
            if (!m_project)
                return nullptr;
            if (!m_project->sounds().peaks(assetId))
                m_project->sounds().buffer(assetId); // load it; loaded() repaints
            return m_project->sounds().peaks(assetId);
        });
    } else {
        m_timeline->setPeaksProvider({});
    }
    reloadScenes();
    reloadSounds();
}

void AudioStudioWorkspace::activated()
{
    if (!m_project)
        return;
    reloadScenes();
    reloadSounds();
}

const Scene* AudioStudioWorkspace::current() const
{
    return (m_project && !m_currentId.isEmpty()) ? m_project->scenes().find(m_currentId) : nullptr;
}

QString AudioStudioWorkspace::currentSceneId() const { return current() ? m_currentId : QString(); }

double AudioStudioWorkspace::fps() const { return m_project ? std::max(1, m_project->manifest().video.fps) : 24.0; }

void AudioStudioWorkspace::reloadScenes()
{
    m_updating = true;
    m_sceneCombo->clear();
    if (m_project) {
        for (const Scene& s : m_project->scenes().scenes())
            m_sceneCombo->addItem(s.name, s.id);
    }
    if (!m_project || !m_project->scenes().find(m_currentId))
        m_currentId = m_sceneCombo->count() > 0 ? m_sceneCombo->itemData(0).toString() : QString();
    m_sceneCombo->setCurrentIndex(m_sceneCombo->findData(m_currentId));
    m_updating = false;
    refreshAll();
}

void AudioStudioWorkspace::reloadSounds()
{
    const QString selected = m_sounds->currentItem() ? m_sounds->currentItem()->data(kAssetIdRole).toString() : QString();
    m_sounds->clear();
    if (!m_project)
        return;
    for (AssetCategory category : {AssetCategory::Audio, AssetCategory::Video}) {
        AssetFilter filter;
        filter.category = category;
        auto list = m_project->assets().list(filter);
        if (!list.ok())
            continue;
        for (const AssetRecord& r : list.value()) {
            auto* item = new QListWidgetItem(
                loadIcon(category == AssetCategory::Audio ? QStringLiteral("file-audio") : QStringLiteral("file-video")),
                r.name, m_sounds);
            item->setData(kAssetIdRole, r.id);
            item->setToolTip(category == AssetCategory::Video ? tr("Sound of a video (needs FFmpeg)") : r.name);
            if (r.id == selected)
                m_sounds->setCurrentItem(item);
        }
    }
}

void AudioStudioWorkspace::selectScene(const QString& id)
{
    if (!m_project || !m_project->scenes().find(id) || id == m_currentId)
        return;
    pause();
    m_currentId = id;
    m_updating = true;
    m_sceneCombo->setCurrentIndex(m_sceneCombo->findData(id));
    m_updating = false;
    refreshAll();
    m_timeline->zoomToFit();
}

void AudioStudioWorkspace::refreshAll()
{
    const Scene* s = current();
    m_timeline->setFps(fps());
    m_timeline->setScene(s ? std::optional<Scene>(*s) : std::nullopt);
    refreshProperties();
    refreshTransport();
}

void AudioStudioWorkspace::refreshTransport()
{
    m_playButton->setText(isPlaying() ? tr("❚❚ Pause") : tr("▶ Play"));
    const Scene* s = current();
    const double end = s ? s->animation.durationFrames / fps() : 0;
    m_timeLabel->setText(tr("%1 / %2").arg(timecode(currentFrame() / fps()), timecode(end)));
    m_playButton->setEnabled(s != nullptr);
    m_recordButton->setEnabled(s != nullptr || isRecording());
    const bool voices = m_voices && !m_voices->voices().isEmpty();
    m_speakButton->setVisible(m_voices != nullptr);
    m_speakButton->setEnabled(s && voices && !isRecording());
    bool placeholders = false;
    if (s) {
        for (const AudioTrack& t : s->audio.tracks) {
            for (const AudioClip& c : t.clips)
                placeholders = placeholders || (c.isPlaceholder() && !c.line.trimmed().isEmpty());
        }
    }
    m_sceneVoicesButton->setVisible(m_voices != nullptr && placeholders);
    bool unwritten = false;
    if (s) {
        for (const AudioTrack& t : s->audio.tracks) {
            for (const AudioClip& c : t.clips)
                unwritten = unwritten || (!c.isPlaceholder() && c.line.trimmed().isEmpty());
        }
    }
    m_transcribeAll->setVisible(m_voices && !m_voices->recognitionModels().isEmpty() && unwritten);
    m_transcribeAll->setEnabled(!isRecording());
    m_sceneVoicesButton->setEnabled(voices && !isRecording());
}

void AudioStudioWorkspace::refreshProperties()
{
    m_updating = true;
    const Scene* s = current();
    int trackIndex = -1;
    const AudioClip* clip = s ? s->audio.clip(selectedClipId(), &trackIndex) : nullptr;
    m_clipBox->setEnabled(clip != nullptr);
    if (clip) {
        m_clipInfo->setText(tr("%1\nStarts at %2, plays %3 s")
                                .arg(clip->name, timecode(clip->startFrame / fps()))
                                .arg(clip->lengthMs / 1000.0, 0, 'f', 2));
        m_clipVolume->setValue(int(std::lround(clip->volume * 100)));
        m_fadeIn->setValue(int(clip->fadeInMs));
        m_fadeOut->setValue(int(clip->fadeOutMs));
        m_clipMute->setChecked(clip->muted);
        m_clipLine->setText(clip->line);
        m_clipLine->setCursorPosition(0);
        m_clipLine->setToolTip(clip->line);
        m_transcribe->setVisible(m_voices && m_voices->recognizer());
        m_transcribe->setEnabled(!clip->isPlaceholder() && m_voices && !m_voices->recognitionModels().isEmpty());
        m_lipSyncWho->clear();
        const QString speaker = speech::speakerObject(*s, clip->speaker);
        for (const scene::SceneObject& o : s->objects) {
            if (o.kind == scene::SceneObjectKind::Character)
                m_lipSyncWho->addItem(o.name, o.id);
        }
        if (const int i = m_lipSyncWho->findData(speaker); i >= 0)
            m_lipSyncWho->setCurrentIndex(i);
        m_lipSyncWho->setEnabled(m_lipSyncWho->count() > 0);
        m_lipSyncButton->setEnabled(m_lipSyncWho->count() > 0 && !clip->isPlaceholder());
    } else {
        m_clipInfo->setText(tr("Select a clip in the tracks."));
    }
    const AudioTrack* track = nullptr;
    if (s) {
        for (const AudioTrack& t : s->audio.tracks) {
            if (t.id == selectedTrackId())
                track = &t;
        }
    }
    m_trackBox->setEnabled(track != nullptr);
    m_trackName->setText(track ? track->name : QString());
    m_trackVolume->setValue(track ? int(std::lround(track->volume * 100)) : 100);
    m_trackMute->setChecked(track && track->muted);
    m_updating = false;
}

bool AudioStudioWorkspace::applyScene(const Scene& after, const QString& undoText, int mergeKey)
{
    if (!m_project)
        return false;
    if (auto st = m_project->scenes().update(after, undoText, mergeKey); !st.ok()) {
        emit statusMessage(st.error());
        refreshAll();
        return false;
    }
    return true;
}

// --------------------------------------------------------------------------
// Editing
// --------------------------------------------------------------------------

QString AudioStudioWorkspace::selectedClipId() const { return m_timeline->selectedClip(); }
QString AudioStudioWorkspace::selectedTrackId() const { return m_timeline->selectedTrack(); }

void AudioStudioWorkspace::selectClip(const QString& clipId)
{
    const Scene* s = current();
    int t = -1;
    if (s && s->audio.clip(clipId, &t))
        m_timeline->setSelection(s->audio.tracks.at(t).id, clipId);
}

int AudioStudioWorkspace::currentFrame() const { return m_timeline->currentFrame(); }

void AudioStudioWorkspace::setCurrentFrame(int frame)
{
    const bool wasPlaying = isPlaying();
    if (wasPlaying)
        pause();
    m_timeline->setCurrentFrame(frame);
    refreshTransport();
}

QString AudioStudioWorkspace::addTrack(const QString& name)
{
    const Scene* s = current();
    if (!s || s->audio.tracks.size() >= audio::kMaxTracks)
        return {};
    Scene after = *s;
    AudioTrack t = audio::makeTrack(name.isEmpty() ? tr("Track %1").arg(after.audio.tracks.size() + 1) : name);
    after.audio.tracks << t;
    if (!applyScene(after, tr("Add audio track")))
        return {};
    m_timeline->setSelection(t.id, QString());
    return t.id;
}

bool AudioStudioWorkspace::removeTrack(const QString& trackId)
{
    const Scene* s = current();
    if (!s)
        return false;
    Scene after = *s;
    const qsizetype before = after.audio.tracks.size();
    after.audio.tracks.removeIf([&](const AudioTrack& t) { return t.id == trackId; });
    if (after.audio.tracks.size() == before)
        return false;
    return applyScene(after, tr("Remove audio track"));
}

bool AudioStudioWorkspace::addSound(const QString& assetId, int frame, const QString& trackId)
{
    const Scene* s = current();
    if (!s || !m_project || assetId.isEmpty())
        return false;
    audio::AudioBufferPtr buffer = m_project->sounds().buffer(assetId);
    if (!buffer) {
        const QString error = m_project->sounds().error(assetId);
        if (!error.isEmpty() && !m_project->sounds().isLoading(assetId)) {
            emit statusMessage(tr("The sound cannot be used: %1").arg(error));
            return false;
        }
        m_pending << PendingAdd{assetId, m_currentId, trackId, frame};
        emit statusMessage(tr("Loading the sound…"));
        return true;
    }
    auto record = m_project->assets().find(assetId);
    const QString name = record.ok() && record.value() ? record.value()->name : tr("Sound");
    Scene after = *s;
    AudioTrack* track = findTrack(after, trackId);
    if (!track) {
        if (after.audio.tracks.size() >= audio::kMaxTracks)
            return false;
        after.audio.tracks << audio::makeTrack(tr("Track %1").arg(after.audio.tracks.size() + 1));
        track = &after.audio.tracks.last();
    }
    AudioClip clip = audio::makeClip(assetId, QFileInfo(name).completeBaseName(), buffer->durationMs(), frame);
    track->clips << clip;
    after.audio.sortClips();
    const QString selectedTrack = track->id;
    if (!applyScene(after, tr("Add sound \"%1\"").arg(clip.name)))
        return false;
    m_timeline->setSelection(selectedTrack, clip.id);
    return true;
}

void AudioStudioWorkspace::onSoundLoaded(const QString& assetId)
{
    m_timeline->update();
    const QList<PendingAdd> pending = m_pending;
    m_pending.removeIf([&](const PendingAdd& p) { return p.assetId == assetId; });
    for (const PendingAdd& p : pending) {
        if (p.assetId == assetId && p.sceneId == m_currentId)
            addSound(p.assetId, p.frame, p.trackId);
    }
}

bool AudioStudioWorkspace::moveClip(const QString& clipId, const QString& trackId, int startFrame)
{
    const Scene* s = current();
    int from = -1;
    if (!s || !s->audio.clip(clipId, &from))
        return false;
    Scene after = *s;
    AudioTrack* target = findTrack(after, trackId);
    if (!target)
        target = &after.audio.tracks[from];
    AudioClip clip = *after.audio.clip(clipId);
    clip.startFrame = std::max(0, startFrame);
    after.audio.tracks[from].clips.removeIf([&](const AudioClip& c) { return c.id == clipId; });
    target->clips << clip;
    after.audio.sortClips();
    const QString targetId = target->id;
    if (!applyScene(after, tr("Move clip")))
        return false;
    m_timeline->setSelection(targetId, clipId);
    return true;
}

bool AudioStudioWorkspace::trimClip(const QString& clipId, int startFrame, qint64 inMs, qint64 lengthMs)
{
    const Scene* s = current();
    if (!s || !s->audio.clip(clipId))
        return false;
    Scene after = *s;
    AudioClip* c = after.audio.clip(clipId);
    c->startFrame = std::max(0, startFrame);
    c->inMs = std::max<qint64>(0, inMs);
    c->lengthMs = std::max<qint64>(1, lengthMs);
    // Never play past the end of the file.
    if (auto b = m_project->sounds().buffer(c->assetId))
        c->lengthMs = std::clamp<qint64>(c->lengthMs, 1, std::max<qint64>(1, b->durationMs() - c->inMs));
    c->fadeInMs = std::min(c->fadeInMs, c->lengthMs);
    c->fadeOutMs = std::min(c->fadeOutMs, c->lengthMs - c->fadeInMs);
    after.audio.sortClips();
    return applyScene(after, tr("Trim clip"));
}

bool AudioStudioWorkspace::removeClip(const QString& clipId)
{
    const Scene* s = current();
    int t = -1;
    if (!s || !s->audio.clip(clipId, &t))
        return false;
    Scene after = *s;
    after.audio.tracks[t].clips.removeIf([&](const AudioClip& c) { return c.id == clipId; });
    return applyScene(after, tr("Remove clip"));
}

bool AudioStudioWorkspace::setClipValues(const QString& clipId, double volume, qint64 fadeInMs, qint64 fadeOutMs,
                                         bool muted)
{
    const Scene* s = current();
    if (!s || !s->audio.clip(clipId))
        return false;
    Scene after = *s;
    AudioClip* c = after.audio.clip(clipId);
    const AudioClip before = *c;
    c->volume = std::clamp(volume, 0.0, audio::kMaxVolume);
    c->fadeInMs = std::clamp<qint64>(fadeInMs, 0, c->lengthMs);
    c->fadeOutMs = std::clamp<qint64>(fadeOutMs, 0, c->lengthMs - c->fadeInMs);
    c->muted = muted;
    if (*c == before)
        return false;
    int field = 0;
    if (c->volume != before.volume)
        field = 1;
    else if (c->fadeInMs != before.fadeInMs)
        field = 2;
    else if (c->fadeOutMs != before.fadeOutMs)
        field = 3;
    else
        field = 4;
    const bool ok = applyScene(after, tr("Change clip"), field == 4 ? -1 : mergeKeyFor(clipId, field));
    refreshProperties(); // shows clamped values
    return ok;
}

bool AudioStudioWorkspace::setTrackValues(const QString& trackId, const QString& name, double volume, bool muted)
{
    const Scene* s = current();
    if (!s)
        return false;
    Scene after = *s;
    AudioTrack* t = findTrack(after, trackId);
    if (!t)
        return false;
    const AudioTrack before = *t;
    if (!name.trimmed().isEmpty())
        t->name = name.trimmed().left(60);
    t->volume = std::clamp(volume, 0.0, audio::kMaxVolume);
    t->muted = muted;
    if (*t == before)
        return false;
    const int field = t->volume != before.volume ? 5 : (t->name != before.name ? 6 : 7);
    return applyScene(after, tr("Change track"), field == 7 ? -1 : mergeKeyFor(trackId, field));
}

QString AudioStudioWorkspace::importSound(const QString& path)
{
    if (!m_project)
        return {};
    QApplication::setOverrideCursor(Qt::WaitCursor);
    auto result = m_project->assets().importFile(path);
    QApplication::restoreOverrideCursor();
    if (!result.ok()) {
        emit statusMessage(result.error());
        return {};
    }
    reloadSounds();
    const QString id = result.value().record.id;
    m_project->sounds().buffer(id); // start decoding now
    emit statusMessage(result.value().duplicate ? tr("This sound was already in the library.")
                                                : tr("Imported \"%1\".").arg(result.value().record.name));
    return id;
}

// --------------------------------------------------------------------------
// Playback and recording
// --------------------------------------------------------------------------

bool AudioStudioWorkspace::isPlaying() const { return m_timer->isActive(); }

void AudioStudioWorkspace::play()
{
    const Scene* s = current();
    if (!s || isPlaying() || !m_project)
        return;
    if (currentFrame() >= s->animation.durationFrames - 1)
        m_timeline->setCurrentFrame(0);
    QHash<QString, audio::AudioBufferPtr> sounds;
    for (const AudioTrack& t : s->audio.tracks) {
        for (const AudioClip& c : t.clips) {
            if (auto b = m_project->sounds().buffer(c.assetId))
                sounds.insert(c.assetId, b);
        }
    }
    if (!m_player)
        m_player = std::make_unique<audio::AudioPlayer>(audio::defaultBackend());
    if (auto st = m_player->play(s->audio, fps(), currentFrame(), sounds); !st.ok()) {
        emit statusMessage(st.error());
        return;
    }
    m_playStartFrame = currentFrame();
    m_timer->start(15);
    refreshTransport();
}

void AudioStudioWorkspace::pause()
{
    if (!m_timer->isActive())
        return;
    m_timer->stop();
    if (m_player)
        m_player->stop();
    refreshTransport();
}

void AudioStudioWorkspace::onTick()
{
    const Scene* s = current();
    if (!s || !m_player) {
        pause();
        return;
    }
    const int frame = m_playStartFrame + int(m_player->elapsedSeconds() * fps());
    if (frame >= s->animation.durationFrames) {
        pause();
        m_timeline->setCurrentFrame(s->animation.durationFrames - 1);
        return;
    }
    m_timeline->setCurrentFrame(frame);
    refreshTransport();
}

bool AudioStudioWorkspace::isRecording() const { return m_recorder && m_recorder->isRecording(); }

bool AudioStudioWorkspace::startRecording()
{
    if (!current() || !m_project || isRecording())
        return false;
    pause();
    if (!m_recorder) {
        m_recorder = std::make_unique<audio::AudioRecorder>(audio::defaultBackend());
        connect(m_recorder.get(), &audio::AudioRecorder::failed, this, [this](const QString& error) {
            emit statusMessage(tr("Recording stopped: %1").arg(error));
            refreshTransport();
        });
    }
    const QString dir = QDir(m_project->rootPath()).filePath(format::kCacheDir + QStringLiteral("/recordings"));
    const QString path =
        QDir(dir).filePath(tr("Recording %1.wav").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH-mm-ss"))));
    if (auto st = m_recorder->start(path); !st.ok()) {
        QMessageBox::warning(this, tr("Record"), st.error());
        return false;
    }
    m_recordStartFrame = currentFrame();
    m_recordPlaceholder.clear();
    if (const AudioClip* c = current()->audio.clip(selectedClipId()); c && c->isPlaceholder()) {
        m_recordPlaceholder = c->id;
        m_recordStartFrame = c->startFrame;
    }
    m_recordButton->setText(tr("■ Stop"));
    m_level->show();
    m_recordTime->show();
    auto* meter = new QTimer(m_recordButton);
    meter->setObjectName(QStringLiteral("RecordMeter"));
    connect(meter, &QTimer::timeout, this, [this, meter] {
        if (!isRecording()) {
            meter->deleteLater();
            return;
        }
        m_level->setValue(int(std::lround(m_recorder->takeLevel() * 100)));
        m_recordTime->setText(timecode(m_recorder->recordedMs() / 1000.0));
    });
    meter->start(80);
    emit statusMessage(tr("Recording… click Stop when you are done."));
    return true;
}

QString AudioStudioWorkspace::stopRecording()
{
    if (!isRecording())
        return {};
    auto file = m_recorder->stop();
    m_recordButton->setText(tr("● Record"));
    m_level->hide();
    m_recordTime->hide();
    if (!file.ok()) {
        emit statusMessage(file.error());
        return {};
    }
    const QString id = importSound(file.value());
    QFile::remove(file.value()); // the Asset Library has its own copy
    if (id.isEmpty())
        return {};
    const QString placeholder = std::exchange(m_recordPlaceholder, QString());
    if (const Scene* s = current(); s && !placeholder.isEmpty() && s->audio.clip(placeholder)) {
        auto sound = m_project->sounds().load(id);
        if (sound.ok()) {
            // Like a made voice: the scene makes room if the take is longer
            // than planned, and the speaker's mouth follows it (TD-025).
            Scene after = speech::placeSpokenLine(
                *s, placeholder,
                speech::LineSound{id, std::max<qint64>(1, sound.value()->durationMs()), QString(),
                                  speech::loudness(*sound.value()), true, speech::voiceShapes(*sound.value())},
                fps());
            after.audio.sortClips();
            if (applyScene(after, tr("Record line"))) {
                emit statusMessage(tr("The recording replaced the placeholder line."));
                return id;
            }
        }
    }
    // Recordings go on a "Voice" track (made if needed).
    QString voice;
    if (const Scene* s = current()) {
        for (const AudioTrack& t : s->audio.tracks) {
            if (t.name == tr("Voice"))
                voice = t.id;
        }
    }
    if (voice.isEmpty())
        voice = addTrack(tr("Voice"));
    (void)m_project->sounds().load(id); // small file: ready at once, so the clip gets its length
    addSound(id, m_recordStartFrame, voice);
    emit statusMessage(tr("Recording added to the Voice track."));
    return id;
}

// --------------------------------------------------------------------------
// Voices
// --------------------------------------------------------------------------

void AudioStudioWorkspace::setVoices(VoiceService* voices)
{
    if (m_voices)
        disconnect(m_voices, nullptr, this, nullptr);
    m_voices = voices;
    if (m_voices)
        connect(m_voices, &VoiceService::voicesChanged, this, &AudioStudioWorkspace::refreshTransport);
    refreshTransport();
}

bool AudioStudioWorkspace::speak()
{
    const Scene* s = current();
    if (!s || !m_voices || !m_project)
        return false;
    pause();
    QString text;
    QString voice;
    if (const AudioClip* c = s->audio.clip(selectedClipId()); c && !c->line.isEmpty()) {
        text = c->line;
        voice = c->voiceId;
        if (voice.isEmpty())
            voice = m_voices->voicesFor(*m_project, {c->speaker}).value(c->speaker);
    }
    SpeakDialog dialog(*m_voices, text, voice, this);
    if (dialog.exec() != QDialog::Accepted)
        return false;
    return speakLine(dialog.text(), dialog.voiceId());
}

bool AudioStudioWorkspace::speakLine(const QString& text, const QString& voiceId)
{
    const Scene* s = current();
    const QString line = text.trimmed().left(audio::kMaxLineLength);
    if (!s || !m_voices || !m_project || line.isEmpty() || voiceId.isEmpty())
        return false;
    QUndoStack* undo = m_project->undoStack();
    const int steps = undo->count();
    undo->beginMacro(tr("Speak line"));
    Scene after = *s;
    QString clipId = selectedClipId();
    AudioClip* c = after.audio.clip(clipId);
    const bool newLine = !c || c->line.isEmpty(); // a story line keeps the scene in step
    if (!newLine) {
        if (c->line != line) {
            c->line = line;
            c->name = (c->speaker.isEmpty() ? tr("Narrator: %1").arg(line)
                                            : QStringLiteral("%1: %2").arg(c->speaker, line)).left(200);
            (void)applyScene(after, tr("Speak line"));
        }
    } else {
        // A new line at the playhead on the Voice track (made if needed).
        AudioTrack* track = nullptr;
        for (AudioTrack& t : after.audio.tracks) {
            if (t.name == tr("Voice"))
                track = &t;
        }
        if (!track && after.audio.tracks.size() < audio::kMaxTracks) {
            after.audio.tracks << audio::makeTrack(tr("Voice"));
            track = &after.audio.tracks.last();
        }
        if (!track) {
            undo->endMacro();
            return false;
        }
        AudioClip clip;
        clip.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        clip.name = line.left(200);
        clip.line = line;
        clip.startFrame = currentFrame();
        clip.lengthMs = 1000;
        track->clips << clip;
        after.audio.sortClips();
        clipId = clip.id;
        (void)applyScene(after, tr("Speak line"));
    }
    const AudioClip* placed = current() ? current()->audio.clip(clipId) : nullptr;
    speech::VoiceApplyResult r;
    if (placed)
        r = m_voices->makeVoices(this, *m_project,
                                 {speech::VoiceLine{m_currentId, clipId, placed->speaker, line, voiceId,
                                                    !newLine}},
                                 tr("Speak line"));
    undo->endMacro();
    if (r.made == 0) {
        if (undo->count() > steps)
            undo->undo(); // nothing was spoken: take the new line away again
        emit statusMessage(VoiceService::describe(r));
        return false;
    }
    selectClip(clipId);
    emit statusMessage(tr("The line was spoken."));
    return true;
}

bool AudioStudioWorkspace::lipSync(const QString& clipId, const QString& objectId)
{
    const Scene* s = current();
    const AudioClip* c = s ? s->audio.clip(clipId) : nullptr;
    if (!c || c->isPlaceholder() || !m_project)
        return false;
    const QString object = objectId.isEmpty() ? speech::speakerObject(*s, c->speaker) : objectId;
    const scene::SceneObject* o = s->object(object);
    if (!o || o->kind != scene::SceneObjectKind::Character) {
        emit statusMessage(tr("Choose the character who says this clip."));
        return false;
    }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    auto sound = m_project->sounds().load(c->assetId);
    QApplication::restoreOverrideCursor();
    if (!sound.ok()) {
        emit statusMessage(tr("Lip sync needs the sound: %1").arg(sound.error()));
        return false;
    }
    Scene after = *s;
    after.audio.clip(clipId)->speaker = o->name;
    bool ok = false;
    after = speech::lipSyncClip(std::move(after), clipId, *sound.value(), fps(), object, &ok);
    if (!ok || !applyScene(after, tr("Lip sync")))
        return false;
    emit statusMessage(tr("%1's mouth now follows the sound.").arg(o->name));
    return true;
}

bool AudioStudioWorkspace::setClipLine(const QString& clipId, const QString& text)
{
    const Scene* s = current();
    if (!s || !s->audio.clip(clipId))
        return false;
    Scene after = *s;
    AudioClip* c = after.audio.clip(clipId);
    const QString line = text.simplified().left(audio::kMaxLineLength);
    if (c->line == line)
        return false;
    c->line = line;
    return applyScene(after, tr("Change words"));
}

QString AudioStudioWorkspace::hearClip(const QString& clipId)
{
    const Scene* s = current();
    const AudioClip* c = s ? s->audio.clip(clipId) : nullptr;
    if (!c || c->isPlaceholder() || !m_voices || !m_project)
        return {};
    pause();
    auto sound = m_project->sounds().load(c->assetId);
    if (!sound.ok()) {
        emit statusMessage(tr("The sound cannot be read: %1").arg(sound.error()));
        return {};
    }
    auto transcript = m_voices->transcribe(this, *sound.value(), c->inMs, c->lengthMs);
    if (!transcript.ok()) {
        emit statusMessage(transcript.error());
        return {};
    }
    const QString text = transcript.value().text().simplified();
    if (text.isEmpty())
        emit statusMessage(tr("No words were heard in this clip."));
    return text;
}

bool AudioStudioWorkspace::transcribeClip(const QString& clipId)
{
    const QString text = hearClip(clipId);
    if (text.isEmpty() || !setClipLine(clipId, text))
        return false;
    emit statusMessage(tr("Transcribed: \"%1\"").arg(text.left(80)));
    return true;
}

int AudioStudioWorkspace::transcribeScene()
{
    const Scene* s = current();
    if (!s || !m_voices || !m_project)
        return 0;
    QStringList ids;
    for (const AudioTrack& t : s->audio.tracks) {
        for (const AudioClip& c : t.clips) {
            if (!c.isPlaceholder() && c.line.trimmed().isEmpty())
                ids << c.id;
        }
    }
    // Listen first, then write all the words in one undo step.
    QList<std::pair<QString, QString>> heard;
    for (const QString& id : ids) {
        const QString text = hearClip(id);
        if (!text.isEmpty())
            heard.append({id, text});
        else if (!m_voices->recognitionUnavailable().isEmpty())
            break; // no point trying the others
    }
    if (heard.isEmpty())
        return 0;
    s = current(); // listening ran an event loop: look again
    if (!s)
        return 0;
    Scene after = *s;
    for (const auto& [id, text] : heard) {
        if (AudioClip* c = after.audio.clip(id))
            c->line = text.left(audio::kMaxLineLength);
    }
    if (!applyScene(after, tr("Transcribe")))
        return 0;
    emit statusMessage(tr("Transcribed %n clip(s).", nullptr, int(heard.size())));
    return int(heard.size());
}

bool AudioStudioWorkspace::makeSceneVoices()
{
    const Scene* s = current();
    if (!s || !m_voices || !m_project)
        return false;
    pause();
    QStringList speakers;
    for (const AudioTrack& t : s->audio.tracks) {
        for (const AudioClip& c : t.clips)
            speakers << c.speaker;
    }
    speakers.removeDuplicates();
    const QMap<QString, QString> chosen = m_voices->voicesFor(*m_project, speakers);
    const auto lines = speech::voiceLines({*s}, false, [&chosen](const QString& who) {
        return chosen.value(who, chosen.value(QString()));
    });
    if (lines.isEmpty())
        return false;
    const speech::VoiceApplyResult r = m_voices->makeVoices(this, *m_project, lines, tr("Make voices"));
    emit statusMessage(VoiceService::describe(r));
    refreshTransport();
    return r.made > 0;
}

} // namespace cf::ui
