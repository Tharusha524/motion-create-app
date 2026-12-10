#pragma once

#include "core/assets/AssetRecord.h"
#include "core/util/Result.h"

#include <QList>
#include <QString>
#include <QVariant>

#include <optional>

namespace cf {

class ProjectDatabase;

/// Manages the files a user imports into a project.
///
/// Imported files are copied into <project>/imported_assets/<category>/ so
/// a project folder is self-contained and can be moved or backed up as a
/// whole. Metadata lives in the project's SQLite database and is written
/// immediately (asset operations are not part of the manual "Save").
///
/// Threading: main thread only (uses the project's database connection).
class AssetManager {
public:
    AssetManager(QString projectRoot, ProjectDatabase& database);

    /// Copies a file into the project and registers it. If a file with the
    /// same content already exists, returns that record with duplicate=true
    /// (restoring its file first if it had gone missing).
    Result<ImportResult> importFile(const QString& sourcePath);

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
    Result<QString> copyIntoProject(const QString& sourcePath, AssetCategory category) const;
    Status updateRow(const QString& id, const QString& column, const QVariant& value);

    QString m_root;
    ProjectDatabase& m_db;
};

} // namespace cf
