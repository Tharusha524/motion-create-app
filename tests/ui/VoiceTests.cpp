#include "core/project/Project.h"
#include "core/project/ProjectManager.h"
#include "core/scene/SceneLibrary.h"
#include "core/settings/AppSettings.h"
#include "core/animation/Animation.h"
#include "core/audio/AudioBuffer.h"
#include "core/audio/AudioCache.h"
#include "core/story/StoryParser.h"
#include "support/FakeSpeech.h"
#include "support/TestSupport.h"
#include "ui/MainWindow.h"
#include "ui/audio/AudioTimelineWidget.h"
#include "ui/audio/RecognitionPanel.h"
#include "ui/audio/VoiceService.h"
#include "ui/audio/VoicesPanel.h"
#include "ui/dialogs/SpeakDialog.h"
#include "ui/theme/ThemeManager.h"
#include "ui/workspaces/AudioStudioWorkspace.h"
#include "ui/workspaces/StoryStudioWorkspace.h"

#include <QComboBox>
#include <QDir>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QUndoStack>

#include <gtest/gtest.h>

#include <cmath>

using namespace cf;
using namespace cf::ui;

namespace {

QString s(const char* text) { return QString::fromUtf8(text); }
std::string str(const QString& text) { return text.toStdString(); }

struct VoiceFixture {
    std::unique_ptr<QTemporaryDir> tmp = test::makeTempDir();
    std::unique_ptr<AppSettings> settings =
        AppSettings::createAt(QDir(tmp->path()).filePath(QStringLiteral("settings.ini")));
    ThemeManager theme;
    ProjectManager projects{*settings};
    test::FakeSpeechEngine* engine = nullptr;
    test::FakeRecognizer* recognizer = nullptr;
    std::unique_ptr<VoiceService> voices;
    std::unique_ptr<MainWindow> window;
    StoryStudioWorkspace* story = nullptr;
    AudioStudioWorkspace* audio = nullptr;

    VoiceFixture()
    {
        settings->setVoiceModelsDirectory(QDir(tmp->path()).filePath(QStringLiteral("voices")));
        auto heard = std::make_unique<test::FakeRecognizer>();
        recognizer = heard.get();
        voices = std::make_unique<VoiceService>(*settings, test::makeFakeSpeech(&engine), std::move(heard));
        settings->setDefaultVoice(QStringLiteral("fake:a"));
        theme.apply(settings->theme());
        window = std::make_unique<MainWindow>(projects, *settings, theme);
        window->resize(1440, 860);
        story = qobject_cast<StoryStudioWorkspace*>(window->workspace(QStringLiteral("story")));
        audio = qobject_cast<AudioStudioWorkspace*>(window->workspace(QStringLiteral("audio")));
        story->setVoices(voices.get());
        audio->setVoices(voices.get());
        EXPECT_TRUE(projects
                        .createProject(QDir(tmp->path()).filePath(QStringLiteral("projects")),
                                       QStringLiteral("Voice Test"), {640, 360, 24})
                        .ok());
        window->showWorkspace(QStringLiteral("story"));
        window->show();
        QCoreApplication::processEvents();
    }
    ~VoiceFixture()
    {
        projects.closeProject();
        window.reset();
    }

    Project& project() { return *projects.current(); }
    QUndoStack& undo() { return *project().undoStack(); }

    void buildStory()
    {
        story->setStoryText(story::exampleStory());
        ASSERT_TRUE(story->makeStoryboard(false));
        ASSERT_TRUE(story->buildScenes(false));
        QCoreApplication::processEvents();
    }

    /// Placeholder lines and lines with a made voice, over all scenes.
    std::pair<int, int> countLines() const
    {
        int placeholders = 0;
        int voiced = 0;
        for (const scene::Scene& sc : projects.current()->scenes().scenes()) {
            for (const cf::audio::AudioTrack& t : sc.audio.tracks) {
                for (const cf::audio::AudioClip& c : t.clips) {
                    if (c.line.isEmpty())
                        continue;
                    placeholders += c.isPlaceholder() ? 1 : 0;
                    voiced += c.voiceId.isEmpty() ? 0 : 1;
                }
            }
        }
        return {placeholders, voiced};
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

TEST(Voices, StoryStudioMakesVoicesForThePlaceholders)
{
    VoiceFixture f;
    auto* make = f.story->findChild<QPushButton*>(QStringLiteral("MakeVoices"));
    ASSERT_NE(make, nullptr);
    EXPECT_TRUE(make->isVisible());
    EXPECT_FALSE(make->isEnabled()); // nothing built yet
    EXPECT_FALSE(f.story->makeVoices(false));

    f.buildStory();
    EXPECT_TRUE(make->isEnabled());
    auto* mia = f.story->findChild<QComboBox*>(QStringLiteral("VoiceFor_Mia"));
    auto* leo = f.story->findChild<QComboBox*>(QStringLiteral("VoiceFor_Leo"));
    auto* narrator = f.story->findChild<QComboBox*>(QStringLiteral("NarratorVoice"));
    ASSERT_NE(mia, nullptr);
    ASSERT_NE(leo, nullptr);
    ASSERT_NE(narrator, nullptr);
    EXPECT_EQ(mia->currentText(), s("Automatic (Bob)"));
    EXPECT_EQ(leo->currentText(), s("Automatic (Dee)"));
    EXPECT_EQ(narrator->currentText(), s("Automatic (Alice)"));
    EXPECT_EQ(mia->count(), 5);

    const auto [placeholders, voiced] = f.countLines();
    ASSERT_GT(placeholders, 3);
    EXPECT_EQ(voiced, 0);
    const int steps = f.undo().count();
    ASSERT_TRUE(f.story->makeVoices(false));
    EXPECT_EQ(f.undo().count(), steps + 1);
    EXPECT_EQ(f.countLines(), std::make_pair(0, placeholders));
    EXPECT_TRUE(f.story->findChild<QLabel*>(QStringLiteral("StoryResult"))->text().contains(s("Made")));
    f.screenshot(QStringLiteral("voices-story"));

    // Choosing a voice is stored and undoable; making the voices again uses it.
    ASSERT_TRUE(f.story->setCastVoice(s("Mia"), s("fake:c")));
    EXPECT_EQ(f.project().story().board.castMember(s("Mia"))->voiceId, s("fake:c"));
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete); // the old combos
    EXPECT_EQ(f.story->findChild<QComboBox*>(QStringLiteral("VoiceFor_Mia"))->currentData().toString(), s("fake:c"));
    ASSERT_TRUE(f.story->makeVoices(false));
    bool miaUsesC = false;
    for (const scene::Scene& sc : f.project().scenes().scenes()) {
        for (const cf::audio::AudioTrack& t : sc.audio.tracks) {
            for (const cf::audio::AudioClip& c : t.clips) {
                if (c.speaker == s("Mia")) {
                    EXPECT_EQ(c.voiceId, s("fake:c"));
                    miaUsesC = true;
                }
            }
        }
    }
    EXPECT_TRUE(miaUsesC);
    ASSERT_TRUE(f.story->setCastVoice(QString(), s("fake:d")));
    EXPECT_EQ(f.project().story().narratorVoice, s("fake:d"));

    // A new storyboard keeps the chosen voices.
    f.story->setStoryText(f.project().story().text + s("\nMia smiles at Leo."));
    ASSERT_TRUE(f.story->makeStoryboard(false));
    EXPECT_EQ(f.project().story().board.castMember(s("Mia"))->voiceId, s("fake:c"));

    // Undo back to before the voices: the placeholders are back.
    f.undo().setIndex(steps);
    EXPECT_EQ(f.countLines(), std::make_pair(placeholders, 0));
    EXPECT_TRUE(f.project().story().narratorVoice.isEmpty());
}

TEST(Voices, AudioStudioSpeaksNewAndSelectedLines)
{
    VoiceFixture f;
    f.buildStory();
    const scene::Scene& first = f.project().scenes().scenes().first();
    f.window->showWorkspace(QStringLiteral("audio"));
    f.audio->selectScene(first.id);
    QCoreApplication::processEvents();
    auto* speakButton = f.audio->findChild<QPushButton*>(QStringLiteral("SpeakButton"));
    auto* allButton = f.audio->findChild<QPushButton*>(QStringLiteral("SceneVoicesButton"));
    ASSERT_NE(speakButton, nullptr);
    ASSERT_NE(allButton, nullptr);
    EXPECT_TRUE(speakButton->isVisible());
    EXPECT_TRUE(speakButton->isEnabled());
    EXPECT_TRUE(allButton->isVisible()); // the scene has placeholders

    // Nothing selected: a new line on the Voice track at the playhead.
    f.audio->selectClip(QString());
    f.audio->setCurrentFrame(10);
    const int steps = f.undo().count();
    ASSERT_TRUE(f.audio->speakLine(s("What a lovely day!"), s("fake:a")));
    EXPECT_EQ(f.undo().count(), steps + 1);
    const scene::Scene* sc = f.project().scenes().find(first.id);
    const cf::audio::AudioClip* added = sc->audio.clip(f.audio->selectedClipId());
    ASSERT_NE(added, nullptr);
    EXPECT_EQ(added->line, s("What a lovely day!"));
    EXPECT_EQ(added->voiceId, s("fake:a"));
    EXPECT_EQ(added->startFrame, 10);
    EXPECT_FALSE(added->isPlaceholder());
    // A line added by hand leaves the animation alone.
    EXPECT_EQ(f.project().scenes().find(first.id)->animation.tracks, first.animation.tracks);
    f.undo().undo();
    EXPECT_EQ(f.project().scenes().find(first.id)->audio, first.audio);
    f.undo().redo();

    // A selected placeholder is replaced, with the edited text.
    QString placeholder;
    for (const cf::audio::AudioTrack& t : f.project().scenes().find(first.id)->audio.tracks) {
        for (const cf::audio::AudioClip& c : t.clips) {
            if (c.isPlaceholder() && !c.speaker.isEmpty() && placeholder.isEmpty())
                placeholder = c.id;
        }
    }
    ASSERT_FALSE(placeholder.isEmpty());
    f.audio->selectClip(placeholder);
    ASSERT_TRUE(f.audio->speakLine(s("A new line for this moment."), s("fake:b")));
    const cf::audio::AudioClip* replaced = f.project().scenes().find(first.id)->audio.clip(placeholder);
    ASSERT_NE(replaced, nullptr);
    EXPECT_FALSE(replaced->isPlaceholder());
    EXPECT_EQ(replaced->line, s("A new line for this moment."));
    EXPECT_EQ(replaced->voiceId, s("fake:b"));
    EXPECT_TRUE(replaced->name.endsWith(s("A new line for this moment.")));

    // A line the voice cannot say changes nothing.
    const int before = f.undo().index();
    EXPECT_FALSE(f.audio->speakLine(s("Please FAIL"), s("fake:a")));
    EXPECT_EQ(f.project().scenes().find(first.id)->audio.clip(placeholder)->line, s("A new line for this moment."));
    EXPECT_EQ(f.undo().index(), before);

    // Voice All Lines fills the rest of the scene.
    ASSERT_TRUE(f.audio->makeSceneVoices());
    for (const cf::audio::AudioTrack& t : f.project().scenes().find(first.id)->audio.tracks) {
        for (const cf::audio::AudioClip& c : t.clips)
            EXPECT_FALSE(c.isPlaceholder() && !c.line.isEmpty()) << str(c.name);
    }
    QCoreApplication::processEvents();
    EXPECT_FALSE(allButton->isVisible());
    f.screenshot(QStringLiteral("voices-audio"));
}

TEST(Voices, SpeakDialogAndVoiceManager)
{
    VoiceFixture f;
    SpeakDialog dialog(*f.voices, s("Hello"), s("fake:b"));
    EXPECT_EQ(dialog.text(), s("Hello"));
    EXPECT_EQ(dialog.voiceId(), s("fake:b"));
    auto* ok = dialog.findChild<QPlainTextEdit*>(QStringLiteral("SpeakText"));
    ASSERT_NE(ok, nullptr);
    ok->setPlainText(s("(only a direction)"));
    bool enabled = true;
    for (QPushButton* b : dialog.findChildren<QPushButton*>()) {
        if (b->text() == s("Speak"))
            enabled = b->isEnabled();
    }
    EXPECT_FALSE(enabled);
    SpeakDialog fallback(*f.voices, QString(), QString());
    EXPECT_EQ(fallback.voiceId(), s("fake:a")); // the default voice

    VoicesPanel panel(*f.voices);
    panel.resize(900, 600);
    auto* table = panel.findChild<QTableWidget*>(QStringLiteral("VoiceTable"));
    ASSERT_NE(table, nullptr);
    EXPECT_EQ(table->rowCount(), 4);
    EXPECT_EQ(table->item(1, 0)->text(), s("Bob · Male"));
    EXPECT_EQ(table->item(1, 5)->text(), s("Test"));
    auto* def = panel.findChild<QComboBox*>(QStringLiteral("DefaultVoice"));
    ASSERT_NE(def, nullptr);
    EXPECT_EQ(def->currentData().toString(), s("fake:a"));
    def->setCurrentIndex(def->findData(s("fake:d")));
    EXPECT_EQ(f.settings->defaultVoice(), s("fake:d"));
    EXPECT_EQ(f.voices->defaultVoice(), s("fake:d"));
    table->selectRow(2);
    const int calls = f.engine->calls;
    EXPECT_TRUE(panel.listen());
    EXPECT_EQ(f.engine->calls, calls + 1);
    EXPECT_EQ(f.engine->lastText, s("Hello! This is how I sound."));
    EXPECT_TRUE(panel.findChild<QLabel*>(QStringLiteral("VoiceStatus"))->text().contains(s("4 voice")));
    f.settings->setVoiceSpeed(1.5);
    EXPECT_TRUE(panel.listen());
    EXPECT_DOUBLE_EQ(f.engine->lastSpeed, 1.5);
}

TEST(Voices, SettingsShowsTheVoiceManager)
{
    VoiceFixture f;
    f.window->showWorkspace(QStringLiteral("settings"));
    QCoreApplication::processEvents();
    auto* panel = f.window->workspace(QStringLiteral("settings"))->findChild<VoicesPanel*>();
    ASSERT_NE(panel, nullptr); // the main window's own voices (Windows voices here)
    f.screenshot(QStringLiteral("voices-settings"));
}

TEST(Voices, LipSyncButtonMovesTheChosenMouth)
{
    VoiceFixture f;
    f.buildStory();
    const scene::Scene first = f.project().scenes().scenes().first();
    // A sound with two bursts and a pause, added by hand (no speaker).
    cf::audio::AudioBuffer tone;
    for (int i = 0; i < cf::audio::kSampleRate; ++i) {
        const bool pause = i > cf::audio::kSampleRate * 4 / 10 && i < cf::audio::kSampleRate * 6 / 10;
        const float v = pause ? 0.0f : float(0.4 * std::sin(i * 0.05));
        tone.samples.push_back(v);
        tone.samples.push_back(v);
    }
    const QString wav = QDir(f.tmp->path()).filePath(s("hello.wav"));
    ASSERT_TRUE(cf::audio::writeWavFile(wav, tone).ok());
    f.window->showWorkspace(QStringLiteral("audio"));
    f.audio->selectScene(first.id);
    const QString asset = f.audio->importSound(wav);
    ASSERT_FALSE(asset.isEmpty());
    (void)f.project().sounds().load(asset);
    const QString track = f.audio->addTrack(s("Hand"));
    ASSERT_TRUE(f.audio->addSound(asset, 48, track));
    QString clipId;
    for (const cf::audio::AudioClip& c : f.project().scenes().find(first.id)->audio.tracks.last().clips)
        clipId = c.id;
    ASSERT_FALSE(clipId.isEmpty());
    f.audio->selectClip(clipId);
    QCoreApplication::processEvents();

    auto* who = f.audio->findChild<QComboBox*>(QStringLiteral("LipSyncWho"));
    auto* button = f.audio->findChild<QPushButton*>(QStringLiteral("LipSyncButton"));
    ASSERT_NE(who, nullptr);
    ASSERT_NE(button, nullptr);
    EXPECT_EQ(who->count(), 2); // Mia and Leo
    EXPECT_TRUE(button->isEnabled());
    EXPECT_FALSE(f.audio->lipSync(clipId)); // nobody says it yet

    const int steps = f.undo().count();
    who->setCurrentIndex(who->findText(s("Leo")));
    button->click();
    EXPECT_EQ(f.undo().count(), steps + 1);
    const scene::Scene* sc = f.project().scenes().find(first.id);
    const cf::audio::AudioClip* clip = sc->audio.clip(clipId);
    EXPECT_EQ(clip->speaker, s("Leo"));
    const QString leo = who->currentData().toString();
    const anim::Track* mouth = sc->animation.track(leo, anim::Property::MouthOpen);
    ASSERT_NE(mouth, nullptr);
    EXPECT_GT(mouth->valueAt(48 + 3), 0.3);         // talking
    EXPECT_EQ(mouth->valueAt(48 + 12), 0.0);        // the pause (0.5 s in)
    EXPECT_GT(mouth->valueAt(48 + 18), 0.3);        // talking again
    EXPECT_EQ(mouth->valueAt(48 + 25), 0.0);        // closed after the sound
    // Now the speaker is known, so the clip alone is enough.
    f.undo().undo();
    EXPECT_FALSE(f.audio->lipSync(clipId));
    f.undo().redo();
    EXPECT_TRUE(f.audio->lipSync(clipId));
}


TEST(Voices, TranscribeWritesTheWordsOfAClip)
{
    VoiceFixture f;
    f.buildStory();
    const scene::Scene first = f.project().scenes().scenes().first();
    cf::audio::AudioBuffer tone;
    for (int i = 0; i < cf::audio::kSampleRate; ++i) { // 1 s
        const float v = float(0.3 * std::sin(i * 0.05));
        tone.samples.push_back(v);
        tone.samples.push_back(v);
    }
    const QString wav = QDir(f.tmp->path()).filePath(s("recorded.wav"));
    ASSERT_TRUE(cf::audio::writeWavFile(wav, tone).ok());
    f.window->showWorkspace(QStringLiteral("audio"));
    f.audio->selectScene(first.id);
    const QString asset = f.audio->importSound(wav);
    ASSERT_FALSE(asset.isEmpty());
    (void)f.project().sounds().load(asset);
    const QString track = f.audio->addTrack(s("Recorded"));
    ASSERT_TRUE(f.audio->addSound(asset, 24, track));
    ASSERT_TRUE(f.audio->addSound(asset, 60, track));
    QStringList clips;
    for (const cf::audio::AudioClip& c : f.project().scenes().find(first.id)->audio.tracks.last().clips)
        clips << c.id;
    ASSERT_EQ(clips.size(), 2);
    f.audio->selectClip(clips[0]);
    QCoreApplication::processEvents();

    auto* line = f.audio->findChild<QLineEdit*>(QStringLiteral("ClipLine"));
    auto* button = f.audio->findChild<QPushButton*>(QStringLiteral("TranscribeButton"));
    auto* all = f.audio->findChild<QPushButton*>(QStringLiteral("TranscribeAllButton"));
    ASSERT_NE(line, nullptr);
    ASSERT_NE(button, nullptr);
    ASSERT_NE(all, nullptr);
    EXPECT_TRUE(line->text().isEmpty());
    EXPECT_TRUE(button->isVisible());
    EXPECT_TRUE(button->isEnabled());
    EXPECT_TRUE(all->isVisible()); // clips with sound but no words

    // Transcribe: the clip's part of the sound, in the chosen language.
    f.settings->setRecognitionLanguage(s("EN"));
    f.recognizer->text = s(" Where is my   kite? ");
    const int steps = f.undo().count();
    button->click();
    EXPECT_EQ(f.undo().count(), steps + 1);
    EXPECT_EQ(f.recognizer->lastModel, s("fake:small"));
    EXPECT_EQ(f.recognizer->lastLanguage, s("en"));
    EXPECT_NEAR(double(f.recognizer->lastSamples), 16000.0, 20.0);
    const cf::audio::AudioClip* clip = f.project().scenes().find(first.id)->audio.clip(clips[0]);
    EXPECT_EQ(clip->line, s("Where is my kite?"));
    QCoreApplication::processEvents();
    EXPECT_EQ(line->text(), s("Where is my kite?"));

    // Typing the words is one undo step too.
    line->setText(s("Where is my red kite?"));
    emit line->editingFinished();
    EXPECT_EQ(f.undo().count(), steps + 2);
    EXPECT_EQ(f.project().scenes().find(first.id)->audio.clip(clips[0])->line, s("Where is my red kite?"));
    f.undo().undo();
    EXPECT_EQ(f.project().scenes().find(first.id)->audio.clip(clips[0])->line, s("Where is my kite?"));

    // A failure or silence changes nothing.
    const int index = f.undo().index();
    f.recognizer->fail = true;
    EXPECT_FALSE(f.audio->transcribeClip(clips[1]));
    f.recognizer->fail = false;
    f.recognizer->text = s("");
    EXPECT_FALSE(f.audio->transcribeClip(clips[1]));
    EXPECT_EQ(f.undo().index(), index);

    // Transcribe All fills only the clips without words, in one step.
    f.recognizer->text = s("Up in the tree!");
    EXPECT_EQ(f.audio->transcribeScene(), 1);
    EXPECT_EQ(f.undo().index(), index + 1);
    const scene::Scene* sc = f.project().scenes().find(first.id);
    EXPECT_EQ(sc->audio.clip(clips[0])->line, s("Where is my kite?"));
    EXPECT_EQ(sc->audio.clip(clips[1])->line, s("Up in the tree!"));
    QCoreApplication::processEvents();
    EXPECT_FALSE(all->isVisible());
    EXPECT_EQ(f.audio->transcribeScene(), 0); // nothing left
    EXPECT_EQ(f.undo().index(), index + 1);
    f.screenshot(QStringLiteral("transcribe-audio"));

    // Without models there is nothing to transcribe with.
    f.recognizer->noModels = true;
    f.voices->refresh();
    f.audio->selectClip(clips[1]);
    QCoreApplication::processEvents();
    EXPECT_FALSE(button->isEnabled());
    EXPECT_FALSE(f.audio->transcribeClip(clips[1]));
}

TEST(Voices, RecognitionSettings)
{
    VoiceFixture f;
    RecognitionPanel panel(*f.voices);
    auto* table = panel.findChild<QTableWidget*>(QStringLiteral("RecognitionTable"));
    auto* model = panel.findChild<QComboBox*>(QStringLiteral("RecognitionModel"));
    auto* language = panel.findChild<QComboBox*>(QStringLiteral("RecognitionLanguage"));
    auto* status = panel.findChild<QLabel*>(QStringLiteral("RecognitionStatus"));
    ASSERT_TRUE(table && model && language && status);
    ASSERT_EQ(table->rowCount(), 1);
    EXPECT_EQ(table->item(0, 0)->text(), s("Fake small"));
    EXPECT_EQ(table->item(0, 4)->text(), s("Test"));
    EXPECT_EQ(model->currentData().toString(), s("fake:small"));
    EXPECT_EQ(f.voices->recognitionModel(), s("fake:small"));
    EXPECT_TRUE(status->text().contains(s("1 model")));
    EXPECT_EQ(language->currentData().toString(), QString()); // detect
    language->setCurrentIndex(language->findData(s("si")));
    EXPECT_EQ(f.settings->recognitionLanguage(), s("si"));

    f.recognizer->noModels = true;
    f.voices->refresh();
    EXPECT_EQ(table->rowCount(), 0);
    EXPECT_FALSE(model->isEnabled());
    EXPECT_TRUE(status->text().contains(s("0 model")));

    // The main window's Settings shows it too.
    f.window->showWorkspace(QStringLiteral("settings"));
    QCoreApplication::processEvents();
    EXPECT_NE(f.window->workspace(QStringLiteral("settings"))->findChild<RecognitionPanel*>(), nullptr);
}
