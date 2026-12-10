#include "core/project/ProjectManifest.h"

#include <QJsonDocument>
#include <QTimeZone>

#include <gtest/gtest.h>

using namespace cf;

namespace {

ProjectManifest sample()
{
    ProjectManifest m;
    m.appVersion = QStringLiteral("0.1.0");
    m.id = QUuid::createUuid();
    m.name = QStringLiteral("Jungle Adventure");
    m.description = QStringLiteral("A girl lost in the jungle");
    m.createdUtc = QDateTime(QDate(2026, 12, 1), QTime(10, 0), QTimeZone::UTC);
    m.modifiedUtc = QDateTime(QDate(2026, 12, 2), QTime(11, 30, 15, 250), QTimeZone::UTC);
    m.video = {1280, 720, 30};
    return m;
}

} // namespace

TEST(ProjectManifest, RoundTripPreservesAllFields)
{
    const ProjectManifest original = sample();
    auto parsed = ProjectManifest::fromJsonBytes(original.toJsonBytes());
    ASSERT_TRUE(parsed.ok()) << parsed.error().toStdString();
    const ProjectManifest& m = parsed.value();
    EXPECT_EQ(m.id, original.id);
    EXPECT_EQ(m.name, original.name);
    EXPECT_EQ(m.description, original.description);
    EXPECT_EQ(m.createdUtc, original.createdUtc);
    EXPECT_EQ(m.modifiedUtc, original.modifiedUtc);
    EXPECT_EQ(m.video, original.video);
    EXPECT_EQ(m.formatVersion, format::kCurrentFormatVersion);
}

TEST(ProjectManifest, WritesFormatIdentification)
{
    const QJsonObject json = sample().toJson();
    EXPECT_EQ(json.value(QStringLiteral("format")).toString(), format::kFormatId);
    EXPECT_EQ(json.value(QStringLiteral("formatVersion")).toInt(), format::kCurrentFormatVersion);
}

TEST(ProjectManifest, RejectsForeignJson)
{
    auto r = ProjectManifest::fromJsonBytes(R"({"hello": "world"})");
    ASSERT_FALSE(r.ok());
    EXPECT_TRUE(r.error().contains(QStringLiteral("not a CartoonForge")));
}

TEST(ProjectManifest, RejectsDamagedJson)
{
    auto r = ProjectManifest::fromJsonBytes("{ \"format\": ");
    ASSERT_FALSE(r.ok());
    EXPECT_TRUE(r.error().contains(QStringLiteral("damaged")));
}

TEST(ProjectManifest, RejectsNewerFormatVersion)
{
    QJsonObject json = sample().toJson();
    json[QStringLiteral("formatVersion")] = format::kCurrentFormatVersion + 1;
    auto r = ProjectManifest::fromJson(json);
    ASSERT_FALSE(r.ok());
    EXPECT_TRUE(r.error().contains(QStringLiteral("newer version")));
}

TEST(ProjectManifest, RejectsMissingIdOrName)
{
    QJsonObject json = sample().toJson();
    json.remove(QStringLiteral("id"));
    EXPECT_FALSE(ProjectManifest::fromJson(json).ok());

    json = sample().toJson();
    json[QStringLiteral("name")] = QStringLiteral("   ");
    EXPECT_FALSE(ProjectManifest::fromJson(json).ok());
}

TEST(ProjectManifest, RejectsInvalidVideoSettings)
{
    QJsonObject json = sample().toJson();
    QJsonObject video = json.value(QStringLiteral("video")).toObject();
    video[QStringLiteral("width")] = 1281; // odd width cannot be encoded as H.264
    json[QStringLiteral("video")] = video;
    EXPECT_FALSE(ProjectManifest::fromJson(json).ok());
}

TEST(ProjectManifest, PreservesUnknownFieldsForForwardCompatibility)
{
    QJsonObject json = sample().toJson();
    json[QStringLiteral("futureFeature")] = QJsonObject{{QStringLiteral("x"), 1}};
    auto r = ProjectManifest::fromJson(json);
    ASSERT_TRUE(r.ok());
    const QJsonObject written = r.value().toJson();
    EXPECT_EQ(written.value(QStringLiteral("futureFeature")).toObject().value(QStringLiteral("x")).toInt(), 1);
}

TEST(VideoSettings, Validation)
{
    EXPECT_TRUE(validateVideoSettings({1920, 1080, 24}).ok());
    EXPECT_TRUE(validateVideoSettings({1280, 720, 30}).ok());
    EXPECT_FALSE(validateVideoSettings({1921, 1080, 24}).ok());
    EXPECT_FALSE(validateVideoSettings({8, 8, 24}).ok());
    EXPECT_FALSE(validateVideoSettings({1920, 1080, 0}).ok());
    EXPECT_FALSE(validateVideoSettings({1920, 1080, 500}).ok());
}
