// The optional Gemini helper (TD-053), against a stand-in server.
#include "core/online/Gemini.h"
#include "core/settings/AppSettings.h"
#include "core/util/Secret.h"
#include "support/FakeGemini.h"
#include "support/TestSupport.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTest>

#include <gtest/gtest.h>

#include <iostream>

using namespace cf;
using namespace cf::online;

namespace {

QString s(const char* text) { return QString::fromUtf8(text); }

GeminiSettings settingsFor(const test::FakeGemini& server)
{
    GeminiSettings g;
    g.enabled = true;
    g.apiKey = s("test-key-123");
    g.baseUrl = server.baseUrl();
    return g;
}

/// Runs a job to the end; its result.
Status run(GeminiJob& job)
{
    QSignalSpy done(&job, &GeminiJob::finished);
    job.start();
    if (!done.wait(20000))
        return Status::failure(s("no answer"));
    return done.first().first().value<Status>();
}

} // namespace

TEST(Gemini, RequestsAreWrittenRight)
{
    GeminiSettings g;
    EXPECT_FALSE(g.usable());
    g.enabled = true;
    EXPECT_FALSE(g.usable()); // no key
    g.apiKey = s(" k ");
    EXPECT_TRUE(g.usable());
    EXPECT_EQ(endpoint(g, s("gemini-x")).toString(),
              s("https://generativelanguage.googleapis.com/v1beta/models/gemini-x:generateContent"));
    EXPECT_FALSE(endpoint(g, s("gemini-x")).toString().contains(s("key=")));

    EXPECT_EQ(aspectRatioFor(QSize(1920, 1080)), s("16:9"));
    EXPECT_EQ(aspectRatioFor(QSize(1080, 1920)), s("9:16"));
    EXPECT_EQ(aspectRatioFor(QSize(1000, 1010)), s("1:1"));
    EXPECT_EQ(aspectRatioFor(QSize(4, 5)), s("4:5"));
    EXPECT_EQ(aspectRatioFor(QSize(2560, 1080)), s("21:9"));

    const QJsonObject image = imageRequest(s("a red cup"), QSize(512, 512));
    EXPECT_EQ(image[s("contents")].toArray()[0].toObject()[s("parts")].toArray()[0].toObject()[s("text")].toString(),
              s("a red cup"));
    const QJsonObject config = image[s("generationConfig")].toObject();
    EXPECT_EQ(config[s("responseModalities")].toArray().first().toString(), s("IMAGE"));
    EXPECT_EQ(config[s("imageConfig")].toObject()[s("aspectRatio")].toString(), s("1:1"));
    const QJsonObject edit = imageRequest(s("add a hat"), QSize(512, 512), test::FakeGemini::redPicture());
    const QJsonObject inline_ =
        edit[s("contents")].toArray()[0].toObject()[s("parts")].toArray()[1].toObject()[s("inlineData")].toObject();
    EXPECT_EQ(inline_[s("mimeType")].toString(), s("image/png"));
    EXPECT_FALSE(QImage::fromData(QByteArray::fromBase64(inline_[s("data")].toString().toLatin1())).isNull());

    EXPECT_FALSE(textRequest(s("hi")).contains(s("generationConfig")));
    EXPECT_EQ(textRequest(s("hi"), true)[s("generationConfig")].toObject()[s("responseMimeType")].toString(),
              s("application/json"));

    const QString person = characterPrompt(s("  a girl\nin a yellow   dress "));
    EXPECT_TRUE(person.contains(s("a girl in a yellow dress"))) << person.toStdString();
    EXPECT_TRUE(person.contains(s("T-pose")));
    EXPECT_TRUE(person.contains(s("white background")));
}

TEST(Gemini, AnswersAndErrorsAreRead)
{
    // A picture after a text part.
    auto image = imageFromResponse(test::FakeGemini::imageAnswer(test::FakeGemini::redPicture()));
    ASSERT_TRUE(image.ok()) << image.error().toStdString();
    EXPECT_EQ(image.value().size(), QSize(64, 64));
    EXPECT_FALSE(imageFromResponse(test::FakeGemini::textAnswer(s("No picture, sorry."))).ok());
    // Blocked: the reason is said.
    auto blocked = imageFromResponse(R"({"promptFeedback":{"blockReason":"SAFETY"}})");
    ASSERT_FALSE(blocked.ok());
    EXPECT_TRUE(blocked.error().contains(s("SAFETY")));
    auto unsafe = imageFromResponse(test::FakeGemini::candidate({}, s("IMAGE_SAFETY")));
    ASSERT_FALSE(unsafe.ok());
    EXPECT_TRUE(unsafe.error().contains(s("blocked")));
    EXPECT_FALSE(imageFromResponse("not json").ok());

    auto text = textFromResponse(test::FakeGemini::textAnswer(s("  OK ")));
    ASSERT_TRUE(text.ok());
    EXPECT_EQ(text.value(), s("OK"));

    EXPECT_TRUE(errorMessage(400, test::FakeGemini::errorAnswer(400, s("INVALID_ARGUMENT"),
                                                                 s("API key not valid. Please pass a valid API key."),
                                                                 s("API_KEY_INVALID")),
                             s("m"))
                    .contains(s("did not accept the API key")));
    EXPECT_TRUE(errorMessage(429, test::FakeGemini::errorAnswer(429, s("RESOURCE_EXHAUSTED"), s("quota")), s("m"))
                    .contains(s("limit")));
    EXPECT_TRUE(errorMessage(404, {}, s("gemini-old")).contains(s("gemini-old")));
    EXPECT_TRUE(errorMessage(0, {}, s("m")).contains(s("online")));
    EXPECT_TRUE(errorMessage(403, {}, s("m")).contains(s("refused")));
    EXPECT_TRUE(errorMessage(503, {}, s("m")).contains(s("busy")));

    // Motions for verbs: fenced JSON, unknown verbs and motions left out.
    const QHash<QString, QString> m = motionsFromAnswer(
        s("```json\n{\"scolds\": \"point\", \"Juggles\": \"WAVE\", \"sneezes\": \"none\", \"dances\": \"moonwalk\", "
          "\"other\": \"jump\"}\n```"),
        {s("scolds"), s("juggles"), s("sneezes"), s("dances")}, {s("point"), s("wave"), s("jump")});
    EXPECT_EQ(m, (QHash<QString, QString>{{s("scolds"), s("point")}, {s("juggles"), s("wave")}}));
    EXPECT_TRUE(motionPrompt({s("scolds")}, {{s("point"), s("Point")}}).contains(s("point (Point)")));
}

TEST(Gemini, JobsTalkToTheServer)
{
    test::FakeGemini server;
    const GeminiSettings g = settingsFor(server);

    GeminiJob drawing(g, GeminiJob::Kind::Image, imageRequest(s("a ball"), QSize(512, 512)));
    ASSERT_TRUE(run(drawing).ok());
    EXPECT_EQ(drawing.image().size(), QSize(64, 64));
    ASSERT_EQ(server.requests.size(), 1);
    // The key goes in a header, never in the address; the model is in the path.
    EXPECT_EQ(server.requests.first().apiKey, s("test-key-123"));
    EXPECT_EQ(server.requests.first().path, s("/v1beta/models/%1:generateContent").arg(kDefaultImageModel));
    EXPECT_FALSE(server.requests.first().path.contains(s("key")));

    server.answer = [](const test::FakeGemini::Request&) {
        return std::pair{200, test::FakeGemini::textAnswer(s("OK"))};
    };
    GeminiJob asking(g, GeminiJob::Kind::Text, textRequest(s("Say OK")));
    ASSERT_TRUE(run(asking).ok());
    EXPECT_EQ(asking.text(), s("OK"));
    EXPECT_TRUE(server.requests.last().path.contains(kDefaultTextModel));

    server.answer = [](const test::FakeGemini::Request&) {
        return std::pair{429, test::FakeGemini::errorAnswer(429, s("RESOURCE_EXHAUSTED"), s("quota"))};
    };
    GeminiJob limited(g, GeminiJob::Kind::Text, textRequest(s("Say OK")));
    const Status st = run(limited);
    ASSERT_FALSE(st.ok());
    EXPECT_TRUE(st.error().contains(s("limit"))) << st.error().toStdString();
    EXPECT_FALSE(st.error().contains(s("test-key-123")));

    // Turned off or no key: nothing is sent.
    GeminiSettings off = g;
    off.enabled = false;
    const int before = int(server.requests.size());
    GeminiJob refused(off, GeminiJob::Kind::Text, textRequest(s("Say OK")));
    EXPECT_FALSE(run(refused).ok());
    EXPECT_EQ(server.requests.size(), before);

    // Nobody there: a plain message.
    GeminiSettings away = g;
    away.baseUrl = s("http://127.0.0.1:1/v1beta");
    GeminiJob nowhere(away, GeminiJob::Kind::Text, textRequest(s("Say OK")));
    const Status gone = run(nowhere);
    ASSERT_FALSE(gone.ok());
    EXPECT_TRUE(gone.error().contains(s("reached"))) << gone.error().toStdString();
}

TEST(Gemini, TheKeyIsStoredEncrypted)
{
    auto sealed = secret::protect(s("AIza-secret-key"));
    ASSERT_TRUE(sealed.ok()) << sealed.error().toStdString();
    EXPECT_FALSE(sealed.value().contains(s("secret")));
    auto opened = secret::unprotect(sealed.value());
    ASSERT_TRUE(opened.ok());
    EXPECT_EQ(opened.value(), s("AIza-secret-key"));
    EXPECT_FALSE(secret::unprotect(s("bm90IGEgcmVhbCBibG9i")).ok());
    EXPECT_EQ(secret::protect(QString()).value(), QString());

    auto dir = test::makeTempDir();
    const QString ini = QDir(dir->path()).filePath(s("settings.ini"));
    auto settings = AppSettings::createAt(ini);
    EXPECT_FALSE(settings->geminiEnabled());
    EXPECT_FALSE(settings->hasGeminiKey());
    EXPECT_EQ(settings->geminiImageModel(), kDefaultImageModel);
    QSignalSpy changed(settings.get(), &AppSettings::onlineSettingsChanged);
    ASSERT_TRUE(settings->setGeminiKey(s("  AIza-secret-key  ")).ok());
    settings->setGeminiEnabled(true);
    settings->setGeminiImageModel(s("gemini-nano-banana-2.1"));
    settings->sync();
    EXPECT_EQ(changed.size(), 3);
    EXPECT_EQ(settings->geminiKey(), s("AIza-secret-key"));
    const GeminiSettings g = settings->geminiSettings();
    EXPECT_TRUE(g.usable());
    EXPECT_EQ(g.imageModel, s("gemini-nano-banana-2.1"));
    QFile f(ini);
    ASSERT_TRUE(f.open(QIODevice::ReadOnly));
    const QByteArray file = f.readAll();
    EXPECT_FALSE(file.contains("AIza-secret-key")) << "the key is not in the settings file as text";
    EXPECT_TRUE(file.contains("geminiKeyProtected"));
    f.close();
    ASSERT_TRUE(settings->setGeminiKey(QString()).ok());
    EXPECT_FALSE(settings->hasGeminiKey());
}

// Talks to Google itself when CF_TEST_GEMINI_HTTPS is set: a made-up key
// must be refused with a plain message (checks HTTPS works). With a real
// key in CF_TEST_GEMINI_KEY it also draws a ball and asks a question (this
// may cost a little money); CF_TEST_GEMINI_OUT keeps the picture.
TEST(Gemini, RealService)
{
    if (qEnvironmentVariable("CF_TEST_GEMINI_HTTPS").isEmpty() && qEnvironmentVariable("CF_TEST_GEMINI_KEY").isEmpty())
        GTEST_SKIP() << "set CF_TEST_GEMINI_HTTPS=1 (and CF_TEST_GEMINI_KEY for real requests)";
    GeminiSettings g;
    g.enabled = true;
    g.apiKey = s("not-a-real-key");
    GeminiJob refused(g, GeminiJob::Kind::Text, textRequest(s("Reply with the single word OK.")));
    const Status st = run(refused);
    ASSERT_FALSE(st.ok());
    std::cout << "made-up key: " << st.error().toStdString() << "\n";
    EXPECT_TRUE(st.error().contains(s("API key"))) << "Google answered over HTTPS";

    const QString key = qEnvironmentVariable("CF_TEST_GEMINI_KEY");
    if (key.isEmpty())
        return;
    g.apiKey = key;
    GeminiJob asking(g, GeminiJob::Kind::Text, textRequest(s("Reply with the single word OK.")));
    ASSERT_TRUE(run(asking).ok());
    std::cout << "text answer: " << asking.text().toStdString() << "\n";
    GeminiJob drawing(g, GeminiJob::Kind::Image,
                      imageRequest(s("a single red ball, 2D cartoon, plain white background"), QSize(512, 512)));
    const Status drawn = run(drawing);
    ASSERT_TRUE(drawn.ok()) << drawn.error().toStdString();
    std::cout << "picture: " << drawing.image().width() << "x" << drawing.image().height() << "\n";
    if (const QString out = qEnvironmentVariable("CF_TEST_GEMINI_OUT"); !out.isEmpty())
        drawing.image().save(out);
}
