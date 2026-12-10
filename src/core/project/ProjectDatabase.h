#pragma once

#include "core/util/Result.h"

#include <QSqlDatabase>
#include <QString>

#include <memory>

namespace cf {

/// Owns the SQLite connection to a project's project.db and keeps its schema
/// up to date (schema version is stored in PRAGMA user_version).
///
/// Threading: a connection may only be used from the thread that opened it.
/// All project database access happens on the main (UI) thread.
class ProjectDatabase {
public:
    ~ProjectDatabase();
    ProjectDatabase(const ProjectDatabase&) = delete;
    ProjectDatabase& operator=(const ProjectDatabase&) = delete;

    /// Opens (or creates) the database and migrates it to the current schema.
    /// Fails if the file was created by a newer schema version.
    static Result<std::unique_ptr<ProjectDatabase>> open(const QString& path);

    QSqlDatabase connection() const;
    QString path() const { return m_path; }

    /// Current schema version, or -1 if it cannot be read.
    int schemaVersion() const;

    /// Executes a statement that returns no rows.
    Status exec(const QString& sql);

    /// Writes a consistent copy of the database to targetPath (overwriting it).
    Status backupTo(const QString& targetPath);

private:
    ProjectDatabase() = default;
    Status migrate();
    Status applyMigration(int toVersion);
    void close();

    QString m_connectionName;
    QString m_path;
};

} // namespace cf
