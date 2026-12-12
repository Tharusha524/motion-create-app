// The optional 3D module (Phase 8, TD-033): reading glTF models and drawing
// them as cartoon pictures.

#include "model3d/Model.h"
#include "model3d/ModelBuilder.h"
#include "model3d/ModelRenderer.h"
#include "support/TestSupport.h"

#include <QDir>
#include <QPainter>
#include <QJsonArray>
#include <QJsonDocument>
#include <QElapsedTimer>
#include <QRandomGenerator>

#include <iostream>

#include <gtest/gtest.h>

using namespace cf;
using namespace cf::model3d;

namespace {

Model loadSample(const QString& id)
{
    auto m = loadModel(sampleModelGlb(id));
    EXPECT_TRUE(m.ok()) << m.error().toStdString();
    return m.ok() ? m.value() : Model{};
}

/// Covered (non-transparent) area of a picture.
QRect coverage(const QImage& img, int minAlpha = 128)
{
    QRect r;
    for (int y = 0; y < img.height(); ++y) {
        for (int x = 0; x < img.width(); ++x) {
            if (qAlpha(img.pixel(x, y)) >= minAlpha)
                r = r.isNull() ? QRect(x, y, 1, 1) : r.united(QRect(x, y, 1, 1));
        }
    }
    return r;
}

int countPixels(const QImage& img, const std::function<bool(QRgb)>& match, const QRect& area = {})
{
    const QRect a = area.isNull() ? img.rect() : area.intersected(img.rect());
    int n = 0;
    for (int y = a.top(); y <= a.bottom(); ++y) {
        for (int x = a.left(); x <= a.right(); ++x) {
            if (match(img.pixel(x, y)))
                ++n;
        }
    }
    return n;
}

bool isEyeCyan(QRgb p) { return qAlpha(p) > 200 && qGreen(p) > 170 && qBlue(p) > 160 && qRed(p) < 120; }
bool isOutline(QRgb p) { return qAlpha(p) > 200 && qRed(p) < 50 && qGreen(p) < 50 && qBlue(p) < 60; }

/// A simple box model as glTF JSON + its binary buffer.
std::pair<QJsonObject, QByteArray> boxParts()
{
    ModelBuilder b;
    const int mat = b.addMaterial(QStringLiteral("Box"), Qt::white);
    b.addNode(QStringLiteral("Box"), b.addMesh(QStringLiteral("Box"), makeBox({1, 1, 1}), mat));
    QByteArray glb = b.glb();
    // Split the GLB back into its JSON and BIN parts.
    const quint32 jsonLen = *reinterpret_cast<const quint32*>(glb.constData() + 12);
    const QJsonObject json = QJsonDocument::fromJson(glb.mid(20, jsonLen)).object();
    const qsizetype binAt = 20 + jsonLen;
    const quint32 binLen = *reinterpret_cast<const quint32*>(glb.constData() + binAt);
    return {json, glb.mid(binAt + 8, binLen)};
}

} // namespace

TEST(Model3d, SampleModelsLoad)
{
    ASSERT_EQ(sampleModels().size(), 2);
    for (const SampleModel& s : sampleModels()) {
        const QByteArray glb = sampleModelGlb(s.id);
        ASSERT_TRUE(isGlb(glb)) << s.id.toStdString();
        auto m = loadModel(glb);
        ASSERT_TRUE(m.ok()) << m.error().toStdString();
        EXPECT_GT(m.value().triangleCount, 100);
        EXPECT_TRUE(m.value().warnings.isEmpty()) << m.value().warnings.join(QLatin1Char(' ')).toStdString();
    }
    const Model robot = loadSample(QStringLiteral("robot"));
    EXPECT_EQ(robot.clipNames(), (QStringList{QStringLiteral("Idle"), QStringLiteral("Wave"), QStringLiteral("Walk")}));
    EXPECT_EQ(robot.clipIndex(QStringLiteral("Wave")), 1);
    EXPECT_EQ(robot.clipIndex(QStringLiteral("Dance")), -1);
    EXPECT_NEAR(robot.clips[1].duration, 2.0, 1e-5);
    // Framed around its rest pose: feet at 0.02, antenna ball at 2.14.
    EXPECT_NEAR(robot.framing.center.y() - robot.framing.halfHeight, 0.0, 0.05);
    EXPECT_NEAR(robot.framing.halfHeight * 2, 2.12, 0.05);
    EXPECT_NEAR(robot.framing.radius, 0.62, 0.05); // hands
    EXPECT_GT(robot.aspectRatio(), 0.3);
    EXPECT_LT(robot.aspectRatio(), 1.0);
    EXPECT_GT(robot.approxBytes(), 10'000);
    EXPECT_TRUE(sampleModelGlb(QStringLiteral("nope")).isEmpty());

    // Picture sheet for a look by eye (CF_SCREENSHOT_DIR).
    const QString shots = qEnvironmentVariable("CF_SCREENSHOT_DIR");
    if (!shots.isEmpty()) {
        const Model rocket = loadSample(QStringLiteral("rocket"));
        QImage sheet(6 * 220, 2 * 340, QImage::Format_ARGB32_Premultiplied);
        sheet.fill(QColor(0xEE, 0xF3, 0xFA));
        QPainter p(&sheet);
        const double yaws[] = {0, 35, 90, 180};
        for (int i = 0; i < 4; ++i) {
            RenderOptions o;
            o.yaw = yaws[i];
            p.drawImage(i * 220, 0, renderModel(robot, o, QSize(220, 340)));
            p.drawImage(i * 220, 340, renderModel(rocket, o, QSize(220, 340)));
        }
        RenderOptions wave;
        wave.clip = 1;
        wave.seconds = 1.0;
        wave.yaw = 20;
        p.drawImage(4 * 220, 0, renderModel(robot, wave, QSize(220, 340)));
        wave.clip = 2;
        wave.seconds = 0.25;
        wave.yaw = 70;
        p.drawImage(5 * 220, 0, renderModel(robot, wave, QSize(220, 340)));
        RenderOptions soft;
        soft.style = Style::Soft;
        soft.yaw = 30;
        soft.pitch = 20;
        p.drawImage(4 * 220, 340, renderModel(rocket, soft, QSize(220, 340)));
        soft.style = Style::Flat;
        p.drawImage(5 * 220, 340, renderModel(rocket, soft, QSize(220, 340)));
        p.end();
        sheet.save(QDir(shots).filePath(QStringLiteral("model3d-samples.png")));
    }
}

TEST(Model3d, DrawsACartoonPicture)
{
    const Model robot = loadSample(QStringLiteral("robot"));
    const QImage img = renderModel(robot, {}, QSize(240, 400));
    ASSERT_EQ(img.size(), QSize(240, 400));
    EXPECT_EQ(img.format(), QImage::Format_ARGB32_Premultiplied);
    const QRect covered = coverage(img);
    ASSERT_FALSE(covered.isNull());
    // Stands on the bottom edge, centred, and fills most of the height.
    EXPECT_GE(covered.bottom(), 390);
    EXPECT_NEAR(covered.center().x(), 120, 6);
    EXPECT_GT(covered.height(), 340);
    EXPECT_EQ(qAlpha(img.pixel(2, 2)), 0) << "the background stays transparent";
    // Seen from the front: its glowing eyes and a dark outline.
    EXPECT_GT(countPixels(img, isEyeCyan), 20);
    EXPECT_GT(countPixels(img, isOutline), 300);

    RenderOptions plain;
    plain.outline = false;
    EXPECT_EQ(countPixels(renderModel(robot, plain, QSize(240, 400)), isOutline), 0);
}

TEST(Model3d, TurnsAndTilts)
{
    const Model robot = loadSample(QStringLiteral("robot"));
    const QSize size(240, 400);
    RenderOptions o;
    const QImage front = renderModel(robot, o, size);
    o.yaw = 90;
    const QImage side = renderModel(robot, o, size);
    o.yaw = 180;
    const QImage back = renderModel(robot, o, size);
    // From the side it is narrower; from the back the eyes are hidden.
    EXPECT_LT(coverage(side).width(), coverage(front).width() * 0.8);
    EXPECT_EQ(countPixels(back, isEyeCyan), 0);
    EXPECT_GT(countPixels(front, isEyeCyan), 20);
    // The same size whichever way it faces: it does not jump or shrink.
    EXPECT_NEAR(coverage(side).height(), coverage(front).height(), 4);
    EXPECT_NEAR(coverage(side).bottom(), coverage(front).bottom(), 2);

    o.yaw = 0;
    o.pitch = 35; // from above: still inside the picture, a little shorter
    const QRect above = coverage(renderModel(robot, o, size));
    EXPECT_GT(above.top(), 0);
    EXPECT_LT(above.bottom(), 399);
    EXPECT_GT(above.bottom(), 300);
    EXPECT_LT(above.height(), coverage(front).height());
}

TEST(Model3d, PlaysItsMotions)
{
    const Model robot = loadSample(QStringLiteral("robot"));
    // A frame of 240 x 400 with a quarter of room around it.
    const QSize size(360, 600);
    RenderOptions o;
    o.margin = 0.25;
    const QImage rest = renderModel(robot, o, size);
    const QRect restArea = coverage(rest);
    EXPECT_NEAR(restArea.bottom(), 500, 4) << "stands on the frame's bottom edge";
    EXPECT_GT(restArea.height(), 360);
    o.clip = robot.clipIndex(QStringLiteral("Wave"));
    o.seconds = 1.0; // arm up
    const QImage waving = renderModel(robot, o, size);
    // The robot's right arm (on the picture's left) is raised beside the
    // head, reaching into the margin.
    const QRect upperLeft(0, 0, 150, 260);
    const auto solid = [](QRgb p) { return qAlpha(p) > 200; };
    EXPECT_GT(countPixels(waving, solid, upperLeft), countPixels(rest, solid, upperLeft) + 200);
    // The motion loops: 3 s into the 2 s wave is 1 s in.
    o.seconds = 3.0;
    EXPECT_EQ(renderModel(robot, o, size), waving);
    EXPECT_NEAR(loopedTime(robot, o.clip, 3.0), 1.0, 1e-9);
    EXPECT_NEAR(loopedTime(robot, o.clip, -0.5), 1.5, 1e-9);
    EXPECT_EQ(loopedTime(robot, -1, 3.0), 0.0);

    // Walking swings the legs.
    o.clip = robot.clipIndex(QStringLiteral("Walk"));
    o.seconds = 0.0;
    const QImage stepA = renderModel(robot, o, size);
    o.yaw = 90; // the swing shows from the side
    const QImage sideA = renderModel(robot, o, size);
    o.seconds = 0.5;
    const QImage sideB = renderModel(robot, o, size);
    EXPECT_NE(sideA, sideB);
    EXPECT_NE(stepA, rest);
}

TEST(Model3d, Styles)
{
    const Model rocket = loadSample(QStringLiteral("rocket"));
    const QSize size(200, 300);
    for (Style s : allStyles())
        EXPECT_EQ(styleFromString(toString(s)), s);
    EXPECT_EQ(styleFromString(QStringLiteral("bogus")), Style::Toon);

    auto shades = [&](Style style) {
        RenderOptions o;
        o.style = style;
        o.outline = false;
        const QImage img = renderModel(rocket, o, size);
        // Distinct colours across the white body (a row through its middle).
        QSet<QRgb> colours;
        const int y = 150;
        for (int x = 0; x < img.width(); ++x) {
            const QRgb p = img.pixel(x, y);
            if (qAlpha(p) == 255)
                colours.insert(p);
        }
        return colours.size();
    };
    const int toon = shades(Style::Toon);
    const int soft = shades(Style::Soft);
    const int flat = shades(Style::Flat);
    EXPECT_LE(toon, 8) << "cartoon shading uses a few flat shades";
    EXPECT_GT(soft, toon + 5) << "soft shading blends smoothly";
    EXPECT_LE(flat, 4);
}

TEST(Model3d, GltfWithSeparateFilesIsPackedIntoOneGlb)
{
    auto dir = test::makeTempDir();
    auto [json, bin] = boxParts();
    QDir(dir->path()).mkpath(QStringLiteral("parts"));
    test::writeFile(dir->path(), QStringLiteral("parts/box data.bin"), bin);
    test::writePng(dir->path(), QStringLiteral("red.png"), 8, 8, QColor(220, 30, 30));
    json[QStringLiteral("buffers")] = QJsonArray{
        QJsonObject{{QStringLiteral("uri"), QStringLiteral("parts/box%20data.bin")}, {QStringLiteral("byteLength"), double(bin.size())}}};
    json[QStringLiteral("images")] = QJsonArray{QJsonObject{{QStringLiteral("uri"), QStringLiteral("red.png")}}};
    json[QStringLiteral("textures")] = QJsonArray{QJsonObject{{QStringLiteral("source"), 0}}};
    QJsonArray mats = json.value(QStringLiteral("materials")).toArray();
    QJsonObject mat = mats.at(0).toObject();
    QJsonObject pbr = mat.value(QStringLiteral("pbrMetallicRoughness")).toObject();
    pbr[QStringLiteral("baseColorTexture")] = QJsonObject{{QStringLiteral("index"), 0}};
    mat[QStringLiteral("pbrMetallicRoughness")] = pbr;
    mats[0] = mat;
    json[QStringLiteral("materials")] = mats;
    const QString gltf = test::writeFile(dir->path(), QStringLiteral("box.gltf"), QJsonDocument(json).toJson());

    auto direct = loadModelFile(gltf);
    ASSERT_TRUE(direct.ok()) << direct.error().toStdString();
    ASSERT_EQ(direct.value().images.size(), 1u);
    EXPECT_FALSE(direct.value().images[0].isNull());

    // Without its folder the separate files cannot be found.
    auto alone = loadModel(QJsonDocument(json).toJson());
    ASSERT_FALSE(alone.ok());
    EXPECT_TRUE(alone.error().contains(QStringLiteral("separate file"))) << alone.error().toStdString();

    auto packed = packAsGlb(gltf);
    ASSERT_TRUE(packed.ok()) << packed.error().toStdString();
    ASSERT_TRUE(isGlb(packed.value()));
    auto fromGlb = loadModel(packed.value()); // no folder needed any more
    ASSERT_TRUE(fromGlb.ok()) << fromGlb.error().toStdString();
    ASSERT_EQ(fromGlb.value().images.size(), 1u);
    EXPECT_FALSE(fromGlb.value().images[0].isNull());
    EXPECT_EQ(fromGlb.value().triangleCount, 12);
    // The red texture shows in the picture.
    RenderOptions flat;
    flat.style = Style::Flat;
    flat.outline = false;
    const QImage img = renderModel(fromGlb.value(), flat, QSize(100, 100));
    const QRgb mid = img.pixel(50, 60);
    EXPECT_GT(qRed(mid), 180);
    EXPECT_LT(qGreen(mid), 80);

    // A missing file is named.
    QFile::remove(QDir(dir->path()).filePath(QStringLiteral("red.png")));
    auto missing = packAsGlb(gltf);
    ASSERT_FALSE(missing.ok());
    EXPECT_TRUE(missing.error().contains(QStringLiteral("red.png"))) << missing.error().toStdString();

    // A .glb is kept as it is.
    const QString glbPath = test::writeFile(dir->path(), QStringLiteral("robot.glb"), sampleModelGlb(QStringLiteral("robot")));
    auto same = packAsGlb(glbPath);
    ASSERT_TRUE(same.ok());
    EXPECT_EQ(same.value(), sampleModelGlb(QStringLiteral("robot")));
}

TEST(Model3d, RefusesFilesOutsideItsFolder)
{
    auto dir = test::makeTempDir();
    auto [json, bin] = boxParts();
    test::writeFile(dir->path(), QStringLiteral("secret.bin"), bin);
    QDir(dir->path()).mkpath(QStringLiteral("model"));
    for (const QString& uri : {QStringLiteral("../secret.bin"), QDir(dir->path()).filePath(QStringLiteral("secret.bin")),
                               QStringLiteral("http://example.com/box.bin")}) {
        json[QStringLiteral("buffers")] = QJsonArray{
            QJsonObject{{QStringLiteral("uri"), uri}, {QStringLiteral("byteLength"), double(bin.size())}}};
        const QString path = test::writeFile(dir->path(), QStringLiteral("model/box.gltf"), QJsonDocument(json).toJson());
        auto m = loadModelFile(path);
        EXPECT_FALSE(m.ok()) << uri.toStdString();
    }
}

TEST(Model3d, ClearMessagesForFilesItCannotUse)
{
    auto [json, bin] = boxParts();
    auto failsWith = [](const QByteArray& data, const QString& words) {
        auto m = loadModel(data);
        EXPECT_FALSE(m.ok());
        EXPECT_TRUE(m.error().contains(words, Qt::CaseInsensitive))
            << "expected \"" << words.toStdString() << "\" in: " << m.error().toStdString();
    };
    failsWith("hello", QStringLiteral("not a glTF"));
    failsWith(QByteArray(), QStringLiteral("not a glTF"));

    QJsonObject old = json;
    old[QStringLiteral("asset")] = QJsonObject{{QStringLiteral("version"), QStringLiteral("1.0")}};
    failsWith(writeGlb(old, bin), QStringLiteral("glTF 2.0"));

    QJsonObject draco = json;
    draco[QStringLiteral("extensionsRequired")] = QJsonArray{QStringLiteral("KHR_draco_mesh_compression")};
    failsWith(writeGlb(draco, bin), QStringLiteral("compressed"));

    QJsonObject empty = json;
    empty.remove(QStringLiteral("meshes"));
    failsWith(writeGlb(empty, bin), QStringLiteral("no surfaces"));

    // A value list that runs past its data.
    QJsonObject bad = json;
    QJsonArray acc = bad.value(QStringLiteral("accessors")).toArray();
    QJsonObject a0 = acc.at(0).toObject();
    a0[QStringLiteral("count")] = 100000;
    acc[0] = a0;
    bad[QStringLiteral("accessors")] = acc;
    failsWith(writeGlb(bad, bin), QStringLiteral("damaged"));

    // A triangle pointing at a missing point.
    QByteArray badIndex = bin;
    const QJsonObject idxAcc = json.value(QStringLiteral("accessors")).toArray().last().toObject();
    const QJsonObject idxView =
        json.value(QStringLiteral("bufferViews")).toArray().at(idxAcc.value(QStringLiteral("bufferView")).toInt()).toObject();
    const quint32 huge = 999999;
    std::memcpy(badIndex.data() + idxView.value(QStringLiteral("byteOffset")).toInt(), &huge, 4);
    failsWith(writeGlb(json, badIndex), QStringLiteral("damaged"));
}

TEST(Model3d, DamagedFilesNeverCrash)
{
    const QByteArray good = sampleModelGlb(QStringLiteral("robot"));
    // Cut short anywhere.
    for (int i = 0; i < 60; ++i) {
        const qsizetype len = good.size() * i / 60;
        auto m = loadModel(good.left(len));
        EXPECT_FALSE(m.ok()) << len;
    }
    // Random bytes changed: may load or fail, must not crash, and anything
    // that loads must draw.
    QRandomGenerator rng(1234);
    for (int round = 0; round < 80; ++round) {
        QByteArray bytes = good;
        for (int k = 0; k < 20; ++k)
            bytes[int(rng.bounded(int(bytes.size())))] = char(rng.bounded(256));
        auto m = loadModel(bytes);
        if (m.ok())
            (void)renderModel(m.value(), {}, QSize(40, 60));
    }
}

TEST(Model3d, SkinnedMeshesBend)
{
    // A bar from y=0 to y=2 with two bones; the top half follows bone 2.
    ModelBuilder b;
    MeshData bar = makeBox({0.2f, 2.0f, 0.2f});
    for (QVector3D& p : bar.positions)
        p += QVector3D(0, 1, 0);
    for (const QVector3D& p : bar.positions) {
        bar.joints.push_back({0, 1, 0, 0});
        bar.weights.push_back(p.y() > 1.0f ? QVector4D(0, 1, 0, 0) : QVector4D(1, 0, 0, 0));
    }
    const int root = b.addNode(QStringLiteral("Root"));
    const int bone1 = b.addNode(QStringLiteral("Bone 1"), -1, {}, {}, root);
    const int bone2 = b.addNode(QStringLiteral("Bone 2"), -1, {0, 1, 0}, {}, bone1);
    const int mesh = b.addNode(QStringLiteral("Bar"), b.addMesh(QStringLiteral("Bar"), bar), {}, {}, root);
    QMatrix4x4 ib2;
    ib2.translate(0, -1, 0);
    b.setSkin(mesh, b.addSkin({bone1, bone2}, {QMatrix4x4(), ib2}));
    ModelBuilder::Track bend;
    bend.node = bone2;
    bend.path = QStringLiteral("rotation");
    bend.times = {0, 1};
    bend.values = {quatValue(QQuaternion()), quatValue(QQuaternion::fromAxisAndAngle(0, 0, 1, 90))};
    b.addClip(QStringLiteral("Bend"), {bend});
    ModelBuilder::Track hop;
    hop.node = root;
    hop.path = QStringLiteral("translation");
    hop.times = {0, 1};
    hop.values = {QVector4D(0, 0, 0, 0), QVector4D(0, 4, 0, 0)};
    hop.interpolation = QStringLiteral("STEP");
    b.addClip(QStringLiteral("Hop"), {hop});

    auto loaded = loadModel(b.glb());
    ASSERT_TRUE(loaded.ok()) << loaded.error().toStdString();
    const Model& m = loaded.value();
    const Primitive& prim = m.meshes[0].primitives[0];
    std::vector<QVector3D> pos;
    auto topY = [&](int clip, double t) {
        posePrimitive(m, nodeMatrices(m, clip, t), mesh, prim, pos, nullptr);
        float maxY = -100, minX = 100;
        for (const QVector3D& p : pos) {
            maxY = std::max(maxY, p.y());
            minX = std::min(minX, p.x());
        }
        return std::pair{maxY, minX};
    };
    EXPECT_NEAR(topY(-1, 0).first, 2.0f, 1e-4f);
    // Bent 90° to the left at the end: the top now points along −x.
    auto [y, x] = topY(0, 0.999);
    EXPECT_LT(y, 1.2f);
    EXPECT_LT(x, -0.9f);
    // Step keys jump: halfway through, the hop has not happened yet.
    EXPECT_NEAR(topY(1, 0.5).first, 2.0f, 1e-4f);
}

// ---- 3D models in scenes and projects ----------------------------------------

#include "core/assets/AssetManager.h"
#include "core/assets/AssetModelCache.h"
#include "core/assets/ThumbnailCache.h"
#include "core/project/Project.h"
#include "core/render/ExportJob.h"
#include "core/render/ProjectExport.h"
#include "core/scene/ModelSpriteCache.h"
#include "core/scene/Scene.h"
#include "core/scene/SceneAnimation.h"
#include "core/scene/SceneLibrary.h"
#include "core/scene/SceneRenderer.h"

using namespace cf::scene;

namespace {

const QSizeF kVideo(1280, 720);

struct ModelProject {
    std::unique_ptr<QTemporaryDir> tmp = test::makeTempDir();
    std::unique_ptr<Project> project;
    QString robotId;

    ModelProject()
    {
        auto created = Project::create(QDir(tmp->path()).filePath(QStringLiteral("p")), QStringLiteral("3D"),
                                       {1280, 720, 24});
        if (!created.ok())
            return;
        project = std::move(created).value();
        const QString path =
            test::writeFile(tmp->path(), QStringLiteral("Robot.glb"), sampleModelGlb(QStringLiteral("robot")));
        auto imported = project->assets().importFile(path);
        if (imported.ok())
            robotId = imported.value().record.id;
    }

    SceneContext context()
    {
        SceneContext ctx;
        ctx.videoSize = kVideo;
        ctx.models = [this](const QString& id) { return project->assetModels().model(id); };
        return ctx;
    }
};

Scene sceneWithRobot(const QString& assetId, double aspect)
{
    Scene s = makeScene(QStringLiteral("Robots"), kVideo);
    s.objects << makeModelObject(assetId, QStringLiteral("Robot"), aspect, QPointF(640, 680), kVideo);
    return s;
}

} // namespace

TEST(Model3dScene, SavedWithTheScene)
{
    Scene s = sceneWithRobot(QStringLiteral("asset-1"), 0.6);
    SceneObject& o = s.objects[0];
    EXPECT_EQ(o.kind, SceneObjectKind::Model);
    EXPECT_NEAR(o.size.height(), 720 * 0.45, 1e-9);
    EXPECT_NEAR(o.size.width(), 720 * 0.45 * 0.6, 1e-9);
    EXPECT_NEAR(o.position.y() + o.size.height() / 2, 680, 1e-9) << "stands where it was dropped";
    EXPECT_TRUE(o.castShadow) << "a 3D model stands on the ground";
    EXPECT_TRUE(validateScene(s).ok());

    // Defaults write nothing extra; the format says "3D inside".
    QJsonObject j = s.toJson();
    EXPECT_EQ(j.value(QStringLiteral("formatVersion")).toInt(), 5);
    EXPECT_FALSE(j.value(QStringLiteral("objects")).toArray().at(0).toObject().contains(QStringLiteral("model")));

    o.modelYaw = 135;
    o.modelPitch = 20;
    o.modelClip = QStringLiteral("Wave");
    o.modelStyle = QStringLiteral("soft");
    o.modelOutline = false;
    auto back = Scene::fromJsonBytes(s.toJsonBytes());
    ASSERT_TRUE(back.ok()) << back.error().toStdString();
    EXPECT_EQ(back.value(), s);

    // Values out of range are clamped; without models it stays format 4.
    QJsonObject bad = s.toJson();
    QJsonArray objs = bad.value(QStringLiteral("objects")).toArray();
    QJsonObject ob = objs.at(0).toObject();
    ob[QStringLiteral("model")] = QJsonObject{{QStringLiteral("pitch"), 500}};
    objs[0] = ob;
    bad[QStringLiteral("objects")] = objs;
    auto clamped = Scene::fromJson(bad);
    ASSERT_TRUE(clamped.ok());
    EXPECT_EQ(clamped.value().objects[0].modelPitch, kMaxModelPitch);
    s.objects.clear();
    EXPECT_EQ(s.toJson().value(QStringLiteral("formatVersion")).toInt(), 4);
}

TEST(Model3dScene, TurnTiltAndMotionAreAnimated)
{
    Scene s = sceneWithRobot(QStringLiteral("asset-1"), 0.6);
    const QString id = s.objects[0].id;
    const QList<anim::Property> props = animatableProperties(s.objects[0]);
    EXPECT_TRUE(props.contains(anim::Property::ModelYaw));
    EXPECT_TRUE(props.contains(anim::Property::ModelClip));
    EXPECT_FALSE(props.contains(anim::Property::HeadTilt));
    SceneObject shape = makeShapeObject(ShapeType::Ellipse, QStringLiteral("Dot"), QRectF(0, 0, 10, 10), Qt::red);
    EXPECT_FALSE(animatableProperties(shape).contains(anim::Property::ModelYaw));
    setPropertyValue(shape, anim::Property::ModelYaw, 90);
    EXPECT_EQ(shape.modelYaw, 0.0) << "only 3D models turn in 3D";

    // Turn from 0° to 180° over a second; the motion changes at frame 24.
    s = applyObjectEdit(s, s.objects[0], 0, true);
    SceneObject turned = s.objects[0];
    turned.modelYaw = 180;
    s = applyObjectEdit(sceneAtFrame(s, 0), turned, 24, true);
    anim::Track& clip = s.animation.ensureTrack(id, anim::Property::ModelClip);
    clip.setKey({0, 0, QStringLiteral("Idle"), anim::Interpolation::Step});
    clip.setKey({24, 0, QStringLiteral("Wave"), anim::Interpolation::Step});
    clip.setKey({48, 0, QStringLiteral("Wave"), anim::Interpolation::Step}); // same motion: keeps playing
    EXPECT_NEAR(sceneAtFrame(s, 12).objects[0].modelYaw, 90, 20);
    EXPECT_EQ(sceneAtFrame(s, 30).objects[0].modelYaw, 180);
    EXPECT_EQ(sceneAtFrame(s, 10).objects[0].modelClip, QStringLiteral("Idle"));
    EXPECT_EQ(sceneAtFrame(s, 10).objects[0].modelFrame, 10);
    EXPECT_EQ(sceneAtFrame(s, 30).objects[0].modelClip, QStringLiteral("Wave"));
    EXPECT_EQ(sceneAtFrame(s, 30).objects[0].modelFrame, 6) << "the wave starts at its key";
    EXPECT_EQ(sceneAtFrame(s, 60).objects[0].modelFrame, 36) << "a repeated key does not restart it";

    // Without any keys the model's motion still plays along the timeline.
    Scene still = sceneWithRobot(QStringLiteral("asset-1"), 0.6);
    still.objects[0].modelClip = QStringLiteral("Walk");
    EXPECT_EQ(sceneAtFrame(still, 15).objects[0].modelFrame, 15);
    // ... and is never saved.
    auto back = Scene::fromJsonBytes(sceneAtFrame(still, 15).toJsonBytes());
    ASSERT_TRUE(back.ok());
    EXPECT_EQ(back.value().objects[0].modelFrame, 0.0);
}

TEST(Model3dScene, ImportedAndDrawnInAScene)
{
    ModelProject p;
    ASSERT_TRUE(p.project);
    ASSERT_FALSE(p.robotId.isEmpty());
    auto record = p.project->assets().find(p.robotId);
    ASSERT_TRUE(record.ok() && record.value());
    EXPECT_EQ(record.value()->category, AssetCategory::Model);
    EXPECT_EQ(record.value()->relativePath, QStringLiteral("imported_assets/models/Robot.glb"));
    EXPECT_EQ(AssetManager::categoryForFile(QStringLiteral("x.GLTF")), AssetCategory::Model);
    EXPECT_TRUE(AssetManager::fileDialogFilter().contains(QStringLiteral("*.glb")));

    const auto model = p.project->assetModels().model(p.robotId);
    ASSERT_TRUE(model);
    EXPECT_EQ(model, p.project->assetModels().model(p.robotId)) << "loaded once, then shared";

    Scene s = sceneWithRobot(p.robotId, model->aspectRatio());
    s.background = Qt::white;
    SceneContext ctx = p.context();
    EXPECT_FALSE(isObjectMissing(s.objects[0], ctx));
    const QImage frame = renderCameraFrame(s, ctx, QSize(640, 360));
    // The robot stands in the middle of the picture, with its cyan eyes.
    EXPECT_GT(countPixels(frame, isEyeCyan, QRect(250, 0, 140, 360)), 5);
    EXPECT_NE(frame.pixel(320, 250), qRgb(255, 255, 255));
    EXPECT_EQ(frame.pixel(40, 40), qRgb(255, 255, 255));

    // Turned round, the eyes are hidden; the canvas cache gives the same picture.
    s.objects[0].modelYaw = 180;
    EXPECT_EQ(countPixels(renderCameraFrame(s, ctx, QSize(640, 360)), isEyeCyan), 0);
    ModelSpriteCache sprites;
    SceneContext cached = ctx;
    cached.modelSprites = &sprites;
    EXPECT_EQ(renderCameraFrame(s, cached, QSize(640, 360)), renderCameraFrame(s, ctx, QSize(640, 360)));

    // With shadows on, it casts one.
    Scene lit = s;
    lit.lighting.shadows = true;
    lit.lighting.shadowOpacity = 0.6;
    EXPECT_NE(renderCameraFrame(lit, ctx, QSize(640, 360)), renderCameraFrame(s, ctx, QSize(640, 360)));

    // A model that cannot be found is drawn as a red placeholder.
    Scene lost = sceneWithRobot(QStringLiteral("no-such-asset"), 0.6);
    EXPECT_TRUE(isObjectMissing(lost.objects[0], ctx));
    EXPECT_FALSE(p.project->assetModels().error(QStringLiteral("no-such-asset")).isEmpty());

    // The scene library knows the model is used, and an export takes it along.
    ASSERT_TRUE(p.project->scenes().add(s).ok());
    EXPECT_EQ(p.project->scenes().scenesUsingAsset(p.robotId), QStringList{s.name});
    QStringList warnings;
    const render::ExportInput in = render::makeExportInput(*p.project, {s.id}, {}, &warnings);
    EXPECT_TRUE(in.models.contains(p.robotId));
    EXPECT_TRUE(warnings.isEmpty()) << warnings.join(QLatin1Char(' ')).toStdString();

    // The Asset Library thumbnail is a picture of the model.
    auto thumb = ThumbnailCache::render(p.project->assets().absolutePath(*record.value()), 96);
    ASSERT_TRUE(thumb.ok()) << thumb.error().toStdString();
    EXPECT_EQ(thumb.value().height(), 96);
    EXPECT_GT(countPixels(thumb.value(), [](QRgb px) { return qAlpha(px) > 200; }), 500);
}

TEST(Model3dScene, ImportChecksAndPacksModels)
{
    ModelProject p;
    ASSERT_TRUE(p.project);
    // The same model again is recognised.
    const QString again =
        test::writeFile(p.tmp->path(), QStringLiteral("Copy.glb"), sampleModelGlb(QStringLiteral("robot")));
    auto dup = p.project->assets().importFile(again);
    ASSERT_TRUE(dup.ok());
    EXPECT_TRUE(dup.value().duplicate);

    // A .gltf with a separate .bin becomes one .glb in the project.
    auto [json, bin] = boxParts();
    const QString dir = QDir(p.tmp->path()).filePath(QStringLiteral("box"));
    QDir().mkpath(dir);
    test::writeFile(dir, QStringLiteral("box.bin"), bin);
    json[QStringLiteral("buffers")] = QJsonArray{
        QJsonObject{{QStringLiteral("uri"), QStringLiteral("box.bin")}, {QStringLiteral("byteLength"), double(bin.size())}}};
    const QString gltf = test::writeFile(dir, QStringLiteral("Box.gltf"), QJsonDocument(json).toJson());
    auto box = p.project->assets().importFile(gltf);
    ASSERT_TRUE(box.ok()) << box.error().toStdString();
    EXPECT_EQ(box.value().record.relativePath, QStringLiteral("imported_assets/models/Box.glb"));
    EXPECT_EQ(box.value().record.name, QStringLiteral("Box"));
    QFile stored(p.project->assets().absolutePath(box.value().record));
    ASSERT_TRUE(stored.open(QIODevice::ReadOnly));
    EXPECT_TRUE(isGlb(stored.readAll()));
    EXPECT_TRUE(p.project->assetModels().model(box.value().record.id));

    // Something that is not a model is refused with a reason, and nothing is added.
    const int before = p.project->assets().count().value();
    const QString junk = test::writeFile(p.tmp->path(), QStringLiteral("junk.glb"), QByteArray("not a model at all"));
    auto refused = p.project->assets().importFile(junk);
    ASSERT_FALSE(refused.ok());
    EXPECT_TRUE(refused.error().contains(QStringLiteral("glTF"))) << refused.error().toStdString();
    EXPECT_EQ(p.project->assets().count().value(), before);
}

TEST(Model3dScene, FrameTime)
{
    // The robot in a Full HD frame (45 % of the height), walking: drawn
    // fresh every frame, as an export does.
    const Model robot = loadSample(QStringLiteral("robot"));
    Scene s = sceneWithRobot(QStringLiteral("robot"), robot.aspectRatio());
    s.objects[0].modelClip = QStringLiteral("Walk");
    auto shared = std::make_shared<const Model>(robot);
    SceneContext ctx;
    ctx.videoSize = kVideo;
    ctx.models = [shared](const QString&) { return shared; };
    renderCameraFrame(sceneAtFrame(s, 0), ctx, QSize(1920, 1080)); // warm up
    QElapsedTimer t;
    t.start();
    constexpr int kFrames = 5;
    for (int i = 1; i <= kFrames; ++i)
        renderCameraFrame(sceneAtFrame(s, i), ctx, QSize(1920, 1080));
    const double ms = double(t.elapsed()) / kFrames;
    std::cout << "[ perf ] 3D robot in a 1920x1080 frame: " << ms << " ms\n";
    CF_EXPECT_FASTER_THAN(ms, 1500);
}
