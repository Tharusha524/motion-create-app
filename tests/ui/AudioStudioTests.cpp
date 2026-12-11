#include "core/assets/AssetManager.h"
#include "core/audio/AudioBuffer.h"
#include "core/audio/AudioCache.h"
#include "core/project/Project.h"
#include "core/project/ProjectManager.h"
#include "core/scene/SceneLibrary.h"
#include "core/settings/AppSettings.h"
#include "support/TestSupport.h"
#include "ui/MainWindow.h"
#include "ui/audio/AudioTimelineWidget.h"
#include "ui/theme/ThemeManager.h"
#include "ui/workspaces/AnimationStudioWorkspace.h"
#include "ui/workspaces/AudioStudioWorkspace.h"

#include <QCheckBox>
#include <QDir>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTest>
#include <QUndoStack>

#include <gtest/gtest.h>

#include <cmath>
#include <numbers>

using namespace cf;
using namespace cf::ui;

namespace {

/// A tone of the given length (stereo, 48 kHz).
audio::AudioBuffer tone(int ms, double hz = 440)
{
    audio::AudioBuffer b;
    const qint64 frames = qint64(ms) * audio::kSampleRate / 1000;
    b.samples.resize(size_t(frames * 2));
    for (qint64 i = 0; i < frames; ++i) {
        const float v = float(0.5 * std::sin(2 * std::numbers::pi * hz * double(i) / audio::kSampleRate));
        b.samples[size_t(i * 2)] = v;
        b.samples[size_t(i * 2 + 1)] = v;
    }
    return b;
}

struct AudioFixture {
    std::unique_ptr<QTemporaryDir> tmp = test::makeTempDir();
    std::unique_ptr<AppSettings> settings =
        AppSettings::createAt(QDir(tmp->path()).filePath(QStringLiteral("settings.ini")));
    ThemeManager theme;
    ProjectManager projects{*settings};
    std::unique_ptr<MainWindow> window;
    AudioStudioWorkspace* studio = nullptr;
    QString sceneId;

    explicit AudioFixture(bool withProject = true)
    {
        theme.apply(settings->theme());
        window = std::make_unique<MainWindow>(projects, *settings, theme);
        window->resize(1440, 860);
        studio = qobject_cast<AudioStudioWorkspace*>(window->workspace(QStringLiteral("audio")));
        if (withProject) {
            EXPECT_TRUE(projects
                            .createProject(QDir(tmp->path()).filePath(QStringLiteral("projects")),
                                           QStringLiteral("Sound Test"), {640, 360, 24})
                            .ok());
            scene::Scene s = scene::makeScene(QStringLiteral("Talk"), QSizeF(640, 360));
            s.animation.durationFrames = 48; // two seconds
            auto id = project().scenes().add(s);
            EXPECT_TRUE(id.ok());
            sceneId = id.value();
            project().undoStack()->clear();
        }
        window->showWorkspace(QStringLiteral("audio"));
        window->show();
        QCoreApplication::processEvents();
    }
    ~AudioFixture()
    {
        projects.closeProject();
        window.reset();
    }

    Project& project() { return *projects.current(); }
    const scene::Scene& scene() { return *project().scenes().find(sceneId); }
    template <typename T>
    T* child(const QString& name)
    {
        T* w = studio->findChild<T*>(name);
        EXPECT_NE(w, nullptr) << name.toStdString();
        return w;
    }
    /// Imports a tone as a sound asset and waits until it is decoded.
    QString importTone(const QString& name, int ms)
    {
        const QString path = QDir(tmp->path()).filePath(name);
        EXPECT_TRUE(audio::writeWavFile(path, tone(ms)).ok());
        const QString id = studio->importSound(path);
        EXPECT_FALSE(id.isEmpty());
        EXPECT_TRUE(project().sounds().load(id).ok());
        return id;
    }
    /// Adds a sound and returns the new clip id.
    QString addClip(const QString& assetId, int frame, const QString& track = {})
    {
        EXPECT_TRUE(studio->addSound(assetId, frame, track));
        return studio->selectedClipId();
    }
    void screenshot(const QString& name)
    {
        const QString dir = qEnvironmentVariable("CF_SCREENSHOT_DIR");
        if (dir.isEmpty())
            return;
        QDir().mkpath(dir);
        QCoreApplication::processEvents();
        window->grab().save(QDir(dir).filePath(name + QStringLiteral(".png")));
    }
};

} // namespace

TEST(AudioStudio, WithoutProjectShowsHint)
{
    AudioFixture f(false);
    ASSERT_NE(f.studio, nullptr);
    EXPECT_EQ(f.studio->findChild<QStackedWidget*>()->currentIndex(), 0);
    EXPECT_TRUE(f.studio->addTrack().isEmpty());
    EXPECT_FALSE(f.studio->startRecording());
}

TEST(AudioStudio, ImportAndAddSoundsAreUndoable)
{
    AudioFixture f;
    EXPECT_EQ(f.studio->currentSceneId(), f.sceneId);
    const QString id = f.importTone(QStringLiteral("hello.wav"), 1000);
    ASSERT_EQ(f.studio->soundList()->count(), 1);
    EXPECT_EQ(f.studio->soundList()->item(0)->text(), QStringLiteral("hello"));

    const QString clip = f.addClip(id, 12);
    ASSERT_FALSE(clip.isEmpty());
    ASSERT_EQ(f.scene().audio.tracks.size(), 1); // a track was made for it
    const audio::AudioClip* c = f.scene().audio.clip(clip);
    ASSERT_NE(c, nullptr);
    EXPECT_EQ(c->startFrame, 12);
    EXPECT_EQ(c->lengthMs, 1000);
    EXPECT_EQ(c->name, QStringLiteral("hello"));
    EXPECT_FALSE(f.studio->timeline()->clipRect(clip).isEmpty());

    // A second sound on the same track.
    const QString track = f.scene().audio.tracks.first().id;
    f.addClip(id, 36, track);
    EXPECT_EQ(f.scene().audio.tracks.first().clips.size(), 2);

    f.project().undoStack()->undo();
    EXPECT_EQ(f.scene().audio.clipCount(), 1);
    f.project().undoStack()->undo();
    EXPECT_TRUE(f.scene().audio.isEmpty());
    f.project().undoStack()->redo();
    EXPECT_EQ(f.scene().audio.clipCount(), 1);

    // The scene keeps its sound after saving and reopening the project.
    ASSERT_TRUE(f.project().save().ok());
    const QString root = f.project().rootPath();
    f.projects.closeProject();
    ASSERT_TRUE(f.projects.openProject(root).ok());
    EXPECT_EQ(f.scene().audio.clipCount(), 1);
    EXPECT_EQ(f.studio->currentSceneId(), f.sceneId);
}

TEST(AudioStudio, SoundStillLoadingIsAddedWhenReady)
{
    AudioFixture f;
    const QString path = QDir(f.tmp->path()).filePath(QStringLiteral("late.wav"));
    ASSERT_TRUE(audio::writeWavFile(path, tone(500)).ok());
    auto imported = f.project().assets().importFile(path);
    ASSERT_TRUE(imported.ok());
    const QString id = imported.value().record.id;
    f.project().sounds().forget(id);

    QSignalSpy loaded(&f.project().sounds(), &audio::AudioCache::loaded);
    EXPECT_TRUE(f.studio->addSound(id, 5));
    if (f.scene().audio.isEmpty())
        ASSERT_TRUE(loaded.wait(10000));
    QCoreApplication::processEvents();
    ASSERT_EQ(f.scene().audio.clipCount(), 1);
    EXPECT_EQ(f.scene().audio.tracks.first().clips.first().startFrame, 5);
    EXPECT_EQ(f.scene().audio.tracks.first().clips.first().lengthMs, 500);

    // A broken file is refused with a message, not a clip.
    const QString bad = QDir(f.tmp->path()).filePath(QStringLiteral("broken.wav"));
    QFile file(bad);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write("RIFF this is not a sound");
    file.close();
    auto badImport = f.project().assets().importFile(bad);
    if (badImport.ok()) { // the library may refuse it already
        QSignalSpy status(f.studio, &AudioStudioWorkspace::statusMessage);
        QSignalSpy failed(&f.project().sounds(), &audio::AudioCache::failed);
        f.studio->addSound(badImport.value().record.id, 0);
        if (f.project().sounds().isLoading(badImport.value().record.id))
            ASSERT_TRUE(failed.wait(30000)); // falls back to FFmpeg, which can start slowly
        QCoreApplication::processEvents();
        EXPECT_EQ(f.scene().audio.clipCount(), 1);
        EXPECT_FALSE(status.isEmpty());
    }
}

TEST(AudioStudio, MoveTrimFadeAndVolume)
{
    AudioFixture f;
    const QString id = f.importTone(QStringLiteral("music.wav"), 2000);
    const QString clip = f.addClip(id, 0);
    const QString first = f.scene().audio.tracks.first().id;
    const QString second = f.studio->addTrack(QStringLiteral("Music"));
    ASSERT_FALSE(second.isEmpty());
    ASSERT_EQ(f.scene().audio.tracks.size(), 2);
    f.project().undoStack()->clear();

    // Move to the second track at frame 6.
    EXPECT_TRUE(f.studio->moveClip(clip, second, 6));
    EXPECT_TRUE(f.scene().audio.tracks.at(0).clips.isEmpty());
    ASSERT_EQ(f.scene().audio.tracks.at(1).clips.size(), 1);
    EXPECT_EQ(f.scene().audio.clip(clip)->startFrame, 6);

    // Trim: start 250 ms into the file, play 1 s; never past the end of the file.
    EXPECT_TRUE(f.studio->trimClip(clip, 6, 250, 1000));
    EXPECT_EQ(f.scene().audio.clip(clip)->inMs, 250);
    EXPECT_EQ(f.scene().audio.clip(clip)->lengthMs, 1000);
    EXPECT_TRUE(f.studio->trimClip(clip, 6, 250, 9000));
    EXPECT_EQ(f.scene().audio.clip(clip)->lengthMs, 1750);

    // Fades are limited to the clip; volume to 200 %.
    EXPECT_TRUE(f.studio->setClipValues(clip, 5.0, 1500, 900, false));
    const audio::AudioClip* c = f.scene().audio.clip(clip);
    EXPECT_DOUBLE_EQ(c->volume, 2.0);
    EXPECT_EQ(c->fadeInMs, 1500);
    EXPECT_EQ(c->fadeOutMs, 250);

    // The properties panel edits the selected clip; repeated volume steps merge.
    f.studio->selectClip(clip);
    f.child<QCheckBox>(QStringLiteral("ClipMute"))->setChecked(true);
    EXPECT_TRUE(f.scene().audio.clip(clip)->muted);
    auto* volume = f.child<QSpinBox>(QStringLiteral("ClipVolume"));
    EXPECT_EQ(volume->value(), 200);
    const int steps = f.project().undoStack()->count();
    volume->setValue(80);
    volume->setValue(60);
    EXPECT_NEAR(f.scene().audio.clip(clip)->volume, 0.6, 1e-9);
    EXPECT_EQ(f.project().undoStack()->count(), steps + 1);

    // Everything is undoable back to the start.
    while (f.project().undoStack()->canUndo())
        f.project().undoStack()->undo();
    ASSERT_EQ(f.scene().audio.tracks.at(0).clips.size(), 1);
    c = f.scene().audio.clip(clip);
    EXPECT_EQ(c->startFrame, 0);
    EXPECT_EQ(c->inMs, 0);
    EXPECT_EQ(c->lengthMs, 2000);
    EXPECT_DOUBLE_EQ(c->volume, 1.0);
    EXPECT_FALSE(c->muted);
    EXPECT_EQ(first, f.scene().audio.tracks.at(0).id);
}

TEST(AudioStudio, DragAndTrimWithTheMouse)
{
    AudioFixture f;
    const QString id = f.importTone(QStringLiteral("drag.wav"), 1000);
    const QString clip = f.addClip(id, 0);
    AudioTimelineWidget* tl = f.studio->timeline();
    tl->setPixelsPerFrame(10);
    QCoreApplication::processEvents();

    // Drag the clip body 12 frames to the right.
    QRectF r = tl->clipRect(clip);
    ASSERT_FALSE(r.isEmpty());
    const QPoint from = r.center().toPoint();
    QTest::mousePress(tl, Qt::LeftButton, {}, from);
    QTest::mouseMove(tl, from + QPoint(60, 0));
    QTest::mouseMove(tl, from + QPoint(120, 0));
    QTest::mouseRelease(tl, Qt::LeftButton, {}, from + QPoint(120, 0));
    EXPECT_EQ(f.scene().audio.clip(clip)->startFrame, 12);
    EXPECT_EQ(f.studio->selectedClipId(), clip);

    // Drag the right edge 6 frames (250 ms at 24 fps) to the left.
    r = tl->clipRect(clip);
    const QPoint edge(int(r.right()) - 2, int(r.center().y()));
    QTest::mousePress(tl, Qt::LeftButton, {}, edge);
    QTest::mouseMove(tl, edge - QPoint(30, 0));
    QTest::mouseMove(tl, edge - QPoint(60, 0));
    QTest::mouseRelease(tl, Qt::LeftButton, {}, edge - QPoint(60, 0));
    EXPECT_NEAR(double(f.scene().audio.clip(clip)->lengthMs), 750.0, 1.0);
    EXPECT_EQ(f.scene().audio.clip(clip)->startFrame, 12);

    // Delete removes the selected clip.
    tl->setFocus();
    QTest::keyClick(tl, Qt::Key_Delete);
    EXPECT_EQ(f.scene().audio.clipCount(), 0);
}

TEST(AudioStudio, TrackPropertiesAndRemoval)
{
    AudioFixture f;
    const QString track = f.studio->addTrack();
    ASSERT_FALSE(track.isEmpty());
    EXPECT_EQ(f.studio->selectedTrackId(), track);
    EXPECT_EQ(f.scene().audio.tracks.first().name, QStringLiteral("Track 1"));

    auto* name = f.child<QLineEdit>(QStringLiteral("TrackName"));
    name->setText(QStringLiteral("Dialogue"));
    emit name->editingFinished();
    EXPECT_EQ(f.scene().audio.tracks.first().name, QStringLiteral("Dialogue"));
    f.child<QSpinBox>(QStringLiteral("TrackVolume"))->setValue(50);
    EXPECT_DOUBLE_EQ(f.scene().audio.tracks.first().volume, 0.5);
    f.child<QCheckBox>(QStringLiteral("TrackMute"))->setChecked(true);
    EXPECT_TRUE(f.scene().audio.tracks.first().muted);

    f.child<QPushButton>(QStringLiteral("RemoveTrack"))->click();
    EXPECT_TRUE(f.scene().audio.tracks.isEmpty());
    f.project().undoStack()->undo();
    ASSERT_EQ(f.scene().audio.tracks.size(), 1);
    EXPECT_EQ(f.scene().audio.tracks.first().name, QStringLiteral("Dialogue"));
}

TEST(AudioStudio, PlaybackMovesThePlayheadAndStopsAtTheEnd)
{
    AudioFixture f;
    const QString id = f.importTone(QStringLiteral("beep.wav"), 500);
    f.addClip(id, 0);
    f.studio->setCurrentFrame(36);
    f.studio->play();
    ASSERT_TRUE(f.studio->isPlaying());
    QTest::qWait(250);
    EXPECT_GT(f.studio->currentFrame(), 36);
    // The scene is 48 frames: playback stops at the last frame.
    QTRY_VERIFY_WITH_TIMEOUT(!f.studio->isPlaying(), 3000);
    EXPECT_EQ(f.studio->currentFrame(), 47);

    // Play again from the end starts at the beginning; pause stops it.
    f.studio->play();
    EXPECT_TRUE(f.studio->isPlaying());
    EXPECT_LT(f.studio->currentFrame(), 10);
    f.studio->pause();
    EXPECT_FALSE(f.studio->isPlaying());
}

TEST(AudioStudio, RecordingAddsATakeOnTheVoiceTrack)
{
    AudioFixture f; // tests use the silent "null" audio device
    f.studio->setCurrentFrame(10);
    ASSERT_TRUE(f.studio->startRecording());
    EXPECT_TRUE(f.studio->isRecording());
    QTest::qWait(500);
    const QString id = f.studio->stopRecording();
    ASSERT_FALSE(id.isEmpty());
    EXPECT_FALSE(f.studio->isRecording());

    ASSERT_EQ(f.scene().audio.tracks.size(), 1);
    EXPECT_EQ(f.scene().audio.tracks.first().name, QStringLiteral("Voice"));
    ASSERT_EQ(f.scene().audio.clipCount(), 1);
    const audio::AudioClip& take = f.scene().audio.tracks.first().clips.first();
    EXPECT_EQ(take.startFrame, 10);
    EXPECT_GT(take.lengthMs, 200);
    EXPECT_EQ(take.assetId, id);
    // The take is in the Asset Library; the temporary file is gone.
    auto record = f.project().assets().find(id);
    ASSERT_TRUE(record.ok() && record.value());
    EXPECT_TRUE(QDir(f.project().rootPath() + QStringLiteral("/.cache/recordings")).isEmpty());

    // A second take goes on the same Voice track.
    f.studio->setCurrentFrame(40);
    ASSERT_TRUE(f.studio->startRecording());
    QTest::qWait(300);
    ASSERT_FALSE(f.studio->stopRecording().isEmpty());
    EXPECT_EQ(f.scene().audio.tracks.size(), 1);
    EXPECT_EQ(f.scene().audio.clipCount(), 2);
}

TEST(AudioStudio, AnimationStudioPlaysTheSceneSound)
{
    AudioFixture f;
    const QString id = f.importTone(QStringLiteral("theme.wav"), 1500);
    f.addClip(id, 0);
    f.addClip(id, 24, f.studio->addTrack(QStringLiteral("Effects")));
    f.studio->selectClip(f.scene().audio.tracks.first().clips.first().id);
    f.screenshot(QStringLiteral("phase5-audio-studio"));

    auto* anim = qobject_cast<AnimationStudioWorkspace*>(f.window->workspace(QStringLiteral("animation")));
    ASSERT_NE(anim, nullptr);
    f.window->showWorkspace(QStringLiteral("animation"));
    anim->selectScene(f.sceneId);
    anim->play();
    EXPECT_TRUE(anim->isPlayingSound());
    QTest::qWait(300);
    EXPECT_GT(anim->currentFrame(), 0);
    anim->pause();
    EXPECT_FALSE(anim->isPlayingSound());
}
