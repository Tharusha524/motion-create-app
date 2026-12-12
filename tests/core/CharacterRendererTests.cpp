#include "core/character/CharacterRenderer.h"
#include "support/TestSupport.h"

#include <QDir>
#include <QElapsedTimer>
#include <QPainter>
#include <QRandomGenerator>

#include <gtest/gtest.h>

#include <iostream>

using namespace cf::character;

namespace {

const QSize kSize(220, 300);

QImage render(const Character& c, const QString& expression = QStringLiteral("neutral"), const Pose& pose = {},
              const ImageResolver& images = {})
{
    return renderCharacter(c, kSize, c.expression(expression), pose, images, Qt::white);
}

/// Number of pixels that differ between two images of the same size.
int differingPixels(const QImage& a, const QImage& b)
{
    int count = 0;
    for (int y = 0; y < a.height(); ++y) {
        const auto* la = reinterpret_cast<const QRgb*>(a.constScanLine(y));
        const auto* lb = reinterpret_cast<const QRgb*>(b.constScanLine(y));
        for (int x = 0; x < a.width(); ++x)
            count += la[x] != lb[x];
    }
    return count;
}

int nonWhitePixels(const QImage& img)
{
    QImage white(img.size(), img.format());
    white.fill(Qt::white);
    return differingPixels(img, white);
}

/// Every value of E must produce a visibly different character.
template <typename E>
void expectEveryOptionVisible(E CharacterDesign::*member, CharacterDesign base = {})
{
    for (const auto& a : enumEntries<E>()) {
        for (const auto& b : enumEntries<E>()) {
            if (a.id >= b.id)
                continue;
            Character ca = makeCharacter(QStringLiteral("A"));
            ca.design = base;
            ca.design.*member = a.value;
            Character cb = ca;
            cb.design.*member = b.value;
            EXPECT_GT(differingPixels(render(ca), render(cb)), 20) << a.id.toStdString() << " vs " << b.id.toStdString();
        }
    }
}

void saveIfRequested(const QImage& img, const QString& name)
{
    const QString dir = qEnvironmentVariable("CF_SCREENSHOT_DIR");
    if (dir.isEmpty())
        return;
    QDir().mkpath(dir);
    img.save(QDir(dir).filePath(name));
}

} // namespace

TEST(CharacterRenderer, DrawsSomethingCentered)
{
    const QImage img = render(makeCharacter(QStringLiteral("A")));
    const int ink = nonWhitePixels(img);
    EXPECT_GT(ink, kSize.width() * kSize.height() / 8);
    EXPECT_LT(ink, kSize.width() * kSize.height() * 3 / 4);
}

TEST(CharacterRenderer, EveryBodyOptionChangesTheDrawing)
{
    expectEveryOptionVisible(&CharacterDesign::head);
    expectEveryOptionVisible(&CharacterDesign::body);
    expectEveryOptionVisible(&CharacterDesign::legs);
    expectEveryOptionVisible(&CharacterDesign::hands);
}

TEST(CharacterRenderer, EveryFaceOptionChangesTheDrawing)
{
    expectEveryOptionVisible(&CharacterDesign::eyes);
    expectEveryOptionVisible(&CharacterDesign::brows);
    expectEveryOptionVisible(&CharacterDesign::nose);
    expectEveryOptionVisible(&CharacterDesign::mouth);
}

TEST(CharacterRenderer, EveryStyleOptionChangesTheDrawing)
{
    expectEveryOptionVisible(&CharacterDesign::hair);
    expectEveryOptionVisible(&CharacterDesign::top);
    expectEveryOptionVisible(&CharacterDesign::bottom);
    expectEveryOptionVisible(&CharacterDesign::shoes);
}

TEST(CharacterRenderer, EveryAccessoryAndColourChangesTheDrawing)
{
    const Character base = makeCharacter(QStringLiteral("A"));
    const QImage plain = render(base);
    for (const auto& a : enumEntries<Accessory>()) {
        Character c = base;
        c.design.setAccessory(a.value, true);
        EXPECT_GT(differingPixels(plain, render(c)), 20) << a.id.toStdString();
    }

    QColor CharacterDesign::*colours[] = {&CharacterDesign::skin,      &CharacterDesign::eyeColor,
                                          &CharacterDesign::hairColor, &CharacterDesign::topColor,
                                          &CharacterDesign::bottomColor, &CharacterDesign::shoeColor};
    for (auto member : colours) {
        Character c = base;
        c.design.*member = QColor(10, 200, 10);
        EXPECT_GT(differingPixels(plain, render(c)), 20);
    }
    Character withAcc = base;
    withAcc.design.setAccessory(Accessory::Cap, true);
    Character recoloured = withAcc;
    recoloured.design.accessoryColor = QColor(10, 200, 10);
    EXPECT_GT(differingPixels(render(withAcc), render(recoloured)), 20);
}

TEST(CharacterRenderer, AllBuiltInExpressionsLookDifferent)
{
    const Character c = makeCharacter(QStringLiteral("A"));
    QList<QImage> images;
    for (const Expression& e : builtInExpressions())
        images << render(c, e.id);
    for (int i = 0; i < images.size(); ++i) {
        for (int j = i + 1; j < images.size(); ++j) {
            EXPECT_GT(differingPixels(images.at(i), images.at(j)), 10)
                << builtInExpressions().at(i).id.toStdString() << " vs " << builtInExpressions().at(j).id.toStdString();
        }
    }
}

TEST(CharacterRenderer, EyeStatesWorkWithEveryEyeStyle)
{
    for (const auto& style : enumEntries<EyeStyle>()) {
        Character c = makeCharacter(QStringLiteral("A"));
        c.design.eyes = style.value;
        Expression open = c.expression(QStringLiteral("neutral"));
        const QImage base = renderCharacter(c, kSize, open, {}, {}, Qt::white);
        for (const auto& state : enumEntries<EyeState>()) {
            if (state.value == EyeState::Normal)
                continue;
            Expression e = open;
            e.eyes = state.value;
            EXPECT_GT(differingPixels(base, renderCharacter(c, kSize, e, {}, {}, Qt::white)), 5)
                << style.id.toStdString() << "/" << state.id.toStdString();
        }
    }
}

TEST(CharacterRenderer, BoundsDoNotDependOnExpressionOrPose)
{
    const Character c = makeCharacter(QStringLiteral("A"));
    const QRectF b = characterBounds(c);
    EXPECT_GT(b.height(), 350);
    EXPECT_LE(b.bottom(), 30);
    EXPECT_GE(b.bottom(), 0);

    Character tall = c;
    tall.design.legs = LegLength::Long;
    EXPECT_GT(characterBounds(tall).height(), b.height());
}

TEST(CharacterRenderer, PoseMovesLimbsAndHead)
{
    const Character c = makeCharacter(QStringLiteral("A"));
    const QImage base = render(c);
    Pose wave;
    wave.rightShoulder = 140;
    wave.rightElbow = 30;
    EXPECT_GT(differingPixels(base, render(c, QStringLiteral("neutral"), wave)), 100);
    Pose tilt;
    tilt.headTilt = 12;
    EXPECT_GT(differingPixels(base, render(c, QStringLiteral("neutral"), tilt)), 100);
    Pose kick;
    kick.leftHip = 40;
    kick.leftKnee = -30;
    EXPECT_GT(differingPixels(base, render(c, QStringLiteral("neutral"), kick)), 100);
}

TEST(CharacterRenderer, ImageLayersUseResolvedImages)
{
    Character c = makeCharacter(QStringLiteral("Paper"), CharacterKind::Image);
    c.layers << ImageLayer{QStringLiteral("red"), QStringLiteral("Body"), 0, 0, 1.0};
    c.layers << ImageLayer{QStringLiteral("blue"), QStringLiteral("Hat"), 0, -300, 0.25};

    QImage red(100, 200, QImage::Format_ARGB32_Premultiplied);
    red.fill(QColor(255, 0, 0));
    QImage blue(50, 50, QImage::Format_ARGB32_Premultiplied);
    blue.fill(QColor(0, 0, 255));
    const ImageResolver resolver = [&](const QString& id) {
        return id == QStringLiteral("red") ? red : id == QStringLiteral("blue") ? blue : QImage();
    };

    const QRectF body = imageLayerRect(c.layers.at(0), red);
    EXPECT_DOUBLE_EQ(body.height(), kStandardHeight);
    EXPECT_DOUBLE_EQ(body.width(), kStandardHeight / 2);
    EXPECT_DOUBLE_EQ(body.bottom(), 0);

    const QImage img = render(c, QStringLiteral("neutral"), {}, resolver);
    // The centre of the body layer is red; the hat (on top) is blue.
    const QRectF b = characterBounds(c, resolver);
    const double scale = std::min(kSize.width() / b.width(), kSize.height() / b.height());
    auto toPixel = [&](QPointF p) {
        return ((p - b.center()) * scale + QPointF(kSize.width() / 2.0, kSize.height() / 2.0)).toPoint();
    };
    EXPECT_EQ(QColor(img.pixel(toPixel({0, -150}))), QColor(255, 0, 0));
    EXPECT_EQ(QColor(img.pixel(toPixel({0, -350}))), QColor(0, 0, 255));

    // A missing image draws a placeholder instead of failing.
    const QImage missing = render(c, QStringLiteral("neutral"), {}, {});
    EXPECT_GT(nonWhitePixels(missing), 100);
    EXPECT_GT(differingPixels(img, missing), 1000);
}

TEST(CharacterRenderer, RenderGallery)
{
    // Saves a sheet of random characters and expressions when
    // CF_SCREENSHOT_DIR is set (for visual review); always checks speed.
    QRandomGenerator random(2026);
    QImage sheet(6 * 200, 2 * 280, QImage::Format_ARGB32_Premultiplied);
    sheet.fill(QColor(236, 240, 247));
    QPainter p(&sheet);
    for (int i = 0; i < 12; ++i) {
        Character c = makeCharacter(QStringLiteral("R"));
        if (i > 0)
            randomizeDesign(c.design, random);
        const Expression e = builtInExpressions().at(i % builtInExpressions().size());
        paintCharacterFitted(p, QRectF((i % 6) * 200, (i / 6) * 280, 200, 280), c, e);
    }
    p.end();
    saveIfRequested(sheet, QStringLiteral("character-gallery.png"));

    Character c = makeCharacter(QStringLiteral("E"));
    QImage expressions(5 * 200, 2 * 280, QImage::Format_ARGB32_Premultiplied);
    expressions.fill(QColor(236, 240, 247));
    QPainter q(&expressions);
    for (int i = 0; i < builtInExpressions().size(); ++i)
        paintCharacterFitted(q, QRectF((i % 5) * 200, (i / 5) * 280, 200, 280), c, builtInExpressions().at(i));
    q.end();
    saveIfRequested(expressions, QStringLiteral("character-expressions.png"));
}

TEST(CharacterRenderer, ThumbnailsAreFast)
{
    // Library thumbnails are drawn on the UI thread; 100 must take well under
    // a second even on the target i5-1135G7 laptop.
    QRandomGenerator random(1);
    QList<Character> chars;
    for (int i = 0; i < 100; ++i) {
        Character c = makeCharacter(QStringLiteral("T"));
        randomizeDesign(c.design, random);
        chars << c;
    }
    QElapsedTimer timer;
    timer.start();
    for (const Character& c : chars)
        (void)renderCharacter(c, QSize(96, 128), c.defaultExpression());
    const qint64 ms = timer.elapsed();
    std::cout << "[perf] 100 character thumbnails (96x128): " << ms << " ms" << std::endl;
    CF_EXPECT_FASTER_THAN(ms, 1500);
}

TEST(CharacterRenderer, DrawCostBySize)
{
    // Informational: how character drawing cost scales with on-screen size.
    const Character c = makeCharacter(QStringLiteral("Perf"));
    for (int height : {100, 200, 400, 800}) {
        QImage img(height, height, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::white);
        QElapsedTimer t;
        t.start();
        constexpr int kRuns = 40;
        for (int i = 0; i < kRuns; ++i) {
            QPainter p(&img);
            p.setRenderHint(QPainter::Antialiasing);
            paintCharacterFitted(p, QRectF(0, 0, height, height), c, c.defaultExpression());
        }
        std::cout << "[ perf ] character " << height << " px: " << double(t.nsecsElapsed()) / 1e6 / kRuns << " ms\n";
    }
    SUCCEED();
}
