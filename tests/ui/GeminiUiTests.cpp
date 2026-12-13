// The optional Gemini helper in the app (TD-053), against a stand-in server:
// Settings, drawing things, drawing a character and choosing motions.
#include "core/online/Gemini.h"
#include "core/settings/AppSettings.h"
#include "core/story/StoryCheck.h"
#include "core/story/StoryParser.h"
#include "support/FakeGemini.h"
#include "support/TestSupport.h"
#include "ui/dialogs/CheckStoryDialog.h"
#include "ui/dialogs/DrawBackgroundsDialog.h"
#include "ui/dialogs/PictureCharacterDialog.h"
#include "ui/online/OnlineAiPanel.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QSignalSpy>
#include <QTest>

#include <gtest/gtest.h>

using namespace cf;
using namespace cf::ui;

namespace {

QString s(const char* text) { return QString::fromUtf8(text); }

online::GeminiSettings settingsFor(const test::FakeGemini& server)
{
    online::GeminiSettings g;
    g.enabled = true;
    g.apiKey = s("test-key-123");
    g.baseUrl = server.baseUrl();
    return g;
}

/// A cartoon figure in a T-pose on white, as Gemini would draw it.
QImage tPoseFigure()
{
    QImage img(400, 500, QImage::Format_RGB32);
    img.fill(Qt::white);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(QColor(230, 180, 140), 16, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(20, 150), QPointF(380, 150)); // both arms
    p.setPen(QPen(QColor(40, 60, 160), 26, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(185, 290), QPointF(170, 460));
    p.drawLine(QPointF(215, 290), QPointF(230, 460));
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(240, 200, 40));
    p.drawRect(QRectF(160, 135, 80, 160));
    p.setBrush(QColor(230, 180, 140));
    p.drawEllipse(QPointF(200, 95), 32, 36);
    p.drawRect(QRectF(192, 125, 16, 14)); // neck
    return img;
}

} // namespace

TEST(GeminiUi, SettingsKeepTheKeySafeAndTestIt)
{
    test::FakeGemini server;
    server.answer = [](const test::FakeGemini::Request&) {
        return std::pair{200, test::FakeGemini::textAnswer(s("OK"))};
    };
    qputenv("CF_GEMINI_BASE_URL", server.baseUrl().toUtf8());
    auto dir = test::makeTempDir();
    const QString ini = QDir(dir->path()).filePath(s("settings.ini"));
    auto settings = AppSettings::createAt(ini);
    OnlineAiPanel panel(*settings);
    auto* enabled = panel.findChild<QCheckBox*>(s("GeminiEnabled"));
    auto* key = panel.findChild<QLineEdit*>(s("GeminiKey"));
    auto* test = panel.findChild<QPushButton*>(s("GeminiTest"));
    ASSERT_TRUE(enabled && key && test);
    EXPECT_FALSE(enabled->isChecked()); // off until turned on
    EXPECT_FALSE(key->isEnabled());
    EXPECT_FALSE(test->isEnabled());

    enabled->setChecked(true);
    EXPECT_TRUE(settings->geminiEnabled());
    key->setText(s("AIza-typed-key"));
    EXPECT_EQ(key->echoMode(), QLineEdit::Password);
    ASSERT_TRUE(panel.saveKey());
    EXPECT_TRUE(key->text().isEmpty()); // not shown again
    EXPECT_EQ(settings->geminiKey(), s("AIza-typed-key"));
    settings->sync();
    QFile f(ini);
    ASSERT_TRUE(f.open(QIODevice::ReadOnly));
    EXPECT_FALSE(f.readAll().contains("AIza-typed-key"));
    f.close();

    EXPECT_TRUE(test->isEnabled());
    QSignalSpy tested(&panel, &OnlineAiPanel::testFinished);
    test->click();
    ASSERT_TRUE(tested.wait(20000));
    EXPECT_TRUE(tested.first().first().toBool()) << panel.status().toStdString();
    EXPECT_TRUE(panel.status().contains(s("works")));
    ASSERT_EQ(server.requests.size(), 1);
    EXPECT_EQ(server.requests.first().apiKey, s("AIza-typed-key"));

    // A wrong key: said plainly.
    server.answer = [](const test::FakeGemini::Request&) {
        return std::pair{400, test::FakeGemini::errorAnswer(400, s("INVALID_ARGUMENT"), s("API key not valid."),
                                                             s("API_KEY_INVALID"))};
    };
    tested.clear();
    ASSERT_TRUE(panel.testKey());
    ASSERT_TRUE(tested.wait(20000));
    EXPECT_FALSE(tested.first().first().toBool());
    EXPECT_TRUE(panel.status().contains(s("did not accept"))) << panel.status().toStdString();

    panel.forgetKey();
    EXPECT_FALSE(settings->hasGeminiKey());
    qunsetenv("CF_GEMINI_BASE_URL");
}

TEST(GeminiUi, DrawsThingsOnline)
{
    test::FakeGemini server; // answers with a red square on white
    auto dir = test::makeTempDir();
    QList<story::StoryScene> scenes = story::parseStory(s("Characters: Mia\nMia picks up a ball.")).board.scenes;
    ASSERT_EQ(scenes.size(), 1);
    int imported = 0;
    auto import = [&](const QString& file) -> Result<QString> {
        EXPECT_TRUE(QFile::exists(file));
        return s("asset-%1").arg(++imported);
    };
    // No local drawing program or model at all: Gemini is the way.
    DrawBackgroundsDialog dialog(DrawBackgroundsDialog::Kind::Things, QDir(dir->path()).filePath(s("none")), {},
                                 scenes, {}, QSizeF(1280, 720), QDir(dir->path()).filePath(s("work")), import);
    EXPECT_FALSE(dialog.canDraw());
    dialog.setOnline(settingsFor(server));
    EXPECT_TRUE(dialog.usingGemini());
    EXPECT_TRUE(dialog.canDraw());
    EXPECT_TRUE(dialog.findChild<QComboBox*>(s("DrawingModel"))->currentText().contains(s("Gemini")));
    QSignalSpy done(&dialog, &DrawBackgroundsDialog::drawingFinished);
    ASSERT_TRUE(dialog.startDrawing());
    ASSERT_TRUE(done.wait(20000));
    EXPECT_TRUE(done.first().first().toBool()) << dialog.status().toStdString();
    EXPECT_EQ(dialog.thingChanges().value(s("ball")), s("asset-1"));
    ASSERT_EQ(server.requests.size(), 1);
    const QString prompt = server.requests.first()
                               .body[s("contents")]
                               .toArray()[0]
                               .toObject()[s("parts")]
                               .toArray()[0]
                               .toObject()[s("text")]
                               .toString();
    EXPECT_TRUE(prompt.startsWith(s("a single ball"))) << prompt.toStdString();
    EXPECT_TRUE(prompt.contains(s("Do not show:")));
}

TEST(GeminiUi, DrawsACharacterInATPose)
{
    test::FakeGemini server;
    server.answer = [](const test::FakeGemini::Request&) {
        return std::pair{200, test::FakeGemini::imageAnswer(tPoseFigure())};
    };
    PictureCharacterDialog dialog(s("Nila"));
    auto* button = dialog.findChild<QPushButton*>(s("DrawWithGemini"));
    ASSERT_NE(button, nullptr);
    EXPECT_TRUE(button->isHidden()); // not turned on
    EXPECT_FALSE(dialog.drawWithGemini(s("a girl")));
    dialog.setOnline(settingsFor(server));
    EXPECT_FALSE(button->isHidden());
    QSignalSpy done(&dialog, &PictureCharacterDialog::geminiFinished);
    ASSERT_TRUE(dialog.drawWithGemini(s("a girl in a yellow t-shirt and blue jeans")));
    EXPECT_TRUE(dialog.isAskingGemini());
    ASSERT_TRUE(done.wait(20000));
    EXPECT_TRUE(done.first().first().toBool()) << dialog.geminiStatus().toStdString();
    ASSERT_EQ(dialog.count(), 1);
    const PictureCharacterDialog::Item item = dialog.item(0);
    EXPECT_EQ(qAlpha(item.image.pixel(0, 0)), 0); // the white is cut away
    EXPECT_TRUE(item.isRigged()) << "a T-pose finds its joints";
    EXPECT_TRUE(dialog.geminiStatus().contains(s("joints were found"))) << dialog.geminiStatus().toStdString();
    const QJsonObject body = server.requests.first().body;
    EXPECT_TRUE(body[s("contents")].toArray()[0].toObject()[s("parts")].toArray()[0].toObject()[s("text")]
                    .toString()
                    .contains(s("yellow t-shirt")));
    EXPECT_EQ(body[s("generationConfig")].toObject()[s("imageConfig")].toObject()[s("aspectRatio")].toString(),
              s("4:5"));

    // Blocked: the reason is shown and nothing is added.
    server.answer = [](const test::FakeGemini::Request&) {
        return std::pair{200, QByteArray(R"({"promptFeedback":{"blockReason":"SAFETY"}})")};
    };
    done.clear();
    ASSERT_TRUE(dialog.drawWithGemini(s("something")));
    ASSERT_TRUE(done.wait(20000));
    EXPECT_FALSE(done.first().first().toBool());
    EXPECT_EQ(dialog.count(), 1);
    EXPECT_TRUE(dialog.geminiStatus().contains(s("SAFETY")));
}

TEST(GeminiUi, ChoosesMotionsForUnknownVerbs)
{
    test::FakeGemini server;
    server.answer = [](const test::FakeGemini::Request& r) {
        // Answer only about the verbs asked.
        const QString asked = r.body[s("contents")].toArray()[0].toObject()[s("parts")].toArray()[0].toObject()[s("text")].toString();
        EXPECT_TRUE(asked.contains(s("juggles")));
        return std::pair{200, test::FakeGemini::textAnswer(s("{\"juggles\": \"wave\", \"ponders\": \"none\"}"))};
    };
    const story::Storyboard board =
        story::parseStory(s("Characters: Mia, Leo\nMia juggles.\nLeo ponders.")).board;
    CheckStoryDialog dialog(board, [](const QString&) { return nullptr; });
    auto* ask = dialog.findChild<QPushButton*>(s("CheckAskGemini"));
    ASSERT_NE(ask, nullptr);
    EXPECT_TRUE(ask->isHidden());
    QStringList verbs = dialog.missingVerbs();
    ASSERT_TRUE(verbs.contains(s("juggles"), Qt::CaseInsensitive)) << verbs.join(u',').toStdString();
    dialog.setOnline(settingsFor(server));
    EXPECT_FALSE(ask->isHidden());
    EXPECT_TRUE(ask->isEnabled());
    QSignalSpy done(&dialog, &CheckStoryDialog::geminiFinished);
    ASSERT_TRUE(dialog.askGemini());
    ASSERT_TRUE(done.wait(20000));
    EXPECT_TRUE(done.first().first().toBool()) << dialog.geminiStatus().toStdString();
    EXPECT_TRUE(dialog.changed());
    bool waved = false;
    for (const story::StoryBeat& b : dialog.board().scenes.first().beats)
        waved = waved || (b.character == s("Mia") && b.motion == s("wave"));
    EXPECT_TRUE(waved);
    EXPECT_FALSE(dialog.missingVerbs().contains(s("juggles"), Qt::CaseInsensitive));
    EXPECT_TRUE(dialog.geminiStatus().contains(s("1 moment"))) << dialog.geminiStatus().toStdString();
}
