#pragma once

#include "core/assets/AssetRecord.h"
#include "core/util/Result.h"

#include <QList>
#include <QString>
#include <QVariant>

#include <atomic>
#include <functional>
#include <optional>

class QFileInfo;

namespace cf {

class ProjectDatabase;

/// A file copied (and hashed) into the project's staging folder by
/// AssetManager::prepareImport, waiting for commitImport.
struct PreparedImport {
    QString sourcePath;  ///< Absolute path of the original file
    QString stagedPath;  ///< Temporary copy inside the project
    QString sha256;
    qint64 sizeBytes = 0;
    AssetCategory category = AssetCategory::Image;
};

/// Manages the files a user imports into a project.
///
/// Imported files are copied into <project>/imported_assets/<category>/ so
/// a project folder is self-contained and can be moved or backed up as a
/// whole. Metadata lives in the project's SQLite database and is written
/// immediately (asset operations are not part of the manual "Save").
///
/// Threading: main thread only (uses the project's database connection),
/// except the static prepareImport().
class AssetManager {
public:
    AssetManager(QString projectRoot, ProjectDatabase& database);

    /// Copies a file into the project and registers it. If a file with the
    /// same content already exists, returns that record with duplicate=true
    /// (restoring its file first if it had gone missing).
    Result<ImportResult> importFile(const QString& sourcePath);

    /// The slow half of an import: checks the file, then copies it into
    /// <project>/.cache/import/ while hashing it (one read of the source).
    /// Touches no database, so it is safe on a worker thread. cancel is
    /// checked between chunks; progress gets bytes copied so far.
    static Result<PreparedImport> prepareImport(const QString& projectRoot, const QString& sourcePath,
                                                const std::atomic_bool* cancel = nullptr,
                                                const std::function<void(qint64)>& progress = {});

    /// The fast half (main thread): registers the staged file, or discards it
    /// when the content is already in the library. The staged file is always
    /// moved or removed.
    Result<ImportResult> commitImport(const PreparedImport& prepared);

    /// Removes staged files left behind by an interrupted import.
    static void clearStaging(const QString& projectRoot);

    Result<QList<AssetRecord>> list(const AssetFilter& filter = {}) const;
    Result<std::optional<AssetRecord>> find(const QString& id) const;
    Result<std::optional<AssetRecord>> findBySha256(const QString& sha256) const;
    Result<int> count() const;

    /// Deletes the asset's file (if present) and its database row.
    Status remove(const QString& id);

    /// Assets whose files no longer exist in the project folder.
    Result<QList<AssetRecord>> findMissing() const;
    bool isMissing(const AssetRecord& record) const;

    /// Replaces the file of an asset (typically a missing one) with another
    /// file of the same category, keeping the asset's id, name and tags.
    Status relocate(const QString& id, const QString& newSourcePath);

    Status setFavorite(const QString& id, bool favorite);
    Status setTags(const QString& id, const QStringList& tags);
    Status rename(const QString& id, const QString& newName);

    /// Absolute path of the asset's file, or empty if the stored path would
    /// point outside the project folder.
    QString absolutePath(const AssetRecord& record) const;

    /// Category for a file name based on its extension, or nullopt if the
    /// type is not supported.
    static std::optional<AssetCategory> categoryForFile(const QString& fileName);
    static QStringList supportedExtensions();
    /// File dialog filter string, e.g. "Supported files (*.png *.jpg ...)".
    static QString fileDialogFilter();
    static QStringList normalizeTags(const QStringList& tags);

private:
    static Result<PreparedImport> prepareModelImport(const QString& projectRoot, const QFileInfo& src);
    Result<QString> copyIntoProject(const QString& sourcePath, AssetCategory category) const;
    /// Free file name in imported_assets/<category>/ based on sourceName.
    Result<QString> destinationFor(const QString& sourceName, AssetCategory category) const;
    Status updateRow(const QString& id, const QString& column, const QVariant& value);

    QString m_root;
    ProjectDatabase& m_db;
};

} // namespace cf
