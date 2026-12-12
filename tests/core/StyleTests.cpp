// Style from a video (TD-036): studying a cartoon and using its style for
// the user's own story.

#include "core/render/Ffmpeg.h"
#include "core/scene/Scene.h"
#include "core/story/StoryBuilder.h"
#include "core/story/StoryParser.h"
#include "core/style/VideoStyle.h"
#include "support/TestSupport.h"

#include <QDir>
#include <QImage>
#include <QPainter>
#include <QProcess>
#include <QRandomGenerator>

#include <gtest/gtest.h>

#include <iostream>

using namespace cf;
using namespace cf::style;

namespace {

QString s(const char* text) { return QString::fromUtf8(text); }

const QColor kSkin(0xE0, 0xA4, 0x7A);
const QColor kHair(0x2A, 0x1A, 0x12);
const QColor kShirt(0xF0, 0xF0, 0xF2);
const QColor kTrousers(0x2B, 0x33, 0x46);
const QColor kNight(0x1B, 0x23, 0x38);
const QColor kEvening(0xC8, 0x76, 0x3A);
const QColor kDay(0x8E, 0xC9, 0xF0);

/// A vertical cartoon picture: a plain background and a character in the
/// middle (hair, face, white shirt, dark trousers).
QImage picture(const QColor& background)
{
    QImage img(160, 284, QImage::Format_RGB32);
    img.fill(background);
    QPainter p(&img);
    auto box = [&](double x0, double y0, double x1, double y1, const QColor& c) {
        p.fillRect(QRectF(x0 * 160, y0 * 284, (x1 - x0) * 160, (y1 - y0) * 284), c);
    };
    box(0.40, 0.18, 0.60, 0.25, kHair);
    box(0.42, 0.25, 0.58, 0.36, kSkin);
    box(0.38, 0.36, 0.62, 0.62, kShirt);
    box(0.40, 0.62, 0.60, 0.92, kTrousers);
    return img;
}

/// Three shots at 3 pictures a second: night (3 s), evening (2 s), day (1 s).
QList<QImage> threeShots()
{
    QList<QImage> frames;
    for (int i = 0; i < 9; ++i)
        frames << picture(kNight);
    for (int i = 0; i < 6; ++i)
        frames << picture(kEvening);
    for (int i = 0; i < 3; ++i)
        frames << picture(kDay);
    return frames;
}

double dist(const QColor& a, const QColor& b)
{
    return std::sqrt(std::pow(a.red() - b.red(), 2) + std::pow(a.green() - b.green(), 2) +
                     std::pow(a.blue() - b.blue(), 2));
}

bool hasColorNear(const QList<QColor>& list, const QColor& c, double within)
{
    return std::any_of(list.begin(), list.end(), [&](const QColor& x) { return dist(x, c) < within; });
}

VideoStyle sampleStyle() { return analyzeFrames(threeShots(), 3.0, QSize(720, 1280)); }

} // namespace

TEST(VideoStyle, ShotsLightAndCamera)
{
    const VideoStyle st = sampleStyle();
    ASSERT_EQ(st.shots.size(), 3);
    EXPECT_DOUBLE_EQ(st.seconds, 6.0);
    EXPECT_DOUBLE_EQ(st.shots.at(0).seconds, 3.0);
    EXPECT_DOUBLE_EQ(st.shots.at(1).start, 3.0);
    EXPECT_DOUBLE_EQ(st.shots.at(2).seconds, 1.0);
    EXPECT_EQ(st.shots.at(0).light, s("night"));
    EXPECT_EQ(st.shots.at(1).light, s("evening"));
    EXPECT_EQ(st.shots.at(2).light, s("day"));
    EXPECT_EQ(st.light, s("night")); // most of the time
    EXPECT_TRUE(st.stillCamera);     // nothing moves within a shot
    EXPECT_EQ(st.videoSize, QSize(720, 1280));
    EXPECT_DOUBLE_EQ(st.averageShotSeconds(), 2.0);
    EXPECT_EQ(st.pace(), s("normal"));
    EXPECT_FALSE(st.summary().isEmpty());
}

TEST(VideoStyle, ColoursOfTheCharacters)
{
    const VideoStyle st = sampleStyle();
    ASSERT_TRUE(st.skin.isValid());
    EXPECT_LT(dist(st.skin, kSkin), 12) << st.skin.name().toStdString();
    ASSERT_TRUE(st.hair.isValid());
    EXPECT_LT(dist(st.hair, kHair), 12) << st.hair.name().toStdString();
    // The clothes are worn in the middle; the backgrounds are not clothes.
    EXPECT_TRUE(hasColorNear(st.characterColors, kShirt, 12));
    EXPECT_TRUE(hasColorNear(st.characterColors, kTrousers, 12));
    EXPECT_FALSE(hasColorNear(st.characterColors, kEvening, 30));
    EXPECT_FALSE(hasColorNear(st.characterColors, kDay, 30));
    EXPECT_FALSE(hasColorNear(st.characterColors, kSkin, 12));
    // The palette has the backgrounds, most used first.
    ASSERT_FALSE(st.palette.isEmpty());
    EXPECT_LE(st.palette.size(), kMaxPaletteColors);
    EXPECT_LT(dist(st.palette.first(), kNight), 12);
    EXPECT_TRUE(hasColorNear(st.palette, kEvening, 12));
}

TEST(VideoStyle, PaceAndMoving)
{
    // Twelve one-picture shots: fast cuts.
    QList<QImage> frames;
    for (int i = 0; i < 12; ++i)
        frames << picture(i % 2 ? kDay : kEvening);
    VideoStyle fast = analyzeFrames(frames, 3.0);
    EXPECT_EQ(fast.shots.size(), 12);
    EXPECT_EQ(fast.pace(), s("fast"));
    EXPECT_LT(fast.paceFactor(), 1.0);
    EXPECT_EQ(fast.videoSize, QSize(160, 284)); // the pictures' own size when none is given

    // One long shot in which the camera pans: slow and moving.
    frames.clear();
    const QImage still = picture(kDay);
    for (int i = 0; i < 18; ++i) {
        QImage img(still.size(), still.format());
        QPainter p(&img);
        const int dx = (i * 24) % 160;
        p.drawImage(-dx, 0, still);
        p.drawImage(160 - dx, 0, still);
        frames << img;
    }
    VideoStyle slow = analyzeFrames(frames, 3.0);
    EXPECT_EQ(slow.shots.size(), 1);
    EXPECT_EQ(slow.pace(), s("slow"));
    EXPECT_GT(slow.paceFactor(), 1.0);
    EXPECT_FALSE(slow.stillCamera);

    EXPECT_TRUE(analyzeFrames({}, 3.0).isEmpty());
    EXPECT_TRUE(analyzeFrames({QImage()}, 3.0).isEmpty());
}

TEST(VideoStyle, SavedAndLoaded)
{
    const VideoStyle st = sampleStyle();
    EXPECT_EQ(VideoStyle::fromJson(st.toJson()).toJson(), st.toJson());

    // Bad values are left out or clamped.
    QJsonObject bad = st.toJson();
    bad[QStringLiteral("light")] = QStringLiteral("disco");
    bad[QStringLiteral("brightness")] = 7;
    bad[QStringLiteral("shots")] = QJsonArray{QJsonObject{{QStringLiteral("seconds"), -1}}, 5};
    bad[QStringLiteral("skin")] = QStringLiteral("not a colour");
    bad[QStringLiteral("palette")] = QJsonArray{QStringLiteral("#112233"), 5, QStringLiteral("x")};
    const VideoStyle loaded = VideoStyle::fromJson(bad);
    EXPECT_EQ(loaded.light, s("day"));
    EXPECT_DOUBLE_EQ(loaded.brightness, 1.0);
    EXPECT_TRUE(loaded.isEmpty()); // no usable shot
    EXPECT_FALSE(loaded.skin.isValid());
    EXPECT_EQ(loaded.palette, (QList<QColor>{QColor(0x11, 0x22, 0x33)}));
    EXPECT_TRUE(VideoStyle::fromJson({}).isEmpty());

    // The story keeps it; stories without one load as before.
    story::StoryDocument doc;
    doc.text = s("Mia waves.");
    doc.style = st;
    auto again = story::StoryDocument::fromJson(doc.toJson());
    ASSERT_TRUE(again.ok());
    EXPECT_EQ(again.value().style.toJson(), st.toJson());
    EXPECT_FALSE(again.value().unknownFields.contains(QStringLiteral("style")));
    story::StoryDocument plain;
    plain.text = s("Mia waves.");
    EXPECT_FALSE(plain.toJson().contains(QStringLiteral("style")));
    EXPECT_TRUE(story::StoryDocument::fromJson(plain.toJson()).value().style.isEmpty());
}

TEST(VideoStyle, NewCharactersWearTheStyle)
{
    const VideoStyle st = sampleStyle();
    for (const char* name : {"Mia", "Leo", "Ann"}) {
        const character::Character c = story::makeStoryCharacter(s(name), st);
        EXPECT_LT(dist(c.design.skin, kSkin), 40) << name;
        EXPECT_LT(dist(c.design.hairColor, kHair), 30) << name;
        EXPECT_TRUE(hasColorNear(st.characterColors, c.design.topColor, 1)) << name;
        EXPECT_NE(c.design.topColor, c.design.bottomColor) << name;
        // The same name always gets the same look.
        EXPECT_EQ(story::makeStoryCharacter(s(name), st).design, c.design);
    }
    // Without a style nothing changes.
    EXPECT_EQ(story::makeStoryCharacter(s("Mia"), {}).design, story::makeStoryCharacter(s("Mia")).design);
}

TEST(VideoStyle, ColoursMoveTowardTheStyle)
{
    VideoStyle muted = sampleStyle();
    muted.saturation = 0.1;
    muted.brightness = 0.25;
    const QColor red(0xE5, 0x3B, 0x3B);
    const QColor out = harmonize(red, muted);
    EXPECT_LT(out.hslSaturationF(), red.hslSaturationF());
    EXPECT_LT(out.lightnessF(), red.lightnessF());
    QColor seeThrough = red;
    seeThrough.setAlpha(100);
    EXPECT_EQ(harmonize(seeThrough, muted).alpha(), 100);
    EXPECT_EQ(harmonize(red, VideoStyle{}), red);
    EXPECT_FALSE(harmonize(QColor(), muted).isValid());

    // Hues move only toward a near palette hue: with a blue video an
    // orange table stays orange, a sky-blue sky moves a little.
    VideoStyle blue;
    blue.shots << Shot{};
    blue.palette = {QColor(0x4C, 0x5E, 0x6E)}; // blue-grey, hue 208°
    const QColor orange(0xC8, 0x80, 0x40);
    EXPECT_NEAR(harmonize(orange, blue).hslHue(), orange.hslHue(), 1);
    const QColor sky(0x40, 0xB0, 0xE0); // hue 198°
    const int moved = harmonize(sky, blue).hslHue();
    EXPECT_GT(moved, sky.hslHue());
    EXPECT_LE(moved, 208);
}

TEST(VideoStyle, ScenesAndPace)
{
    const VideoStyle st = sampleStyle();
    story::BuildContext ctx;
    ctx.videoSize = QSizeF(1280, 720);
    ctx.fps = 24;
    ctx.style = st;
    const auto parsed = story::parseStory(
        s("Scene 1: The park\nCharacters: Mia, Leo\nMia: Hello!\nLeo waves.\n\nScene 2: The park in the morning\nMia jumps.\n"));
    ASSERT_EQ(parsed.board.scenes.size(), 2);

    // Pace: a slow video lengthens action moments, not spoken lines.
    VideoStyle slow = st;
    slow.seconds = 30; // three shots of 10 s
    story::Storyboard board = parsed.board;
    applyPace(board, slow);
    EXPECT_DOUBLE_EQ(board.scenes[0].beats[0].seconds, parsed.board.scenes[0].beats[0].seconds); // dialogue
    EXPECT_GT(board.scenes[0].beats[1].seconds, parsed.board.scenes[0].beats[1].seconds);
    story::Storyboard same = parsed.board;
    applyPace(same, st); // normal pace
    EXPECT_EQ(same, parsed.board);

    auto plan = story::planBuild(parsed.board, ctx);
    ASSERT_TRUE(plan.ok()) << plan.error().toStdString();
    const scene::Scene& first = plan.value().newScenes.at(0);
    const scene::Scene& second = plan.value().newScenes.at(1);
    // No light in the story: the video's (night). "In the morning" stays.
    EXPECT_EQ(scene::matchingLightingPreset(scene::lightingPreset(s("night"))), s("night"));
    EXPECT_LT(first.lighting.brightness, scene::lightingPreset(s("day")).brightness);
    EXPECT_GT(second.lighting.brightness, first.lighting.brightness);
    // The video's camera is still: no camera moves.
    EXPECT_EQ(first.animation.track(anim::kCameraTarget, anim::Property::CameraZoom), nullptr);
    // New characters wear the style.
    for (const character::Character& c : plan.value().newCharacters)
        EXPECT_LT(dist(c.design.skin, kSkin), 40);
    // Colours of the background change; without a style they do not.
    story::BuildContext plainCtx = ctx;
    plainCtx.style = {};
    auto plain = story::planBuild(parsed.board, plainCtx);
    ASSERT_TRUE(plain.ok());
    const scene::Scene& plainFirst = plain.value().newScenes.at(0);
    ASSERT_EQ(plainFirst.objects.size(), first.objects.size());
    int changed = 0;
    for (int i = 0; i < first.objects.size(); ++i) {
        if (first.objects.at(i).kind == scene::SceneObjectKind::Shape &&
            first.objects.at(i).fill != plainFirst.objects.at(i).fill)
            ++changed;
    }
    EXPECT_GT(changed, 3);
    EXPECT_NE(plainFirst.animation.track(anim::kCameraTarget, anim::Property::CameraZoom), nullptr);
}

TEST(VideoStyle, ProjectSize)
{
    VideoStyle st;
    st.videoSize = QSize(720, 1280);
    EXPECT_EQ(projectSizeFor(st), QSize(720, 1280));
    st.videoSize = QSize(3840, 2160);
    EXPECT_EQ(projectSizeFor(st), QSize(1920, 1080));
    st.videoSize = QSize(201, 101);
    EXPECT_EQ(projectSizeFor(st), QSize(716, 360));
    st.videoSize = {};
    EXPECT_EQ(projectSizeFor(st), QSize(1920, 1080));
}

TEST(VideoStyle, StudiesAVideoFile)
{
    const QString ff = ffmpeg::find();
    if (ff.isEmpty())
        GTEST_SKIP() << "FFmpeg is not installed";
    auto dir = test::makeTempDir();
    const QString file = QDir(dir->path()).filePath(QStringLiteral("two shots.mp4"));
    QProcess p;
    p.start(ff, {QStringLiteral("-hide_banner"), QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-f"),
                 QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("color=c=0x1B2338:s=320x568:d=2:r=24"),
                 QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                 QStringLiteral("color=c=0xC8763A:s=320x568:d=2:r=24"), QStringLiteral("-filter_complex"),
                 QStringLiteral("[0:v][1:v]concat=n=2:v=1[v]"), QStringLiteral("-map"), QStringLiteral("[v]"),
                 QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"), file});
    ASSERT_TRUE(p.waitForFinished(60000));
    ASSERT_EQ(p.exitCode(), 0) << p.readAllStandardError().toStdString();

    double seen = 0;
    auto st = analyzeVideo(file, ff, nullptr, [&](double seconds) { seen = seconds; });
    ASSERT_TRUE(st.ok()) << st.error().toStdString();
    EXPECT_EQ(st.value().source, s("two shots.mp4"));
    EXPECT_EQ(st.value().videoSize, QSize(320, 568));
    EXPECT_NEAR(st.value().seconds, 4.0, 0.5);
    EXPECT_NEAR(seen, st.value().seconds, 0.01);
    ASSERT_EQ(st.value().shots.size(), 2);
    EXPECT_EQ(st.value().shots.at(0).light, s("night"));
    EXPECT_EQ(st.value().shots.at(1).light, s("evening"));

    // Cancelling stops it; files that are not videos fail with a message.
    std::atomic_bool cancel{true};
    EXPECT_FALSE(analyzeVideo(file, ff, &cancel).ok());
    const QString text = test::writeFile(dir->path(), QStringLiteral("notes.txt"), "not a video");
    auto bad = analyzeVideo(text, ff);
    ASSERT_FALSE(bad.ok());
    EXPECT_FALSE(bad.error().isEmpty());
    EXPECT_FALSE(analyzeVideo(QDir(dir->path()).filePath(QStringLiteral("missing.mp4")), ff).ok());
    EXPECT_FALSE(analyzeVideo(file, QString()).ok());
}

TEST(VideoStyle, RealCartoon)
{
    // Optional: set CF_TEST_STYLE_VIDEO to a cartoon video file.
    const QString file = qEnvironmentVariable("CF_TEST_STYLE_VIDEO");
    const QString ff = ffmpeg::find();
    if (file.isEmpty() || ff.isEmpty())
        GTEST_SKIP() << "CF_TEST_STYLE_VIDEO is not set or FFmpeg is missing";
    auto st = analyzeVideo(file, ff);
    ASSERT_TRUE(st.ok()) << st.error().toStdString();
    const VideoStyle& v = st.value();
    std::cout << "    " << v.summary().toStdString() << "\n    size " << v.videoSize.width() << "x"
              << v.videoSize.height() << ", " << v.seconds << " s, " << v.shots.size() << " shots\n";
    for (const Shot& shot : v.shots)
        std::cout << "    shot " << shot.start << " s +" << shot.seconds << " s: " << shot.light.toStdString()
                  << " brightness " << shot.brightness << " motion " << shot.motion << "\n";
    auto names = [](const QList<QColor>& l) {
        QStringList out;
        for (const QColor& c : l)
            out << c.name();
        return out.join(QLatin1Char(' ')).toStdString();
    };
    std::cout << "    palette " << names(v.palette) << "\n    clothes " << names(v.characterColors) << "\n    skin "
              << v.skin.name().toStdString() << " hair " << v.hair.name().toStdString() << "\n";
    EXPECT_FALSE(v.isEmpty());
}
