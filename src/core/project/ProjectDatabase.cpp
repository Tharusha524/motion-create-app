#include "core/project/ProjectDatabase.h"

#include "core/project/ProjectFormat.h"

#include <QDir>
#include <QFile>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

namespace cf {

namespace {
const QString kDriver = QStringLiteral("QSQLITE");
}

ProjectDatabase::~ProjectDatabase() { close(); }

void ProjectDatabase::close()
{
    if (m_connectionName.isEmpty())
        return;
    {
        QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
        if (db.isOpen())
            db.close();
    }
    QSqlDatabase::removeDatabase(m_connectionName);
    m_connectionName.clear();
}

Result<std::unique_ptr<ProjectDatabase>> ProjectDatabase::open(const QString& path)
{
    if (!QSqlDatabase::isDriverAvailable(kDriver)) {
        return Status::failure(QStringLiteral("The SQLite database driver is not available. The installation may be "
                                              "incomplete (missing sqldrivers/qsqlite.dll)."));
    }

    std::unique_ptr<ProjectDatabase> self(new ProjectDatabase());
    self->m_path = path;
    self->m_connectionName = QStringLiteral("cf_project_%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(kDriver, self->m_connectionName);
        db.setDatabaseName(path);
        if (!db.open()) {
            return Status::failure(QStringLiteral("Could not open the project database \"%1\": %2")
                                       .arg(QDir::toNativeSeparators(path), db.lastError().text()));
        }
    }

    // WAL + synchronous=NORMAL avoids several disk flushes per transaction,
    // which costs ~250 ms per change on a laptop HDD. The database stays
    // consistent after an application crash; after a power cut the last few
    // transactions may roll back. See docs/TECHNICAL_DECISIONS.md (TD-007).
    const QStringList pragmas = {QStringLiteral("PRAGMA journal_mode = WAL"),
                                 QStringLiteral("PRAGMA synchronous = NORMAL"),
                                 QStringLiteral("PRAGMA foreign_keys = ON")};
    for (const QString& pragma : pragmas) {
        if (auto st = self->exec(pragma); !st.ok())
            return st;
    }
    if (auto st = self->migrate(); !st.ok())
        return st;
    return self;
}

QSqlDatabase ProjectDatabase::connection() const { return QSqlDatabase::database(m_connectionName, false); }

int ProjectDatabase::schemaVersion() const
{
    QSqlQuery q(connection());
    if (!q.exec(QStringLiteral("PRAGMA user_version")) || !q.next())
        return -1;
    return q.value(0).toInt();
}

Status ProjectDatabase::exec(const QString& sql)
{
    QSqlQuery q(connection());
    if (!q.exec(sql)) {
        return Status::failure(
            QStringLiteral("Database error: %1 (statement: %2)").arg(q.lastError().text(), sql.left(120)));
    }
    return Status::success();
}

Status ProjectDatabase::migrate()
{
    const int current = schemaVersion();
    if (current < 0)
        return Status::failure(QStringLiteral("The project database is damaged (cannot read its schema version)."));
    if (current > format::kCurrentSchemaVersion) {
        return Status::failure(QStringLiteral("The project database was created by a newer version of CartoonForge "
                                              "Studio (schema %1, this version supports %2). Please update the "
                                              "application.")
                                   .arg(current)
                                   .arg(format::kCurrentSchemaVersion));
    }
    if (current == format::kCurrentSchemaVersion)
        return Status::success();

    QSqlDatabase db = connection();
    if (!db.transaction())
        return Status::failure(QStringLiteral("Could not start a database transaction: %1").arg(db.lastError().text()));

    for (int next = current + 1; next <= format::kCurrentSchemaVersion; ++next) {
        if (auto st = applyMigration(next); !st.ok()) {
            db.rollback();
            return st;
        }
    }
    if (auto st = exec(QStringLiteral("PRAGMA user_version = %1").arg(format::kCurrentSchemaVersion)); !st.ok()) {
        db.rollback();
        return st;
    }
    if (!db.commit()) {
        const QString reason = db.lastError().text();
        db.rollback();
        return Status::failure(QStringLiteral("Could not update the project database: %1").arg(reason));
    }
    return Status::success();
}

Status ProjectDatabase::applyMigration(int toVersion)
{
    switch (toVersion) {
    case 1: {
        const QStringList statements = {
            QStringLiteral("CREATE TABLE assets ("
                           "  id           TEXT PRIMARY KEY,"
                           "  name         TEXT NOT NULL,"
                           "  category     TEXT NOT NULL,"
                           "  rel_path     TEXT NOT NULL UNIQUE,"
                           "  sha256       TEXT NOT NULL,"
                           "  size_bytes   INTEGER NOT NULL,"
                           "  source_path  TEXT NOT NULL DEFAULT '',"
                           "  imported_utc TEXT NOT NULL,"
                           "  favorite     INTEGER NOT NULL DEFAULT 0,"
                           "  tags         TEXT NOT NULL DEFAULT ''"
                           ")"),
            QStringLiteral("CREATE INDEX idx_assets_sha256 ON assets(sha256)"),
            QStringLiteral("CREATE INDEX idx_assets_category ON assets(category)"),
        };
        for (const QString& sql : statements) {
            if (auto st = exec(sql); !st.ok())
                return st;
        }
        return Status::success();
    }
    default:
        return Status::failure(QStringLiteral("Unknown database schema version %1.").arg(toVersion));
    }
}

Status ProjectDatabase::backupTo(const QString& targetPath)
{
    if (QFile::exists(targetPath) && !QFile::remove(targetPath)) {
        return Status::failure(
            QStringLiteral("Could not replace the old backup \"%1\".").arg(QDir::toNativeSeparators(targetPath)));
    }
    QString escaped = QDir::fromNativeSeparators(targetPath);
    escaped.replace(QLatin1Char('\''), QStringLiteral("''"));
    return exec(QStringLiteral("VACUUM INTO '%1'").arg(escaped));
}

} // namespace cf
