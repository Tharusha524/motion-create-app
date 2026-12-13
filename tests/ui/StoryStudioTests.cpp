#include "core/character/CharacterLibrary.h"
#include "core/project/Project.h"
#include "core/project/ProjectManager.h"
#include "core/scene/SceneLibrary.h"
#include "core/settings/AppSettings.h"
#include "core/story/StoryParser.h"
#include "support/TestSupport.h"
#include "ui/MainWindow.h"
#include "ui/theme/ThemeManager.h"
#include "ui/workspaces/AnimationStudioWorkspace.h"
#include "ui/workspaces/AudioStudioWorkspace.h"
#include "ui/workspaces/PlannedWorkspace.h"
#include "ui/workspaces/StoryStudioWorkspace.h"
#include "ui/dialogs/VideoStyleDialog.h"
#include "ui/dialogs/DrawBackgroundsDialog.h"
#include "ui/dialogs/CheckStoryDialog.h"
#include "core/assets/AssetImageCache.h"
#include "core/story/StoryCheck.h"
#include "core/assets/AssetManager.h"
#include "core/render/Ffmpeg.h"
#include "core/scene/Lighting.h"
#include "ui/scene/SceneCanvas.h"
#include "ui/tour/TourOverlay.h"
#include "ui/workspaces/SceneStudioWorkspace.h"
#include "ui/workspaces/CharacterStudioWorkspace.h"
#include "ui/character/CharacterCanvas.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSignalSpy>
#include <QTableWidget>
#include <QTest>
#include <QTreeWidget>
#include <QUndoStack>

#include <QElapsedTimer>

#include <QPointer>

#include <gtest/gtest.h>

using namespace cf;
using namespace cf::ui;

namespace {

QString s(const char* text) { return QString::fromUtf8(text); }

struct StoryFixture {
    std::unique_ptr<QTemporaryDir> tmp = test::makeTempDir();
    std::unique_ptr<AppSettings> settings =
        AppSettings::createAt(QDir(tmp->path()).filePath(QStringLiteral("settings.ini")));
    ThemeManager theme;
    ProjectManager projects{*settings};
    std::unique_ptr<MainWindow> window;
    StoryStudioWorkspace* studio = nullptr;

    explicit StoryFixture(bool withProject = true)
    {
        theme.apply(settings->theme());
        window = std::make_unique<MainWindow>(projects, *settings, theme);
        window->resize(1440, 860);
        studio = qobject_cast<StoryStudioWorkspace*>(window->workspace(QStringLiteral("story")));
        if (withProject) {
            EXPECT_TRUE(projects
                            .createProject(QDir(tmp->path()).filePath(QStringLiteral("projects")),
                                           QStringLiteral("Story Test"), {640, 360, 24})
                            .ok());
        }
        window->showWorkspace(QStringLiteral("story"));
        window->show();
        QCoreApplication::processEvents();
    }
    ~StoryFixture()
    {
        projects.closeProject();
        window.reset();
    }

    Project& project() { return *projects.current(); }
    QUndoStack& undo() { return *project().undoStack(); }
    template <typename T>
    T* find(const char* name)
    {
        return studio->findChild<T*>(QString::fromLatin1(name));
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

TEST(StoryStudio, ReplacesThePlaceholderAndNeedsAProject)
{
    StoryFixture f(false);
    ASSERT_NE(f.studio, nullptr);
    EXPECT_EQ(qobject_cast<PlannedWorkspace*>(f.window->workspace(QStringLiteral("story"))), nullptr);
    EXPECT_FALSE(f.find<QPlainTextEdit>("StoryText")->isVisible());
    EXPECT_EQ(f.studio->storyboard(), nullptr);
    EXPECT_FALSE(f.studio->makeStoryboard(false));
    EXPECT_FALSE(f.studio->buildScenes(false));
}

TEST(StoryStudio, TypingIsStoredAndUndoable)
{
    StoryFixture f;
    auto* text = f.find<QPlainTextEdit>("StoryText");
    ASSERT_TRUE(text->isVisible());
    text->setFocus();
    QTest::keyClicks(text, s("Mia waves."));
    QTest::qWait(700); // stored shortly after typing stops
    EXPECT_EQ(f.project().story().text, s("Mia waves."));
    EXPECT_EQ(f.undo().count(), 1); // all the typing is one step
    EXPECT_TRUE(f.project().isDirty());

    f.undo().undo();
    EXPECT_TRUE(f.project().story().text.isEmpty());
    EXPECT_TRUE(text->toPlainText().isEmpty());
    f.undo().redo();
    EXPECT_EQ(text->toPlainText(), s("Mia waves."));

    // Switching away stores what was typed at once.
    QTest::keyClicks(text, s(" Leo runs."));
    f.window->showWorkspace(QStringLiteral("dashboard"));
    EXPECT_EQ(f.project().story().text, s("Mia waves. Leo runs."));
}

TEST(StoryStudio, ExampleToStoryboardToScenes)
{
    StoryFixture f;
    f.studio->setStoryText(story::exampleStory());
    QTest::mouseClick(f.find<QPushButton>("MakeStoryboard"), Qt::LeftButton);
    const story::Storyboard* board = f.studio->storyboard();
    ASSERT_NE(board, nullptr);
    ASSERT_EQ(board->scenes.size(), 3);

    auto* tree = f.find<QTreeWidget>("Storyboard");
    ASSERT_EQ(tree->topLevelItemCount(), 3);
    EXPECT_EQ(tree->topLevelItem(0)->childCount(), 6);
    EXPECT_TRUE(tree->topLevelItem(0)->text(0).contains(s("A windy day in the park")));
    EXPECT_TRUE(tree->topLevelItem(0)->text(0).contains(s("Sunny park")));
    EXPECT_FALSE(f.find<QLabel>("StorySummary")->text().isEmpty());
    auto* cast = f.find<QTableWidget>("StoryCast");
    ASSERT_EQ(cast->rowCount(), 2);
    EXPECT_EQ(cast->item(0, 0)->text(), s("Mia"));
    EXPECT_TRUE(f.studio->warnings().join(QLatin1Char('\n')).contains(s("new character will be made")));
    f.screenshot(QStringLiteral("phase6-story-studio"));

    QPushButton* build = f.find<QPushButton>("BuildScenes");
    ASSERT_TRUE(build->isEnabled());
    f.studio->setShowBuildTour(false); // the tour has its own test
    QTest::mouseClick(build, Qt::LeftButton); // first build: nothing to replace, no question
    EXPECT_EQ(f.project().scenes().count(), 3);
    EXPECT_EQ(f.project().characters().count(), 2);
    EXPECT_TRUE(f.find<QLabel>("StoryResult")->text().contains(s("3 scene")));

    // Open a built scene in the Animation Studio.
    QPushButton* open = f.find<QPushButton>("StoryOpenScene");
    ASSERT_TRUE(open->isVisible());
    ASSERT_TRUE(f.studio->selectItem(1));
    QTest::mouseClick(open, Qt::LeftButton);
    auto* anim = qobject_cast<AnimationStudioWorkspace*>(f.window->workspace(QStringLiteral("animation")));
    ASSERT_NE(anim, nullptr);
    EXPECT_TRUE(anim->isVisible());
    EXPECT_EQ(anim->currentSceneId(), f.project().story().board.scenes.at(1).sceneId);
    anim->setCurrentFrame(60);
    f.screenshot(QStringLiteral("phase6-built-scene"));

    // Undo removes the whole build in one step.
    f.undo().undo();
    EXPECT_EQ(f.project().scenes().count(), 0);
    EXPECT_EQ(f.project().characters().count(), 0);
}

TEST(StoryStudio, EditingTheStoryboard)
{
    StoryFixture f;
    f.studio->setStoryText(story::exampleStory());
    ASSERT_TRUE(f.studio->makeStoryboard(false));
    const int steps = f.undo().count();

    // Scene details.
    ASSERT_TRUE(f.studio->selectItem(0));
    auto* setting = f.find<QComboBox>("StorySceneSetting");
    ASSERT_TRUE(setting->isVisible());
    setting->setCurrentIndex(setting->findData(s("night")));
    EXPECT_EQ(f.project().story().board.scenes.at(0).setting, s("night"));
    EXPECT_EQ(f.undo().count(), steps + 1);
    auto* light = f.find<QComboBox>("StorySceneLight");
    light->setCurrentIndex(light->findData(s("evening")));
    EXPECT_EQ(f.project().story().board.scenes.at(0).light, s("evening"));
    f.find<QCheckBox>("StorySceneStillCamera")->setChecked(true);
    EXPECT_TRUE(f.project().story().board.scenes.at(0).stillCamera);
    EXPECT_EQ(f.undo().count(), steps + 3);
    f.undo().undo();
    f.undo().undo();
    EXPECT_TRUE(f.project().story().board.scenes.at(0).light.isEmpty());
    EXPECT_FALSE(f.project().story().board.scenes.at(0).stillCamera);
    ASSERT_TRUE(f.studio->selectItem(0));
    EXPECT_TRUE(light->currentData().toString().isEmpty());

    // Moment details: motion, face, length (steps merge), together.
    ASSERT_TRUE(f.studio->selectItem(0, 0));
    auto* motion = f.find<QComboBox>("StoryBeatMotion");
    ASSERT_TRUE(motion->isVisible());
    motion->setCurrentIndex(motion->findData(s("jump")));
    EXPECT_EQ(f.project().story().board.scenes.at(0).beats.at(0).motion, s("jump"));
    auto* face = f.find<QComboBox>("StoryBeatFace");
    face->setCurrentIndex(face->findData(s("surprised")));
    EXPECT_EQ(f.project().story().board.scenes.at(0).beats.at(0).expression, s("surprised"));
    auto* seconds = f.find<QDoubleSpinBox>("StoryBeatSeconds");
    const int before = f.undo().count();
    seconds->stepUp();
    seconds->stepUp();
    seconds->stepUp();
    EXPECT_EQ(f.undo().count(), before + 1);
    // The run was 2 s; three steps of 0.5 s.
    EXPECT_DOUBLE_EQ(f.project().story().board.scenes.at(0).beats.at(0).seconds, 3.5);

    ASSERT_TRUE(f.studio->selectItem(0, 1));
    auto* who = f.find<QComboBox>("StoryBeatWho");
    who->setCurrentIndex(who->findData(s("Mia")));
    EXPECT_EQ(f.project().story().board.scenes.at(0).beats.at(1).character, s("Mia"));

    // Remove a moment and a scene; undo brings them back.
    ASSERT_TRUE(f.studio->selectItem(0, 5));
    QTest::mouseClick(f.find<QPushButton>("StoryRemoveBeat"), Qt::LeftButton);
    EXPECT_EQ(f.project().story().board.scenes.at(0).beats.size(), 5);
    EXPECT_TRUE(f.studio->removeScene(2));
    EXPECT_EQ(f.project().story().board.scenes.size(), 2);
    f.undo().undo();
    f.undo().undo();
    EXPECT_EQ(f.project().story().board.scenes.size(), 3);
    EXPECT_EQ(f.project().story().board.scenes.at(0).beats.size(), 6);
    EXPECT_EQ(f.find<QTreeWidget>("Storyboard")->topLevelItem(0)->childCount(), 6);
}

TEST(StoryStudio, CastingAndBuildingAgain)
{
    StoryFixture f;
    character::Character hero = character::makeCharacter(s("Hero"));
    auto heroId = f.project().characters().add(hero);
    ASSERT_TRUE(heroId.ok());
    f.studio->setStoryText(story::exampleStory());
    ASSERT_TRUE(f.studio->makeStoryboard(false));

    // Mia is played by the existing "Hero".
    auto* combo = f.studio->findChild<QComboBox*>(s("CastFor_Mia"));
    ASSERT_NE(combo, nullptr);
    combo->setCurrentIndex(combo->findData(heroId.value()));
    QCoreApplication::processEvents(); // applied after the combo's signal
    EXPECT_EQ(f.project().story().board.castMember(s("Mia"))->characterId, heroId.value());
    EXPECT_FALSE(f.studio->warnings().join(QLatin1Char('\n')).contains(s("Mia is not")));

    ASSERT_TRUE(f.studio->buildScenes(false));
    EXPECT_EQ(f.project().characters().count(), 2); // Hero + new Leo
    const QString park = f.project().story().board.scenes.at(0).sceneId;
    bool heroInPark = false;
    for (const scene::SceneObject& o : f.project().scenes().find(park)->objects)
        heroInPark = heroInPark || o.refId == heroId.value();
    EXPECT_TRUE(heroInPark);

    // Make the storyboard again: built scenes and casting are kept, and
    // building again replaces the same scenes.
    ASSERT_TRUE(f.studio->makeStoryboard(false));
    EXPECT_EQ(f.project().story().board.scenes.at(0).sceneId, park);
    EXPECT_EQ(f.project().story().board.castMember(s("Mia"))->characterId, heroId.value());
    ASSERT_TRUE(f.studio->buildScenes(false));
    EXPECT_EQ(f.project().scenes().count(), 3);
    EXPECT_EQ(f.project().characters().count(), 2);
    EXPECT_TRUE(f.find<QLabel>("StoryResult")->text().contains(s("updated 3 scene")));

    // The story survives save and reopen.
    ASSERT_TRUE(f.project().save().ok());
    const QString root = f.project().rootPath();
    f.projects.closeProject();
    ASSERT_TRUE(f.projects.openProject(root).ok());
    EXPECT_EQ(f.studio->storyboard()->scenes.size(), 3);
    EXPECT_EQ(f.find<QPlainTextEdit>("StoryText")->toPlainText(), story::exampleStory());
    EXPECT_EQ(f.find<QTreeWidget>("Storyboard")->topLevelItemCount(), 3);
}

TEST(StoryStudio, BuildTourShowsTheSteps)
{
    StoryFixture f;
    f.studio->setStoryText(story::exampleStory());
    ASSERT_TRUE(f.studio->makeStoryboard(false));
    auto* showTour = f.find<QCheckBox>("ShowBuildTour");
    ASSERT_NE(showTour, nullptr);
    EXPECT_TRUE(showTour->isChecked()) << "on by default";

    QTest::mouseClick(f.find<QPushButton>("BuildScenes"), Qt::LeftButton);
    EXPECT_EQ(f.project().scenes().count(), 3) << "everything is built at once, before the tour";
    QPointer<TourOverlay> tour = f.window->findChild<TourOverlay*>(QStringLiteral("TourOverlay"));
    ASSERT_TRUE(tour);
    EXPECT_TRUE(tour->isRunning());
    EXPECT_TRUE(tour->isVisible());
    EXPECT_TRUE(tour->captionTitle().contains(s("Building")));
    tour->setSpeed(4);

    auto waitFor = [&](const std::function<bool()>& done, int ms = 20000) {
        QElapsedTimer t;
        t.start();
        while (!done() && t.elapsed() < ms)
            QTest::qWait(20);
        return done();
    };
    // New characters are made first in the Character Studio, part by part;
    // the saved characters are not touched (they are already finished).
    const QStringList newIds = f.studio->newCharacterIds();
    ASSERT_GE(newIds.size(), 2);
    const character::Character finished = *f.project().characters().find(newIds.first());
    auto* chars = qobject_cast<CharacterStudioWorkspace*>(f.window->workspace(QStringLiteral("character")));
    ASSERT_NE(chars, nullptr);
    ASSERT_TRUE(waitFor([&] { return tour && tour->captionText().startsWith(s("The face")); }));
    EXPECT_EQ(f.window->currentWorkspaceId(), QStringLiteral("character"));
    EXPECT_TRUE(tour->captionTitle().contains(finished.name));
    EXPECT_EQ(chars->currentCharacterId(), finished.id);
    const int allCharacters = f.project().characters().count();
    EXPECT_EQ(chars->visibleCharacterCount(), allCharacters - int(newIds.size()) + 1)
        << "the characters not made yet are left out of the list";
    ASSERT_TRUE(chars->canvas()->character());
    EXPECT_EQ(chars->canvas()->character()->design.skin, finished.design.skin) << "the body is done";
    EXPECT_NE(chars->canvas()->character()->design, finished.design) << "hair and clothes are not";
    EXPECT_EQ(f.project().characters().find(finished.id)->design, finished.design);
    f.screenshot(QStringLiteral("tour-making-character"));

    // A character is being dragged into the first scene: the Scene Studio
    // shows the background without the characters that are not in yet.
    ASSERT_TRUE(waitFor([&] { return tour && tour->captionText().startsWith(s("Adding")); }));
    auto* scenes = qobject_cast<SceneStudioWorkspace*>(f.window->workspace(QStringLiteral("scene")));
    ASSERT_NE(scenes, nullptr);
    EXPECT_EQ(f.window->currentWorkspaceId(), QStringLiteral("scene"));
    const QString firstId = f.project().story().board.scenes.at(0).sceneId;
    EXPECT_EQ(scenes->currentSceneId(), firstId);
    const int allObjects = int(f.project().scenes().find(firstId)->objects.size());
    ASSERT_TRUE(scenes->canvas()->scene());
    EXPECT_LT(int(scenes->canvas()->scene()->objects.size()), allObjects);
    f.screenshot(QStringLiteral("tour-adding-character"));

    // Clicks on the window are ignored while the tour plays.
    const QString before = f.window->currentWorkspaceId();
    QTest::mouseClick(tour, Qt::LeftButton, {}, QPoint(100, 120));
    EXPECT_EQ(f.window->currentWorkspaceId(), before);

    // The motions play in the Animation Studio.
    ASSERT_TRUE(waitFor([&] { return tour && tour->captionText().contains(s("Playing")); }));
    EXPECT_EQ(f.window->currentWorkspaceId(), QStringLiteral("animation"));
    EXPECT_EQ(int(scenes->canvas()->scene()->objects.size()), allObjects) << "all characters are in";
    f.screenshot(QStringLiteral("tour-playing"));

    // Esc skips to the end: the first scene, ready to play.
    QTest::keyClick(tour, Qt::Key_Escape);
    EXPECT_FALSE(tour && tour->isRunning());
    QTest::qWait(50);
    EXPECT_FALSE(tour) << "the tour removes itself";
    auto* anim = qobject_cast<AnimationStudioWorkspace*>(f.window->workspace(QStringLiteral("animation")));
    EXPECT_EQ(f.window->currentWorkspaceId(), QStringLiteral("animation"));
    EXPECT_EQ(anim->currentSceneId(), firstId);
    EXPECT_FALSE(anim->isPlaying());
    EXPECT_EQ(chars->visibleCharacterCount(), allCharacters) << "all characters are listed again";
    chars->selectCharacter(finished.id);
    EXPECT_EQ(chars->canvas()->character()->design, finished.design) << "the saved look is shown again";

    // Played to the end it finishes by itself.
    f.undo().undo();
    f.window->showWorkspace(QStringLiteral("story"));
    QTest::mouseClick(f.find<QPushButton>("BuildScenes"), Qt::LeftButton);
    tour = f.window->findChild<TourOverlay*>(QStringLiteral("TourOverlay"));
    ASSERT_TRUE(tour);
    tour->setSpeed(64);
    ASSERT_TRUE(waitFor([&] { return !tour; }, 60000));
    EXPECT_EQ(f.window->currentWorkspaceId(), QStringLiteral("animation"));

    // Turned off, Build Scenes just builds (and the choice is remembered).
    f.undo().undo();
    f.window->showWorkspace(QStringLiteral("story"));
    showTour->setChecked(false);
    EXPECT_FALSE(f.settings->showBuildTour());
    QTest::mouseClick(f.find<QPushButton>("BuildScenes"), Qt::LeftButton);
    EXPECT_EQ(f.project().scenes().count(), 3);
    EXPECT_EQ(f.window->findChild<TourOverlay*>(QStringLiteral("TourOverlay")), nullptr);
    EXPECT_EQ(f.window->currentWorkspaceId(), QStringLiteral("story"));
}

TEST(StoryStudio, RecordingReplacesADialoguePlaceholder)
{
    StoryFixture f; // tests use the silent "null" audio device
    f.studio->setStoryText(s("Mia: Hello there, Leo!\nLeo: Hi!"));
    ASSERT_TRUE(f.studio->makeStoryboard(false));
    ASSERT_TRUE(f.studio->buildScenes(false));
    const QString sceneId = f.project().story().board.scenes.at(0).sceneId;
    const scene::Scene* sc = f.project().scenes().find(sceneId);
    ASSERT_NE(sc, nullptr);
    ASSERT_EQ(sc->audio.clipCount(), 2);
    const audio::AudioClip line = sc->audio.tracks.first().clips.first();
    ASSERT_TRUE(line.isPlaceholder());

    f.window->showWorkspace(QStringLiteral("audio"));
    auto* audioStudio = qobject_cast<AudioStudioWorkspace*>(f.window->workspace(QStringLiteral("audio")));
    ASSERT_NE(audioStudio, nullptr);
    audioStudio->selectScene(sceneId);
    audioStudio->selectClip(line.id);
    f.screenshot(QStringLiteral("phase6-dialogue-placeholders"));
    ASSERT_TRUE(audioStudio->startRecording());
    QTest::qWait(400);
    const QString asset = audioStudio->stopRecording();
    ASSERT_FALSE(asset.isEmpty());

    sc = f.project().scenes().find(sceneId);
    ASSERT_EQ(sc->audio.clipCount(), 2); // replaced, not added
    const audio::AudioClip* recorded = sc->audio.clip(line.id);
    ASSERT_NE(recorded, nullptr);
    EXPECT_EQ(recorded->assetId, asset);
    EXPECT_EQ(recorded->startFrame, line.startFrame);
    EXPECT_EQ(recorded->name, line.name);
    f.undo().undo();
    EXPECT_TRUE(f.project().scenes().find(sceneId)->audio.clip(line.id)->isPlaceholder());
}

// ---- Style from a video (TD-036) -------------------------------------------

namespace {

style::VideoStyle testStyle()
{
    style::VideoStyle st;
    st.source = QStringLiteral("my favourite cartoon.mp4");
    st.videoSize = QSize(720, 1280);
    st.seconds = 30;
    for (int i = 0; i < 3; ++i) {
        style::Shot shot;
        shot.start = i * 10.0;
        shot.seconds = 10; // slow shots
        shot.average = QColor(0x30, 0x38, 0x50);
        shot.brightness = 0.25;
        shot.saturation = 0.1;
        shot.light = QStringLiteral("night");
        st.shots << shot;
    }
    st.palette = {QColor(0x30, 0x38, 0x50), QColor(0x80, 0x84, 0x88), QColor(0x4C, 0x5E, 0x6E)};
    st.characterColors = {QColor(0xE1, 0xE9, 0xEB), QColor(0x25, 0x25, 0x29), QColor(0x4C, 0x5E, 0x6E)};
    st.skin = QColor(0xE6, 0xB4, 0x84);
    st.hair = QColor(0x20, 0x28, 0x31);
    st.brightness = 0.25;
    st.saturation = 0.1;
    st.light = QStringLiteral("night");
    st.stillCamera = true;
    return st;
}

} // namespace

TEST(StoryStudio, StyleFromAVideo)
{
    StoryFixture f;
    f.studio->setStoryText(story::exampleStory());
    ASSERT_TRUE(f.studio->makeStoryboard(false));
    const story::StoryBeat before = f.project().story().board.scenes.at(0).beats.at(0); // "Mia runs"
    ASSERT_EQ(before.kind, story::BeatKind::Action);

    auto* button = f.find<QPushButton>("VideoStyleButton");
    ASSERT_NE(button, nullptr);
    EXPECT_TRUE(button->isVisible());
    EXPECT_FALSE(f.find<QLabel>("VideoStyleInfo")->isVisible());

    const int steps = f.undo().count();
    ASSERT_TRUE(f.studio->setVideoStyle(testStyle(), true));
    EXPECT_EQ(f.project().story().style, testStyle());
    EXPECT_EQ(f.undo().count(), steps + 2); // the style, then the video shape
    EXPECT_EQ(f.project().manifest().video.width, 720);
    EXPECT_EQ(f.project().manifest().video.height, 1280);
    // Slow shots: action moments take longer.
    EXPECT_GT(f.project().story().board.scenes.at(0).beats.at(0).seconds, before.seconds);
    QLabel* info = f.find<QLabel>("VideoStyleInfo");
    EXPECT_TRUE(info->isVisible());
    EXPECT_TRUE(info->text().contains(s("my favourite cartoon.mp4")));
    f.screenshot(QStringLiteral("video-style-story-studio"));

    // Making the storyboard again keeps the pace.
    ASSERT_TRUE(f.studio->makeStoryboard(false));
    EXPECT_GT(f.project().story().board.scenes.at(0).beats.at(0).seconds, before.seconds);

    // The built story wears the style.
    f.studio->setShowBuildTour(false);
    ASSERT_TRUE(f.studio->buildScenes(false));
    for (const story::CastMember& m : f.project().story().board.cast) {
        const character::Character* c = f.project().characters().find(m.characterId);
        ASSERT_NE(c, nullptr);
        EXPECT_LT(std::abs(c->design.skin.lightness() - testStyle().skin.lightness()), 25) << m.name.toStdString();
        EXPECT_TRUE(testStyle().characterColors.contains(c->design.topColor)) << m.name.toStdString();
    }
    const scene::Scene* park = f.project().scenes().find(f.project().story().board.scenes.at(0).sceneId);
    ASSERT_NE(park, nullptr);
    EXPECT_LT(park->lighting.brightness, scene::lightingPreset(QStringLiteral("day")).brightness); // night
    EXPECT_EQ(park->animation.track(anim::kCameraTarget, anim::Property::CameraZoom), nullptr);  // still camera

    // Removing it brings the old pace back; undo brings the style back.
    f.undo().undo(); // the build
    ASSERT_TRUE(f.studio->removeVideoStyle());
    EXPECT_TRUE(f.project().story().style.isEmpty());
    EXPECT_NEAR(f.project().story().board.scenes.at(0).beats.at(0).seconds, before.seconds, 0.26);
    EXPECT_FALSE(f.find<QLabel>("VideoStyleInfo")->isVisible());
    EXPECT_FALSE(f.studio->removeVideoStyle());
    f.undo().undo();
    EXPECT_EQ(f.project().story().style, testStyle());
    EXPECT_FALSE(f.studio->setVideoStyle(style::VideoStyle{}));
}

TEST(StoryStudio, StyleDialogWatchesAVideo)
{
    StoryFixture f;
    // Without FFmpeg nothing can be watched.
    {
        VideoStyleDialog dialog(QString(), {}, QSize(640, 360));
        EXPECT_TRUE(dialog.status().contains(s("FFmpeg")));
        EXPECT_FALSE(dialog.study(QStringLiteral("whatever.mp4")));
        EXPECT_FALSE(dialog.findChild<QPushButton*>(QStringLiteral("UseStyle"))->isEnabled());
    }
    // The style in use is shown.
    {
        VideoStyleDialog dialog(QString(), testStyle(), QSize(720, 1280));
        EXPECT_TRUE(dialog.findChild<QPushButton*>(QStringLiteral("UseStyle"))->isEnabled());
        EXPECT_FALSE(dialog.useVideoShape()); // the project already has its shape
        EXPECT_TRUE(dialog.findChild<QLabel*>(QStringLiteral("StyleCamera"))->text().contains(s("still")));
    }

    const QString ff = ffmpeg::find();
    if (ff.isEmpty())
        GTEST_SKIP() << "FFmpeg is not installed";
    const QString file = QDir(f.tmp->path()).filePath(QStringLiteral("cartoon.mp4"));
    QProcess p;
    p.start(ff, {QStringLiteral("-hide_banner"), QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-f"),
                 QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("color=c=0x1B2338:s=320x568:d=2:r=24"),
                 QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                 QStringLiteral("color=c=0xC8763A:s=320x568:d=2:r=24"), QStringLiteral("-filter_complex"),
                 QStringLiteral("[0:v][1:v]concat=n=2:v=1[v]"), QStringLiteral("-map"), QStringLiteral("[v]"),
                 QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"), file});
    ASSERT_TRUE(p.waitForFinished(60000));
    ASSERT_EQ(p.exitCode(), 0);

    VideoStyleDialog dialog(ff, {}, QSize(640, 360), f.window.get());
    dialog.show();
    QSignalSpy studied(&dialog, &VideoStyleDialog::studied);
    EXPECT_FALSE(dialog.study(QDir(f.tmp->path()).filePath(QStringLiteral("missing.mp4"))));
    ASSERT_TRUE(dialog.study(file));
    EXPECT_TRUE(dialog.isStudying());
    EXPECT_FALSE(dialog.findChild<QPushButton*>(QStringLiteral("UseStyle"))->isEnabled());
    ASSERT_TRUE(studied.wait(60000));
    EXPECT_TRUE(studied.first().first().toBool());
    EXPECT_FALSE(dialog.isStudying());
    EXPECT_EQ(dialog.videoStyle().shots.size(), 2);
    EXPECT_EQ(dialog.videoStyle().source, s("cartoon.mp4"));
    EXPECT_TRUE(dialog.findChild<QPushButton*>(QStringLiteral("UseStyle"))->isEnabled());
    EXPECT_TRUE(dialog.useVideoShape()); // vertical video, wide project
    EXPECT_TRUE(dialog.findChild<QCheckBox*>(QStringLiteral("StyleUseShape"))->text().contains(s("vertical")));
    EXPECT_TRUE(dialog.findChild<QLabel*>(QStringLiteral("StyleShots"))->text().contains(s("2 shot")));
    dialog.setUseVideoShape(false);
    EXPECT_FALSE(dialog.useVideoShape());
    const QString shotDir = qEnvironmentVariable("CF_SCREENSHOT_DIR");
    if (!shotDir.isEmpty())
        dialog.grab().save(QDir(shotDir).filePath(QStringLiteral("video-style-dialog.png")));
    dialog.reject();
}

TEST(StoryStudio, DrawsBackgroundsWithAI)
{
    StoryFixture f;
    f.studio->setStoryText(
        s("Scene 1: At the office\nCharacters: Mia, Leo\nMia: Hello!\nLeo waves.\n\nScene 2: The street\nMia runs.\n"));
    ASSERT_TRUE(f.studio->makeStoryboard(false));
    auto* button = f.find<QPushButton>("DrawBackgroundsButton");
    ASSERT_NE(button, nullptr);
    EXPECT_TRUE(button->isEnabled());

    // A drawing folder with the stand-in program and a model.
    const QDir root(QDir(f.tmp->path()).filePath(QStringLiteral("drawing")));
    QDir().mkpath(root.filePath(QStringLiteral("engine")));
    QDir().mkpath(root.filePath(QStringLiteral("turbo")));
    ASSERT_TRUE(QFile::copy(QStringLiteral(CF_FAKE_DRAW), root.filePath(QStringLiteral("engine/sd-cli.exe"))));
    {
        QFile m(root.filePath(QStringLiteral("turbo/sd_turbo.gguf")));
        ASSERT_TRUE(m.open(QIODevice::WriteOnly));
        m.write("GGUF");
        ASSERT_TRUE(m.resize(51LL * 1024 * 1024));
    }
    Project* project = &f.project();
    auto import = [project](const QString& file) -> Result<QString> {
        auto r = project->assets().importFile(file);
        if (!r.ok())
            return r.status();
        return r.value().record.id;
    };
    const QString work = QDir(f.tmp->path()).filePath(QStringLiteral("work"));
    const QList<story::StoryScene> scenes = f.project().story().board.scenes;

    // Without the program nothing can be drawn.
    {
        DrawBackgroundsDialog none(QDir(f.tmp->path()).filePath(QStringLiteral("empty")), {}, scenes, {},
                                   QSizeF(640, 360), work, import);
        EXPECT_FALSE(none.canDraw());
        EXPECT_TRUE(none.findChild<QLabel*>(QStringLiteral("DrawingTools"))->text().contains(s("not found")));
        EXPECT_FALSE(none.startDrawing());
    }

    DrawBackgroundsDialog dialog(root.path(), {}, scenes, {}, QSizeF(640, 360), work, import, f.window.get());
    dialog.show();
    ASSERT_TRUE(dialog.canDraw());
    EXPECT_EQ(dialog.modelId(), s("draw:turbo/sd_turbo.gguf"));
    EXPECT_TRUE(dialog.promptFor(0).startsWith(s("office interior"))) << dialog.promptFor(0).toStdString();
    EXPECT_TRUE(dialog.promptFor(1).startsWith(s("street"))) << dialog.promptFor(1).toStdString();
    QSignalSpy done(&dialog, &DrawBackgroundsDialog::drawingFinished);
    ASSERT_TRUE(dialog.startDrawing());
    EXPECT_TRUE(dialog.isDrawing());
    EXPECT_FALSE(dialog.findChild<QPushButton*>(QStringLiteral("DrawUse"))->isEnabled());
    ASSERT_TRUE(done.wait(30000));
    EXPECT_TRUE(done.first().first().toBool()) << dialog.status().toStdString();
    const QHash<int, QString> changes = dialog.changes();
    ASSERT_EQ(changes.size(), 2);
    EXPECT_TRUE(dialog.findChild<QPushButton*>(QStringLiteral("DrawUse"))->isEnabled());
    EXPECT_TRUE(dialog.status().contains(s("2 background")));
    const QString shotDir = qEnvironmentVariable("CF_SCREENSHOT_DIR");
    if (!shotDir.isEmpty())
        dialog.grab().save(QDir(shotDir).filePath(QStringLiteral("draw-backgrounds-dialog.png")));
    const auto record = f.project().assets().find(changes.value(0));
    ASSERT_TRUE(record.ok() && record.value().has_value());

    // Using them is one undo step; building puts them in the scenes.
    const int steps = f.undo().count();
    ASSERT_TRUE(f.studio->setScenePictures(changes));
    EXPECT_EQ(f.undo().count(), steps + 1);
    EXPECT_EQ(f.project().story().board.scenes.at(0).picture, changes.value(0));
    f.studio->setShowBuildTour(false);
    ASSERT_TRUE(f.studio->buildScenes(false));
    const scene::Scene* office = f.project().scenes().find(f.project().story().board.scenes.at(0).sceneId);
    ASSERT_NE(office, nullptr);
    ASSERT_FALSE(office->objects.isEmpty());
    EXPECT_EQ(office->objects.first().kind, scene::SceneObjectKind::Image);
    EXPECT_EQ(office->objects.first().refId, changes.value(0));

    // Back to the simple background for the first scene only.
    DrawBackgroundsDialog again(root.path(), {}, f.project().story().board.scenes, {}, QSizeF(640, 360), work,
                                import);
    again.setSceneChecked(1, false);
    again.useSimpleBackgrounds();
    EXPECT_EQ(again.changes(), (QHash<int, QString>{{0, QString()}}));
    ASSERT_TRUE(f.studio->setScenePictures(again.changes()));
    EXPECT_TRUE(f.project().story().board.scenes.at(0).picture.isEmpty());
    EXPECT_EQ(f.project().story().board.scenes.at(1).picture, changes.value(1));
    f.undo().undo();
    EXPECT_EQ(f.project().story().board.scenes.at(0).picture, changes.value(0));
}

// Drawing the things a story names (TD-049): each once, cut out; a thing
// that cannot be cut out stays a simple shape.
TEST(StoryStudio, DrawsThingsWithAI)
{
    StoryFixture f;
    f.studio->setStoryText(s("Scene 1: The shop\nCharacters: Mia, Leo\nMia gives a ball to Leo.\n"
                             "Leo holds an umbrella.\n\nScene 2: The street\nCharacters: Leo\nLeo throws the ball.\n"));
    ASSERT_TRUE(f.studio->makeStoryboard(false));
    auto* button = f.find<QPushButton>("DrawThingsButton");
    ASSERT_NE(button, nullptr);
    EXPECT_TRUE(button->isEnabled());

    const QDir root(QDir(f.tmp->path()).filePath(QStringLiteral("drawing")));
    QDir().mkpath(root.filePath(QStringLiteral("engine")));
    QDir().mkpath(root.filePath(QStringLiteral("turbo")));
    ASSERT_TRUE(QFile::copy(QStringLiteral(CF_FAKE_DRAW), root.filePath(QStringLiteral("engine/sd-cli.exe"))));
    {
        QFile m(root.filePath(QStringLiteral("turbo/sd_turbo.gguf")));
        ASSERT_TRUE(m.open(QIODevice::WriteOnly));
        m.write("GGUF");
        ASSERT_TRUE(m.resize(51LL * 1024 * 1024));
    }
    Project* project = &f.project();
    auto import = [project](const QString& file) -> Result<QString> {
        auto r = project->assets().importFile(file);
        if (!r.ok())
            return r.status();
        return r.value().record.id;
    };
    const QString work = QDir(f.tmp->path()).filePath(QStringLiteral("work"));

    DrawBackgroundsDialog dialog(DrawBackgroundsDialog::Kind::Things, root.path(), {},
                                 f.project().story().board.scenes, {}, QSizeF(640, 360), work, import,
                                 f.window.get());
    dialog.show();
    EXPECT_EQ(dialog.windowTitle(), s("Draw Things"));
    EXPECT_EQ(dialog.things(), (QStringList{s("ball"), s("umbrella")})); // the ball once
    EXPECT_TRUE(dialog.promptFor(0).startsWith(s("a single ball"))) << dialog.promptFor(0).toStdString();
    QSignalSpy done(&dialog, &DrawBackgroundsDialog::drawingFinished);
    ASSERT_TRUE(dialog.startDrawing());
    ASSERT_TRUE(done.wait(30000));
    EXPECT_TRUE(done.first().first().toBool()) << dialog.status().toStdString();
    EXPECT_TRUE(dialog.status().contains(s("1 of 2 thing"))) << dialog.status().toStdString();
    EXPECT_TRUE(dialog.status().contains(s("umbrella"))) << dialog.status().toStdString();
    const QHash<QString, QString> changes = dialog.thingChanges();
    ASSERT_EQ(changes.size(), 1);
    ASSERT_TRUE(changes.contains(s("ball")));
    const QString shotDir = qEnvironmentVariable("CF_SCREENSHOT_DIR");
    if (!shotDir.isEmpty())
        dialog.grab().save(QDir(shotDir).filePath(QStringLiteral("draw-things-dialog.png")));
    // The picture is cut out: see-through corners, a red disk.
    const QImage ball = f.project().assetImages().image(changes.value(s("ball")));
    ASSERT_FALSE(ball.isNull());
    EXPECT_EQ(qAlpha(ball.pixel(0, 0)), 0);
    EXPECT_GT(qRed(ball.pixel(ball.width() / 2, ball.height() / 2)), 200);

    // Using it is one undo step; both scenes with a ball get it.
    const int steps = f.undo().count();
    ASSERT_TRUE(f.studio->setThingPictures(changes));
    EXPECT_EQ(f.undo().count(), steps + 1);
    for (int i : {0, 1})
        EXPECT_EQ(story::thingPicture(f.project().story().board.scenes.at(i), s("ball")), changes.value(s("ball")));
    f.studio->setShowBuildTour(false);
    ASSERT_TRUE(f.studio->buildScenes(false));
    const scene::Scene* shop = f.project().scenes().find(f.project().story().board.scenes.at(0).sceneId);
    ASSERT_NE(shop, nullptr);
    const scene::SceneObject* drawnBall = nullptr;
    const scene::SceneObject* umbrella = nullptr;
    for (const scene::SceneObject& o : shop->objects) {
        if (o.name == s("ball"))
            drawnBall = &o;
        if (o.name == s("umbrella"))
            umbrella = &o;
    }
    ASSERT_NE(drawnBall, nullptr);
    EXPECT_EQ(drawnBall->kind, scene::SceneObjectKind::Image);
    EXPECT_EQ(drawnBall->refId, changes.value(s("ball")));
    ASSERT_NE(umbrella, nullptr);
    EXPECT_EQ(umbrella->kind, scene::SceneObjectKind::Shape);

    // Drawn before: unticked when the window opens again.
    DrawBackgroundsDialog again(DrawBackgroundsDialog::Kind::Things, root.path(), {},
                                f.project().story().board.scenes, {}, QSizeF(640, 360), work, import);
    auto* list = again.findChild<QListWidget*>(QStringLiteral("DrawScenes"));
    ASSERT_EQ(list->count(), 2);
    EXPECT_EQ(list->item(0)->checkState(), Qt::Unchecked);
    EXPECT_EQ(list->item(1)->checkState(), Qt::Checked);
}

// Check Story (TD-043): the list of what the story needs, fixing actions
// with motions, then building.
TEST(StoryStudio, CheckStoryListsAndFixesThenBuilds)
{
    StoryFixture f;
    f.studio->setShowBuildTour(false);
    f.studio->setStoryText(s("The kid walks to the shop. The kid pays money to the shop owner. "
                             "The shop owner sells the kid a biscuit packet. The kid hugs the shop owner."));
    ASSERT_TRUE(f.studio->makeStoryboard(false));
    auto* check = f.find<QPushButton>("CheckStoryButton");
    ASSERT_TRUE(check);
    EXPECT_TRUE(check->isEnabled());

    const character::CharacterLibrary* lib = &f.project().characters();
    CheckStoryDialog dialog(*f.studio->storyboard(), [lib](const QString& id) { return lib->find(id); });
    const story::StoryCheck& c = dialog.check();
    EXPECT_EQ(c.count(story::CheckKind::Character, story::CheckState::WillMake), 2); // kid, shop owner
    EXPECT_GE(c.count(story::CheckKind::Action, story::CheckState::Missing), 2);     // pays, sells
    EXPECT_EQ(c.count(story::CheckKind::Place, story::CheckState::Missing), 1);      // the shop
    EXPECT_GE(c.count(story::CheckKind::Object, story::CheckState::Missing), 2);     // money, biscuit packet
    auto* list = dialog.findChild<QTreeWidget*>(QStringLiteral("CheckList"));
    ASSERT_TRUE(list);
    EXPECT_EQ(list->topLevelItemCount(), 4);
    EXPECT_TRUE(dialog.findChild<QPushButton*>(QStringLiteral("CheckDrawBackgrounds"))->isEnabled());
    const QString shotDir = qEnvironmentVariable("CF_SCREENSHOT_DIR");
    if (!shotDir.isEmpty())
        dialog.grab().save(QDir(shotDir).filePath(QStringLiteral("check-story.png")));

    // One action by hand, the rest the nearest way.
    int first = -1;
    for (int i = 0; i < c.items.size() && first < 0; ++i)
        if (c.items.at(i).kind == story::CheckKind::Action && c.items.at(i).state == story::CheckState::Missing)
            first = i;
    ASSERT_GE(first, 0);
    EXPECT_TRUE(dialog.chooseMotion(first, s("wave")));
    EXPECT_FALSE(dialog.chooseMotion(0, s("wave"))); // a character, not an action
    EXPECT_GE(dialog.useNearestMotions(), 1);
    EXPECT_EQ(dialog.check().count(story::CheckKind::Action, story::CheckState::Missing), 0);
    EXPECT_TRUE(dialog.changed());

    // Used: one undo step; building makes the kid and the shop owner.
    ASSERT_TRUE(f.studio->useCheckedStoryboard(dialog.board()));
    EXPECT_EQ(f.undo().undoText(), s("Fix story actions"));
    ASSERT_TRUE(f.studio->buildScenes(false));
    EXPECT_EQ(f.project().characters().count(), 2);
    bool shopOwner = false;
    for (const character::Character& ch : f.project().characters().characters())
        shopOwner = shopOwner || ch.name == s("Shop owner");
    EXPECT_TRUE(shopOwner);
}
