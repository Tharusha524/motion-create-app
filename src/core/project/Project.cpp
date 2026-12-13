#include "core/project/Project.h"

#include "core/Version.h"
#include "core/assets/AssetImageCache.h"
#include "core/assets/AssetModelCache.h"
#include "core/audio/AudioCache.h"
#include "core/assets/AssetManager.h"
#include "core/character/CharacterLibrary.h"
#include "core/scene/SceneLibrary.h"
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
#include <QUndoCommand>
#include <QUndoStack>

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

/// Undoable change of the project's name, description or video settings.
class ProjectMetadataCommand : public QUndoCommand {
public:
    ProjectMetadataCommand(Project& project, ProjectMetadata before, ProjectMetadata after, const QString& text)
        : m_project(project)
        , m_before(std::move(before))
        , m_after(std::move(after))
    {
        setText(text);
    }
    void redo() override { m_project.applyMetadata(m_after); }
    void undo() override { m_project.applyMetadata(m_before); }

private:
    Project& m_project;
    ProjectMetadata m_before;
    ProjectMetadata m_after;
};

class StoryCommand : public QUndoCommand {
public:
    StoryCommand(Project& project, story::StoryDocument before, story::StoryDocument after, const QString& text,
                 int mergeKey)
        : m_project(project)
        , m_before(std::move(before))
        , m_after(std::move(after))
        , m_mergeKey(mergeKey)
    {
        setText(text);
    }

    void redo() override { apply(m_after); }
    void undo() override { apply(m_before); }
    int id() const override { return m_mergeKey >= 0 ? 0x5700 + m_mergeKey : -1; }
    bool mergeWith(const QUndoCommand* other) override
    {
        const auto* o = static_cast<const StoryCommand*>(other);
        if (o->m_mergeKey != m_mergeKey)
            return false;
        m_after = o->m_after;
        return true;
    }

private:
    void apply(const story::StoryDocument& story)
    {
        m_project.m_manifest.story = story;
        emit m_project.storyChanged();
    }

    Project& m_project;
    story::StoryDocument m_before;
    story::StoryDocument m_after;
    int m_mergeKey;
};

Project::Project(QString root, ProjectManifest manifest, std::unique_ptr<QLockFile> lock,
                 std::unique_ptr<ProjectDatabase> db)
    : m_root(std::move(root))
    , m_manifest(std::move(manifest))
    , m_lock(std::move(lock))
    , m_db(std::move(db))
{
    m_assets = std::make_unique<AssetManager>(m_root, *m_db);
    AssetManager::clearStaging(m_root); // leftovers of an import interrupted by a crash
    m_thumbnails = std::make_unique<ThumbnailCache>(
        QDir(m_root).filePath(format::kCacheDir + QStringLiteral("/thumbnails")));
    m_assetImages = std::make_unique<AssetImageCache>(*m_assets);
    m_assetModels = std::make_unique<AssetModelCache>(*m_assets);
    m_sounds = std::make_unique<audio::AudioCache>([this](const QString& assetId) -> QString {
        auto record = m_assets->find(assetId);
        if (!record.ok() || !record.value())
            return {};
        const QString path = m_assets->absolutePath(*record.value());
        return QFileInfo::exists(path) ? path : QString();
    });

    m_undo = new QUndoStack(this);
    m_undo->setUndoLimit(500);
    connect(m_undo, &QUndoStack::cleanChanged, this, [this] { updateDirty(); });

    m_characters = std::make_unique<character::CharacterLibrary>(
        QDir(m_root).filePath(format::kCharactersDir), *m_undo);
    m_openWarnings << m_characters->loadFromDisk();
    m_scenes = std::make_unique<scene::SceneLibrary>(QDir(m_root).filePath(format::kScenesDir), *m_undo);
    m_openWarnings << m_scenes->loadFromDisk();
}

Project::~Project()
{
    // Order matters: undo commands refer to the libraries and the asset
    // manager refers to the database.
    m_undo->clear();
    m_scenes.reset();
    m_characters.reset();
    m_sounds.reset();
    m_assetModels.reset();
    m_assetImages.reset();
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

void Project::updateDirty()
{
    const bool dirty = m_forcedDirty || !m_undo->isClean();
    if (dirty == m_lastDirty)
        return;
    m_lastDirty = dirty;
    emit dirtyChanged(dirty);
}

ProjectMetadata Project::metadata() const
{
    return {m_manifest.name, m_manifest.description, m_manifest.video, m_manifest.film, m_manifest.episodes};
}

void Project::applyMetadata(const ProjectMetadata& metadata)
{
    m_manifest.name = metadata.name;
    m_manifest.description = metadata.description;
    m_manifest.video = metadata.video;
    m_manifest.film = metadata.film;
    m_manifest.episodes = metadata.episodes;
    emit metadataChanged();
}

void Project::pushMetadata(const ProjectMetadata& after, const QString& text)
{
    const ProjectMetadata before = metadata();
    if (before == after)
        return;
    m_undo->push(new ProjectMetadataCommand(*this, before, after, text));
}

Status Project::setMetadata(const ProjectMetadata& metadata, const QString& undoText)
{
    ProjectMetadata m = metadata;
    m.name = m.name.trimmed();
    if (m.name.isEmpty())
        return Status::failure(QStringLiteral("The project name cannot be empty."));
    if (auto st = validateVideoSettings(m.video); !st.ok())
        return st;
    pushMetadata(m, undoText);
    return Status::success();
}

void Project::setFilm(const FilmOrder& film, const QString& undoText)
{
    ProjectMetadata m = metadata();
    m.film = film;
    pushMetadata(m, undoText);
}

Status Project::setStory(const story::StoryDocument& story, const QString& undoText, int mergeKey)
{
    if (auto st = story::validateStory(story); !st.ok())
        return st;
    if (story == m_manifest.story)
        return Status::success();
    m_undo->push(new StoryCommand(*this, m_manifest.story, story, undoText, mergeKey));
    return Status::success();
}

const Episode* Project::episode(const QString& id) const
{
    for (const Episode& e : m_manifest.episodes) {
        if (e.id == id)
            return &e;
    }
    return nullptr;
}

Status Project::setEpisodes(const QList<Episode>& episodes, const QString& undoText)
{
    if (episodes.size() > kMaxEpisodes)
        return Status::failure(tr("A project can have at most %1 episodes.").arg(kMaxEpisodes));
    QStringList ids;
    for (const Episode& e : episodes) {
        if (e.id.isEmpty() || ids.contains(e.id))
            return Status::failure(tr("Each episode needs its own id."));
        if (e.name.trimmed().isEmpty())
            return Status::failure(tr("An episode needs a name."));
        if (e.name.size() > kMaxEpisodeNameLength)
            return Status::failure(tr("An episode name can be at most %1 characters.").arg(kMaxEpisodeNameLength));
        ids << e.id;
    }
    ProjectMetadata m = metadata();
    m.episodes = episodes;
    pushMetadata(m, undoText);
    return Status::success();
}

QStringList Project::filmSceneIds(const QString& episodeId) const
{
    if (episodeId.isEmpty())
        return filmSceneIds();
    const Episode* e = episode(episodeId);
    if (!e)
        return {};
    QStringList all;
    for (const scene::Scene& s : m_scenes->scenes())
        all << s.id;
    return e->resolve(all);
}

QStringList Project::filmSceneIds() const
{
    QStringList all;
    for (const scene::Scene& s : m_scenes->scenes())
        all << s.id;
    return m_manifest.film.resolve(all);
}

void Project::setName(const QString& name)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty())
        return;
    ProjectMetadata m = metadata();
    m.name = trimmed;
    pushMetadata(m, QStringLiteral("Rename project"));
}

void Project::setDescription(const QString& description)
{
    ProjectMetadata m = metadata();
    m.description = description;
    pushMetadata(m, QStringLiteral("Change project description"));
}

Status Project::setVideoSettings(const VideoSettings& video)
{
    if (auto st = validateVideoSettings(video); !st.ok())
        return st;
    ProjectMetadata m = metadata();
    m.video = video;
    pushMetadata(m, QStringLiteral("Change video settings"));
    return Status::success();
}

Status Project::save()
{
    if (auto st = m_characters->saveToDisk(); !st.ok())
        return st;
    if (auto st = m_scenes->saveToDisk(); !st.ok())
        return st;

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
    m_forcedDirty = false;
    m_undo->setClean();
    updateDirty();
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
                                 format::kCharactersDir, format::kScenesDir,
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

    // Characters and scenes: the in-memory state (including unsaved edits),
    // plus any files the libraries do not manage (e.g. damaged ones) unchanged.
    auto copyLibrary = [&](const QString& folder, auto& library) -> Status {
        const QString destDir = QDir(dest).filePath(folder);
        if (auto st = library.writeAllTo(destDir); !st.ok())
            return st;
        for (const QString& file : library.unmanagedFiles()) {
            if (!QFile::copy(file, QDir(destDir).filePath(QFileInfo(file).fileName())))
                qCWarning(lcProject) << "Could not copy" << file << "to the new project";
        }
        return Status::success();
    };
    for (auto st : {copyLibrary(format::kCharactersDir, *m_characters), copyLibrary(format::kScenesDir, *m_scenes)}) {
        if (!st.ok()) {
            cleanupFolder(dest, existed);
            return st;
        }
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
    if (auto st = fs::writeFileAtomic(autosaveCharactersPath(), m_characters->snapshot()); !st.ok())
        return st;
    if (auto st = fs::writeFileAtomic(autosaveScenesPath(), m_scenes->snapshot()); !st.ok())
        return st;
    ProjectManifest snapshot = m_manifest;
    snapshot.modifiedUtc = QDateTime::currentDateTimeUtc();
    // The manifest is written last: its presence marks a complete autosave.
    return snapshot.writeFile(autosaveManifestPath());
}

QString Project::autosaveCharactersPath() const
{
    return QDir(m_root).filePath(format::kAutosaveDir + QLatin1Char('/') + format::kAutosaveCharactersFile);
}

QString Project::autosaveScenesPath() const
{
    return QDir(m_root).filePath(format::kAutosaveDir + QLatin1Char('/') + format::kAutosaveScenesFile);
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

    // Read both files before changing anything.
    std::optional<QByteArray> characterBytes;
    std::optional<QByteArray> sceneBytes;
    if (QFileInfo::exists(autosaveCharactersPath())) {
        auto bytes = fs::readFile(autosaveCharactersPath());
        if (!bytes.ok())
            return Status::failure(QStringLiteral("The autosaved characters could not be read: %1").arg(bytes.error()));
        characterBytes = bytes.value();
    }
    if (QFileInfo::exists(autosaveScenesPath())) {
        auto bytes = fs::readFile(autosaveScenesPath());
        if (!bytes.ok())
            return Status::failure(QStringLiteral("The autosaved scenes could not be read: %1").arg(bytes.error()));
        sceneBytes = bytes.value();
    }
    if (characterBytes) {
        if (auto st = m_characters->restoreSnapshot(*characterBytes); !st.ok())
            return st;
    }
    if (sceneBytes) {
        if (auto st = m_scenes->restoreSnapshot(*sceneBytes); !st.ok())
            return st;
    }

    m_manifest = std::move(recovered).value();
    m_undo->clear();
    m_forcedDirty = true;
    updateDirty();
    emit metadataChanged();
    emit storyChanged();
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
