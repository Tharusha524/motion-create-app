#include "core/audio/AudioCache.h"
#include "core/project/Project.h"
#include "core/scene/SceneLibrary.h"
#include "core/speech/Speech.h"
#include "core/speech/VitsVoices.h"
#include "core/speech/VoiceLines.h"
#include "core/speech/WindowsVoices.h"
#include "core/story/StoryBuilder.h"
#include "core/story/StoryParser.h"
#include "support/FakeSpeech.h"
#include "support/TestSupport.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QUndoStack>

#include <gtest/gtest.h>

#include <iostream>

using namespace cf;
using namespace cf::speech;

namespace {

QString s(const char* text) { return QString::fromUtf8(text); }
std::string str(const QString& text) { return text.toStdString(); }

struct SpeechProject {
    std::unique_ptr<QTemporaryDir> dir = test::makeTempDir();
    std::unique_ptr<Project> project;
    test::FakeSpeechEngine* engine = nullptr;
    std::unique_ptr<SpeechRegistry> registry = test::makeFakeSpeech(&engine);

    SpeechProject()
    {
        auto created = Project::create(dir->path(), s("Speech Test"), {640, 360, 24});
        EXPECT_TRUE(created.ok()) << str(created.error());
        project = std::move(created).value();
    }
    Project& p() { return *project; }

    /// Builds the example story into scenes.
    void buildStory()
    {
        story::StoryDocument d;
        d.text = story::exampleStory();
        d.board = story::parseStory(d.text, {}).board;
        ASSERT_TRUE(p().setStory(d, s("Make storyboard")).ok());
        auto plan = story::planBuild(p().story().board, story::buildContext(p()));
        ASSERT_TRUE(plan.ok()) << str(plan.error());
        ASSERT_TRUE(story::applyBuild(p(), plan.value()).ok());
        p().undoStack()->clear();
    }

    QString cacheDir() const { return QDir(project->rootPath()).filePath(s(".cache/voices")); }
};

/// Waits for a job to finish (it reports through the event loop).
void waitFor(SpeechJob& job)
{
    QSignalSpy done(&job, &SpeechJob::finished);
    job.start();
    ASSERT_TRUE(done.wait(20000));
}

QString writeVoiceFolder(const QString& root, const QString& name, const QJsonObject& json)
{
    QDir().mkpath(QDir(root).filePath(name));
    test::writeFile(QDir(root).filePath(name), s("voice.json"), QJsonDocument(json).toJson());
    test::writeFile(QDir(root).filePath(name), s("model.onnx"), QByteArray(4096, 'x'));
    return QDir(root).filePath(name);
}

QJsonObject tinyVoiceJson()
{
    // ‍ is dropped; "ka" → "k", the longer "kaa" → "K" first, then a second
    // table maps "K" → "ka:".
    return QJsonDocument::fromJson(QByteArray(R"json({
        "name": "Tiny (test)", "language": "xx", "licence": "MIT (test)",
        "sample_rate": 16000, "add_blank": true, "blank": 9,
        "letters": {" ": 1, "k": 2, "a": 3, ":": 4, "b": 5},
        "drop": ["‍"],
        "romanize": [[["kaa", "K"], ["ka", "k"]], [["K", "ka:"]]]
    })json")).object();
}

} // namespace

// --------------------------------------------------------------------------

TEST(SpeechText, CleaningSplittingAndRates)
{
    EXPECT_EQ(cleanSpeechText(s("(whispers) Where   is *my* kite? [beat]")), s("Where is my kite?"));
    EXPECT_EQ(cleanSpeechText(s("  ")), QString());
    const QStringList parts = splitSentences(s("One. Two!  Three? Four"));
    EXPECT_EQ(parts, (QStringList{s("One."), s("Two!"), s("Three?"), s("Four")}));
    const QString longText = QString(s("word ")).repeated(100);
    for (const QString& p : splitSentences(longText, 60))
        EXPECT_LE(p.size(), 60);
    EXPECT_EQ(splitSentences(longText, 60).join(QLatin1Char(' ')).split(QLatin1Char(' '), Qt::SkipEmptyParts).size(),
              100);
    EXPECT_EQ(sapiRate(1.0), 0);
    EXPECT_EQ(sapiRate(3.0), 10);
    EXPECT_EQ(sapiRate(1.0 / 3.0), -10);
    EXPECT_EQ(sapiRate(9.0), 10);
    EXPECT_EQ(sapiRate(-1), 0);
    EXPECT_EQ(sizeText(0), s("Part of Windows"));
    EXPECT_EQ(sizeText(114LL * 1024 * 1024), s("114 MB"));
}

TEST(SpeechText, ResamplingAndTrimming)
{
    Speech sp;
    sp.sampleRate = 16000;
    sp.samples.assign(16000, 0.25f);
    const audio::AudioBuffer b = toAudioBuffer(sp);
    EXPECT_NEAR(double(b.frameCount()), 48000.0, 3.0);
    EXPECT_FLOAT_EQ(b.samples.at(100), 0.25f);
    EXPECT_FLOAT_EQ(b.samples.at(101), 0.25f);

    Speech quiet;
    quiet.sampleRate = 1000;
    quiet.samples.assign(1000, 0.0f);
    for (int i = 400; i < 500; ++i)
        quiet.samples[size_t(i)] = 0.5f;
    trimSilence(quiet, 0.01, 50);
    EXPECT_EQ(quiet.samples.size(), 200u); // 100 loud + 50 ms each side
    Speech silent;
    silent.samples.assign(100, 0.0f);
    trimSilence(silent);
    EXPECT_TRUE(silent.isEmpty());
}

TEST(SpeechRegistry, SpeaksCleanTextAndChecksInput)
{
    test::FakeSpeechEngine* engine = nullptr;
    auto r = test::makeFakeSpeech(&engine);
    ASSERT_EQ(r->voices().size(), 4);
    EXPECT_EQ(r->voice(s("fake:b"))->name, s("Bob"));
    EXPECT_FALSE(r->voice(s("fake:z")).has_value());
    EXPECT_EQ(r->engineIds(), QStringList{s("fake")});

    auto spoken = r->speak(s("fake:a"), s("(happily) Hello there"), {1.0});
    ASSERT_TRUE(spoken.ok()) << str(spoken.error());
    EXPECT_EQ(engine->lastText, s("Hello there"));
    // Silence is trimmed to 60 ms at each end.
    EXPECT_NEAR(spoken.value().seconds(), 11 * test::FakeSpeechEngine::kSecondsPerChar + 0.12, 0.02);

    auto fast = r->speak(s("fake:a"), s("Hello there"), {9.0});
    ASSERT_TRUE(fast.ok());
    EXPECT_DOUBLE_EQ(engine->lastSpeed, kMaxSpeed);

    EXPECT_FALSE(r->speak(s("fake:z"), s("Hi")).ok());
    EXPECT_FALSE(r->speak(s("fake:a"), s("(only a direction)")).ok());
    EXPECT_FALSE(r->speak(s("fake:a"), QString(kMaxSpeechText + 1, QLatin1Char('a'))).ok());
    const auto failed = r->speak(s("fake:a"), s("Please FAIL"));
    ASSERT_FALSE(failed.ok());
    EXPECT_EQ(failed.error(), s("The test voice refuses."));
    std::atomic_bool cancel{true};
    EXPECT_FALSE(r->speak(s("fake:a"), s("Hi"), {}, &cancel).ok());
}

TEST(SpeechRegistry, AutoVoicesGiveCharactersDifferentVoices)
{
    const QList<Voice> voices = test::FakeSpeechEngine().voices();
    // Narrator: the default; characters: the other English voices in turn.
    auto v = autoVoices({s("Mia"), s("Leo"), s("Rex")}, {}, voices, s("fake:a"));
    EXPECT_EQ(v.value(QString()), s("fake:a"));
    EXPECT_EQ(v.value(s("Mia")), s("fake:b"));
    EXPECT_EQ(v.value(s("Leo")), s("fake:d"));
    EXPECT_EQ(v.value(s("Rex")), s("fake:b"));
    // Chosen voices stay; missing ones are replaced.
    auto chosen = autoVoices({s("Mia"), s("Leo")}, {{s("Mia"), s("fake:c")}, {s("Leo"), s("gone:x")}}, voices,
                             s("fake:a"));
    EXPECT_EQ(chosen.value(s("Mia")), s("fake:c"));
    EXPECT_EQ(chosen.value(s("Leo")), s("fake:b"));
    // An unknown default falls back to the first voice; a language with one
    // voice shares it.
    EXPECT_EQ(autoVoices({}, {}, voices, s("nope")).value(QString()), s("fake:a"));
    EXPECT_EQ(autoVoices({s("Mia")}, {}, voices, s("fake:c")).value(s("Mia")), s("fake:c"));
    EXPECT_TRUE(autoVoices({s("Mia")}, {}, {}, s("fake:a")).isEmpty());
}

TEST(VitsVoices, TokenizerFollowsVoiceJson)
{
    auto t = VitsTokenizer::fromJson(tinyVoiceJson());
    ASSERT_TRUE(t.ok()) << str(t.error());
    EXPECT_EQ(t.value().romanize(s("kaa ka‍b")), s("ka: kb"));
    const std::vector<int64_t> expected{9, 2, 9, 3, 9, 4, 9, 1, 9, 2, 9, 5, 9};
    EXPECT_EQ(t.value().tokens(s("kaa ka‍b?")), expected); // "?" is not a letter
    EXPECT_EQ(t.value().tokens(s("AB")), (std::vector<int64_t>{9, 3, 9, 5, 9})); // case folded
    EXPECT_FALSE(VitsTokenizer::fromJson(QJsonObject{}).ok());
    QJsonObject bad = tinyVoiceJson();
    bad[s("letters")] = QJsonObject{{s("ab"), 1}};
    EXPECT_FALSE(VitsTokenizer::fromJson(bad).ok());
}

TEST(VitsVoices, ModelFoldersAreListed)
{
    auto dir = test::makeTempDir();
    writeVoiceFolder(dir->path(), s("tiny"), tinyVoiceJson());
    writeVoiceFolder(dir->path(), s("broken"), QJsonObject{{s("name"), s("No letters")}});
    QDir().mkpath(QDir(dir->path()).filePath(s("empty")));

    VitsVoices engine(dir->path(), QDir(dir->path()).filePath(s("missing/onnxruntime.dll")));
    const QList<Voice> voices = engine.voices();
    ASSERT_EQ(voices.size(), 1);
    EXPECT_EQ(voices.first().id, s("vits:tiny"));
    EXPECT_EQ(voices.first().name, s("Tiny (test)"));
    EXPECT_EQ(voices.first().language, s("xx"));
    EXPECT_EQ(voices.first().licence, s("MIT (test)"));
    EXPECT_EQ(voices.first().sizeBytes, 4096);
    EXPECT_GT(voices.first().memoryBytes, 4096);
    // A dummy model cannot speak, whatever runtime is found.
    EXPECT_FALSE(engine.speak(voices.first(), s("ka"), {}, nullptr).ok());

    engine.setModelsDirectory(QDir(dir->path()).filePath(s("empty")));
    EXPECT_TRUE(engine.voices().isEmpty());
    EXPECT_FALSE(engine.unavailableReason().isEmpty());
}

TEST(VitsVoices, RealModelsMatchTheirTestTokensAndSpeak)
{
    // Optional: set CF_TEST_VOICE_MODELS to a folder of voice models.
    const QString root = qEnvironmentVariable("CF_TEST_VOICE_MODELS");
    if (root.isEmpty())
        GTEST_SKIP() << "CF_TEST_VOICE_MODELS is not set";
    VitsVoices engine(root, {});
    ASSERT_FALSE(engine.voices().isEmpty());
    for (const Voice& v : engine.voices()) {
        QFile json(QDir(v.location).filePath(s("voice.json")));
        ASSERT_TRUE(json.open(QIODevice::ReadOnly));
        auto t = VitsTokenizer::fromJson(QJsonDocument::fromJson(json.readAll()).object());
        ASSERT_TRUE(t.ok());
        QFile tsv(QDir(v.location).filePath(s("tokens_test.tsv")));
        if (tsv.open(QIODevice::ReadOnly)) {
            int lines = 0;
            for (const QString& line : QString::fromUtf8(tsv.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
                const QStringList cols = line.trimmed().split(QLatin1Char('\t'));
                ASSERT_EQ(cols.size(), 3);
                EXPECT_EQ(t.value().romanize(cols.at(0)), cols.at(1)) << str(cols.at(0));
                std::vector<int64_t> ids;
                for (const QString& n : cols.at(2).split(QLatin1Char(' '), Qt::SkipEmptyParts))
                    ids.push_back(n.toLongLong());
                EXPECT_EQ(t.value().tokens(cols.at(0)), ids) << str(cols.at(0));
                ++lines;
            }
            std::cout << "    " << str(v.name) << ": " << lines << " token lines match\n";
        }
        if (!engine.unavailableReason().isEmpty())
            continue; // no ONNX Runtime here
        SpeechRegistry r;
        r.addEngine(std::make_unique<VitsVoices>(root, QString()));
        QElapsedTimer timer;
        timer.start();
        auto spoken = r.speak(v.id, s("ආයුබෝවන්. මම හොඳින් ඉන්නවා."));
        ASSERT_TRUE(spoken.ok()) << str(spoken.error());
        std::cout << "    " << str(v.name) << ": " << spoken.value().seconds() << " s of speech in "
                  << timer.elapsed() << " ms\n";
        EXPECT_GT(spoken.value().seconds(), 1.0);
        EXPECT_LT(spoken.value().seconds(), 10.0);
    }
}

TEST(WindowsVoices, InstalledVoicesSpeak)
{
    WindowsVoices engine;
    const QList<Voice> voices = engine.voices();
    if (voices.isEmpty())
        GTEST_SKIP() << "No Windows voices installed";
    SpeechRegistry r;
    r.addEngine(std::make_unique<WindowsVoices>());
    for (const Voice& v : voices) {
        EXPECT_TRUE(v.id.startsWith(s("windows:")));
        EXPECT_FALSE(v.name.isEmpty());
        QElapsedTimer timer;
        timer.start();
        auto spoken = r.speak(v.id, s("Where is my kite?"));
        ASSERT_TRUE(spoken.ok()) << str(v.name) << ": " << str(spoken.error());
        std::cout << "    " << str(v.name) << " (" << str(v.language) << ", " << str(v.gender)
                  << "): " << spoken.value().seconds() << " s in " << timer.elapsed() << " ms\n";
        EXPECT_GT(spoken.value().seconds(), 0.5);
        EXPECT_LT(spoken.value().seconds(), 5.0);
    }
    // Faster speech is shorter.
    auto normal = r.speak(voices.first().id, s("Where is my kite? It flew over the trees."));
    auto fast = r.speak(voices.first().id, s("Where is my kite? It flew over the trees."), {2.0});
    ASSERT_TRUE(normal.ok() && fast.ok());
    EXPECT_LT(fast.value().seconds(), normal.value().seconds() * 0.8);
}

// --------------------------------------------------------------------------

TEST(VoiceLines, LinesAreSavedWithClipsAndStory)
{
    audio::AudioClip c;
    c.id = s("c1");
    c.name = s("Mia: Hi");
    c.lengthMs = 1000;
    c.speaker = s("Mia");
    c.line = s("Hi");
    c.voiceId = s("fake:a");
    audio::SceneAudio a;
    a.tracks << audio::makeTrack(s("Dialogue"));
    a.tracks[0].clips << c;
    auto back = audio::SceneAudio::fromJson(a.toJson());
    ASSERT_TRUE(back.ok());
    EXPECT_EQ(back.value(), a);
    a.tracks[0].clips[0].line = QString(audio::kMaxLineLength + 1, QLatin1Char('x'));
    EXPECT_FALSE(audio::validateSceneAudio(a).ok());

    story::StoryDocument d;
    d.board.cast << story::CastMember{s("Mia"), {}, s("fake:b")};
    d.narratorVoice = s("fake:a");
    auto doc = story::StoryDocument::fromJson(d.toJson());
    ASSERT_TRUE(doc.ok()) << str(doc.error());
    EXPECT_EQ(doc.value(), d);
    EXPECT_FALSE(d.isEmpty());
}

TEST(VoiceLines, PlaceholdersOfABuiltStoryAreListed)
{
    SpeechProject f;
    f.buildStory();
    const QList<Voice> voices = f.registry->voices();
    const auto chosen = storyVoices(f.p().story(), voices, s("fake:a"), {s("MIA")});
    EXPECT_EQ(chosen.value(QString()), s("fake:a"));
    EXPECT_EQ(chosen.value(s("Mia")), s("fake:b"));
    EXPECT_EQ(chosen.value(s("Leo")), s("fake:d"));
    EXPECT_EQ(chosen.value(s("MIA")), s("fake:b")); // matched to the cast

    const auto lines = voiceLines(f.p().scenes().scenes(), false,
                                  [&chosen](const QString& who) { return chosen.value(who); });
    ASSERT_GE(lines.size(), 4);
    bool narrator = false;
    for (const VoiceLine& l : lines) {
        EXPECT_FALSE(l.text.isEmpty());
        EXPECT_FALSE(l.voiceId.isEmpty());
        const scene::Scene* sc = f.p().scenes().find(l.sceneId);
        ASSERT_NE(sc, nullptr);
        const audio::AudioClip* c = sc->audio.clip(l.clipId);
        ASSERT_NE(c, nullptr);
        EXPECT_TRUE(c->isPlaceholder());
        narrator = narrator || l.speaker.isEmpty();
    }
    EXPECT_TRUE(narrator);
}

TEST(VoiceLines, MadeVoicesReplacePlaceholdersInOneUndoStep)
{
    SpeechProject f;
    f.buildStory();
    const auto chosen = storyVoices(f.p().story(), f.registry->voices(), s("fake:a"));
    const auto voiceFor = [&chosen](const QString& who) { return chosen.value(who); };
    const auto lines = voiceLines(f.p().scenes().scenes(), false, voiceFor);
    ASSERT_FALSE(lines.isEmpty());
    const QList<scene::Scene> before = f.p().scenes().scenes();

    SpeechJob job(*f.registry, lines, f.cacheDir());
    QSignalSpy progress(&job, &SpeechJob::progress);
    waitFor(job);
    EXPECT_EQ(progress.count(), lines.size());
    const QList<SpokenLine> spoken = job.results();
    ASSERT_EQ(spoken.size(), lines.size());
    for (const SpokenLine& l : spoken)
        ASSERT_TRUE(l.ok()) << str(l.error);

    const VoiceApplyResult result = applySpokenLines(f.p(), spoken, s("Make voices"));
    EXPECT_EQ(result.made, lines.size());
    EXPECT_TRUE(result.errors.isEmpty()) << str(result.errors.join(QLatin1Char('\n')));
    EXPECT_EQ(f.p().undoStack()->count(), 1);
    EXPECT_TRUE(QDir(f.cacheDir()).entryList(QDir::Files).isEmpty()); // WAVs were imported and removed

    for (const VoiceLine& l : lines) {
        const audio::AudioClip* c = f.p().scenes().find(l.sceneId)->audio.clip(l.clipId);
        ASSERT_NE(c, nullptr);
        EXPECT_FALSE(c->isPlaceholder());
        EXPECT_EQ(c->voiceId, l.voiceId);
        EXPECT_EQ(c->line, l.text);
        auto sound = f.p().sounds().load(c->assetId);
        ASSERT_TRUE(sound.ok()) << str(sound.error());
        EXPECT_NEAR(double(sound.value()->durationMs()), double(c->lengthMs), 30.0);
    }
    for (const scene::Scene& sc : f.p().scenes().scenes()) {
        EXPECT_GE(sc.animation.durationFrames, sc.audio.endFrame(24.0));
        EXPECT_TRUE(scene::validateScene(sc).ok());
    }
    // Nothing left to do, unless voices are made again.
    EXPECT_TRUE(voiceLines(f.p().scenes().scenes(), false, voiceFor).isEmpty());
    EXPECT_EQ(voiceLines(f.p().scenes().scenes(), true, voiceFor).size(), lines.size());

    f.p().undoStack()->undo();
    EXPECT_EQ(f.p().scenes().scenes(), before);
    f.p().undoStack()->redo();
    EXPECT_TRUE(voiceLines(f.p().scenes().scenes(), false, voiceFor).isEmpty());
}

TEST(VoiceLines, LongerLinesPushLaterLinesAndTheSceneGrows)
{
    scene::Scene sc;
    sc.id = s("s");
    sc.animation.durationFrames = 48; // 2 s at 24 fps
    audio::AudioTrack t = audio::makeTrack(s("Dialogue"));
    const auto line = [](const QString& id, int start, qint64 ms) {
        audio::AudioClip c;
        c.id = id;
        c.name = id;
        c.line = id;
        c.startFrame = start;
        c.lengthMs = ms;
        return c;
    };
    t.clips << line(s("a"), 0, 500) << line(s("b"), 12, 500) << line(s("c"), 30, 500);
    audio::AudioClip music = line(s("m"), 40, 500);
    music.line.clear();
    t.clips << music;
    sc.audio.tracks << t;

    bool longer = false;
    // "a" now takes 1 s (24 frames): "b" moves to 24, ends at 36; "c" moves to 36.
    scene::Scene out = placeSpokenLine(sc, s("a"), s("asset"), 1000, s("fake:a"), 24.0, &longer);
    EXPECT_TRUE(longer);
    EXPECT_EQ(out.audio.clip(s("a"))->assetId, s("asset"));
    EXPECT_EQ(out.audio.clip(s("b"))->startFrame, 24);
    EXPECT_EQ(out.audio.clip(s("c"))->startFrame, 36);
    EXPECT_EQ(out.audio.clip(s("m"))->startFrame, 40); // not a line: stays
    EXPECT_GE(out.animation.durationFrames, 48);

    // A shorter sound moves nothing.
    scene::Scene shorter = placeSpokenLine(sc, s("c"), s("asset"), 3000, s("fake:a"), 24.0, &longer);
    EXPECT_TRUE(longer);
    EXPECT_EQ(shorter.animation.durationFrames, 30 + 72); // grows to fit the 3 s line
    placeSpokenLine(sc, s("b"), s("asset"), 100, s("fake:a"), 24.0, &longer);
    EXPECT_FALSE(longer);
}

TEST(VoiceLines, FailedAndCancelledLinesAreReported)
{
    SpeechProject f;
    f.buildStory();
    auto lines = voiceLines(f.p().scenes().scenes(), false, [](const QString&) { return s("fake:a"); });
    ASSERT_GE(lines.size(), 2);
    lines[0].text = s("Please FAIL");
    lines[1].voiceId = s("gone:x");
    SpeechJob job(*f.registry, lines.mid(0, 3), f.cacheDir());
    waitFor(job);
    const auto spoken = job.results();
    ASSERT_EQ(spoken.size(), 3);
    EXPECT_FALSE(spoken.at(0).ok());
    EXPECT_FALSE(spoken.at(1).ok());
    EXPECT_TRUE(spoken.at(2).ok());
    const VoiceApplyResult r = applySpokenLines(f.p(), spoken, s("Make voices"));
    EXPECT_EQ(r.made, 1);
    EXPECT_EQ(r.errors.size(), 2);

    // A cancelled job stops early and its results can still be used.
    SpeechJob cancelled(*f.registry, lines, f.cacheDir());
    cancelled.cancel();
    waitFor(cancelled);
    EXPECT_TRUE(cancelled.wasCancelled());
    EXPECT_LT(cancelled.results().size(), lines.size());
}
