#pragma once

#include "core/project/ProjectFormat.h"
#include "core/story/Story.h"
#include "core/util/Result.h"

#include <QByteArray>
#include <QDateTime>
#include <QJsonObject>
#include <QStringList>
#include <QString>
#include <QUuid>

namespace cf {

/// Output video settings of a project. The whole animation engine will use
/// whole frames at this frame rate as its time unit.
struct VideoSettings {
    int width = 1920;
    int height = 1080;
    int fps = 24;

    friend bool operator==(const VideoSettings&, const VideoSettings&) = default;
};

inline constexpr int kMinVideoDimension = 16;
inline constexpr int kMaxVideoDimension = 8192;
inline constexpr int kMinFps = 1;
inline constexpr int kMaxFps = 120;

/// Which scenes make up the finished film, and in which order (Production
/// Studio). Scenes that are not mentioned follow at the end in library
/// order, so a new scene joins the film automatically.
struct FilmOrder {
    QStringList order;    ///< Scene ids in film order (ids of deleted scenes are ignored)
    QStringList excluded; ///< Scenes left out of the film

    bool isEmpty() const { return order.isEmpty() && excluded.isEmpty(); }
    /// The film's scene ids, given every scene id in library order.
    QStringList resolve(const QStringList& allSceneIds) const;
    /// Every scene id in display order (included or not).
    QStringList arrange(const QStringList& allSceneIds) const;

    friend bool operator==(const FilmOrder&, const FilmOrder&) = default;
};

/// An episode (TD-050): a named film of its own, made of chosen scenes in
/// order. Unlike the main film, a new scene does not join an episode by
/// itself.
struct Episode {
    QString id;         ///< Stable id (a UUID without braces)
    QString name;       ///< "Episode 1: The biscuit"
    QStringList scenes; ///< Scene ids in play order (ids of deleted scenes are ignored)

    /// The episode's scene ids that still exist, in order.
    QStringList resolve(const QStringList& allSceneIds) const;
    /// Every scene id: the episode's in order, then the others in library order.
    QStringList arrange(const QStringList& allSceneIds) const;

    friend bool operator==(const Episode&, const Episode&) = default;
};

inline constexpr int kMaxEpisodes = 200;
inline constexpr int kMaxEpisodeNameLength = 200;

/// A new episode with a fresh id.
Episode makeEpisode(const QString& name, const QStringList& sceneIds = {});

/// Checks dimensions (even numbers, required by H.264) and frame rate.
Status validateVideoSettings(const VideoSettings& video);

/// In-memory form of project.json.
///
/// Unknown top-level fields are kept in unknownFields and written back on
/// save, so opening a project in an older build does not drop data that a
/// newer build added (as long as the format version is still supported).
struct ProjectManifest {
    int formatVersion = format::kCurrentFormatVersion;
    QString appVersion;
    QUuid id;
    QString name;
    QString description;
    QDateTime createdUtc;
    QDateTime modifiedUtc;
    VideoSettings video;
    FilmOrder film;
    QList<Episode> episodes;    ///< TD-050; empty = only the main film
    story::StoryDocument story; ///< Story Studio text and storyboard (TD-022)
    QJsonObject unknownFields;

    QJsonObject toJson() const;
    QByteArray toJsonBytes() const;

    /// Validates and (if needed) migrates an older format version.
    static Result<ProjectManifest> fromJson(const QJsonObject& json);
    static Result<ProjectManifest> fromJsonBytes(const QByteArray& bytes);

    static Result<ProjectManifest> readFile(const QString& path);
    Status writeFile(const QString& path) const;
};

} // namespace cf
