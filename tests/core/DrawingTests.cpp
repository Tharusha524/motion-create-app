// AI drawing (TD-037): a local image model draws scene backgrounds in the
// style taken from a video.

#include "core/draw/Drawing.h"
#include "core/scene/Scene.h"
#include "core/scene/SceneTemplates.h"
#include "core/story/Story.h"
#include "core/story/StoryBuilder.h"
#include "core/story/StoryParser.h"
#include "core/style/VideoStyle.h"
#include "support/TestSupport.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonDocument>
#include <QTest>

#include <gtest/gtest.h>

#include <iostream>
#include <optional>

using namespace cf;
using namespace cf::draw;

namespace {

QString s(const char* text) { return QString::fromUtf8(text); }
std::string str(const QString& text) { return text.toStdString(); }

void writeModel(const QString& path, const QByteArray& head = "GGUF", qint64 size = 51LL * 1024 * 1024)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    ASSERT_TRUE(f.open(QIODevice::WriteOnly));
    f.write(head);
    ASSERT_TRUE(f.resize(size));
}

void writeText(const QString& path, const QByteArray& text)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    ASSERT_TRUE(f.open(QIODevice::WriteOnly));
    f.write(text);
}

DrawingModel fakeModel()
{
    DrawingModel m;
    m.id = s("draw:fake.gguf");
    m.name = s("Fake");
    m.file = s("C:/models/fake.gguf");
    m.steps = 2;
    m.cfg = 1.0;
    return m;
}

struct JobRun {
    std::optional<Status> result;
    QList<std::pair<int, int>> steps;
};

JobRun runJob(DrawJob& job, int stopAfterMs = -1, qint64 limitMs = 30000)
{
    JobRun run;
    QObject::connect(&job, &DrawJob::progress, [&](int step, int steps) { run.steps << std::pair{step, steps}; });
    QObject::connect(&job, &DrawJob::finished, [&](const Status& st) { run.result = st; });
    job.start();
    QElapsedTimer clock;
    clock.start();
    while (!run.result && clock.elapsed() < limitMs) {
        QTest::qWait(10);
        if (stopAfterMs >= 0 && clock.elapsed() > stopAfterMs && job.isRunning())
            job.cancel();
    }
    EXPECT_TRUE(run.result.has_value()) << "the job did not finish in " << limitMs / 1000 << " s";
    return run;
}

style::VideoStyle mutedStyle()
{
    style::VideoStyle st;
    style::Shot shot;
    shot.seconds = 3;
    shot.light = s("indoor");
    st.shots << shot;
    st.seconds = 3;
    st.palette = {QColor(0xE1, 0xE9, 0xEB), QColor(0x25, 0x25, 0x29), QColor(0x4C, 0x5E, 0x6E)};
    st.brightness = 0.5;
    st.saturation = 0.08;
    st.light = s("indoor");
    return st;
}

} // namespace

TEST(Drawing, FindsModelsAndTheProgram)
{
    auto dir = test::makeTempDir();
    const QDir root(dir->path());
    // A turbo model in its own folder, a language model (left out), a
    // small file (left out) and a safetensors model with model.json.
    writeModel(root.filePath(s("sd-turbo/sd_turbo-q8_0.gguf")));
    writeModel(root.filePath(s("sd-turbo/taesd.safetensors")), "{}", 10 * 1024 * 1024); // a decoder, not a model
    writeModel(root.filePath(s("qwen/qwen.gguf")), QByteArray("GGUF") + "....general.architecture");
    writeModel(root.filePath(s("tiny/tiny.gguf")), "GGUF", 1024);
    writeModel(root.filePath(s("toon/toon.safetensors")), "{}");
    writeText(root.filePath(s("toon/model.json")),
              R"({"name":"Toon Painter","licence":"CreativeML OpenRAIL-M","steps":30,"cfg":6.5,"size":768,
                  "sampler":"euler_a"})");

    const QList<DrawingModel> models = findDrawingModels(root.path());
    ASSERT_EQ(models.size(), 2);
    const DrawingModel& turbo = models.at(0);
    EXPECT_EQ(turbo.id, s("draw:sd-turbo/sd_turbo-q8_0.gguf"));
    EXPECT_EQ(turbo.name, s("sd_turbo-q8_0"));
    EXPECT_EQ(turbo.steps, 2); // a turbo model needs few steps
    EXPECT_DOUBLE_EQ(turbo.cfg, 1.0);
    EXPECT_EQ(turbo.side, 512);
    EXPECT_TRUE(turbo.licence.contains(s("Not stated")));
    EXPECT_EQ(QFileInfo(turbo.decoder).fileName(), s("taesd.safetensors"));
    const DrawingModel& toon = models.at(1);
    EXPECT_EQ(toon.name, s("Toon Painter"));
    EXPECT_EQ(toon.licence, s("CreativeML OpenRAIL-M"));
    EXPECT_EQ(toon.steps, 30);
    EXPECT_DOUBLE_EQ(toon.cfg, 6.5);
    EXPECT_EQ(toon.side, 768);
    EXPECT_EQ(toon.sampler, s("euler_a"));
    EXPECT_TRUE(toon.decoder.isEmpty());
    EXPECT_TRUE(findDrawingModels(root.filePath(s("missing"))).isEmpty());
    EXPECT_TRUE(findDrawingModels({}).isEmpty());

    // The program: in the "engine" sub-folder (or another one).
    EXPECT_TRUE(findDrawingEngine(root.path()).isEmpty());
    QDir().mkpath(root.filePath(s("engine")));
    ASSERT_TRUE(QFile::copy(QStringLiteral(CF_FAKE_DRAW), root.filePath(s("engine/sd-cli.exe"))));
    EXPECT_EQ(QFileInfo(findDrawingEngine(root.path())).canonicalFilePath(),
              QFileInfo(root.filePath(s("engine/sd-cli.exe"))).canonicalFilePath());
    EXPECT_TRUE(findDrawingEngine({}).isEmpty());
}

TEST(Drawing, SizesArgumentsAndProgress)
{
    EXPECT_EQ(drawingSize(QSizeF(1920, 1080), 512), QSize(704, 384));
    EXPECT_EQ(drawingSize(QSizeF(1080, 1920), 512), QSize(384, 704));
    EXPECT_EQ(drawingSize(QSizeF(1000, 1000), 512), QSize(512, 512));
    EXPECT_EQ(drawingSize(QSizeF(4000, 100), 1024), QSize(1024, 256)); // kept within 256–1024
    EXPECT_EQ(drawingSize(QSizeF(), 512), QSize(704, 384));

    DrawingModel m = fakeModel();
    DrawRequest r;
    r.prompt = s("a park");
    r.negative = s("people");
    r.size = QSize(704, 384);
    r.seed = 42;
    QStringList args = engineArguments(m, r, s("C:/out/bg.png"));
    auto after = [&](const char* name) {
        const qsizetype i = args.indexOf(s(name));
        return i >= 0 && i + 1 < args.size() ? args.at(i + 1) : QString();
    };
    EXPECT_EQ(after("--prompt"), s("a park"));
    EXPECT_EQ(after("--width"), s("704"));
    EXPECT_EQ(after("--height"), s("384"));
    EXPECT_EQ(after("--steps"), s("2"));
    EXPECT_EQ(after("--cfg-scale"), s("1"));
    EXPECT_EQ(after("--seed"), s("42"));
    EXPECT_EQ(after("--output"), QDir::toNativeSeparators(s("C:/out/bg.png")));
    EXPECT_FALSE(args.contains(s("--negative-prompt"))); // not followed at cfg 1
    EXPECT_FALSE(args.contains(s("--sampling-method")));
    EXPECT_FALSE(args.contains(s("--taesd")));
    m.cfg = 7;
    m.sampler = s("euler_a");
    m.decoder = s("C:/models/taesd.safetensors");
    r.steps = 9;
    args = engineArguments(m, r, s("out.png"));
    EXPECT_EQ(after("--negative-prompt"), s("people"));
    EXPECT_EQ(after("--sampling-method"), s("euler_a"));
    EXPECT_EQ(after("--steps"), s("9")); // the request wins
    EXPECT_EQ(after("--taesd"), QDir::toNativeSeparators(s("C:/models/taesd.safetensors")));

    EXPECT_EQ(parseProgress(s("  |=========>      | 3/4 - 2.10s/it")), (std::pair{3, 4}));
    EXPECT_EQ(parseProgress(s("|==| 1/2 - 1.50it/s")), (std::pair{1, 2}));
    EXPECT_EQ(parseProgress(s("[INFO ] loading 1/2 files")), (std::pair{0, 0}));
    EXPECT_EQ(parseProgress(s("5/4 - 1.0s/it")), (std::pair{0, 0}));
}

TEST(Drawing, PlacesAndPrompts)
{
    EXPECT_EQ(story::placeForText(s("They work hard at the office.")), s("office"));
    EXPECT_EQ(story::placeForText(s("Mia walks down the streets.")), s("street"));
    EXPECT_EQ(story::placeForText(s("A ride in the taxi")), s("taxi"));
    EXPECT_EQ(story::placeForText(s("ඔවුන් කාර්යාලයේ වැඩ කරනවා.")), s("office"));
    EXPECT_EQ(story::placeForText(s("මියා පාසලට යනවා.")), s("school"));
    EXPECT_EQ(story::placeForText(s("Mia smiles.")), QString());

    EXPECT_EQ(colourName(QColor(Qt::white)), s("white"));
    EXPECT_EQ(colourName(QColor(0x10, 0x10, 0x12)), s("black"));
    EXPECT_EQ(colourName(QColor(0x30, 0x60, 0xE0)), s("blue"));
    EXPECT_EQ(colourName(QColor(0x10, 0x40, 0x10)), s("dark green"));
    EXPECT_EQ(colourName(QColor(0x8B, 0x5A, 0x2B)), s("brown"));

    const QSizeF video(1920, 1080);
    const DrawRequest office = backgroundRequest(s("office"), s("room"), s("evening"), mutedStyle(), video, 512);
    EXPECT_TRUE(office.prompt.startsWith(s("office interior"))) << str(office.prompt);
    EXPECT_TRUE(office.prompt.contains(s("2D cartoon")));
    EXPECT_TRUE(office.prompt.contains(s("sunset")));
    EXPECT_TRUE(office.prompt.contains(s("muted")));
    EXPECT_TRUE(office.prompt.contains(s("colour palette of white, dark grey, blue"))) << str(office.prompt);
    EXPECT_TRUE(office.negative.contains(s("people")));
    EXPECT_EQ(office.size, QSize(704, 384));
    // The same place draws the same picture; another place another one.
    EXPECT_EQ(backgroundRequest(s("office"), s("room"), s("evening"), mutedStyle(), video, 512).seed, office.seed);
    EXPECT_NE(backgroundRequest(s("street"), s("room"), s("evening"), mutedStyle(), video, 512).seed, office.seed);
    EXPECT_TRUE(backgroundRequest(s("street"), s("park"), {}, {}, video, 512)
                    .prompt.startsWith(s("street, wide outdoor view")));
    EXPECT_TRUE(backgroundRequest(s("bus"), s("blank"), {}, {}, video, 512).prompt.startsWith(s("inside a bus")));
    // No place word: from the scene template; no style: no colour words.
    const DrawRequest park = backgroundRequest({}, s("park"), s("day"), {}, video, 512);
    EXPECT_TRUE(park.prompt.startsWith(s("park with trees"))) << str(park.prompt);
    EXPECT_FALSE(park.prompt.contains(s("palette")));
}

TEST(Drawing, PicturesTakeTheStyleColours)
{
    QImage img(32, 16, QImage::Format_RGB32);
    img.fill(QColor(0xFF, 0x30, 0x30)); // strong red
    EXPECT_EQ(fitToStyle(img, {}), img);
    const QImage fitted = fitToStyle(img, mutedStyle());
    ASSERT_EQ(fitted.size(), img.size());
    EXPECT_LT(fitted.pixelColor(5, 5).hslSaturationF(), QColor(0xFF, 0x30, 0x30).hslSaturationF() - 0.2);
    EXPECT_TRUE(fitToStyle(QImage(), mutedStyle()).isNull());
}

TEST(Drawing, JobDrawsAPicture)
{
    auto dir = test::makeTempDir();
    const QString engine = QStringLiteral(CF_FAKE_DRAW);
    ASSERT_TRUE(QFileInfo(engine).isFile());
    DrawRequest r = backgroundRequest(s("office"), s("room"), {}, {}, QSizeF(1920, 1080), 512);
    const QString out = QDir(dir->path()).filePath(s("pictures/bg.png"));
    DrawJob job(engine, fakeModel(), r, out);
    JobRun run = runJob(job);
    ASSERT_TRUE(run.result && run.result->ok()) << str(run.result ? run.result->error() : QString());
    EXPECT_EQ(run.steps, (QList<std::pair<int, int>>{{1, 2}, {2, 2}}));
    const QImage picture(out);
    EXPECT_EQ(picture.size(), QSize(704 / 8, 384 / 8));
    EXPECT_TRUE(job.lastLines().contains(s("--steps")));
    EXPECT_FALSE(job.isRunning());
}

TEST(Drawing, JobReportsFailuresAndStops)
{
    auto dir = test::makeTempDir();
    const QString engine = QStringLiteral(CF_FAKE_DRAW);
    const QString out = QDir(dir->path()).filePath(s("bg.png"));
    auto request = [](const char* prompt) {
        DrawRequest r;
        r.prompt = s(prompt);
        return r;
    };
    {
        DrawJob job(engine, fakeModel(), request("FAIL"), out);
        JobRun run = runJob(job);
        ASSERT_TRUE(run.result);
        EXPECT_FALSE(run.result->ok());
        EXPECT_TRUE(run.result->error().contains(s("failed to load model"))) << str(run.result->error());
    }
    {
        DrawJob job(engine, fakeModel(), request("CRASH"), out);
        JobRun run = runJob(job);
        ASSERT_TRUE(run.result);
        EXPECT_TRUE(run.result->error().contains(s("stopped unexpectedly"))) << str(run.result->error());
    }
    {
        DrawJob job(engine, fakeModel(), request("NOPIC"), out);
        JobRun run = runJob(job);
        ASSERT_TRUE(run.result);
        EXPECT_TRUE(run.result->error().contains(s("made no picture"))) << str(run.result->error());
    }
    {
        DrawJob job(s("C:/no/such/sd-cli.exe"), fakeModel(), request("x"), out);
        JobRun run = runJob(job);
        ASSERT_TRUE(run.result);
        EXPECT_TRUE(run.result->error().contains(s("could not be started")));
    }
    {
        DrawJob job(engine, fakeModel(), request("SLOW"), out);
        JobRun run = runJob(job, 300);
        ASSERT_TRUE(run.result);
        EXPECT_EQ(run.result->error(), s("Stopped."));
        EXPECT_TRUE(job.wasCancelled());
        EXPECT_FALSE(QFileInfo::exists(out));
    }
}

TEST(Drawing, ScenesUseTheDrawnPicture)
{
    const auto parsed =
        story::parseStory(s("Scene 1: At the office\nCharacters: Mia, Leo\nMia: Hello!\nLeo waves.\n"));
    ASSERT_EQ(parsed.board.scenes.size(), 1);
    story::Storyboard board = parsed.board;
    board.scenes[0].picture = s("pic-1");

    story::BuildContext ctx;
    ctx.videoSize = QSizeF(1920, 1080);
    ctx.fps = 24;
    ctx.pictureSize = [](const QString& id) { return id == QLatin1String("pic-1") ? QSize(704, 384) : QSize(); };
    auto plan = story::planBuild(board, ctx);
    ASSERT_TRUE(plan.ok()) << str(plan.error());
    const scene::Scene& sc = plan.value().newScenes.at(0);
    ASSERT_GE(sc.objects.size(), 3);
    const scene::SceneObject& bg = sc.objects.first();
    EXPECT_EQ(bg.kind, scene::SceneObjectKind::Image);
    EXPECT_EQ(bg.refId, s("pic-1"));
    EXPECT_TRUE(bg.locked);
    const QRectF cam = scene::cameraRect(sc.camera, ctx.videoSize);
    const QRectF covered(bg.position - QPointF(bg.size.width() / 2, bg.size.height() / 2), bg.size);
    EXPECT_TRUE(covered.contains(cam)) << "the picture covers the frame";
    int shapes = 0, characters = 0;
    for (const scene::SceneObject& o : sc.objects) {
        shapes += o.kind == scene::SceneObjectKind::Shape ? 1 : 0;
        characters += o.kind == scene::SceneObjectKind::Character ? 1 : 0;
    }
    EXPECT_EQ(shapes, 0);
    EXPECT_EQ(characters, 2);
    EXPECT_EQ(sc.lighting, scene::makeSceneFromTemplate(s("room"), s("x"), ctx.videoSize).lighting);

    // A missing picture: the simple background, with a warning.
    board.scenes[0].picture = s("gone");
    auto missing = story::planBuild(board, ctx);
    ASSERT_TRUE(missing.ok());
    EXPECT_EQ(missing.value().newScenes.at(0).objects.first().kind, scene::SceneObjectKind::Shape);
    EXPECT_TRUE(missing.value().warnings.join(u'\n').contains(s("drawn background is missing")));

    // The picture is saved with the story.
    story::StoryDocument doc;
    doc.board = board;
    const auto loaded = story::StoryDocument::fromJson(doc.toJson());
    ASSERT_TRUE(loaded.ok());
    EXPECT_EQ(loaded.value().board.scenes.at(0).picture, s("gone"));
    EXPECT_EQ(loaded.value(), doc);
}

// Draws one real picture when CF_TEST_DRAW_DIR names a folder with the
// drawing program and a model (D:\CartoonForge\Drawing).
TEST(Drawing, RealModel)
{
    const QString dir = qEnvironmentVariable("CF_TEST_DRAW_DIR");
    if (dir.isEmpty())
        GTEST_SKIP() << "set CF_TEST_DRAW_DIR to a folder with sd-cli and a model";
    const QString engine = findDrawingEngine(dir);
    const QList<DrawingModel> models = findDrawingModels(dir);
    ASSERT_FALSE(engine.isEmpty());
    ASSERT_FALSE(models.isEmpty());
    auto tmp = test::makeTempDir();
    const DrawRequest r = backgroundRequest(s("office"), s("room"), s("day"), mutedStyle(), QSizeF(1920, 1080),
                                            models.first().side);
    const QString out = QDir(tmp->path()).filePath(s("office.png"));
    DrawJob job(engine, models.first(), r, out);
    QElapsedTimer clock;
    clock.start();
    JobRun run = runJob(job, -1, 15 * 60 * 1000);
    ASSERT_TRUE(run.result && run.result->ok())
        << str(run.result ? run.result->error() : QString()) << "\n"
        << str(job.lastLines().join(u'\n'));
    const QImage picture(out);
    EXPECT_EQ(picture.size(), r.size);
    std::cout << "drew " << r.size.width() << "x" << r.size.height() << " with " << str(models.first().name)
              << " in " << clock.elapsed() / 1000.0 << " s\nprompt: " << str(r.prompt) << "\n";
    if (const QString keep = qEnvironmentVariable("CF_TEST_DRAW_KEEP"); !keep.isEmpty()) {
        QFile::remove(keep);
        fitToStyle(picture, mutedStyle()).save(keep);
    }
}
