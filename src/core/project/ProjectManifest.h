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
