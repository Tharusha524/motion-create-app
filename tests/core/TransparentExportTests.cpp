// See-through video (TD-051): frames without a background, and the WebM,
// ProRes and PNG exports that keep it.
#include "core/audio/AudioBuffer.h"
#include "core/audio/SceneAudio.h"
#include "core/character/Character.h"
#include "core/render/ExportJob.h"
#include "core/render/Ffmpeg.h"
#include "core/scene/Scene.h"
#include "core/scene/SceneRenderer.h"
#include "support/TestSupport.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTest>

#include <gtest/gtest.h>

using namespace cf;
using namespace cf::render;

namespace {

constexpr QSize kSize(320, 180);

struct Stage {
    scene::Scene scene;
    character::Character mia = character::makeCharacter(QStringLiteral("Mia"));
    QString miaId, treeId, ballId, stoneId;

    Stage()
    {
        scene = scene::makeScene(QStringLiteral("Park"), QSizeF(kSize));
        scene.background = QColor(90, 180, 70);
        scene.animation.durationFrames = 12;
        scene::SceneObject tree = scene::makeShapeObject(scene::ShapeType::Ellipse, QStringLiteral("Tree"),
                                                         QRectF(0, 0, 60, 120), QColor(30, 120, 40));
        tree.position = QPointF(40, 60);
        scene::SceneObject girl = scene::makeCharacterObject(mia, QPointF(160, 170), kSize.height());
        scene::SceneObject ball = scene::makeShapeObject(scene::ShapeType::Ellipse, QStringLiteral("Ball"),
                                                         QRectF(-8, -8, 16, 16), QColor(240, 200, 30));
        ball.heldBy = scene::heldByText(girl.id);
        scene::SceneObject stone = scene::makeShapeObject(scene::ShapeType::Ellipse, QStringLiteral("Stone"),
                                                          QRectF(-8, -8, 16, 16), Qt::gray);
        stone.position = QPointF(280, 170);
        miaId = girl.id;
        treeId = tree.id;
        ballId = ball.id;
        stoneId = stone.id;
        scene.objects = {tree, girl, ball, stone};
    }
    scene::SceneContext context() const
    {
        scene::SceneContext ctx;
        ctx.videoSize = QSizeF(kSize);
        ctx.characters = [this](const QString& id) { return id == mia.id ? &mia : nullptr; };
        return ctx;
    }
    ExportInput input() const
    {
        ExportInput in;
        in.title = QStringLiteral("See-through");
        in.videoSize = QSizeF(kSize);
        in.projectFps = 24;
        in.scenes = {scene};
        in.characters.insert(mia.id, mia);
        in.ffmpegPath = ffmpeg::find();
        return in;
    }
};

/// A point well inside the character: the middle of the solid run down the
/// centre column of a see-through frame.
QPoint solidPoint(const QImage& frame)
{
    int first = -1, last = -1;
    for (int y = 0; y < frame.height(); ++y) {
        if (qAlpha(frame.pixel(frame.width() / 2, y)) == 255) {
            if (first < 0)
                first = y;
            last = y;
        }
    }
    return first < 0 ? QPoint(-1, -1) : QPoint(frame.width() / 2, (first + last) / 2);
}

ExportResult runJob(const ExportInput& in, const ExportSettings& s)
{
    ExportJob job(in, s, {});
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

/// The first frame of a video as RGBA, decoded by FFmpeg (decoder first:
/// FFmpeg's own VP9 decoder drops the alpha). Read as two PPM pictures —
/// the colour, and the alpha as grey — which the shipped FFmpeg can write.
QImage firstFrame(const QString& ff, const QString& file, const QString& decoder = {})
{
    auto dir = test::makeTempDir();
    auto decode = [&](const QString& out, const QString& filter) {
        QStringList args{QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y")};
        if (!decoder.isEmpty())
            args << QStringLiteral("-c:v") << decoder;
        args << QStringLiteral("-i") << file << QStringLiteral("-frames:v") << QStringLiteral("1");
        if (!filter.isEmpty())
            args << QStringLiteral("-vf") << filter;
        args << out;
        auto r = ffmpeg::run(ff, args);
        if (!r.ok())
            ADD_FAILURE() << r.error().toStdString();
        return QImage(out);
    };
    const QImage colour = decode(QDir(dir->path()).filePath(QStringLiteral("colour.ppm")), {});
    const QImage alpha =
        decode(QDir(dir->path()).filePath(QStringLiteral("alpha.ppm")), QStringLiteral("alphaextract,format=rgb24"));
    if (colour.size() != kSize || alpha.size() != kSize) {
        ADD_FAILURE() << "could not decode " << file.toStdString();
        return {};
    }
    QImage out(kSize, QImage::Format_ARGB32);
    for (int y = 0; y < kSize.height(); ++y) {
        for (int x = 0; x < kSize.width(); ++x) {
            const QRgb c = colour.pixel(x, y);
            out.setPixel(x, y, qRgba(qRed(c), qGreen(c), qBlue(c), qGray(alpha.pixel(x, y))));
        }
    }
    return out;
}

/// The first frame of a video without alpha.
QImage firstOpaqueFrame(const QString& ff, const QString& file)
{
    auto dir = test::makeTempDir();
    const QString out = QDir(dir->path()).filePath(QStringLiteral("frame.ppm"));
    auto r = ffmpeg::run(ff, {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-i"),
                              file, QStringLiteral("-frames:v"), QStringLiteral("1"), out});
    if (!r.ok())
        ADD_FAILURE() << r.error().toStdString();
    return QImage(out);
}

QString describe(const QString& ff, const QString& file)
{
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(ff, {QStringLiteral("-hide_banner"), QStringLiteral("-i"), file});
    p.waitForFinished(60000);
    return QString::fromUtf8(p.readAll());
}

} // namespace

TEST(Transparent, OnlyCharactersAndWhatTheyHold)
{
    const Stage st;
    const scene::Scene s = scene::withoutBackground(st.scene);
    EXPECT_EQ(s.background.alpha(), 0);
    QStringList ids;
    for (const scene::SceneObject& o : s.objects)
        ids << o.id;
    EXPECT_EQ(ids, (QStringList{st.miaId, st.ballId}));

    // A thing held only later in the scene stays too.
    scene::Scene later = st.scene;
    anim::Track& t = later.animation.ensureTrack(st.stoneId, anim::Property::HeldBy);
    anim::Keyframe k;
    k.frame = 6;
    k.text = scene::heldByText(st.miaId);
    k.interpolation = anim::Interpolation::Step;
    t.setKey(k);
    EXPECT_EQ(scene::withoutBackground(later).objects.size(), 3);
}

TEST(Transparent, FramesAreSeeThroughAndLit)
{
    Stage st;
    const scene::SceneContext ctx = st.context();
    const QImage normal = scene::renderCameraFrame(st.scene, ctx, kSize);
    EXPECT_EQ(qAlpha(normal.pixel(2, 2)), 255);
    const QImage clear = scene::renderCameraFrame(st.scene, ctx, kSize, true);
    EXPECT_EQ(qAlpha(clear.pixel(2, 2)), 0);
    EXPECT_EQ(qAlpha(clear.pixel(40, 60)), 0); // the tree is left out
    const QPoint at = solidPoint(clear);
    ASSERT_GE(at.y(), 0) << "the character is drawn";
    EXPECT_EQ(clear.pixel(at), normal.pixel(at)); // drawn the same

    // Night light: the character is darker, the empty parts stay clear.
    st.scene.lighting.brightness = 0.5;
    st.scene.lighting.tint = QColor(40, 60, 160);
    st.scene.lighting.tintAmount = 0.6;
    const QImage night = scene::renderCameraFrame(st.scene, ctx, kSize, true);
    EXPECT_EQ(qAlpha(night.pixel(2, 2)), 0);
    EXPECT_EQ(qAlpha(night.pixel(at)), 255);
    EXPECT_LT(qGray(night.pixel(at)), qGray(clear.pixel(at)));
}

TEST(Transparent, PngImagesKeepTheSeeThroughParts)
{
    const Stage st;
    auto dir = test::makeTempDir();
    ExportSettings s;
    s.format = ExportFormat::PngSequence;
    s.size = kSize;
    s.fps = 24;
    s.transparent = true;
    s.outputPath = QDir(dir->path()).filePath(QStringLiteral("frames"));
    const ExportResult r = runJob(st.input(), s);
    ASSERT_TRUE(r.status.ok()) << r.status.error().toStdString();
    const QStringList files = QDir(s.outputPath).entryList({QStringLiteral("*.png")}, QDir::Files, QDir::Name);
    ASSERT_EQ(files.size(), 12);
    const QImage frame(QDir(s.outputPath).filePath(files.first()));
    EXPECT_TRUE(frame.hasAlphaChannel());
    EXPECT_EQ(qAlpha(frame.pixel(2, 2)), 0);
    const QPoint at = solidPoint(frame.convertToFormat(QImage::Format_ARGB32));
    ASSERT_GE(at.y(), 0);

    // MP4 and GIF cannot be see-through.
    ExportSettings mp4 = s;
    mp4.format = ExportFormat::Mp4;
    EXPECT_FALSE(validateExportSettings(mp4).ok());
    EXPECT_TRUE(supportsTransparency(ExportFormat::WebM));
    EXPECT_TRUE(supportsTransparency(ExportFormat::ProRes));
    EXPECT_FALSE(supportsTransparency(ExportFormat::Gif));
}

TEST(Transparent, WebmAndProResThroughFfmpeg)
{
    const QString ff = ffmpeg::find();
    if (ff.isEmpty())
        GTEST_SKIP() << "ffmpeg.exe not found";
    const QStringList have = ffmpeg::encoders(ff);
    if (!have.contains(QStringLiteral("libvpx-vp9")) || !have.contains(QStringLiteral("prores_ks")))
        GTEST_SKIP() << "this FFmpeg has no VP9 or ProRes encoder";
    const Stage st;
    const QImage expected = scene::renderCameraFrame(st.scene, st.context(), kSize, true);
    const QPoint at = solidPoint(expected);
    ASSERT_GE(at.y(), 0);
    auto dir = test::makeTempDir();

    // WebM: see-through, VP9.
    ExportSettings w;
    w.format = ExportFormat::WebM;
    w.size = kSize;
    w.fps = 24;
    w.transparent = true;
    w.outputPath = QDir(dir->path()).filePath(QStringLiteral("clear.webm"));
    ExportResult r = runJob(st.input(), w);
    ASSERT_TRUE(r.status.ok()) << r.status.error().toStdString();
    EXPECT_TRUE(describe(ff, w.outputPath).contains(QStringLiteral("vp9")));
    QImage frame = firstFrame(ff, w.outputPath, QStringLiteral("libvpx-vp9"));
    ASSERT_FALSE(frame.isNull());
    EXPECT_LT(qAlpha(frame.pixel(2, 2)), 10);
    EXPECT_GT(qAlpha(frame.pixel(at)), 245);

    // ProRes 4444: see-through, near-exact colours.
    ExportSettings p = w;
    p.format = ExportFormat::ProRes;
    p.outputPath = QDir(dir->path()).filePath(QStringLiteral("clear.mov"));
    r = runJob(st.input(), p);
    ASSERT_TRUE(r.status.ok()) << r.status.error().toStdString();
    EXPECT_TRUE(describe(ff, p.outputPath).contains(QStringLiteral("prores"))) << describe(ff, p.outputPath).toStdString();
    frame = firstFrame(ff, p.outputPath);
    ASSERT_FALSE(frame.isNull());
    EXPECT_EQ(qAlpha(frame.pixel(2, 2)), 0);
    EXPECT_EQ(qAlpha(frame.pixel(at)), 255);
    const QColor want = QColor::fromRgba(expected.pixel(at)), got = frame.pixelColor(at);
    EXPECT_NEAR(got.red(), want.red(), 6);
    EXPECT_NEAR(got.green(), want.green(), 6);
    EXPECT_NEAR(got.blue(), want.blue(), 6);

    // An ordinary WebM: the background is there.
    ExportSettings o = w;
    o.transparent = false;
    o.outputPath = QDir(dir->path()).filePath(QStringLiteral("park.webm"));
    ExportInput withSound = st.input();
    audio::AudioTrack track = audio::makeTrack(QStringLiteral("Music"));
    track.clips << audio::makeClip(QStringLiteral("hum"), QStringLiteral("Hum"), 400, 0);
    withSound.scenes[0].audio.tracks << track;
    auto hum = std::make_shared<audio::AudioBuffer>();
    hum->samples.assign(size_t(audio::kSampleRate * 4 / 10) * audio::kChannels, 0.3f);
    withSound.sounds.insert(QStringLiteral("hum"), hum);
    r = runJob(withSound, o);
    ASSERT_TRUE(r.status.ok()) << r.status.error().toStdString();
    frame = firstOpaqueFrame(ff, o.outputPath);
    ASSERT_EQ(frame.size(), kSize);
    EXPECT_GT(frame.pixelColor(300, 20).green(), 140); // the green park
    EXPECT_TRUE(describe(ff, o.outputPath).contains(QStringLiteral("opus"))) << describe(ff, o.outputPath).toStdString();
}
