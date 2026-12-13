#include "core/assets/AssetManager.h"
#include "core/audio/AudioBuffer.h"
#include "core/character/CharacterLibrary.h"
#include "core/project/Project.h"
#include "core/project/ProjectManager.h"
#include "core/render/Ffmpeg.h"
#include "core/scene/SceneLibrary.h"
#include "core/settings/AppSettings.h"
#include "support/TestSupport.h"
#include "ui/MainWindow.h"
#include "ui/theme/ThemeManager.h"
#include "ui/workspaces/ProductionStudioWorkspace.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSignalSpy>
#include <QTest>
#include <QUndoStack>

#include <gtest/gtest.h>

using namespace cf;
using namespace cf::ui;
using render::ExportFormat;

namespace {

struct ProductionFixture {
    std::unique_ptr<QTemporaryDir> tmp = test::makeTempDir();
    std::unique_ptr<AppSettings> settings =
        AppSettings::createAt(QDir(tmp->path()).filePath(QStringLiteral("settings.ini")));
    ThemeManager theme;
    ProjectManager projects{*settings};
    std::unique_ptr<MainWindow> window;
    ProductionStudioWorkspace* studio = nullptr;
    QStringList sceneIds;

    explicit ProductionFixture(bool withProject = true)
    {
        theme.apply(settings->theme());
        window = std::make_unique<MainWindow>(projects, *settings, theme);
        window->resize(1440, 860);
        studio = qobject_cast<ProductionStudioWorkspace*>(window->workspace(QStringLiteral("production")));
        if (withProject) {
            EXPECT_TRUE(projects
                            .createProject(QDir(tmp->path()).filePath(QStringLiteral("projects")),
                                           QStringLiteral("Film Test"), {640, 360, 24})
                            .ok());
            const QList<std::pair<QString, QColor>> scenes = {{QStringLiteral("Intro"), QColor(220, 40, 40)},
                                                               {QStringLiteral("Middle"), QColor(40, 200, 40)},
                                                               {QStringLiteral("End"), QColor(40, 40, 220)}};
            for (const auto& [name, color] : scenes) {
                scene::Scene s = scene::makeScene(name, QSizeF(640, 360));
                s.background = color;
                s.animation.durationFrames = 12; // half a second each
                auto id = project().scenes().add(s);
                EXPECT_TRUE(id.ok());
                sceneIds << id.value();
            }
            project().undoStack()->clear();
        }
        window->showWorkspace(QStringLiteral("production"));
        window->show();
        QCoreApplication::processEvents();
    }
    ~ProductionFixture()
    {
        projects.closeProject();
        window.reset();
    }

    Project& project() { return *projects.current(); }
    /// Scenes in the order of the Scenes list (sorted by name).
    QStringList libraryOrder()
    {
        QStringList ids;
        for (const scene::Scene& s : project().scenes().scenes())
            ids << s.id;
        return ids;
    }
    template <typename T>
    T* child(const QString& name)
    {
        T* w = studio->findChild<T*>(name);
        EXPECT_NE(w, nullptr) << name.toStdString();
        return w;
    }
    QString out(const QString& name) { return QDir(tmp->path()).filePath(QStringLiteral("out/") + name); }
    render::ExportResult exportAndWait()
    {
        QSignalSpy done(studio, &ProductionStudioWorkspace::exportFinished);
        EXPECT_TRUE(studio->startExport(false));
        EXPECT_TRUE(studio->isExporting());
        EXPECT_TRUE(done.wait(120000));
        return studio->lastResult();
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

TEST(ProductionStudio, ReplacesThePlaceholderAndNeedsAProject)
{
    ProductionFixture f(false);
    ASSERT_NE(f.studio, nullptr);
    EXPECT_EQ(f.window->currentWorkspaceId(), QStringLiteral("production"));
    EXPECT_TRUE(f.studio->filmSceneIds().isEmpty());
}

TEST(ProductionStudio, FilmOrderAndExclusionsAreUndoable)
{
    ProductionFixture f;
    auto* list = f.child<QListWidget>(QStringLiteral("FilmList"));
    ASSERT_EQ(list->count(), 3);
    // By default the film follows the Scenes list: End, Intro, Middle.
    const QStringList start = f.libraryOrder();
    EXPECT_EQ(start, (QStringList{f.sceneIds[2], f.sceneIds[0], f.sceneIds[1]}));
    EXPECT_EQ(f.studio->filmSceneIds(), start);
    EXPECT_TRUE(f.child<QLabel>(QStringLiteral("FilmLength"))->text().contains(QStringLiteral("0:02")));

    // Move "End" (first) to the last place with the button.
    list->setCurrentRow(0);
    f.child<QPushButton>(QStringLiteral("FilmDown"))->click();
    f.child<QPushButton>(QStringLiteral("FilmDown"))->click();
    EXPECT_EQ(f.studio->filmSceneIds(), f.sceneIds); // Intro, Middle, End
    EXPECT_EQ(list->currentRow(), 2);
    EXPECT_FALSE(f.child<QPushButton>(QStringLiteral("FilmDown"))->isEnabled());

    // Untick "Middle" (the checkbox in the list).
    list->item(1)->setCheckState(Qt::Unchecked);
    QCoreApplication::processEvents();
    EXPECT_EQ(f.studio->filmSceneIds(), (QStringList{f.sceneIds[0], f.sceneIds[2]}));
    EXPECT_TRUE(f.project().isDirty());

    f.project().undoStack()->undo();
    EXPECT_EQ(f.studio->filmSceneIds(), f.sceneIds);
    f.project().undoStack()->undo();
    f.project().undoStack()->undo();
    EXPECT_EQ(f.studio->filmSceneIds(), start);

    // Once the film has its own order, a new scene joins the end of it
    // (without one, the film simply follows the sorted Scenes list).
    f.project().undoStack()->redo();
    auto id = f.project().scenes().add(scene::makeScene(QStringLiteral("Bonus"), QSizeF(640, 360)));
    ASSERT_TRUE(id.ok());
    EXPECT_EQ(f.studio->filmSceneIds().last(), id.value());
    EXPECT_EQ(list->count(), 4);
}

TEST(ProductionStudio, ExportsTheFilmAsWav)
{
    ProductionFixture f;
    // Give the middle scene a sound.
    const QString wav = QDir(f.tmp->path()).filePath(QStringLiteral("beep.wav"));
    audio::AudioBuffer beep;
    beep.samples.assign(size_t(audio::kSampleRate / 4) * audio::kChannels, 0.4f);
    ASSERT_TRUE(audio::writeWavFile(wav, beep).ok());
    auto imported = f.project().assets().importFile(wav);
    ASSERT_TRUE(imported.ok()) << imported.error().toStdString();
    scene::Scene middle = *f.project().scenes().find(f.sceneIds[1]);
    audio::AudioTrack t = audio::makeTrack(QStringLiteral("Sound"));
    t.clips << audio::makeClip(imported.value().record.id, QStringLiteral("Beep"), 250, 0);
    t.clips.last().line = QStringLiteral("Beep beep!"); // its subtitle
    middle.audio.tracks << t;
    ASSERT_TRUE(f.project().scenes().update(middle, QStringLiteral("Add sound")).ok());

    FilmOrder film;
    film.order = f.sceneIds; // Intro, Middle, End
    f.project().setFilm(film, QStringLiteral("Order"));
    f.studio->setFormat(ExportFormat::Wav);
    f.studio->setOutputPath(f.out(QStringLiteral("film.wav")));
    // Subtitles: a file is possible with sound only; burning in is not.
    auto* subtitleFile = f.child<QCheckBox>(QStringLiteral("SubtitleFile"));
    auto* burn = f.child<QCheckBox>(QStringLiteral("BurnSubtitles"));
    EXPECT_FALSE(burn->isEnabled());
    burn->setChecked(true);
    subtitleFile->setChecked(true);
    EXPECT_TRUE(f.studio->exportSettings().subtitleFile);
    EXPECT_FALSE(f.studio->exportSettings().burnSubtitles);
    const render::ExportResult r = f.exportAndWait();
    ASSERT_TRUE(r.status.ok()) << r.status.error().toStdString();
    QFile srt(f.out(QStringLiteral("film.srt")));
    ASSERT_TRUE(srt.open(QIODevice::ReadOnly));
    EXPECT_EQ(QString::fromUtf8(srt.readAll()),
              QStringLiteral("1\r\n00:00:00,500 --> 00:00:00,750\r\nBeep beep!\r\n\r\n"));
    EXPECT_FALSE(r.subtitlePath.isEmpty());
    auto decoded = audio::decodeAudioFile(f.out(QStringLiteral("film.wav")));
    ASSERT_TRUE(decoded.ok());
    EXPECT_EQ(decoded.value().durationMs(), 1500);
    const auto& s = decoded.value().samples;
    EXPECT_NEAR(s[size_t(audio::kSampleRate / 4) * 2], 0.0, 1e-3);                     // intro: silent
    EXPECT_NEAR(s[size_t(audio::kSampleRate / 2 + audio::kSampleRate / 8) * 2], 0.4, 1e-3); // middle: beep
    EXPECT_TRUE(QFileInfo::exists(r.logPath));
    EXPECT_TRUE(r.logPath.startsWith(f.project().rootPath()));

    auto* history = f.child<QListWidget>(QStringLiteral("ExportHistory"));
    ASSERT_EQ(history->count(), 1);
    EXPECT_TRUE(history->item(0)->text().contains(QStringLiteral("film.wav")));
    EXPECT_FALSE(f.studio->isExporting());
    EXPECT_TRUE(f.child<QPushButton>(QStringLiteral("ExportButton"))->isEnabled());
}

TEST(ProductionStudio, PngSequenceOfOneSceneAndCancel)
{
    ProductionFixture f;
    f.studio->setExportWholeFilm(false, f.sceneIds[2]);
    f.studio->setFormat(ExportFormat::PngSequence);
    f.studio->setCustomSize(QSize(64, 36), 12);
    f.studio->setOutputPath(f.out(QStringLiteral("end")));
    EXPECT_TRUE(f.child<QLabel>(QStringLiteral("ExportSummary"))->text().contains(QStringLiteral("6 frames")));
    const render::ExportResult r = f.exportAndWait();
    ASSERT_TRUE(r.status.ok()) << r.status.error().toStdString();
    const QStringList files = QDir(f.out(QStringLiteral("end"))).entryList({QStringLiteral("*.png")});
    ASSERT_EQ(files.size(), 6);
    EXPECT_EQ(QColor(QImage(QDir(f.out(QStringLiteral("end"))).filePath(files.first())).pixel(32, 18)),
              QColor(40, 40, 220));

    // A long export can be cancelled from the Cancel button.
    scene::Scene longScene = *f.project().scenes().find(f.sceneIds[0]);
    longScene.animation.durationFrames = 5000;
    ASSERT_TRUE(f.project().scenes().update(longScene, QStringLiteral("Longer")).ok());
    f.studio->setExportWholeFilm(false, f.sceneIds[0]);
    f.studio->setCustomSize(QSize(1280, 720), 60);
    f.studio->setOutputPath(f.out(QStringLiteral("long")));
    QSignalSpy done(f.studio, &ProductionStudioWorkspace::exportFinished);
    ASSERT_TRUE(f.studio->startExport(false));
    QTest::qWait(300);
    f.child<QPushButton>(QStringLiteral("CancelExport"))->click();
    ASSERT_TRUE(done.wait(30000));
    EXPECT_TRUE(f.studio->lastResult().cancelled);
    EXPECT_FALSE(QFileInfo::exists(f.out(QStringLiteral("long"))));
    EXPECT_FALSE(QFileInfo::exists(f.out(QStringLiteral("long.part"))));
}

TEST(ProductionStudio, ExportsMp4WhileTheProjectCanStillBeEdited)
{
    if (ffmpeg::find().isEmpty())
        GTEST_SKIP() << "ffmpeg.exe not found (set CF_FFMPEG_DIR when building)";
    ProductionFixture f;
    f.studio->setFormat(ExportFormat::Mp4);
    f.studio->setPreset(QStringLiteral("project"));
    EXPECT_EQ(f.studio->exportSettings().size, QSize(640, 360));
    f.studio->setOutputPath(f.out(QStringLiteral("film.mp4")));
    QSignalSpy done(f.studio, &ProductionStudioWorkspace::exportFinished);
    ASSERT_TRUE(f.studio->startExport(false));
    // Editing during the export does not disturb it (it works on a copy).
    scene::Scene intro = *f.project().scenes().find(f.sceneIds[0]);
    intro.background = Qt::yellow;
    ASSERT_TRUE(f.project().scenes().update(intro, QStringLiteral("Recolour")).ok());
    ASSERT_TRUE(done.wait(120000));
    const render::ExportResult r = f.studio->lastResult();
    ASSERT_TRUE(r.status.ok()) << r.status.error().toStdString();
    EXPECT_GT(QFileInfo(f.out(QStringLiteral("film.mp4"))).size(), 1000);
    f.screenshot(QStringLiteral("phase5-production-studio"));

    // The suggested name for the next export is free again.
    const QString next = f.studio->exportSettings().outputPath;
    EXPECT_FALSE(QFileInfo::exists(QDir::fromNativeSeparators(next)));
}

TEST(ProductionStudio, RefusesBadSettingsWithoutStarting)
{
    ProductionFixture f;
    f.studio->setFormat(ExportFormat::PngSequence);
    QDir().mkpath(f.out(QStringLiteral("full")));
    test::writeFile(f.out(QStringLiteral("full")), QStringLiteral("x.txt"), "x");
    f.studio->setOutputPath(f.out(QStringLiteral("full")));
    // A modal warning would block the test: check validation directly.
    EXPECT_FALSE(render::validateExportSettings(f.studio->exportSettings()).ok());
    // Unticking every scene leaves nothing to export.
    for (const QString& id : f.sceneIds)
        f.studio->setSceneIncluded(id, false);
    EXPECT_TRUE(f.studio->filmSceneIds().isEmpty());
    EXPECT_TRUE(f.child<QLabel>(QStringLiteral("ExportSummary"))->text().contains(QStringLiteral("Nothing")));
}

// Episodes (TD-050): films of their own, made of chosen scenes; undoable.
TEST(ProductionStudio, EpisodesHaveTheirOwnScenes)
{
    ProductionFixture f;
    auto* combo = f.child<QComboBox>(QStringLiteral("EpisodeCombo"));
    auto* list = f.child<QListWidget>(QStringLiteral("FilmList"));
    ASSERT_EQ(combo->count(), 1); // the whole film
    EXPECT_FALSE(f.child<QPushButton>(QStringLiteral("RemoveEpisode"))->isEnabled());
    EXPECT_FALSE(f.child<QPushButton>(QStringLiteral("AddAllEpisodes"))->isEnabled());

    const QString id = f.studio->addEpisode(QStringLiteral("Episode 1: The start"));
    ASSERT_FALSE(id.isEmpty());
    EXPECT_EQ(combo->count(), 2);
    EXPECT_EQ(f.studio->currentEpisode(), id);
    EXPECT_TRUE(f.studio->filmSceneIds().isEmpty()); // a new episode has no scenes
    ASSERT_EQ(list->count(), 3);
    for (int i = 0; i < list->count(); ++i)
        EXPECT_EQ(list->item(i)->checkState(), Qt::Unchecked);
    EXPECT_TRUE(f.child<QLabel>(QStringLiteral("FilmLength"))->text().contains(QStringLiteral("episode")));

    // Tick End, then Intro: they play in the order they were ticked.
    EXPECT_TRUE(f.studio->setSceneIncluded(f.sceneIds[2], true));
    EXPECT_TRUE(f.studio->setSceneIncluded(f.sceneIds[0], true));
    EXPECT_EQ(f.studio->filmSceneIds(), (QStringList{f.sceneIds[2], f.sceneIds[0]}));
    EXPECT_TRUE(f.studio->moveScene(f.sceneIds[0], -1));
    EXPECT_EQ(f.studio->filmSceneIds(), (QStringList{f.sceneIds[0], f.sceneIds[2]}));
    // Ticking in the list.
    list->item(2)->setCheckState(Qt::Checked); // Middle (not in it yet: last row)
    QCoreApplication::processEvents();
    EXPECT_EQ(f.studio->filmSceneIds(), (QStringList{f.sceneIds[0], f.sceneIds[2], f.sceneIds[1]}));
    // The main film is untouched.
    EXPECT_EQ(f.project().filmSceneIds(), f.libraryOrder());
    EXPECT_EQ(f.project().filmSceneIds(id), f.studio->filmSceneIds());
    // A new scene does not join the episode by itself.
    ASSERT_TRUE(f.project().scenes().add(scene::makeScene(QStringLiteral("Bonus"), QSizeF(640, 360))).ok());
    EXPECT_EQ(f.studio->filmSceneIds().size(), 3);
    EXPECT_EQ(f.studio->currentEpisode(), id);

    EXPECT_TRUE(f.studio->renameEpisode(id, QStringLiteral("Pilot")));
    EXPECT_EQ(combo->currentText(), QStringLiteral("Pilot"));
    f.screenshot(QStringLiteral("production-episodes"));

    // Back to the whole film, and undo everything about the episode.
    EXPECT_TRUE(f.studio->setCurrentEpisode(QString()));
    EXPECT_EQ(f.studio->filmSceneIds().size(), 4);
    EXPECT_TRUE(f.studio->setCurrentEpisode(id));
    EXPECT_TRUE(f.studio->removeEpisode(id));
    EXPECT_EQ(combo->count(), 1);
    EXPECT_TRUE(f.studio->currentEpisode().isEmpty());
    f.project().undoStack()->undo(); // the delete
    ASSERT_NE(f.project().episode(id), nullptr);
    EXPECT_EQ(f.project().episode(id)->name, QStringLiteral("Pilot"));
    EXPECT_EQ(f.project().filmSceneIds(id).size(), 3);

    // Saved with the project.
    ASSERT_TRUE(f.project().save().ok());
    auto manifest = ProjectManifest::readFile(QDir(f.project().rootPath()).filePath(QStringLiteral("project.json")));
    ASSERT_TRUE(manifest.ok());
    ASSERT_EQ(manifest.value().episodes.size(), 1);
    EXPECT_EQ(manifest.value().episodes.first().name, QStringLiteral("Pilot"));
}

// The render queue (TD-050): every episode and a scene, made one after
// another; Stop keeps the rest waiting.
TEST(ProductionStudio, RenderQueueMakesExportsInTurn)
{
    ProductionFixture f;
    const QString one = f.studio->addEpisode(QStringLiteral("Episode 1"), {f.sceneIds[0], f.sceneIds[1]});
    const QString two = f.studio->addEpisode(QStringLiteral("Episode 2"), {f.sceneIds[2]});
    f.studio->addEpisode(QStringLiteral("Empty"));
    ASSERT_FALSE(one.isEmpty());
    ASSERT_FALSE(two.isEmpty());
    f.studio->setFormat(ExportFormat::Wav);
    EXPECT_EQ(f.studio->addAllEpisodesToQueue(), 2); // the empty one is left out
    render::RenderQueue& q = f.studio->queue();
    ASSERT_EQ(q.tasks().size(), 2);
    EXPECT_TRUE(q.tasks().at(0).settings.outputPath.endsWith(QStringLiteral("Episode 1.wav")));
    EXPECT_TRUE(q.tasks().at(1).settings.outputPath.endsWith(QStringLiteral("Episode 2.wav")));
    EXPECT_EQ(q.tasks().at(0).sceneIds, (QStringList{f.sceneIds[0], f.sceneIds[1]}));

    // One scene as PNG frames too; the same output twice is refused.
    f.studio->setCurrentEpisode(QString());
    f.studio->setFormat(ExportFormat::PngSequence);
    f.studio->setExportWholeFilm(false, f.sceneIds[1]);
    f.studio->setOutputPath(f.out(QStringLiteral("middle frames")));
    EXPECT_TRUE(f.studio->addToQueue());
    f.studio->setOutputPath(f.out(QStringLiteral("middle frames")));
    EXPECT_FALSE(f.studio->addToQueue());
    ASSERT_EQ(q.tasks().size(), 3);
    auto* queueList = f.child<QListWidget>(QStringLiteral("QueueList"));
    EXPECT_EQ(queueList->count(), 3);
    EXPECT_TRUE(f.child<QPushButton>(QStringLiteral("StartQueue"))->isEnabled());

    // Start, and stop at once: the running export goes back to waiting.
    QSignalSpy finished(&q, &render::RenderQueue::finished);
    ASSERT_TRUE(f.studio->startQueue());
    EXPECT_TRUE(f.studio->isExporting());
    EXPECT_FALSE(f.child<QPushButton>(QStringLiteral("ExportButton"))->isEnabled());
    f.studio->stopQueue();
    ASSERT_TRUE(finished.wait(60000));
    EXPECT_TRUE(finished.first().at(2).toBool()); // stopped
    EXPECT_FALSE(f.studio->isExporting());
    EXPECT_GT(q.count(render::TaskState::Waiting), 0);

    // Start again: everything is made, in turn.
    finished.clear();
    QSignalSpy started(&q, &render::RenderQueue::taskStarted);
    ASSERT_TRUE(f.studio->startQueue());
    ASSERT_TRUE(finished.wait(120000));
    EXPECT_FALSE(finished.first().at(2).toBool());
    EXPECT_EQ(finished.first().at(1).toInt(), 0); // none failed
    EXPECT_EQ(q.count(render::TaskState::Done), 3);
    for (int i = 1; i < started.size(); ++i)
        EXPECT_LT(started.at(i - 1).first().toInt(), started.at(i).first().toInt());
    for (const render::RenderTask& t : q.tasks())
        EXPECT_TRUE(QFileInfo::exists(t.settings.outputPath)) << t.settings.outputPath.toStdString();
    auto e1 = audio::decodeAudioFile(q.tasks().at(0).settings.outputPath);
    ASSERT_TRUE(e1.ok());
    EXPECT_EQ(e1.value().durationMs(), 1000); // two scenes of half a second
    EXPECT_EQ(QDir(q.tasks().at(2).settings.outputPath).entryList({QStringLiteral("*.png")}).size(), 12);
    EXPECT_GE(f.child<QListWidget>(QStringLiteral("ExportHistory"))->count(), 3);
    EXPECT_TRUE(f.child<QPushButton>(QStringLiteral("ExportButton"))->isEnabled());
    f.screenshot(QStringLiteral("production-queue"));

    // Finished ones can be cleared.
    EXPECT_EQ(q.clearFinished(), 3);
    EXPECT_EQ(queueList->count(), 0);
}

// WebM, ProRes and a see-through background (TD-051): offered when the
// FFmpeg in use can make them, greyed out and refused when it cannot.
TEST(ProductionStudio, WebmProResAndSeeThrough)
{
    ProductionFixture f;
    auto* format = f.child<QComboBox>(QStringLiteral("FormatCombo"));
    auto* clear = f.child<QCheckBox>(QStringLiteral("TransparentBackground"));
    ASSERT_GE(format->findData(QStringLiteral("webm")), 0);
    ASSERT_GE(format->findData(QStringLiteral("prores")), 0);

    f.studio->setFormat(ExportFormat::Mp4);
    EXPECT_FALSE(clear->isEnabled());
    clear->setChecked(true);
    EXPECT_FALSE(f.studio->exportSettings().transparent); // not for MP4
    f.studio->setFormat(ExportFormat::PngSequence);
    EXPECT_TRUE(clear->isEnabled());
    EXPECT_TRUE(f.studio->exportSettings().transparent);
    f.studio->setFormat(ExportFormat::ProRes);
    EXPECT_TRUE(f.child<QCheckBox>(QStringLiteral("IncludeSound"))->isEnabled());
    EXPECT_FALSE(f.child<QComboBox>(QStringLiteral("EncoderCombo"))->isEnabled());
    EXPECT_TRUE(f.studio->exportSettings().outputPath.endsWith(QStringLiteral(".mov")));

    f.studio->setFormat(ExportFormat::WebM);
    EXPECT_TRUE(f.studio->exportSettings().outputPath.endsWith(QStringLiteral(".webm")));
    const QStringList have = ffmpeg::encoders(f.studio->ffmpegPath());
    const bool vp9 = have.contains(QStringLiteral("libvpx-vp9"));
    EXPECT_EQ(f.studio->canMake(ExportFormat::WebM), vp9 || have.isEmpty());
    if (!f.studio->canMake(ExportFormat::WebM)) {
        // The FFmpeg in use cannot: said, greyed out, refused.
        EXPECT_FALSE(f.child<QPushButton>(QStringLiteral("ExportButton"))->isEnabled());
        EXPECT_TRUE(f.child<QLabel>(QStringLiteral("ErrorText"))->text().contains(QStringLiteral("libvpx-vp9")));
        EXPECT_FALSE(f.studio->addToQueue());
        return;
    }
    f.studio->setOutputPath(f.out(QStringLiteral("clear.webm")));
    const render::ExportResult r = f.exportAndWait();
    ASSERT_TRUE(r.status.ok()) << r.status.error().toStdString();
    EXPECT_GT(QFileInfo(f.out(QStringLiteral("clear.webm"))).size(), 0);
    QFile log(r.logPath);
    ASSERT_TRUE(log.open(QIODevice::ReadOnly));
    const QByteArray text = log.readAll();
    EXPECT_TRUE(text.contains("See-through")) << text.toStdString();
    EXPECT_TRUE(text.contains("yuva420p")) << text.toStdString();
}
