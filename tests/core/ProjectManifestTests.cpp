#include "core/project/ProjectManifest.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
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

// Episodes (TD-050): saved in order; damaged entries are skipped, not fatal.
TEST(ProjectManifest, EpisodesRoundTrip)
{
    ProjectManifest m = sample();
    EXPECT_FALSE(m.toJson().contains(QStringLiteral("episodes"))); // none: not written
    const Episode one = makeEpisode(QStringLiteral("  Episode 1:   The shop "), {QStringLiteral("s1"), QStringLiteral("s2")});
    EXPECT_EQ(one.name, QStringLiteral("Episode 1: The shop"));
    EXPECT_FALSE(one.id.isEmpty());
    m.episodes = {one, makeEpisode(QStringLiteral("Episode 2"))};
    auto back = ProjectManifest::fromJson(m.toJson());
    ASSERT_TRUE(back.ok()) << back.error().toStdString();
    EXPECT_EQ(back.value().episodes, m.episodes);
    EXPECT_FALSE(back.value().unknownFields.contains(QStringLiteral("episodes")));

    // A missing id, a repeated id and repeated scenes.
    QJsonObject json = m.toJson();
    QJsonArray list = json.value(QStringLiteral("episodes")).toArray();
    list.append(QJsonObject{{QStringLiteral("name"), QStringLiteral("No id")}});
    list.append(QJsonObject{{QStringLiteral("id"), one.id}, {QStringLiteral("name"), QStringLiteral("Copy")}});
    list.append(QJsonObject{{QStringLiteral("id"), QStringLiteral("e3")},
                            {QStringLiteral("scenes"), QJsonArray{QStringLiteral("a"), QStringLiteral("a"), 5}}});
    json[QStringLiteral("episodes")] = list;
    auto damaged = ProjectManifest::fromJson(json);
    ASSERT_TRUE(damaged.ok());
    ASSERT_EQ(damaged.value().episodes.size(), 3);
    EXPECT_EQ(damaged.value().episodes.at(2).scenes, (QStringList{QStringLiteral("a")}));
    EXPECT_EQ(damaged.value().episodes.at(2).name, QStringLiteral("Episode 3")); // a name is given

    // Order: the episode's scenes that exist, then the others.
    const Episode e{QStringLiteral("e"), QStringLiteral("E"), {QStringLiteral("c"), QStringLiteral("gone"), QStringLiteral("a")}};
    const QStringList all{QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")};
    EXPECT_EQ(e.resolve(all), (QStringList{QStringLiteral("c"), QStringLiteral("a")}));
    EXPECT_EQ(e.arrange(all), (QStringList{QStringLiteral("c"), QStringLiteral("a"), QStringLiteral("b")}));
}
