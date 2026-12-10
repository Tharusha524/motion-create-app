#pragma once

#include "core/project/ProjectManifest.h"
#include "core/util/Result.h"

#include <QDateTime>
#include <QObject>
#include <QString>

#include <memory>
#include <optional>

class QLockFile;

namespace cf {

class AssetManager;
class ProjectDatabase;
class ThumbnailCache;

/// An open CartoonForge project folder.
///
/// A Project holds an exclusive lock on its folder for as long as it exists,
/// so the same project cannot be opened twice (by this or another process).
/// Destroying a Project never deletes its autosave data; that only happens
/// on save() or an explicit discardAutosave(), so data survives a crash.
class Project : public QObject {
    Q_OBJECT

public:
    /// Creates <parentDir>/<sanitized name>/ with the standard layout.
    /// Fails if that folder already exists and is not empty.
    static Result<std::unique_ptr<Project>> create(const QString& parentDir, const QString& name,
                                                   const VideoSettings& video, const QString& description = {});

    /// Opens a project from its folder or its project.json file.
    static Result<std::unique_ptr<Project>> open(const QString& path);

    /// Folder name used for a project with the given name.
    static QString folderNameFor(const QString& projectName);

    ~Project() override;

    QString rootPath() const { return m_root; }
    QString manifestPath() const;
    QString databasePath() const;
    QString autosaveManifestPath() const;

    const ProjectManifest& manifest() const { return m_manifest; }
    QString name() const { return m_manifest.name; }

    void setName(const QString& name);
    void setDescription(const QString& description);
    Status setVideoSettings(const VideoSettings& video);

    /// True when metadata changed since the last save.
    bool isDirty() const { return m_dirty; }

    /// Writes project.json atomically, keeps the previous version as
    /// project.json.bak, backs up project.db and clears autosave data.
    Status save();

    /// Copies the project (including unsaved changes) to a new folder with
    /// a new id and name, and returns the opened copy. The original folder
    /// is left as it was on disk.
    Result<std::unique_ptr<Project>> saveCopyAs(const QString& parentDir, const QString& newName) const;

    // --- Crash recovery -------------------------------------------------
    Status writeAutosave();
    bool hasRecoverableAutosave() const;
    std::optional<QDateTime> autosaveTimestampUtc() const;
    /// Replaces in-memory metadata with the autosaved version (marks dirty).
    Status recoverFromAutosave();
    void discardAutosave();

    ProjectDatabase& database() { return *m_db; }
    AssetManager& assets() { return *m_assets; }
    const AssetManager& assets() const { return *m_assets; }
    const ThumbnailCache& thumbnails() const { return *m_thumbnails; }

signals:
    void dirtyChanged(bool dirty);
    void metadataChanged();
    void saved();

private:
    Project(QString root, ProjectManifest manifest, std::unique_ptr<QLockFile> lock,
            std::unique_ptr<ProjectDatabase> db);

    static Result<std::unique_ptr<QLockFile>> acquireLock(const QString& root);
    void setDirty(bool dirty);

    QString m_root;
    ProjectManifest m_manifest;
    std::unique_ptr<QLockFile> m_lock;
    std::unique_ptr<ProjectDatabase> m_db;
    std::unique_ptr<AssetManager> m_assets;
    std::unique_ptr<ThumbnailCache> m_thumbnails;
    bool m_dirty = false;
};

} // namespace cf
