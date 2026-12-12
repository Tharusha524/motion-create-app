#include "core/audio/AudioBuffer.h"
#include "core/audio/AudioMixer.h"
#include "core/audio/SceneAudio.h"
#include "core/render/ExportJob.h"
#include "core/render/Ffmpeg.h"
#include "core/scene/Scene.h"
#include "support/TestSupport.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QTest>

#include <gtest/gtest.h>

#include <cmath>
#include <numbers>
#include <QProcess>

using namespace cf;
using namespace cf::audio;
using namespace cf::render;

namespace {

/// A sine tone (both channels) of the given length and amplitude.
AudioBuffer tone(qint64 ms, double hz = 440, double amplitude = 0.5)
{
    AudioBuffer b;
    const qint64 frames = ms * kSampleRate / 1000;
    b.samples.resize(size_t(frames) * kChannels);
    for (qint64 i = 0; i < frames; ++i) {
        const float v = float(amplitude * std::sin(2 * std::numbers::pi * hz * double(i) / kSampleRate));
        b.samples[size_t(i) * 2] = v;
        b.samples[size_t(i) * 2 + 1] = v;
    }
    return b;
}

/// Constant value (DC) buffer: makes gains easy to check.
AudioBufferPtr constant(qint64 ms, float value)
{
    auto b = std::make_shared<AudioBuffer>();
    b->samples.assign(size_t(ms * kSampleRate / 1000) * kChannels, value);
    return b;
}

float peakOf(const float* s, qint64 frames)
{
    float p = 0;
    for (qint64 i = 0; i < frames * kChannels; ++i)
        p = std::max(p, std::abs(s[i]));
    return p;
}

QString ffmpegForTests() { return ffmpeg::find(); }

/// Everything FFmpeg prints about a file (its streams).
QString describe(const QString& ff, const QString& file)
{
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(ff, {QStringLiteral("-hide_banner"), QStringLiteral("-i"), file, QStringLiteral("-f"),
                 QStringLiteral("null"), QStringLiteral("-")});
    p.waitForFinished(60000);
    return QString::fromUtf8(p.readAll());
}

scene::Scene coloredScene(const QString& name, const QColor& color, int frames)
{
    scene::Scene s = scene::makeScene(name, QSizeF(1280, 720));
    s.background = color;
    s.animation.durationFrames = frames;
    return s;
}

} // namespace

// --------------------------------------------------------------------------
// Model
// --------------------------------------------------------------------------

TEST(SceneAudioModel, JsonRoundTripAndValidation)
{
    SceneAudio a;
    AudioTrack music = makeTrack(QStringLiteral("Music"));
    music.volume = 0.8;
    AudioClip c = makeClip(QStringLiteral("asset-1"), QStringLiteral("Song"), 12000, 24);
    c.inMs = 500;
    c.lengthMs = 8000;
    c.volume = 1.5;
    c.fadeInMs = 1000;
    c.fadeOutMs = 2000;
    music.clips << c;
    AudioTrack voice = makeTrack(QStringLiteral("Voice"));
    voice.muted = true;
    voice.clips << makeClip(QStringLiteral("asset-2"), QStringLiteral("Hello"), 1500, 0);
    a.tracks << music << voice;

    auto back = SceneAudio::fromJson(a.toJson());
    ASSERT_TRUE(back.ok()) << back.error().toStdString();
    EXPECT_EQ(back.value(), a);
    EXPECT_EQ(a.clipCount(), 2);
    EXPECT_TRUE(a.usesAsset(QStringLiteral("asset-2")));
    EXPECT_EQ(c.endFrame(24), 24 + 192);
    EXPECT_EQ(a.endFrame(24), 216);

    SceneAudio bad = a;
    bad.tracks[0].clips[0].fadeOutMs = 9000;
    EXPECT_FALSE(validateSceneAudio(bad).ok());
    bad = a;
    bad.tracks[1].clips[0].id = bad.tracks[0].clips[0].id;
    EXPECT_FALSE(validateSceneAudio(bad).ok());
    bad = a;
    bad.tracks[0].volume = 3;
    EXPECT_FALSE(validateSceneAudio(bad).ok());
    bad = a;
    bad.tracks[0].clips[0].lengthMs = 0;
    EXPECT_FALSE(validateSceneAudio(bad).ok());
}

TEST(SceneAudioModel, EditingACopyLeavesTheOriginalAlone)
{
    // Regression: the editable clip() lookup once wrote through Qt's shared
    // list data, so an "after" copy also changed the library's scene and the
    // edit skipped the undo stack.
    SceneAudio original;
    AudioTrack t = makeTrack(QStringLiteral("Voice"));
    t.clips << makeClip(QStringLiteral("a"), QStringLiteral("Hi"), 1000, 0);
    original.tracks << t;
    const QString id = t.clips.first().id;
    SceneAudio copy = original;
    int track = -1;
    AudioClip* c = copy.clip(id, &track);
    ASSERT_NE(c, nullptr);
    EXPECT_EQ(track, 0);
    c->startFrame = 50;
    EXPECT_EQ(original.clip(id)->startFrame, 0);
    EXPECT_EQ(copy.clip(id)->startFrame, 50);
    EXPECT_FALSE(original == copy);
}

TEST(SceneAudioModel, SavedInsideTheSceneAndOldFilesOpen)
{
    scene::Scene s = scene::makeScene(QStringLiteral("Talk"), QSizeF(1280, 720));
    AudioTrack t = makeTrack(QStringLiteral("Voice"));
    t.clips << makeClip(QStringLiteral("a"), QStringLiteral("Line 1"), 2000, 10);
    s.audio.tracks << t;
    auto back = scene::Scene::fromJsonBytes(s.toJsonBytes());
    ASSERT_TRUE(back.ok()) << back.error().toStdString();
    EXPECT_EQ(back.value().audio, s.audio);
    EXPECT_EQ(s.toJson().value(QStringLiteral("formatVersion")).toInt(), 4); // no 3D models (TD-033)

    // A scene without sound writes no "audio" field; format 2 and 3 files open.
    scene::Scene silent = scene::makeScene(QStringLiteral("Quiet"), QSizeF(1280, 720));
    QJsonObject json = silent.toJson();
    EXPECT_FALSE(json.contains(QStringLiteral("audio")));
    json[QStringLiteral("formatVersion")] = 2;
    EXPECT_TRUE(scene::Scene::fromJson(json).ok());
    QJsonObject withSound = s.toJson();
    withSound[QStringLiteral("formatVersion")] = 3;
    EXPECT_TRUE(scene::Scene::fromJson(withSound).ok());
    withSound[QStringLiteral("formatVersion")] = scene::kSceneFormatVersion + 1;
    EXPECT_FALSE(scene::Scene::fromJson(withSound).ok()) << "newer files are refused";
}

// --------------------------------------------------------------------------
// Files
// --------------------------------------------------------------------------

TEST(AudioFiles, WavWriteAndDecodeRoundTrip)
{
    auto dir = test::makeTempDir();
    const QString path = QDir(dir->path()).filePath(QStringLiteral("tone.wav"));
    const AudioBuffer original = tone(750);
    ASSERT_TRUE(writeWavFile(path, original).ok());
    EXPECT_FALSE(QFileInfo::exists(path + QStringLiteral(".part")));
    EXPECT_EQ(QFileInfo(path).size(), 44 + original.frameCount() * 4);

    auto decoded = decodeAudioFile(path);
    ASSERT_TRUE(decoded.ok()) << decoded.error().toStdString();
    ASSERT_EQ(decoded.value().frameCount(), original.frameCount());
    double maxError = 0;
    for (size_t i = 0; i < original.samples.size(); ++i)
        maxError = std::max(maxError, double(std::abs(decoded.value().samples[i] - original.samples[i])));
    EXPECT_LT(maxError, 1.0 / 16000); // 16-bit quantisation only
    EXPECT_EQ(decoded.value().durationMs(), 750);
}

TEST(AudioFiles, ResamplesOtherRatesAndRefusesBadFiles)
{
    auto dir = test::makeTempDir();
    // 22050 Hz mono WAV written by hand: decoded to 48 kHz stereo.
    {
        audio::WavWriter w(QDir(dir->path()).filePath(QStringLiteral("mono.wav")), 22050, 1);
        ASSERT_TRUE(w.open().ok());
        std::vector<float> s(22050, 0.25f); // 1 second
        ASSERT_TRUE(w.write(s.data(), qint64(s.size())).ok());
        ASSERT_TRUE(w.finish().ok());
    }
    auto decoded = decodeAudioFile(QDir(dir->path()).filePath(QStringLiteral("mono.wav")));
    ASSERT_TRUE(decoded.ok()) << decoded.error().toStdString();
    EXPECT_NEAR(double(decoded.value().frameCount()), 48000.0, 100.0);
    EXPECT_NEAR(decoded.value().samples[48000], 0.25, 0.01);
    EXPECT_NEAR(decoded.value().samples[48001], 0.25, 0.01);

    const QString junk = test::writeFile(dir->path(), QStringLiteral("junk.wav"), QByteArray(500, 'x'));
    EXPECT_FALSE(decodeAudioFile(junk).ok());
    EXPECT_FALSE(decodeAudioFile(QDir(dir->path()).filePath(QStringLiteral("missing.wav"))).ok());
    const QString ogg = test::writeFile(dir->path(), QStringLiteral("song.ogg"), QByteArray(500, 'x'));
    auto r = decodeAudioFile(ogg);
    ASSERT_FALSE(r.ok());
    EXPECT_TRUE(r.error().contains(QStringLiteral("FFmpeg"))) << r.error().toStdString();
}

TEST(AudioFiles, DecodesMp3AndOggThroughTheRightDecoder)
{
    const QString ff = ffmpegForTests();
    if (ff.isEmpty())
        GTEST_SKIP() << "ffmpeg.exe not found (set CF_FFMPEG_DIR when building)";
    auto dir = test::makeTempDir();
    const QString wav = QDir(dir->path()).filePath(QStringLiteral("tone.wav"));
    ASSERT_TRUE(writeWavFile(wav, tone(2000)).ok());
    for (const QString& ext : {QStringLiteral("mp3"), QStringLiteral("ogg"), QStringLiteral("flac")}) {
        const QString out = QDir(dir->path()).filePath(QStringLiteral("tone.") + ext);
        const QString codec = ext == QLatin1String("mp3")   ? QStringLiteral("libmp3lame")
                              : ext == QLatin1String("ogg") ? QStringLiteral("libvorbis")
                                                            : QStringLiteral("flac");
        auto made = ffmpeg::run(ff, {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"),
                                     QStringLiteral("-i"), wav, QStringLiteral("-c:a"), codec, out});
        if (!made.ok()) {
            ADD_FAILURE() << "could not make " << ext.toStdString() << ": " << made.error().toStdString();
            continue;
        }
        // MP3 and FLAC work without FFmpeg; OGG needs it.
        auto withoutFfmpeg = decodeAudioFile(out);
        EXPECT_EQ(withoutFfmpeg.ok(), ext != QLatin1String("ogg")) << ext.toStdString();
        auto decoded = decodeAudioFile(out, ff);
        ASSERT_TRUE(decoded.ok()) << ext.toStdString() << ": " << decoded.error().toStdString();
        EXPECT_NEAR(double(decoded.value().durationMs()), 2000.0, 80.0) << ext.toStdString();
        EXPECT_NEAR(peakOf(decoded.value().samples.data(), decoded.value().frameCount()), 0.5, 0.06)
            << ext.toStdString();
    }
}

TEST(AudioFiles, PeaksSummariseTheWave)
{
    AudioBuffer b = tone(1000, 100, 0.8);
    const auto peaks = computePeaks(b, 4800); // 10 per second
    ASSERT_EQ(peaks.size(), 20u);
    for (size_t i = 0; i < peaks.size(); i += 2) {
        EXPECT_NEAR(peaks[i], -0.8, 0.01);
        EXPECT_NEAR(peaks[i + 1], 0.8, 0.01);
    }
    EXPECT_TRUE(computePeaks(AudioBuffer{}, 100).empty());
}

// --------------------------------------------------------------------------
// Mixer
// --------------------------------------------------------------------------

TEST(AudioMixer, PlacesTrimsAndScalesClips)
{
    SceneAudio a;
    AudioTrack t = makeTrack(QStringLiteral("T"));
    AudioClip c = makeClip(QStringLiteral("dc"), QStringLiteral("DC"), 2000, 24); // starts at 1 s (24 fps)
    c.inMs = 500;
    c.lengthMs = 1000;
    c.volume = 0.5;
    t.clips << c;
    t.volume = 0.5;
    a.tracks << t;
    // Source: 0.2 for the first 500 ms, then 0.8 (so trimming is visible).
    auto src = std::make_shared<AudioBuffer>();
    src->samples.assign(size_t(2 * kSampleRate) * kChannels, 0.8f);
    std::fill(src->samples.begin(), src->samples.begin() + kSampleRate / 2 * kChannels, 0.2f);
    const BufferLookup lookup = [&](const QString& id) { return id == QLatin1String("dc") ? src : nullptr; };

    std::vector<float> out(size_t(3 * kSampleRate) * kChannels, 0.0f);
    mixScene(a, 24, lookup, 0, out.data(), 3 * kSampleRate);
    EXPECT_FLOAT_EQ(out[size_t(kSampleRate / 2) * 2], 0.0f);                   // before the clip
    EXPECT_NEAR(out[size_t(kSampleRate + 100) * 2], 0.8 * 0.5 * 0.5, 1e-6);    // trimmed part skipped
    EXPECT_NEAR(out[size_t(2 * kSampleRate - 100) * 2 + 1], 0.2, 1e-6);         // right channel too
    EXPECT_FLOAT_EQ(out[size_t(2 * kSampleRate + 100) * 2], 0.0f);             // after the clip

    // Mixing in pieces gives the same result as one call.
    std::vector<float> pieces(out.size(), 0.0f);
    for (qint64 s = 0; s < 3 * kSampleRate; s += 1000)
        mixScene(a, 24, lookup, s, pieces.data() + s * kChannels, std::min<qint64>(1000, 3 * kSampleRate - s));
    EXPECT_EQ(pieces, out);

    // Mute (clip or track) and missing sounds are silent.
    a.tracks[0].muted = true;
    std::vector<float> silent(out.size(), 0.0f);
    mixScene(a, 24, lookup, 0, silent.data(), 3 * kSampleRate);
    EXPECT_FLOAT_EQ(peakOf(silent.data(), 3 * kSampleRate), 0.0f);
    a.tracks[0].muted = false;
    mixScene(a, 24, [](const QString&) { return AudioBufferPtr(); }, 0, silent.data(), 3 * kSampleRate);
    EXPECT_FLOAT_EQ(peakOf(silent.data(), 3 * kSampleRate), 0.0f);
}

TEST(AudioMixer, FadesAndLimiting)
{
    SceneAudio a;
    AudioTrack t = makeTrack(QStringLiteral("T"));
    AudioClip c = makeClip(QStringLiteral("dc"), QStringLiteral("DC"), 1000, 0);
    c.fadeInMs = 200;
    c.fadeOutMs = 400;
    t.clips << c;
    a.tracks << t;
    auto src = constant(1000, 0.5f);
    const BufferLookup lookup = [&](const QString&) { return src; };
    std::vector<float> out(size_t(kSampleRate) * kChannels, 0.0f);
    mixScene(a, 24, lookup, 0, out.data(), kSampleRate);
    auto at = [&](int ms) { return out[size_t(ms * kSampleRate / 1000) * 2]; };
    EXPECT_NEAR(at(0), 0.0, 1e-6);
    EXPECT_NEAR(at(100), 0.25, 1e-3);  // halfway through the fade-in
    EXPECT_NEAR(at(400), 0.5, 1e-6);   // full volume
    EXPECT_NEAR(at(800), 0.25, 1e-3);  // halfway through the fade-out
    EXPECT_NEAR(clipGainAt(c, 100), 0.5, 1e-9);
    EXPECT_NEAR(clipGainAt(c, 900), 0.25, 1e-9);
    EXPECT_EQ(clipGainAt(c, 1000), 0.0);

    // Two loud clips: the limiter keeps the sum below 1 without changing quiet parts.
    std::vector<float> loud = {0.5f, -0.5f, 1.6f, -1.6f, 0.95f};
    limit(loud.data(), qint64(loud.size()));
    EXPECT_FLOAT_EQ(loud[0], 0.5f);
    EXPECT_FLOAT_EQ(loud[1], -0.5f);
    EXPECT_LT(loud[2], 1.0f);
    EXPECT_GT(loud[2], 0.95f);
    EXPECT_GT(loud[3], -1.0f);
    EXPECT_GT(loud[4], 0.9f);
    EXPECT_LT(loud[4], 0.95f);
}

// --------------------------------------------------------------------------
// Export
// --------------------------------------------------------------------------

TEST(Export, FilmTimingAcrossScenesAndFrameRates)
{
    QList<scene::Scene> scenes = {coloredScene(QStringLiteral("A"), Qt::red, 24),
                                  coloredScene(QStringLiteral("B"), Qt::blue, 48)};
    const FilmTiming t = filmTiming(scenes, 24);
    EXPECT_DOUBLE_EQ(t.totalSeconds, 3.0);
    EXPECT_EQ(t.frameCount(24), 72);
    EXPECT_EQ(t.frameCount(30), 90);
    EXPECT_EQ(t.sceneAt(0.5, scenes, 24), std::make_pair(0, 12.0));
    EXPECT_EQ(t.sceneAt(1.0, scenes, 24), std::make_pair(1, 0.0));
    EXPECT_EQ(t.sceneAt(2.5, scenes, 24), std::make_pair(1, 36.0));
    EXPECT_EQ(t.sceneAt(99, scenes, 24).first, 1); // clamped to the last frame
    EXPECT_EQ(t.sceneAt(99, scenes, 24).second, 47.0);

    ExportInput in;
    in.scenes = scenes;
    in.videoSize = QSizeF(1280, 720);
    // Frame 30 at 30 fps = 1.0 s = first frame of scene B.
    EXPECT_EQ(QColor(renderFilmFrame(in, t, 29, 30, QSize(64, 36)).pixel(32, 18)), QColor(Qt::red));
    EXPECT_EQ(QColor(renderFilmFrame(in, t, 30, 30, QSize(64, 36)).pixel(32, 18)), QColor(Qt::blue));
    // A square output keeps the 16:9 picture and adds black bars.
    const QImage square = renderFilmFrame(in, t, 0, 24, QSize(64, 64));
    EXPECT_EQ(QColor(square.pixel(32, 2)), QColor(Qt::black));
    EXPECT_EQ(QColor(square.pixel(32, 32)), QColor(Qt::red));
}

TEST(Export, SettingsValidationAndBitrate)
{
    ExportSettings s;
    s.outputPath = QStringLiteral("x.mp4");
    EXPECT_TRUE(validateExportSettings(s).ok());
    s.size = QSize(1281, 720);
    EXPECT_FALSE(validateExportSettings(s).ok()) << "odd width for MP4";
    s.format = ExportFormat::Gif;
    EXPECT_TRUE(validateExportSettings(s).ok());
    s.fps = 0;
    EXPECT_FALSE(validateExportSettings(s).ok());
    s.fps = 24;
    s.outputPath.clear();
    EXPECT_FALSE(validateExportSettings(s).ok());

    EXPECT_NEAR(double(videoBitrate({1920, 1080}, 24, 1)), 8.0e6, 0.1e6);
    EXPECT_LT(videoBitrate({1920, 1080}, 24, 0), videoBitrate({1920, 1080}, 24, 1));
    EXPECT_GT(videoBitrate({1920, 1080}, 24, 2), videoBitrate({1920, 1080}, 24, 1));
    EXPECT_EQ(exportFormatFromString(QStringLiteral("gif")), ExportFormat::Gif);
    EXPECT_FALSE(exportFormatFromString(QStringLiteral("avi")).has_value());
}

namespace {

ExportResult runJob(ExportInput input, ExportSettings settings, const QString& log, QList<ExportProgress>* seen = nullptr,
                    bool cancelEarly = false)
{
    ExportJob job(std::move(input), std::move(settings), log);
    ExportResult result;
    bool done = false;
    QObject::connect(&job, &ExportJob::finished, [&](const ExportResult& r) {
        result = r;
        done = true;
    });
    QObject::connect(&job, &ExportJob::progress, [&](const ExportProgress& p) {
        if (seen)
            *seen << p;
        if (cancelEarly && p.frame > 0)
            job.cancel();
    });
    job.start();
    QElapsedTimer clock;
    clock.start();
    while (!done && clock.elapsed() < 120000)
        QTest::qWait(20);
    EXPECT_TRUE(done) << "export did not finish";
    return result;
}

ExportInput twoSceneFilmWithSound()
{
    ExportInput in;
    in.title = QStringLiteral("Test film");
    in.videoSize = QSizeF(1280, 720);
    in.projectFps = 24;
    scene::Scene a = coloredScene(QStringLiteral("A"), QColor(220, 40, 40), 24);
    scene::Scene b = coloredScene(QStringLiteral("B"), QColor(40, 40, 220), 24);
    AudioTrack t = makeTrack(QStringLiteral("Music"));
    t.clips << makeClip(QStringLiteral("dc"), QStringLiteral("DC"), 500, 0);
    b.audio.tracks << t; // sound only in the second scene
    in.scenes = {a, b};
    in.sounds.insert(QStringLiteral("dc"), constant(500, 0.5f));
    in.ffmpegPath = ffmpegForTests();
    return in;
}

} // namespace

TEST(Export, WavOfTheWholeFilm)
{
    auto dir = test::makeTempDir();
    ExportSettings s;
    s.format = ExportFormat::Wav;
    s.outputPath = QDir(dir->path()).filePath(QStringLiteral("film.wav"));
    const QString log = QDir(dir->path()).filePath(QStringLiteral("logs/film.log"));
    ExportResult r = runJob(twoSceneFilmWithSound(), s, log);
    ASSERT_TRUE(r.status.ok()) << r.status.error().toStdString();

    auto decoded = decodeAudioFile(s.outputPath);
    ASSERT_TRUE(decoded.ok());
    EXPECT_EQ(decoded.value().frameCount(), 2 * kSampleRate);
    const auto& smp = decoded.value().samples;
    EXPECT_NEAR(smp[size_t(kSampleRate / 2) * 2], 0.0, 1e-4);               // scene A: silent
    EXPECT_NEAR(smp[size_t(kSampleRate + kSampleRate / 4) * 2], 0.5, 1e-3); // scene B: the clip
    EXPECT_NEAR(smp[size_t(kSampleRate * 2 - 100) * 2], 0.0, 1e-4);         // after the 0.5 s clip
    QFile f(log);
    ASSERT_TRUE(f.open(QIODevice::ReadOnly));
    EXPECT_TRUE(f.readAll().contains("Finished"));
}

TEST(Export, PngSequenceAndCancel)
{
    auto dir = test::makeTempDir();
    ExportSettings s;
    s.format = ExportFormat::PngSequence;
    s.size = QSize(160, 90);
    s.fps = 12;
    s.outputPath = QDir(dir->path()).filePath(QStringLiteral("frames"));
    QList<ExportProgress> seen;
    ExportResult r = runJob(twoSceneFilmWithSound(), s, {}, &seen);
    ASSERT_TRUE(r.status.ok()) << r.status.error().toStdString();
    const QStringList files = QDir(s.outputPath).entryList({QStringLiteral("*.png")}, QDir::Files, QDir::Name);
    ASSERT_EQ(files.size(), 24);
    EXPECT_EQ(files.first(), QStringLiteral("frames_00001.png"));
    EXPECT_EQ(QColor(QImage(QDir(s.outputPath).filePath(files.first())).pixel(80, 45)), QColor(220, 40, 40));
    EXPECT_EQ(QColor(QImage(QDir(s.outputPath).filePath(files.last())).pixel(80, 45)), QColor(40, 40, 220));
    ASSERT_FALSE(seen.isEmpty());
    EXPECT_EQ(seen.last().frame, 24);
    EXPECT_EQ(seen.last().totalFrames, 24);

    // A folder that already holds files is refused.
    EXPECT_FALSE(runJob(twoSceneFilmWithSound(), s, {}).status.ok());

    // Cancelling leaves no output and no temporary folder behind.
    ExportSettings big = s;
    big.size = QSize(1280, 720);
    big.fps = 60;
    big.outputPath = QDir(dir->path()).filePath(QStringLiteral("cancelled"));
    ExportInput longFilm = twoSceneFilmWithSound();
    longFilm.scenes[0].animation.durationFrames = 2400;
    ExportResult c = runJob(longFilm, big, {}, nullptr, true);
    EXPECT_FALSE(c.status.ok());
    EXPECT_TRUE(c.cancelled);
    EXPECT_FALSE(QFileInfo::exists(big.outputPath));
    EXPECT_FALSE(QFileInfo::exists(big.outputPath + QStringLiteral(".part")));
}

TEST(Export, Mp4WithSoundAndGifThroughFfmpeg)
{
    const QString ff = ffmpegForTests();
    if (ff.isEmpty())
        GTEST_SKIP() << "ffmpeg.exe not found (set CF_FFMPEG_DIR when building)";
    auto dir = test::makeTempDir();
    ExportSettings s;
    s.size = QSize(640, 360);
    s.outputPath = QDir(dir->path()).filePath(QStringLiteral("film.mp4"));
    QElapsedTimer clock;
    clock.start();
    ExportResult r = runJob(twoSceneFilmWithSound(), s, QDir(dir->path()).filePath(QStringLiteral("mp4.log")));
    ASSERT_TRUE(r.status.ok()) << r.status.error().toStdString();
    std::cout << "[ perf ] 48-frame 640x360 MP4 with sound: " << clock.elapsed() << " ms\n";
    EXPECT_FALSE(QFileInfo::exists(s.outputPath + QStringLiteral(".part")));
    EXPECT_FALSE(QFileInfo::exists(s.outputPath + QStringLiteral(".sound.wav")));

    // Check the file with FFmpeg itself: one H.264 stream, one AAC stream, 2 s.
    const QString info = describe(ff, s.outputPath);
    EXPECT_TRUE(info.contains(QStringLiteral("h264"))) << info.toStdString();
    EXPECT_TRUE(info.contains(QStringLiteral("aac"))) << info.toStdString();
    // Decode the middle of each half: red, then blue.
    for (const auto& [time, expected] : {std::pair{0.5, QColor(220, 40, 40)}, std::pair{1.5, QColor(40, 40, 220)}}) {
        const QString png = QDir(dir->path()).filePath(QStringLiteral("probe-%1.png").arg(time));
        ASSERT_TRUE(ffmpeg::run(ff, {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"),
                                     QStringLiteral("-ss"), QString::number(time), QStringLiteral("-i"), s.outputPath,
                                     QStringLiteral("-frames:v"), QStringLiteral("1"), png})
                        .ok());
        const QColor c = QImage(png).pixel(320, 180);
        EXPECT_NEAR(c.red(), expected.red(), 12) << time;
        EXPECT_NEAR(c.blue(), expected.blue(), 12) << time;
    }
    auto sound = decodeAudioFile(s.outputPath, ff);
    ASSERT_TRUE(sound.ok()) << sound.error().toStdString();
    EXPECT_NEAR(double(sound.value().durationMs()), 2000.0, 60.0);

    ExportSettings g = s;
    g.format = ExportFormat::Gif;
    g.size = QSize(160, 90);
    g.fps = 12;
    g.outputPath = QDir(dir->path()).filePath(QStringLiteral("film.gif"));
    ExportResult gr = runJob(twoSceneFilmWithSound(), g, {});
    ASSERT_TRUE(gr.status.ok()) << gr.status.error().toStdString();
    QFile gif(g.outputPath);
    ASSERT_TRUE(gif.open(QIODevice::ReadOnly));
    EXPECT_TRUE(gif.read(6).startsWith("GIF8"));
}

TEST(Export, MissingFfmpegIsAClearError)
{
    auto dir = test::makeTempDir();
    ExportInput in = twoSceneFilmWithSound();
    in.ffmpegPath.clear();
    ExportSettings s;
    s.outputPath = QDir(dir->path()).filePath(QStringLiteral("film.mp4"));
    ExportResult r = runJob(in, s, {});
    ASSERT_FALSE(r.status.ok());
    EXPECT_TRUE(r.status.error().contains(QStringLiteral("FFmpeg"))) << r.status.error().toStdString();
    EXPECT_FALSE(QFileInfo::exists(s.outputPath));
}

// --------------------------------------------------------------------------
// Cache, devices, film order
// --------------------------------------------------------------------------

#include "core/audio/AudioCache.h"
#include "core/audio/AudioDevice.h"
#include "core/project/ProjectManifest.h"

TEST(AudioCacheTest, DecodesInTheBackgroundWithPeaks)
{
    auto dir = test::makeTempDir();
    const QString wav = QDir(dir->path()).filePath(QStringLiteral("a.wav"));
    ASSERT_TRUE(writeWavFile(wav, tone(1000)).ok());
    AudioCache cache([&](const QString& id) { return id == QLatin1String("a") ? wav : QString(); });
    QSignalSpy loaded(&cache, &AudioCache::loaded);
    QSignalSpy failed(&cache, &AudioCache::failed);

    EXPECT_EQ(cache.buffer(QStringLiteral("a")), nullptr); // starts decoding
    EXPECT_TRUE(cache.isLoading(QStringLiteral("a")));
    ASSERT_TRUE(loaded.wait(10000));
    AudioBufferPtr b = cache.buffer(QStringLiteral("a"));
    ASSERT_NE(b, nullptr);
    EXPECT_EQ(b->durationMs(), 1000);
    ASSERT_NE(cache.peaks(QStringLiteral("a")), nullptr);
    EXPECT_EQ(cache.peaks(QStringLiteral("a"))->size(), 200u); // 100 per second, min+max
    EXPECT_EQ(cache.bytes(), qint64(b->samples.size() * sizeof(float)));

    EXPECT_EQ(cache.buffer(QStringLiteral("missing")), nullptr);
    EXPECT_EQ(failed.count(), 1);
    EXPECT_FALSE(cache.error(QStringLiteral("missing")).isEmpty());
    EXPECT_FALSE(cache.load(QStringLiteral("missing")).ok());

    cache.clear();
    EXPECT_EQ(cache.bytes(), 0);
    auto direct = cache.load(QStringLiteral("a")); // blocking path
    ASSERT_TRUE(direct.ok());
    EXPECT_EQ(direct.value()->durationMs(), 1000);
}

TEST(AudioCacheTest, DropsOldSoundsAboveTheLimit)
{
    auto dir = test::makeTempDir();
    QHash<QString, QString> files;
    for (const QString& id : {QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")}) {
        files[id] = QDir(dir->path()).filePath(id + QStringLiteral(".wav"));
        ASSERT_TRUE(writeWavFile(files[id], tone(1000)).ok()); // 384 KB as float
    }
    AudioCache cache([&](const QString& id) { return files.value(id); }, 900 * 1024);
    for (const QString& id : {QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")})
        ASSERT_TRUE(cache.load(id).ok());
    EXPECT_LE(cache.bytes(), 900 * 1024);
    EXPECT_EQ(cache.peaks(QStringLiteral("a")), nullptr) << "least recently used is dropped";
    EXPECT_NE(cache.peaks(QStringLiteral("b")), nullptr);
    EXPECT_NE(cache.peaks(QStringLiteral("c")), nullptr);
}

TEST(AudioDevices, NullDevicePlaysInRealTime)
{
    AudioPlayer player(AudioBackend::Null);
    SceneAudio a;
    AudioTrack t = makeTrack(QStringLiteral("T"));
    t.clips << makeClip(QStringLiteral("dc"), QStringLiteral("DC"), 1000, 0);
    a.tracks << t;
    ASSERT_TRUE(player.play(a, 24, 12, {{QStringLiteral("dc"), constant(1000, 0.3f)}}).ok());
    EXPECT_TRUE(player.isPlaying());
    QTest::qWait(300);
    const double elapsed = player.elapsedSeconds();
    EXPECT_GT(elapsed, 0.15);
    EXPECT_LT(elapsed, 1.0);
    player.stop();
    EXPECT_FALSE(player.isPlaying());
    const double after = player.elapsedSeconds();
    QTest::qWait(100);
    EXPECT_DOUBLE_EQ(player.elapsedSeconds(), after);
    // Playing again restarts the clock.
    ASSERT_TRUE(player.play(a, 24, 0, {}).ok());
    EXPECT_LT(player.elapsedSeconds(), 0.15);
}

TEST(AudioDevices, NullMicrophoneRecordsAWavFile)
{
    auto dir = test::makeTempDir();
    AudioRecorder rec(AudioBackend::Null);
    const QString path = QDir(dir->path()).filePath(QStringLiteral("take.wav"));
    ASSERT_TRUE(rec.start(path).ok());
    EXPECT_TRUE(rec.isRecording());
    QTest::qWait(500);
    EXPECT_GT(rec.recordedMs(), 200);
    auto done = rec.stop();
    ASSERT_TRUE(done.ok()) << done.error().toStdString();
    EXPECT_FALSE(rec.isRecording());
    auto decoded = decodeAudioFile(done.value());
    ASSERT_TRUE(decoded.ok());
    EXPECT_GT(decoded.value().durationMs(), 200);
    EXPECT_LT(decoded.value().durationMs(), 2000);

    // Cancel leaves nothing behind.
    const QString other = QDir(dir->path()).filePath(QStringLiteral("cancelled.wav"));
    ASSERT_TRUE(rec.start(other).ok());
    QTest::qWait(150);
    rec.cancel();
    EXPECT_FALSE(QFileInfo::exists(other));
    EXPECT_FALSE(QFileInfo::exists(other + QStringLiteral(".part")));
}

TEST(FilmOrderTest, ResolvesOrderNewScenesAndExclusions)
{
    FilmOrder f;
    const QStringList all = {QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")};
    EXPECT_EQ(f.resolve(all), all); // default: every scene in library order
    f.order = {QStringLiteral("c"), QStringLiteral("gone"), QStringLiteral("a")};
    f.excluded = {QStringLiteral("a")};
    EXPECT_EQ(f.arrange(all), (QStringList{QStringLiteral("c"), QStringLiteral("a"), QStringLiteral("b")}));
    EXPECT_EQ(f.resolve(all), (QStringList{QStringLiteral("c"), QStringLiteral("b")}));

    ProjectManifest m;
    m.id = QUuid::createUuid();
    m.name = QStringLiteral("Film");
    m.createdUtc = m.modifiedUtc = QDateTime::currentDateTimeUtc();
    m.film = f;
    auto back = ProjectManifest::fromJson(m.toJson());
    ASSERT_TRUE(back.ok()) << back.error().toStdString();
    EXPECT_EQ(back.value().film, f);
    m.film = {};
    EXPECT_FALSE(m.toJson().contains(QStringLiteral("film")));
}

#include "core/project/Project.h"
#include "core/scene/SceneLibrary.h"

#include <QUndoStack>

TEST(FilmOrderTest, ProjectFilmIsUndoableAndSaved)
{
    auto dir = test::makeTempDir();
    auto created = Project::create(dir->path(), QStringLiteral("Film"), {1280, 720, 24});
    ASSERT_TRUE(created.ok()) << created.error().toStdString();
    Project& p = *created.value();
    QStringList ids;
    for (const QString& name : {QStringLiteral("One"), QStringLiteral("Two"), QStringLiteral("Three")}) {
        auto id = p.scenes().add(scene::makeScene(name, QSizeF(1280, 720)));
        ASSERT_TRUE(id.ok());
        ids << id.value();
    }
    EXPECT_EQ(p.filmSceneIds().size(), 3);
    FilmOrder f;
    f.order = {ids[2], ids[0], ids[1]};
    f.excluded = {ids[1]};
    p.setFilm(f, QStringLiteral("Reorder film"));
    EXPECT_EQ(p.filmSceneIds(), (QStringList{ids[2], ids[0]}));
    // Changing other properties keeps the film.
    ProjectMetadata m = p.metadata();
    m.description = QStringLiteral("About a film");
    ASSERT_TRUE(p.setMetadata(m, QStringLiteral("Describe")).ok());
    EXPECT_EQ(p.manifest().film, f);
    p.undoStack()->undo();
    p.undoStack()->undo();
    EXPECT_TRUE(p.manifest().film.isEmpty());
    p.undoStack()->redo();
    ASSERT_TRUE(p.save().ok());
    const QString root = p.rootPath();
    created.value().reset();
    auto reopened = Project::open(root);
    ASSERT_TRUE(reopened.ok()) << reopened.error().toStdString();
    EXPECT_EQ(reopened.value()->filmSceneIds(), (QStringList{ids[2], ids[0]}));
}
