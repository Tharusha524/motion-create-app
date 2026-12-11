#include "core/audio/SceneAudio.h"
#include "core/render/ExportJob.h"
#include "core/render/Subtitles.h"
#include "core/scene/Scene.h"
#include "core/speech/Recognizer.h"
#include "core/speech/Speech.h"
#include "core/speech/WindowsVoices.h"
#include "support/TestSupport.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QPainter>
#include <QTest>

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <functional>
#include <iostream>
#include <numbers>

using namespace cf;
using namespace cf::render;

namespace {

QString s(const char* text) { return QString::fromUtf8(text); }
std::string str(const QString& text) { return text.toStdString(); }

scene::Scene plainScene(const QString& name, int frames)
{
    scene::Scene sc = scene::makeScene(name, QSizeF(1280, 720));
    sc.background = QColor(30, 90, 160);
    sc.animation.durationFrames = frames;
    return sc;
}

audio::AudioClip lineClip(const QString& line, qint64 ms, int startFrame, const QString& asset = s("snd"))
{
    audio::AudioClip c = audio::makeClip(asset, s("Line"), ms, startFrame);
    c.line = line;
    return c;
}

/// Two 2-second scenes at 24 fps; scene B has two spoken lines.
ExportInput filmWithLines()
{
    ExportInput in;
    in.title = s("Subtitled");
    in.videoSize = QSizeF(1280, 720);
    in.projectFps = 24;
    scene::Scene a = plainScene(s("A"), 48);
    scene::Scene b = plainScene(s("B"), 48);
    audio::AudioTrack t = audio::makeTrack(s("Dialogue"));
    t.clips << lineClip(s("Where is my kite?"), 1000, 0) << lineClip(s("Up in the tree!"), 3000, 24);
    b.audio.tracks << t;
    in.scenes = {a, b};
    auto quiet = std::make_shared<audio::AudioBuffer>();
    quiet->samples.assign(size_t(3 * audio::kSampleRate) * audio::kChannels, 0.0f);
    in.sounds.insert(s("snd"), quiet);
    return in;
}

ExportResult runExport(ExportInput input, ExportSettings settings)
{
    ExportJob job(std::move(input), std::move(settings), {});
    ExportResult result;
    bool done = false;
    QObject::connect(&job, &ExportJob::finished, [&](const ExportResult& r) {
        result = r;
        done = true;
    });
    job.start();
    QElapsedTimer clock;
    clock.start();
    while (!done && clock.elapsed() < 120000)
        QTest::qWait(20);
    EXPECT_TRUE(done) << "export did not finish";
    return result;
}

QString readText(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

void writeBytes(const QString& path, const QByteArray& bytes)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    ASSERT_TRUE(f.open(QIODevice::WriteOnly));
    f.write(bytes);
}

/// A file with the header of a whisper model (whisper-small's sizes),
/// grown to `size` bytes. `change` edits the 13 header numbers.
void writeFakeModel(const QString& path, qint64 size = 9LL * 1024 * 1024,
                    const std::function<void(std::array<qint32, 13>&)>& change = {})
{
    std::array<qint32, 13> v = {51865, 1500, 768, 12, 12, 448, 768, 12, 12, 80, 1009, 80, 201};
    if (change)
        change(v);
    QByteArray bytes("lmgg");
    bytes.append(reinterpret_cast<const char*>(v.data()), int(sizeof(qint32) * v.size()));
    writeBytes(path, bytes);
    QFile f(path);
    ASSERT_TRUE(f.resize(size));
}

} // namespace

// --------------------------------------------------------------------------
// Subtitles
// --------------------------------------------------------------------------

TEST(Subtitles, WrapAtSpacesAndCutLongWords)
{
    EXPECT_EQ(wrapSubtitle(s("  Where   is my kite? ")), QStringList{s("Where is my kite?")});
    EXPECT_EQ(wrapSubtitle(s("one two three four"), 9), (QStringList{s("one two"), s("three"), s("four")}));
    EXPECT_EQ(wrapSubtitle(s("abcdefghijkl"), 8), (QStringList{s("abcdefgh"), s("ijkl")}));
    EXPECT_TRUE(wrapSubtitle(s("   ")).isEmpty());
    for (const QString& line : wrapSubtitle(QString(s("word ")).repeated(40)))
        EXPECT_LE(line.size(), kSubtitleLineChars);
}

TEST(Subtitles, CuesFollowTheFilmAndSkipSilentClips)
{
    ExportInput in = filmWithLines();
    audio::AudioTrack extra = audio::makeTrack(s("Other"));
    audio::AudioClip placeholder = lineClip(s("Not recorded yet"), 1000, 0, QString());
    audio::AudioClip muted = lineClip(s("Muted"), 1000, 0);
    muted.muted = true;
    extra.clips << placeholder << muted << lineClip(QString(), 1000, 0);
    in.scenes[0].audio.tracks << extra;
    audio::AudioTrack mutedTrack = audio::makeTrack(s("Muted track"));
    mutedTrack.muted = true;
    mutedTrack.clips << lineClip(s("Hidden"), 1000, 0);
    in.scenes[0].audio.tracks << mutedTrack;

    const QList<SubtitleCue> cues = filmSubtitles(in.scenes, filmTiming(in.scenes, 24), 24);
    ASSERT_EQ(cues.size(), 2);
    EXPECT_EQ(cues[0], (SubtitleCue{2000, 3000, s("Where is my kite?")}));
    // 3 s of sound, but the scene ends at 4 s: the cue stops there.
    EXPECT_EQ(cues[1], (SubtitleCue{3000, 4000, s("Up in the tree!")}));
}

TEST(Subtitles, LongLinesAreSplitIntoTwoLinePieces)
{
    scene::Scene sc = plainScene(s("A"), 240);
    audio::AudioTrack t = audio::makeTrack(s("Dialogue"));
    const QString words = QString(s("the quick brown fox jumps over the lazy dog ")).repeated(6).trimmed();
    t.clips << lineClip(words, 9000, 0);
    sc.audio.tracks << t;
    const QList<SubtitleCue> cues = filmSubtitles({sc}, filmTiming({sc}, 24), 24);
    ASSERT_GE(cues.size(), 3);
    EXPECT_EQ(cues.first().startMs, 0);
    EXPECT_EQ(cues.last().endMs, 9000);
    QStringList joined;
    for (int i = 0; i < cues.size(); ++i) {
        EXPECT_LE(cues[i].text.count(QLatin1Char('\n')), kSubtitleLines - 1);
        if (i > 0)
            EXPECT_EQ(cues[i].startMs, cues[i - 1].endMs);
        joined << QString(cues[i].text).replace(QLatin1Char('\n'), QLatin1Char(' '));
    }
    EXPECT_EQ(joined.join(QLatin1Char(' ')), words);
}

TEST(Subtitles, SrtAndVttText)
{
    const QList<SubtitleCue> cues = {{1500, 3250, s("Hello <there>\nfriend")}, {3723004, 3724000, s("Bye & go")}};
    EXPECT_EQ(toSrt(cues), s("1\r\n00:00:01,500 --> 00:00:03,250\r\nHello <there>\r\nfriend\r\n\r\n"
                             "2\r\n01:02:03,004 --> 01:02:04,000\r\nBye & go\r\n\r\n"));
    EXPECT_EQ(toVtt(cues), s("WEBVTT\n\n00:00:01.500 --> 00:00:03.250\nHello &lt;there&gt;\nfriend\n\n"
                             "01:02:03.004 --> 01:02:04.000\nBye &amp; go\n\n"));
    // An empty line would end a cue early.
    EXPECT_EQ(toSrt({{0, 10, s("a\n\nb")}}), s("1\r\n00:00:00,000 --> 00:00:00,010\r\na\r\nb\r\n\r\n"));
    EXPECT_TRUE(toSrt({}).isEmpty());
}

TEST(Subtitles, TextAtATime)
{
    const QList<SubtitleCue> cues = {{0, 1000, s("one")}, {500, 1500, s("two")}, {600, 700, s("three")}};
    EXPECT_EQ(subtitleAt(cues, 100), s("one"));
    EXPECT_EQ(subtitleAt(cues, 550), s("one\ntwo"));
    EXPECT_EQ(subtitleAt(cues, 650), s("two\nthree")); // at most two stacked
    EXPECT_EQ(subtitleAt(cues, 1000), s("two"));
    EXPECT_TRUE(subtitleAt(cues, 1500).isEmpty());
}

TEST(Subtitles, DrawnAtTheBottom)
{
    QImage img(320, 180, QImage::Format_ARGB32);
    img.fill(QColor(30, 90, 160));
    const QImage before = img;
    {
        QPainter p(&img);
        drawSubtitle(p, img.rect(), s("Where is my kite?"));
    }
    int top = 0, bottom = 0, white = 0;
    for (int y = 0; y < img.height(); ++y) {
        for (int x = 0; x < img.width(); ++x) {
            if (img.pixel(x, y) == before.pixel(x, y))
                continue;
            (y < img.height() / 2 ? top : bottom)++;
            white += QColor(img.pixel(x, y)).lightness() > 230 ? 1 : 0;
        }
    }
    EXPECT_EQ(top, 0);
    EXPECT_GT(bottom, 300);
    EXPECT_GT(white, 50);
}

TEST(Subtitles, ExportWritesSrtAndBurnsIn)
{
    auto dir = test::makeTempDir();

    // WAV: the .srt goes next to it.
    ExportSettings wav;
    wav.format = ExportFormat::Wav;
    wav.outputPath = QDir(dir->path()).filePath(s("film.wav"));
    wav.subtitleFile = true;
    ExportResult r = runExport(filmWithLines(), wav);
    ASSERT_TRUE(r.status.ok()) << str(r.status.error());
    const QString srt = QDir(dir->path()).filePath(s("film.srt"));
    EXPECT_EQ(QDir::cleanPath(r.subtitlePath), QDir::cleanPath(srt));
    EXPECT_EQ(readText(srt), s("1\r\n00:00:02,000 --> 00:00:03,000\r\nWhere is my kite?\r\n\r\n"
                               "2\r\n00:00:03,000 --> 00:00:04,000\r\nUp in the tree!\r\n\r\n"));

    // No lines with words: no file.
    ExportInput silent = filmWithLines();
    silent.scenes[1].audio.tracks.clear();
    wav.outputPath = QDir(dir->path()).filePath(s("silent.wav"));
    r = runExport(silent, wav);
    ASSERT_TRUE(r.status.ok());
    EXPECT_TRUE(r.subtitlePath.isEmpty());
    EXPECT_FALSE(QFileInfo::exists(QDir(dir->path()).filePath(s("silent.srt"))));

    // PNG frames with the subtitles drawn in, and the .srt in the folder.
    ExportSettings png;
    png.format = ExportFormat::PngSequence;
    png.size = QSize(320, 180);
    png.fps = 4;
    png.outputPath = QDir(dir->path()).filePath(s("frames"));
    png.subtitleFile = true;
    png.burnSubtitles = true;
    r = runExport(filmWithLines(), png);
    ASSERT_TRUE(r.status.ok()) << str(r.status.error());
    EXPECT_TRUE(QFileInfo::exists(QDir(png.outputPath).filePath(s("frames.srt"))));
    const QStringList files = QDir(png.outputPath).entryList({s("*.png")}, QDir::Files, QDir::Name);
    ASSERT_EQ(files.size(), 16);
    auto changed = [&](int frame) {
        const QImage img(QDir(png.outputPath).filePath(files.at(frame)));
        int n = 0;
        for (int y = img.height() / 2; y < img.height(); ++y) {
            for (int x = 0; x < img.width(); ++x)
                n += QColor(img.pixel(x, y)) != QColor(30, 90, 160) ? 1 : 0;
        }
        return n;
    };
    EXPECT_EQ(changed(2), 0);   // 0.5 s: scene A, no words
    EXPECT_GT(changed(10), 300); // 2.5 s: "Where is my kite?"
}

// --------------------------------------------------------------------------
// Speech recognition
// --------------------------------------------------------------------------

TEST(Recognizer, MonoAt16kHz)
{
    audio::AudioBuffer b;
    b.samples.resize(size_t(audio::kSampleRate) * audio::kChannels); // 1 s
    for (qint64 i = 0; i < audio::kSampleRate; ++i) {
        b.samples[size_t(i) * 2] = i < audio::kSampleRate / 2 ? 0.2f : 0.6f;
        b.samples[size_t(i) * 2 + 1] = i < audio::kSampleRate / 2 ? 0.4f : 0.6f;
    }
    const std::vector<float> all = speech::toMono16k(b);
    ASSERT_EQ(all.size(), 16000u);
    EXPECT_NEAR(all.front(), 0.3f, 1e-6);
    EXPECT_NEAR(all.back(), 0.6f, 1e-6);
    const std::vector<float> part = speech::toMono16k(b, 250, 500);
    ASSERT_EQ(part.size(), 8000u);
    EXPECT_NEAR(part.front(), 0.3f, 1e-6);
    EXPECT_NEAR(part.back(), 0.6f, 1e-6);
    EXPECT_TRUE(speech::toMono16k(b, 5000, 100).empty());
}

TEST(Recognizer, ModelsAreFoundAndChecked)
{
    auto dir = test::makeTempDir();
    const QDir root(dir->path());
    writeFakeModel(root.filePath(s("ggml-tiny.bin")));
    writeFakeModel(root.filePath(s("sinhala/model.bin")), 10LL * 1024 * 1024);
    // Not offered: whisper.dll would stop the program on these.
    writeBytes(root.filePath(s("notes.bin")), QByteArray("hello") + QByteArray(1000, 'x'));
    writeBytes(root.filePath(s("gguf.bin")), QByteArray("GGUF") + QByteArray(9 * 1024 * 1024, 'x'));
    writeBytes(root.filePath(s("garbage.bin")), QByteArray("lmgg") + QByteArray(9 * 1024 * 1024, 'x'));
    writeFakeModel(root.filePath(s("small.bin")), 4096);
    writeFakeModel(root.filePath(s("badtype.bin")), 9LL * 1024 * 1024, [](auto& v) { v[10] = 5; });
    writeFakeModel(root.filePath(s("badmels.bin")), 9LL * 1024 * 1024, [](auto& v) { v[9] = v[11] = 64; });
    writeFakeModel(root.filePath(s("badheads.bin")), 9LL * 1024 * 1024, [](auto& v) { v[3] = 7; });
    writeBytes(root.filePath(s("sinhala/model.json")),
               R"json({"name": "Sinhala small", "language": "si", "licence": "Apache-2.0"})json");
    writeBytes(root.filePath(s("empty/readme.txt")), "nothing");

    speech::WhisperRecognizer w(root.path(), root.filePath(s("no-runtime")));
    w.refresh();
    const QList<speech::RecognitionModel> models = w.models();
    ASSERT_EQ(models.size(), 2);
    const auto* tiny = &models[0];
    const auto* sinhala = &models[1];
    if (tiny->name != s("ggml-tiny"))
        std::swap(tiny, sinhala);
    EXPECT_EQ(tiny->name, s("ggml-tiny"));
    EXPECT_TRUE(tiny->id.startsWith(s("whisper:")));
    EXPECT_TRUE(tiny->language.isEmpty());
    EXPECT_EQ(tiny->sizeBytes, 9LL * 1024 * 1024);
    EXPECT_FALSE(tiny->licence.isEmpty());
    EXPECT_GT(tiny->memoryBytes, tiny->sizeBytes);
    EXPECT_EQ(sinhala->name, s("Sinhala small"));
    EXPECT_EQ(sinhala->language, s("si"));
    EXPECT_EQ(sinhala->licence, s("Apache-2.0"));

    // Without whisper.dll it says so. An unknown model fails cleanly.
    if (w.runtimeFile().isEmpty())
        EXPECT_TRUE(w.unavailableReason().contains(s("whisper")));
    EXPECT_FALSE(w.transcribe(s("whisper:missing"), std::vector<float>(16000, 0.0f), {}, nullptr).ok());

    speech::WhisperRecognizer none(root.filePath(s("empty")), {});
    none.refresh();
    EXPECT_TRUE(none.models().isEmpty());
    EXPECT_FALSE(none.unavailableReason().isEmpty());
}

TEST(Recognizer, WhisperHearsAWindowsVoice)
{
    // Optional: set CF_TEST_RECOGNITION_MODELS to a folder of whisper models
    // (the smallest one is used). whisper.dll comes from bin/whisper.
    const QString root = qEnvironmentVariable("CF_TEST_RECOGNITION_MODELS");
    if (root.isEmpty())
        GTEST_SKIP() << "CF_TEST_RECOGNITION_MODELS is not set";
    speech::WhisperRecognizer w(root, {});
    w.refresh();
    if (!w.unavailableReason().isEmpty())
        GTEST_SKIP() << str(w.unavailableReason());
    QList<speech::RecognitionModel> models = w.models();
    std::sort(models.begin(), models.end(), [](const auto& a, const auto& b) { return a.sizeBytes < b.sizeBytes; });

    speech::SpeechRegistry voices;
    voices.addEngine(std::make_unique<speech::WindowsVoices>());
    QString english;
    for (const speech::Voice& v : voices.voices()) {
        if (english.isEmpty() && v.language.startsWith(s("en")))
            english = v.id;
    }
    if (english.isEmpty())
        GTEST_SKIP() << "No English Windows voice";
    auto spoken = voices.speak(english, s("Where is my kite? It flew over the big green tree."));
    ASSERT_TRUE(spoken.ok()) << str(spoken.error());
    const audio::AudioBuffer sound = speech::toAudioBuffer(spoken.value());

    QElapsedTimer timer;
    timer.start();
    auto t = w.transcribe(models.first().id, speech::toMono16k(sound), s("en"), nullptr);
    ASSERT_TRUE(t.ok()) << str(t.error());
    std::cout << "    " << str(models.first().name) << ": \"" << str(t.value().text()) << "\" in " << timer.elapsed()
              << " ms\n";
    const QString text = t.value().text().toLower();
    EXPECT_TRUE(text.contains(s("kite"))) << str(text);
    EXPECT_TRUE(text.contains(s("tree"))) << str(text);
    ASSERT_FALSE(t.value().segments.isEmpty());
    EXPECT_LE(t.value().segments.last().endMs, qint64(spoken.value().seconds() * 1000) + 1500);

    // Stopping right away gives an error, not a crash.
    std::atomic_bool cancel{true};
    EXPECT_FALSE(w.transcribe(models.first().id, speech::toMono16k(sound), s("en"), &cancel).ok());
    w.unload();
}
