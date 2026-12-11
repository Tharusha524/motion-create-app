#include "core/animation/Animation.h"
#include "core/audio/AudioCache.h"
#include "core/character/Character.h"
#include "core/character/CharacterRenderer.h"
#include "core/project/Project.h"
#include "core/scene/SceneLibrary.h"
#include "core/speech/LipSync.h"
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
#include <QPainter>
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

    anim::Track keys;
    keys.targetId = s("x");
    keys.property = anim::Property::PositionX;
    for (int f : {0, 12, 30})
        keys.setKey(anim::Keyframe{f, double(f)});
    sc.animation.tracks << keys;

    // A line added by hand (no fitting): "a" now takes 1 s (24 frames), so
    // "b" moves to 24 and ends at 36; "c" moves to 36; the rest stays.
    bool longer = false;
    LineSound hand{s("asset"), 1000, s("fake:a"), {}, false};
    scene::Scene out = placeSpokenLine(sc, s("a"), hand, 24.0, &longer);
    EXPECT_TRUE(longer);
    EXPECT_EQ(out.audio.clip(s("a"))->assetId, s("asset"));
    EXPECT_EQ(out.audio.clip(s("b"))->startFrame, 24);
    EXPECT_EQ(out.audio.clip(s("c"))->startFrame, 36);
    EXPECT_EQ(out.audio.clip(s("m"))->startFrame, 40); // not a line: stays
    EXPECT_EQ(out.animation.tracks.first().keys.at(1).frame, 12); // animation untouched
    EXPECT_GE(out.animation.durationFrames, 48);

    // A planned line makes room: everything from its planned end (frame 12)
    // moves 12 frames later, animation and sound alike.
    LineSound planned{s("asset"), 1000, s("fake:a"), {}, true};
    scene::Scene fitted = placeSpokenLine(sc, s("a"), planned, 24.0, &longer);
    EXPECT_TRUE(longer);
    EXPECT_EQ(fitted.audio.clip(s("b"))->startFrame, 24);
    EXPECT_EQ(fitted.audio.clip(s("c"))->startFrame, 42);
    EXPECT_EQ(fitted.audio.clip(s("m"))->startFrame, 52);
    const QList<anim::Keyframe>& moved = fitted.animation.tracks.first().keys;
    EXPECT_EQ(moved.at(0).frame, 0);
    EXPECT_EQ(moved.at(1).frame, 24);
    EXPECT_EQ(moved.at(2).frame, 42);
    EXPECT_EQ(fitted.animation.durationFrames, 64); // 48 + 12, then up to the end of "m" (52 + 12)

    // A 3 s line at the end; a shorter sound moves nothing.
    scene::Scene last = placeSpokenLine(sc, s("c"), LineSound{s("asset"), 3000, {}, {}, true}, 24.0, &longer);
    EXPECT_TRUE(longer);
    EXPECT_EQ(last.audio.clip(s("m"))->startFrame, 40); // started before the planned end
    EXPECT_GE(last.animation.durationFrames, 30 + 72);
    scene::Scene shorter = placeSpokenLine(sc, s("b"), LineSound{s("asset"), 100, {}, {}, true}, 24.0, &longer);
    EXPECT_FALSE(longer);
    EXPECT_EQ(shorter.audio.clip(s("c"))->startFrame, 30);
}

TEST(LipSync, LoudnessAndMouthShapes)
{
    audio::AudioBuffer b;
    b.samples.assign(size_t(audio::kSampleRate) * 2, 0.5f); // 1 s
    const std::vector<float> l = loudness(b);
    ASSERT_EQ(l.size(), 100u);
    EXPECT_NEAR(l.front(), 0.5, 1e-4);

    // 24 fps, 1 s: loud 0.5 s, silent 0.2 s, quieter 0.3 s.
    std::vector<float> level(100, 0.0f);
    for (int i = 0; i < 50; ++i)
        level[size_t(i)] = 0.3f;
    for (int i = 70; i < 100; ++i)
        level[size_t(i)] = 0.1f;
    const std::vector<double> m = mouthShapes(level, 0, 1000, 24.0);
    ASSERT_EQ(m.size(), 24u);
    EXPECT_EQ(m.at(0), kMouthWide);
    EXPECT_EQ(m.at(10), kMouthWide);
    EXPECT_EQ(m.at(14), kMouthClosed); // the pause
    EXPECT_EQ(m.at(20), kMouthSmall);  // a third as loud
    EXPECT_EQ(m.back(), kMouthClosed);
    // Trimmed clips use their own part; very quiet sound keeps it closed.
    const std::vector<double> part = mouthShapes(level, 700, 300, 24.0);
    ASSERT_EQ(part.size(), 8u);
    EXPECT_EQ(part.at(0), kMouthWide); // loud relative to its own part
    std::vector<float> hiss(100, 0.001f);
    for (double v : mouthShapes(hiss, 0, 1000, 24.0))
        EXPECT_EQ(v, kMouthClosed);
    // One-frame flickers are smoothed.
    std::vector<float> flicker(100, 0.3f);
    for (int i = 41; i < 46; ++i)
        flicker[size_t(i)] = 0.0f; // 50 ms: frame 10 alone is quiet
    const std::vector<double> smooth = mouthShapes(flicker, 0, 1000, 24.0);
    EXPECT_EQ(smooth.at(10), kMouthWide);
    EXPECT_TRUE(mouthShapes({}, 0, 1000, 24.0).empty());
}

TEST(LipSync, MouthKeysReplaceTheTalkMotionAndTimeCanBeInserted)
{
    scene::Scene sc;
    scene::SceneObject mia;
    mia.id = s("mia");
    mia.name = s("Mia");
    mia.kind = scene::SceneObjectKind::Character;
    sc.objects << mia;
    EXPECT_EQ(speakerObject(sc, s(" mia ")), s("mia"));
    EXPECT_TRUE(speakerObject(sc, s("Leo")).isEmpty());
    EXPECT_TRUE(speakerObject(sc, QString()).isEmpty());

    // A talk motion from 10 to 40.
    anim::Track& talk = sc.animation.ensureTrack(s("mia"), anim::Property::MouthOpen);
    for (int f = 10; f <= 40; f += 3)
        talk.setKey(anim::Keyframe{f, (f / 3) % 2 ? 1.0 : 0.0});
    talk.setKey(anim::Keyframe{50, 1.0}); // a later line
    const std::vector<double> shapes{kMouthWide, kMouthWide, kMouthHalf, kMouthClosed, kMouthSmall, kMouthClosed};
    const scene::Scene out = applyMouth(sc, s("mia"), 10, shapes, 39);
    const anim::Track* mouth = out.animation.track(s("mia"), anim::Property::MouthOpen);
    ASSERT_NE(mouth, nullptr);
    QList<int> frames;
    for (const anim::Keyframe& k : mouth->keys)
        frames << k.frame;
    EXPECT_EQ(frames, (QList<int>{10, 12, 13, 14, 15, 16, 40, 50}));
    EXPECT_DOUBLE_EQ(mouth->valueAt(12), kMouthHalf);
    EXPECT_DOUBLE_EQ(mouth->valueAt(14), kMouthSmall);
    EXPECT_DOUBLE_EQ(mouth->valueAt(30), kMouthClosed);
    EXPECT_DOUBLE_EQ(mouth->valueAt(50), 1.0);

    // A new mouth track holds closed until the line.
    scene::Scene fresh = sc;
    fresh.animation.tracks.clear();
    const scene::Scene held = applyMouth(fresh, s("mia"), 24, shapes, 0);
    EXPECT_EQ(held.animation.track(s("mia"), anim::Property::MouthOpen)->keys.first().frame, 0);
    EXPECT_EQ(applyMouth(fresh, s("nobody"), 0, shapes, 0), fresh);

    // insertTime moves keys and clips at or after the frame.
    scene::Scene withClip = sc;
    withClip.audio.tracks << audio::makeTrack(s("T"));
    withClip.audio.tracks[0].clips << audio::makeClip(s("x"), s("x"), 500, 20)
                                   << audio::makeClip(s("y"), s("y"), 500, 5);
    const QString keep = withClip.audio.tracks[0].clips.at(0).id;
    const int duration = withClip.animation.durationFrames;
    const scene::Scene later = insertTime(withClip, 20, 6);
    EXPECT_EQ(later.audio.tracks[0].clips.at(0).startFrame, 26);
    EXPECT_EQ(later.audio.tracks[0].clips.at(1).startFrame, 5);
    EXPECT_EQ(later.animation.track(s("mia"), anim::Property::MouthOpen)->keys.last().frame, 56);
    EXPECT_EQ(later.animation.durationFrames, duration + 6);
    EXPECT_EQ(insertTime(withClip, 20, 6, keep).audio.tracks[0].clips.at(0).startFrame, 20);
    EXPECT_EQ(insertTime(withClip, 20, anim::kMaxDurationFrames), withClip);
}

TEST(LipSync, MadeVoicesMoveMouthsAndSlowLinesMoveTheStory)
{
    SpeechProject f;
    f.buildStory();
    const QList<scene::Scene> before = f.p().scenes().scenes();
    auto lines = voiceLines(f.p().scenes().scenes(), false, [](const QString&) { return s("fake:b"); });
    ASSERT_FALSE(lines.isEmpty());
    // Slow speech: most lines take longer than the storyboard planned.
    SpeechJob job(*f.registry, lines, f.cacheDir(), SpeechOptions{0.5});
    waitFor(job);
    const VoiceApplyResult r = applySpokenLines(f.p(), job.results(), s("Make voices"));
    EXPECT_EQ(r.made, lines.size());
    EXPECT_GT(r.longer, 0);

    for (const scene::Scene& old : before) {
        const scene::Scene* now = f.p().scenes().find(old.id);
        ASSERT_NE(now, nullptr);
        EXPECT_TRUE(scene::validateScene(*now).ok());
        EXPECT_GE(now->animation.durationFrames, old.animation.durationFrames);
        EXPECT_GE(now->animation.durationFrames, now->audio.endFrame(24.0));
        // Lines keep their order, and no line starts before an earlier one ends.
        QList<const audio::AudioClip*> spoken;
        for (const audio::AudioTrack& t : now->audio.tracks) {
            for (const audio::AudioClip& c : t.clips)
                spoken << &c;
        }
        std::sort(spoken.begin(), spoken.end(), [&old](const audio::AudioClip* a, const audio::AudioClip* b) {
            return old.audio.clip(a->id)->startFrame < old.audio.clip(b->id)->startFrame;
        });
        for (int i = 1; i < spoken.size(); ++i) {
            const audio::AudioClip* prev = spoken.at(i - 1);
            const audio::AudioClip* cur = spoken.at(i);
            if (old.audio.clip(prev->id)->endFrame(24.0) <= old.audio.clip(cur->id)->startFrame)
                EXPECT_GE(cur->startFrame, prev->endFrame(24.0) - 1) << str(cur->name);
        }
        // Every speaker's mouth follows their lines: open at the start, closed after.
        for (const audio::AudioTrack& t : now->audio.tracks) {
            for (const audio::AudioClip& c : t.clips) {
                const QString object = speakerObject(*now, c.speaker);
                if (object.isEmpty())
                    continue; // the narrator
                const anim::Track* mouth = now->animation.track(object, anim::Property::MouthOpen);
                ASSERT_NE(mouth, nullptr);
                EXPECT_GT(mouth->valueAt(c.startFrame + 3), 0.3) << str(c.name); // after the short lead-in
                EXPECT_EQ(mouth->valueAt(c.endFrame(24.0) + 1), kMouthClosed) << str(c.name);
            }
        }
    }
    f.p().undoStack()->undo();
    EXPECT_EQ(f.p().scenes().scenes(), before);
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

TEST(LipSync, MouthOpensInSteps)
{
    const character::Character mia = character::makeCharacter(s("Mia"));
    QList<QImage> images;
    for (double open : {kMouthClosed, kMouthSmall, kMouthHalf, kMouthWide}) {
        character::Pose pose;
        pose.mouthOpen = open;
        images << character::renderCharacter(mia, QSize(240, 360), mia.defaultExpression(), pose);
    }
    for (int i = 1; i < images.size(); ++i)
        EXPECT_NE(images.at(i), images.at(i - 1)) << i;
    const QString dir = qEnvironmentVariable("CF_SCREENSHOT_DIR");
    if (!dir.isEmpty()) {
        QImage strip(240 * 4, 360, QImage::Format_ARGB32);
        strip.fill(Qt::white);
        QPainter p(&strip);
        for (int i = 0; i < images.size(); ++i)
            p.drawImage(240 * i, 0, images.at(i));
        p.end();
        QDir().mkpath(dir);
        strip.save(QDir(dir).filePath(s("mouth-steps.png")));
    }
}

