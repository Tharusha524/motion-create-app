// Scene effects (TD-047): weather, glow and blur, and transitions between
// scenes.

#include "core/render/ExportJob.h"
#include "core/scene/Effects.h"
#include "core/scene/SceneRenderer.h"
#include "core/story/StoryBuilder.h"
#include "core/story/StoryParser.h"

#include <QJsonDocument>
#include <QPainter>

#include <gtest/gtest.h>

using namespace cf;

namespace {

QString s(const char* text) { return QString::fromUtf8(text); }
std::string str(const QString& text) { return text.toStdString(); }

scene::Scene plainScene(const QColor& colour, int frames = 24)
{
    scene::Scene sc = scene::makeScene(s("Test"), QSizeF(1280, 720));
    sc.background = colour;
    sc.animation.durationFrames = frames;
    return sc;
}

int changedPixels(const QImage& a, const QImage& b)
{
    int n = 0;
    for (int y = 0; y < a.height(); ++y)
        for (int x = 0; x < a.width(); ++x)
            n += a.pixel(x, y) != b.pixel(x, y);
    return n;
}

QImage weatherPicture(scene::WeatherKind kind, double t)
{
    QImage img(320, 180, QImage::Format_ARGB32_Premultiplied);
    img.fill(QColor(40, 60, 90));
    QPainter p(&img);
    scene::paintWeather(p, {kind, 0.7, 0.3}, QRectF(0, 0, 320, 180), t);
    return img;
}

} // namespace

TEST(Effects, SavedWithTheScene)
{
    scene::Scene sc = plainScene(Qt::white);
    sc.weather = {scene::WeatherKind::Snow, 0.8, -0.5};
    sc.effects = {0.4, 0.2};
    sc.transitionIn = {scene::TransitionKind::WipeLeft, 1.5};
    auto back = scene::Scene::fromJson(QJsonDocument::fromJson(sc.toJsonBytes()).object());
    ASSERT_TRUE(back.ok()) << str(back.error());
    EXPECT_EQ(back.value().weather, sc.weather);
    EXPECT_EQ(back.value().effects, sc.effects);
    EXPECT_EQ(back.value().transitionIn, sc.transitionIn);
    EXPECT_TRUE(back.value().unknownFields.isEmpty());

    // A plain scene writes none of them; bad values are kept in range.
    const QJsonObject plain = plainScene(Qt::white).toJson();
    EXPECT_FALSE(plain.contains(s("weather")));
    EXPECT_FALSE(plain.contains(s("effects")));
    EXPECT_FALSE(plain.contains(s("transition")));
    const scene::Weather w = scene::weatherFromJson(
        QJsonObject{{s("kind"), s("hail")}, {s("amount"), 7.0}, {s("wind"), -9.0}});
    EXPECT_EQ(w.kind, scene::WeatherKind::None);
    EXPECT_EQ(w.amount, 1.0);
    EXPECT_EQ(w.wind, -1.0);
    EXPECT_EQ(scene::transitionFromJson(QJsonObject{{s("kind"), s("fade")}, {s("seconds"), 60}}).seconds,
              scene::kMaxTransitionSeconds);
    for (scene::WeatherKind k : scene::allWeatherKinds())
        EXPECT_EQ(scene::weatherFromString(scene::toString(k)), k);
    for (scene::TransitionKind k : scene::allTransitionKinds())
        EXPECT_EQ(scene::transitionFromString(scene::toString(k)), k);
}

TEST(Effects, WeatherIsDrawnAndMoves)
{
    QImage plain(320, 180, QImage::Format_ARGB32_Premultiplied);
    plain.fill(QColor(40, 60, 90));
    for (scene::WeatherKind k : scene::allWeatherKinds()) {
        const QImage a = weatherPicture(k, 1.0);
        if (k == scene::WeatherKind::None) {
            EXPECT_EQ(changedPixels(a, plain), 0);
            continue;
        }
        SCOPED_TRACE(str(scene::toString(k)));
        EXPECT_GT(changedPixels(a, plain), 200);                   // something is drawn
        EXPECT_EQ(a, weatherPicture(k, 1.0));                       // the same time, the same picture
        EXPECT_GT(changedPixels(a, weatherPicture(k, 1.5)), 50);    // and it moves
    }
}

TEST(Effects, GlowLightensAndBlurSoftens)
{
    QImage img(200, 100, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::black);
    QPainter(&img).fillRect(QRect(90, 40, 20, 20), Qt::white);
    QImage glow = img;
    scene::applyPictureEffects(glow, {0.8, 0.0});
    EXPECT_GT(qGray(glow.pixel(80, 50)), qGray(img.pixel(80, 50)) + 5); // light spreads
    EXPECT_EQ(qGray(glow.pixel(100, 50)), 255);                         // bright stays bright
    QImage blur = img;
    scene::applyPictureEffects(blur, {0.0, 0.8});
    EXPECT_LT(qGray(blur.pixel(100, 50)), 250);                         // the edge is soft
    EXPECT_GT(qGray(blur.pixel(87, 50)), 5);
    QImage none = img;
    scene::applyPictureEffects(none, {});
    EXPECT_EQ(none, img);
}

TEST(Effects, TransitionsMixTwoPictures)
{
    QImage red(64, 36, QImage::Format_ARGB32_Premultiplied), blue = red;
    red.fill(Qt::red);
    blue.fill(Qt::blue);
    using scene::TransitionKind;
    EXPECT_EQ(QColor(scene::blendTransition(red, blue, TransitionKind::Cut, 0.1).pixel(32, 18)), QColor(Qt::blue));
    // Fade: down to black in the middle.
    const QColor mid(scene::blendTransition(red, blue, TransitionKind::Fade, 0.5).pixel(32, 18));
    EXPECT_LT(mid.red() + mid.blue(), 20);
    EXPECT_GT(QColor(scene::blendTransition(red, blue, TransitionKind::Fade, 0.1).pixel(32, 18)).red(), 150);
    // Dissolve: half of each.
    const QColor half(scene::blendTransition(red, blue, TransitionKind::Dissolve, 0.5).pixel(32, 18));
    EXPECT_NEAR(half.red(), 128, 10);
    EXPECT_NEAR(half.blue(), 128, 10);
    // Wipe from the left: the left side is new, the right side old.
    const QImage wipe = scene::blendTransition(red, blue, TransitionKind::WipeRight, 0.5);
    EXPECT_EQ(QColor(wipe.pixel(4, 18)), QColor(Qt::blue));
    EXPECT_EQ(QColor(wipe.pixel(60, 18)), QColor(Qt::red));
    const QImage wipe2 = scene::blendTransition(red, blue, TransitionKind::WipeLeft, 0.5);
    EXPECT_EQ(QColor(wipe2.pixel(4, 18)), QColor(Qt::red));
    EXPECT_EQ(QColor(wipe2.pixel(60, 18)), QColor(Qt::blue));
}

TEST(Effects, FilmUsesTheTransition)
{
    QList<scene::Scene> scenes = {plainScene(Qt::red), plainScene(Qt::blue)};
    scenes[1].transitionIn = {scene::TransitionKind::Dissolve, 0.5};
    render::ExportInput in;
    in.scenes = scenes;
    in.videoSize = QSizeF(1280, 720);
    in.projectFps = 24;
    const render::FilmTiming t = render::filmTiming(scenes, 24);
    // Scene B starts at frame 24; a quarter second in, it is half there.
    const QColor at(render::renderFilmFrame(in, t, 30, 24, QSize(64, 36)).pixel(32, 18));
    EXPECT_NEAR(at.red(), 128, 12);
    EXPECT_NEAR(at.blue(), 128, 12);
    EXPECT_EQ(QColor(render::renderFilmFrame(in, t, 40, 24, QSize(64, 36)).pixel(32, 18)), QColor(Qt::blue));
    EXPECT_EQ(QColor(render::renderFilmFrame(in, t, 10, 24, QSize(64, 36)).pixel(32, 18)), QColor(Qt::red));
}

TEST(Effects, StoryWordsSetTheWeather)
{
    EXPECT_EQ(story::weatherForText(s("It is raining in the village.")), s("rain"));
    EXPECT_EQ(story::weatherForText(s("A snowy morning.")), s("snow"));
    EXPECT_EQ(story::weatherForText(s("The forest is misty.")), s("fog"));
    EXPECT_EQ(story::weatherForText(s("Falling leaves in the park.")), s("leaves"));
    EXPECT_EQ(story::weatherForText(s("Mia leaves the room.")), QString());
    EXPECT_EQ(story::weatherForText(s("Tom walks to school.")), QString());
    EXPECT_EQ(story::weatherForText(s("එළියේ වැස්ස වහිනවා.")), s("rain"));
    EXPECT_EQ(story::weatherForText(s("මීදුම තියෙනවා.")), s("fog"));

    story::ParseResult r = story::parseStory(s("It was raining. Tom walks home."));
    ASSERT_EQ(r.board.scenes.size(), 1);
    EXPECT_EQ(r.board.scenes.first().weather, s("rain"));
    story::BuildContext ctx;
    ctx.videoSize = QSizeF(1280, 720);
    ctx.fps = 24;
    auto plan = story::planBuild(r.board, ctx);
    ASSERT_TRUE(plan.ok()) << str(plan.error());
    const scene::Scene& built = plan.value().newScenes.first();
    EXPECT_EQ(built.weather.kind, scene::WeatherKind::Rain);
    EXPECT_EQ(built.transitionIn.kind, scene::TransitionKind::Fade);
}

// Optional: CF_TEST_EFFECTS_OUT=<folder> saves a picture of each weather
// over a story scene, to look at.
TEST(Effects, PicturesToLookAt)
{
    const QString out = qEnvironmentVariable("CF_TEST_EFFECTS_OUT");
    if (out.isEmpty())
        GTEST_SKIP() << "set CF_TEST_EFFECTS_OUT to a folder";
    story::ParseResult r = story::parseStory(s("Tom walks in the park."));
    story::BuildContext ctx;
    ctx.videoSize = QSizeF(1280, 720);
    ctx.fps = 24;
    auto plan = story::planBuild(r.board, ctx);
    ASSERT_TRUE(plan.ok());
    scene::Scene sc = plan.value().newScenes.first();
    scene::SceneContext sctx;
    sctx.videoSize = ctx.videoSize;
    sctx.time = 2.0;
    for (scene::WeatherKind k : scene::allWeatherKinds()) {
        sc.weather = {k, 0.6, 0.3};
        sc.effects = k == scene::WeatherKind::Sparkles ? scene::PictureEffects{0.6, 0} : scene::PictureEffects{};
        scene::renderCameraFrame(sc, sctx, QSize(640, 360)).save(out + s("/") + scene::toString(k) + s(".png"));
    }
}
