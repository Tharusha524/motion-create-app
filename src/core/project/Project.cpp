#include "core/project/Project.h"

#include "core/Version.h"
#include "core/assets/AssetManager.h"
#include "core/assets/ThumbnailCache.h"
#include "core/project/ProjectDatabase.h"
#include "core/project/ProjectFormat.h"
#include "core/util/FileUtils.h"
#include "core/util/Logging.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QTimeZone>

namespace cf {

namespace {

QString native(const QString& p) { return QDir::toNativeSeparators(p); }

bool isNonEmptyDir(const QString& path)
{
    const QDir dir(path);
    return dir.exists() && !dir.isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
}

/// Validates the name and target folder shared by create() and saveCopyAs().
Result<QString> prepareTargetFolder(const QString& parentDir, const QString& name)
{
    if (name.trimmed().isEmpty())
        return Status::failure(QStringLiteral("Please enter a project name."));
    if (parentDir.trimmed().isEmpty())
        return Status::failure(QStringLiteral("Please choose a location for the project."));

    const QString folder = Project::folderNameFor(name);
    if (folder.isEmpty())
        return Status::failure(QStringLiteral("The project name must contain letters or numbers."));

    if (auto st = fs::ensureDir(parentDir); !st.ok())
        return st;

    const QString root = QDir::cleanPath(QDir(parentDir).absoluteFilePath(folder));
    const QFileInfo info(root);
    if (info.exists() && !info.isDir())
        return Status::failure(QStringLiteral("A file named \"%1\" already exists at that location.").arg(folder));
    if (isNonEmptyDir(root)) {
        return Status::failure(QStringLiteral("A folder named \"%1\" already exists in \"%2\". Choose a different "
                                              "name or location.")
                                   .arg(folder, native(parentDir)));
    }
    return root;
}

/// Removes a folder created during a failed operation.
void cleanupFolder(const QString& root, bool existedBefore)
{
    QDir dir(root);
    if (!dir.removeRecursively())
        qCWarning(lcProject) << "Could not clean up after a failed operation:" << root;
    if (existedBefore)
        QDir().mkpath(root);
}

} // namespace

Project::Project(QString root, ProjectManifest manifest, std::unique_ptr<QLockFile> lock,
                 std::unique_ptr<ProjectDatabase> db)
    : m_root(std::move(root))
    , m_manifest(std::move(manifest))
    , m_lock(std::move(lock))
    , m_db(std::move(db))
{
    m_assets = std::make_unique<AssetManager>(m_root, *m_db);
    m_thumbnails = std::make_unique<ThumbnailCache>(
        QDir(m_root).filePath(format::kCacheDir + QStringLiteral("/thumbnails")));
}

Project::~Project()
{
    // Order matters: the asset manager refers to the database.
    m_thumbnails.reset();
    m_assets.reset();
    m_db.reset();
    if (m_lock)
        m_lock->unlock();
}

QString Project::folderNameFor(const QString& projectName) { return fs::sanitizeFileName(projectName.trimmed()); }

QString Project::manifestPath() const { return QDir(m_root).filePath(format::kManifestFile); }
QString Project::databasePath() const { return QDir(m_root).filePath(format::kDatabaseFile); }
QString Project::autosaveManifestPath() const
{
    return QDir(m_root).filePath(format::kAutosaveDir + QLatin1Char('/') + format::kManifestFile);
}

Result<std::unique_ptr<QLockFile>> Project::acquireLock(const QString& root)
{
    auto lock = std::make_unique<QLockFile>(QDir(root).filePath(format::kLockFile));
    lock->setStaleLockTime(0); // held for the whole session; staleness = owner process gone
    if (lock->tryLock(0))
        return std::move(lock);

    switch (lock->error()) {
    case QLockFile::LockFailedError: {
        qint64 pid = 0;
        QString host;
        QString app;
        lock->getLockInfo(&pid, &host, &app);
        return Status::failure(QStringLiteral("This project is already open in CartoonForge Studio (process %1). "
                                              "Close it there before opening it again.")
                                   .arg(pid));
    }
    case QLockFile::PermissionError:
        return Status::failure(QStringLiteral("CartoonForge Studio cannot write to \"%1\". Projects must be stored "
                                              "in a folder you have permission to modify.")
                                   .arg(native(root)));
    default:
        return Status::failure(QStringLiteral("Could not lock the project folder \"%1\".").arg(native(root)));
    }
}

Result<std::unique_ptr<Project>> Project::create(const QString& parentDir, const QString& name,
                                                 const VideoSettings& video, const QString& description)
{
    if (auto st = validateVideoSettings(video); !st.ok())
        return st;

    auto target = prepareTargetFolder(parentDir, name);
    if (!target.ok())
        return target.status();
    const QString root = target.value();
    const bool existed = QFileInfo(root).isDir();

    for (const QString& folder : format::kStandardFolders) {
        if (auto st = fs::ensureDir(QDir(root).filePath(folder)); !st.ok()) {
            cleanupFolder(root, existed);
            return st;
        }
    }

    ProjectManifest manifest;
    manifest.appVersion = app::version();
    manifest.id = QUuid::createUuid();
    manifest.name = name.trimmed();
    manifest.description = description.trimmed();
    manifest.createdUtc = QDateTime::currentDateTimeUtc();
    manifest.modifiedUtc = manifest.createdUtc;
    manifest.video = video;

    if (auto st = manifest.writeFile(QDir(root).filePath(format::kManifestFile)); !st.ok()) {
        cleanupFolder(root, existed);
        return st;
    }

    auto lock = acquireLock(root);
    if (!lock.ok()) {
        cleanupFolder(root, existed);
        return lock.status();
    }

    auto db = ProjectDatabase::open(QDir(root).filePath(format::kDatabaseFile));
    if (!db.ok()) {
        lock.value()->unlock();
        cleanupFolder(root, existed);
        return db.status();
    }

    qCInfo(lcProject) << "Created project" << manifest.name << "at" << root;
    return std::unique_ptr<Project>(
        new Project(root, std::move(manifest), std::move(lock).value(), std::move(db).value()));
}

Result<std::unique_ptr<Project>> Project::open(const QString& path)
{
    if (path.trimmed().isEmpty())
        return Status::failure(QStringLiteral("No project path was given."));

    const QFileInfo info(path);
    QString root;
    if (info.isDir()) {
        root = info.absoluteFilePath();
    } else if (info.isFile() && info.fileName().compare(format::kManifestFile, Qt::CaseInsensitive) == 0) {
        root = info.absolutePath();
    } else if (!info.exists()) {
        return Status::failure(QStringLiteral("The project could not be found at \"%1\". It may have been moved or "
                                              "deleted.")
                                   .arg(native(path)));
    } else {
        return Status::failure(QStringLiteral("\"%1\" is not a CartoonForge project. Select the project's "
                                              "project.json file or its folder.")
                                   .arg(native(path)));
    }
    root = QDir::cleanPath(root);

    const QString manifestFile = QDir(root).filePath(format::kManifestFile);
    if (!QFileInfo::exists(manifestFile)) {
        return Status::failure(QStringLiteral("\"%1\" is not a CartoonForge project (project.json is missing).")
                                   .arg(native(root)));
    }

    auto manifest = ProjectManifest::readFile(manifestFile);
    if (!manifest.ok()) {
        QString message = manifest.error();
        if (QFileInfo::exists(QDir(root).filePath(format::kManifestBackupFile))) {
            message += QStringLiteral("\n\nA backup of the previous save exists (project.json.bak). Rename it to "
                                      "project.json to restore that version.");
        }
        return Status::failure(message);
    }

    auto lock = acquireLock(root);
    if (!lock.ok())
        return lock.status();

    const QString dbFile = QDir(root).filePath(format::kDatabaseFile);
    if (!QFileInfo::exists(dbFile)) {
        QString message = QStringLiteral("The project database (project.db) is missing from \"%1\".").arg(native(root));
        const QString backup = QDir(root).filePath(format::kBackupDir + QLatin1Char('/') + format::kDatabaseBackupFile);
        if (QFileInfo::exists(backup)) {
            message += QStringLiteral("\n\nA backup exists at \"%1\". Copy it to project.db to restore it.")
                           .arg(native(backup));
        }
        return Status::failure(message);
    }

    auto db = ProjectDatabase::open(dbFile);
    if (!db.ok())
        return db.status();

    // Repair: recreate standard folders the user may have deleted.
    for (const QString& folder : format::kStandardFolders) {
        if (auto st = fs::ensureDir(QDir(root).filePath(folder)); !st.ok())
            qCWarning(lcProject) << st.error();
    }

    qCInfo(lcProject) << "Opened project" << manifest.value().name << "at" << root;
    return std::unique_ptr<Project>(
        new Project(root, std::move(manifest).value(), std::move(lock).value(), std::move(db).value()));
}

void Project::setDirty(bool dirty)
{
    if (m_dirty == dirty)
        return;
    m_dirty = dirty;
    emit dirtyChanged(dirty);
}

void Project::setName(const QString& name)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty() || trimmed == m_manifest.name)
        return;
    m_manifest.name = trimmed;
    setDirty(true);
    emit metadataChanged();
}

void Project::setDescription(const QString& description)
{
    if (description == m_manifest.description)
        return;
    m_manifest.description = description;
    setDirty(true);
    emit metadataChanged();
}

Status Project::setVideoSettings(const VideoSettings& video)
{
    if (auto st = validateVideoSettings(video); !st.ok())
        return st;
    if (video == m_manifest.video)
        return Status::success();
    m_manifest.video = video;
    setDirty(true);
    emit metadataChanged();
    return Status::success();
}

Status Project::save()
{
    ProjectManifest toWrite = m_manifest;
    toWrite.modifiedUtc = QDateTime::currentDateTimeUtc();
    toWrite.appVersion = app::version();

    const QString manifestFile = manifestPath();
    const QString manifestBackup = QDir(m_root).filePath(format::kManifestBackupFile);
    if (QFileInfo::exists(manifestFile)) {
        QFile::remove(manifestBackup);
        if (!QFile::copy(manifestFile, manifestBackup))
            qCWarning(lcProject) << "Could not back up the previous project.json to" << manifestBackup;
    }

    if (auto st = toWrite.writeFile(manifestFile); !st.ok())
        return st;
    m_manifest = toWrite;

    const QString backupDir = QDir(m_root).filePath(format::kBackupDir);
    if (auto st = fs::ensureDir(backupDir); st.ok()) {
        if (auto b = m_db->backupTo(QDir(backupDir).filePath(format::kDatabaseBackupFile)); !b.ok())
            qCWarning(lcProject) << "Database backup failed:" << b.error();
    } else {
        qCWarning(lcProject) << "Could not create backup folder:" << st.error();
    }

    discardAutosave();
    setDirty(false);
    emit metadataChanged();
    emit saved();
    qCInfo(lcProject) << "Saved project" << m_manifest.name;
    return Status::success();
}

Result<std::unique_ptr<Project>> Project::saveCopyAs(const QString& parentDir, const QString& newName) const
{
    auto target = prepareTargetFolder(parentDir, newName);
    if (!target.ok())
        return target.status();
    const QString dest = target.value();

    if (dest.compare(m_root, Qt::CaseInsensitive) == 0 || fs::isPathInside(m_root, dest))
        return Status::failure(QStringLiteral("A copy cannot be saved inside the current project folder."));

    const bool existed = QFileInfo(dest).isDir();
    const QStringList exclude = {format::kLockFile,     format::kDatabaseFile,       format::kAutosaveDir,
                                 format::kCacheDir,     format::kBackupDir,          format::kManifestFile,
                                 format::kManifestBackupFile, QStringLiteral("project.db-journal"),
                                 QStringLiteral("project.db-wal"), QStringLiteral("project.db-shm")};

    if (auto st = fs::copyDirectory(m_root, dest, exclude); !st.ok()) {
        cleanupFolder(dest, existed);
        return st;
    }
    if (auto st = m_db->backupTo(QDir(dest).filePath(format::kDatabaseFile)); !st.ok()) {
        cleanupFolder(dest, existed);
        return st;
    }

    ProjectManifest copy = m_manifest;
    copy.id = QUuid::createUuid();
    copy.name = newName.trimmed();
    copy.appVersion = app::version();
    copy.createdUtc = QDateTime::currentDateTimeUtc();
    copy.modifiedUtc = copy.createdUtc;
    if (auto st = copy.writeFile(QDir(dest).filePath(format::kManifestFile)); !st.ok()) {
        cleanupFolder(dest, existed);
        return st;
    }

    auto opened = Project::open(dest);
    if (!opened.ok())
        cleanupFolder(dest, existed);
    return opened;
}

Status Project::writeAutosave()
{
    if (auto st = fs::ensureDir(QDir(m_root).filePath(format::kAutosaveDir)); !st.ok())
        return st;
    ProjectManifest snapshot = m_manifest;
    snapshot.modifiedUtc = QDateTime::currentDateTimeUtc();
    return snapshot.writeFile(autosaveManifestPath());
}

bool Project::hasRecoverableAutosave() const { return QFileInfo::exists(autosaveManifestPath()); }

std::optional<QDateTime> Project::autosaveTimestampUtc() const
{
    const QFileInfo info(autosaveManifestPath());
    if (!info.exists())
        return std::nullopt;
    return info.lastModified(QTimeZone::UTC);
}

Status Project::recoverFromAutosave()
{
    auto recovered = ProjectManifest::readFile(autosaveManifestPath());
    if (!recovered.ok())
        return Status::failure(QStringLiteral("The autosaved data could not be read: %1").arg(recovered.error()));
    if (recovered.value().id != m_manifest.id)
        return Status::failure(QStringLiteral("The autosaved data belongs to a different project and was not used."));

    m_manifest = std::move(recovered).value();
    setDirty(true);
    emit metadataChanged();
    qCInfo(lcProject) << "Recovered autosaved changes for" << m_manifest.name;
    return Status::success();
}

void Project::discardAutosave()
{
    QDir dir(QDir(m_root).filePath(format::kAutosaveDir));
    if (dir.exists() && !dir.removeRecursively())
        qCWarning(lcProject) << "Could not remove autosave folder" << dir.path();
}

} // namespace cf
