#include "core/project/ProjectManifest.h"

#include "core/util/FileUtils.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>

#include <algorithm>

namespace cf {

namespace {

namespace key {
const QString format = QStringLiteral("format");
const QString formatVersion = QStringLiteral("formatVersion");
const QString appVersion = QStringLiteral("appVersion");
const QString id = QStringLiteral("id");
const QString name = QStringLiteral("name");
const QString description = QStringLiteral("description");
const QString createdUtc = QStringLiteral("createdUtc");
const QString modifiedUtc = QStringLiteral("modifiedUtc");
const QString video = QStringLiteral("video");
const QString width = QStringLiteral("width");
const QString height = QStringLiteral("height");
const QString fps = QStringLiteral("fps");
const QString film = QStringLiteral("film");
const QString story = QStringLiteral("story");
const QString order = QStringLiteral("order");
const QString excluded = QStringLiteral("excluded");
const QString episodes = QStringLiteral("episodes");
const QString scenes = QStringLiteral("scenes");
} // namespace key

QString toIso(const QDateTime& dt) { return dt.isValid() ? dt.toUTC().toString(Qt::ISODateWithMs) : QString(); }

QDateTime fromIso(const QJsonValue& value)
{
    QDateTime dt = QDateTime::fromString(value.toString(), Qt::ISODateWithMs);
    if (!dt.isValid())
        dt = QDateTime::fromString(value.toString(), Qt::ISODate);
    return dt.isValid() ? dt.toUTC() : QDateTime();
}

// Migrations from older manifest versions go here, one step per version:
//   if (fromVersion == 1) { ...transform json to version 2...; fromVersion = 2; }
// Version 1 is the first released format, so there is nothing to migrate yet.
Status migrate(QJsonObject& /*json*/, int fromVersion)
{
    if (fromVersion == format::kCurrentFormatVersion)
        return Status::success();
    return Status::failure(QStringLiteral("No migration exists from project format version %1.").arg(fromVersion));
}

} // namespace

Status validateVideoSettings(const VideoSettings& video)
{
    auto badDimension = [](int v) { return v < kMinVideoDimension || v > kMaxVideoDimension; };
    if (badDimension(video.width) || badDimension(video.height)) {
        return Status::failure(QStringLiteral("Video size %1 × %2 is out of range (each side must be %3–%4 pixels).")
                                   .arg(video.width)
                                   .arg(video.height)
                                   .arg(kMinVideoDimension)
                                   .arg(kMaxVideoDimension));
    }
    if (video.width % 2 != 0 || video.height % 2 != 0) {
        return Status::failure(QStringLiteral("Video width and height must be even numbers (required for MP4 "
                                              "export). %1 × %2 is not allowed.")
                                   .arg(video.width)
                                   .arg(video.height));
    }
    if (video.fps < kMinFps || video.fps > kMaxFps) {
        return Status::failure(
            QStringLiteral("Frame rate %1 is out of range (%2–%3 fps).").arg(video.fps).arg(kMinFps).arg(kMaxFps));
    }
    return Status::success();
}

QJsonObject ProjectManifest::toJson() const
{
    QJsonObject json = unknownFields;
    json[key::format] = format::kFormatId;
    json[key::formatVersion] = format::kCurrentFormatVersion;
    json[key::appVersion] = appVersion;
    json[key::id] = id.toString(QUuid::WithoutBraces);
    json[key::name] = name;
    json[key::description] = description;
    json[key::createdUtc] = toIso(createdUtc);
    json[key::modifiedUtc] = toIso(modifiedUtc);

    QJsonObject v;
    v[key::width] = video.width;
    v[key::height] = video.height;
    v[key::fps] = video.fps;
    json[key::video] = v;
    if (!film.isEmpty()) {
        json[key::film] = QJsonObject{{key::order, QJsonArray::fromStringList(film.order)},
                                      {key::excluded, QJsonArray::fromStringList(film.excluded)}};
    } else {
        json.remove(key::film);
    }
    if (!episodes.isEmpty()) {
        QJsonArray list;
        for (const Episode& e : episodes)
            list.append(QJsonObject{{key::id, e.id}, {key::name, e.name},
                                    {key::scenes, QJsonArray::fromStringList(e.scenes)}});
        json[key::episodes] = list;
    } else {
        json.remove(key::episodes);
    }
    if (!story.isEmpty())
        json[key::story] = story.toJson();
    else if (!unknownFields.contains(key::story)) // a story this build could not read is kept as it was
        json.remove(key::story);
    return json;
}

QStringList FilmOrder::arrange(const QStringList& allSceneIds) const
{
    QStringList ids;
    for (const QString& id : order) {
        if (allSceneIds.contains(id) && !ids.contains(id))
            ids << id;
    }
    for (const QString& id : allSceneIds) {
        if (!ids.contains(id))
            ids << id;
    }
    return ids;
}

QStringList Episode::resolve(const QStringList& allSceneIds) const
{
    QStringList ids;
    for (const QString& id : scenes) {
        if (allSceneIds.contains(id) && !ids.contains(id))
            ids << id;
    }
    return ids;
}

QStringList Episode::arrange(const QStringList& allSceneIds) const
{
    QStringList ids = resolve(allSceneIds);
    for (const QString& id : allSceneIds) {
        if (!ids.contains(id))
            ids << id;
    }
    return ids;
}

Episode makeEpisode(const QString& name, const QStringList& sceneIds)
{
    return Episode{QUuid::createUuid().toString(QUuid::WithoutBraces), name.simplified().left(kMaxEpisodeNameLength),
                   sceneIds};
}

QStringList FilmOrder::resolve(const QStringList& allSceneIds) const
{
    QStringList ids = arrange(allSceneIds);
    ids.removeIf([this](const QString& id) { return excluded.contains(id); });
    return ids;
}

QByteArray ProjectManifest::toJsonBytes() const { return QJsonDocument(toJson()).toJson(QJsonDocument::Indented); }

Result<ProjectManifest> ProjectManifest::fromJson(const QJsonObject& input)
{
    QJsonObject json = input;

    if (json.value(key::format).toString() != format::kFormatId) {
        return Status::failure(
            QStringLiteral("This file is not a CartoonForge Studio project (the \"format\" field is missing or wrong)."));
    }

    const QJsonValue versionValue = json.value(key::formatVersion);
    const int version = versionValue.isDouble() ? versionValue.toInt(-1) : -1;
    if (version < 1)
        return Status::failure(QStringLiteral("The project file has a missing or invalid format version."));
    if (version > format::kCurrentFormatVersion) {
        return Status::failure(QStringLiteral("This project was saved by a newer version of CartoonForge Studio "
                                              "(project format %1). This version can open format %2 or older. "
                                              "Please update the application.")
                                   .arg(version)
                                   .arg(format::kCurrentFormatVersion));
    }
    if (version < format::kCurrentFormatVersion) {
        if (auto st = migrate(json, version); !st.ok())
            return st;
    }

    ProjectManifest m;
    m.formatVersion = format::kCurrentFormatVersion;
    m.appVersion = json.value(key::appVersion).toString();

    m.id = QUuid::fromString(json.value(key::id).toString());
    if (m.id.isNull())
        return Status::failure(QStringLiteral("The project file has no valid project id."));

    m.name = json.value(key::name).toString().trimmed();
    if (m.name.isEmpty())
        return Status::failure(QStringLiteral("The project file has no project name."));

    m.description = json.value(key::description).toString();

    // Timestamps are informational; a damaged value must not lock users out.
    m.createdUtc = fromIso(json.value(key::createdUtc));
    m.modifiedUtc = fromIso(json.value(key::modifiedUtc));
    if (!m.modifiedUtc.isValid())
        m.modifiedUtc = m.createdUtc;

    const QJsonObject v = json.value(key::video).toObject();
    m.video.width = v.value(key::width).toInt(0);
    m.video.height = v.value(key::height).toInt(0);
    m.video.fps = v.value(key::fps).toInt(0);
    if (auto st = validateVideoSettings(m.video); !st.ok())
        return Status::failure(QStringLiteral("The project's video settings are invalid: %1").arg(st.error()));

    const QJsonObject film = json.value(key::film).toObject();
    for (const QJsonValue& id : film.value(key::order).toArray())
        m.film.order << id.toString();
    for (const QJsonValue& id : film.value(key::excluded).toArray())
        m.film.excluded << id.toString();
    m.film.order.removeAll(QString());
    m.film.excluded.removeAll(QString());

    // Episodes: a damaged entry is skipped rather than refusing the project.
    for (const QJsonValue& v : json.value(key::episodes).toArray()) {
        const QJsonObject o = v.toObject();
        Episode e;
        e.id = o.value(key::id).toString();
        e.name = o.value(key::name).toString().simplified().left(kMaxEpisodeNameLength);
        for (const QJsonValue& id : o.value(key::scenes).toArray()) {
            if (const QString s = id.toString(); !s.isEmpty() && !e.scenes.contains(s))
                e.scenes << s;
        }
        if (e.id.isEmpty() || std::any_of(m.episodes.begin(), m.episodes.end(),
                                          [&](const Episode& x) { return x.id == e.id; }))
            continue;
        if (e.name.isEmpty())
            e.name = QStringLiteral("Episode %1").arg(m.episodes.size() + 1);
        m.episodes << e;
        if (m.episodes.size() == kMaxEpisodes)
            break;
    }

    if (json.contains(key::story)) {
        auto story = story::StoryDocument::fromJson(json.value(key::story).toObject());
        if (story.ok())
            m.story = std::move(story).value();
        else // keep it unchanged rather than lose it; the Story Studio starts empty
            m.unknownFields.insert(key::story, json.value(key::story));
    }

    static const QStringList known = {key::format,      key::formatVersion, key::appVersion,
                                      key::id,          key::name,          key::description,
                                      key::createdUtc,  key::modifiedUtc,   key::video,
                                      key::film,        key::story,         key::episodes};
    for (auto it = json.constBegin(); it != json.constEnd(); ++it) {
        if (!known.contains(it.key()))
            m.unknownFields.insert(it.key(), it.value());
    }
    return m;
}

Result<ProjectManifest> ProjectManifest::fromJsonBytes(const QByteArray& bytes)
{
    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &error);
    if (error.error != QJsonParseError::NoError) {
        return Status::failure(QStringLiteral("The project file is damaged (JSON error at byte %1: %2).")
                                   .arg(error.offset)
                                   .arg(error.errorString()));
    }
    if (!doc.isObject())
        return Status::failure(QStringLiteral("The project file is damaged (expected a JSON object)."));
    return fromJson(doc.object());
}

Result<ProjectManifest> ProjectManifest::readFile(const QString& path)
{
    auto bytes = fs::readFile(path, 16ll * 1024 * 1024);
    if (!bytes.ok())
        return bytes.status();
    return fromJsonBytes(bytes.value());
}

Status ProjectManifest::writeFile(const QString& path) const { return fs::writeFileAtomic(path, toJsonBytes()); }

} // namespace cf
