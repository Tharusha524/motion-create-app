#include "core/assets/AssetManager.h"

#include "model3d/Model.h"

#include "core/project/ProjectDatabase.h"
#include "core/project/ProjectFormat.h"
#include "core/util/FileUtils.h"
#include "core/util/Logging.h"

#include <QCryptographicHash>
#include <QDir>
#include <QSaveFile>
#include <QFile>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

namespace cf {

namespace {

const QString kColumns = QStringLiteral(
    "id, name, category, rel_path, sha256, size_bytes, source_path, imported_utc, favorite, tags");

struct ExtensionMap {
    QString extension;
    AssetCategory category;
};

const QList<ExtensionMap>& extensionMap()
{
    static const QList<ExtensionMap> map = {
        {QStringLiteral("png"), AssetCategory::Image},  {QStringLiteral("jpg"), AssetCategory::Image},
        {QStringLiteral("jpeg"), AssetCategory::Image}, {QStringLiteral("bmp"), AssetCategory::Image},
        {QStringLiteral("gif"), AssetCategory::Image},  {QStringLiteral("svg"), AssetCategory::Vector},
        {QStringLiteral("wav"), AssetCategory::Audio},  {QStringLiteral("mp3"), AssetCategory::Audio},
        {QStringLiteral("ogg"), AssetCategory::Audio},  {QStringLiteral("flac"), AssetCategory::Audio},
        {QStringLiteral("mp4"), AssetCategory::Video},  {QStringLiteral("mov"), AssetCategory::Video},
        {QStringLiteral("webm"), AssetCategory::Video}, {QStringLiteral("mkv"), AssetCategory::Video},
        {QStringLiteral("glb"), AssetCategory::Model},  {QStringLiteral("gltf"), AssetCategory::Model},
    };
    return map;
}

QString folderFor(AssetCategory category)
{
    switch (category) {
    case AssetCategory::Image: return QStringLiteral("images");
    case AssetCategory::Vector: return QStringLiteral("vector");
    case AssetCategory::Audio: return QStringLiteral("audio");
    case AssetCategory::Video: return QStringLiteral("video");
    case AssetCategory::Model: return QStringLiteral("models");
    }
    return QStringLiteral("other");
}

QString dbError(const QSqlQuery& q)
{
    return QStringLiteral("Asset database error: %1").arg(q.lastError().text());
}

AssetRecord recordFromQuery(const QSqlQuery& q)
{
    AssetRecord r;
    r.id = q.value(0).toString();
    r.name = q.value(1).toString();
    r.category = categoryFromString(q.value(2).toString()).value_or(AssetCategory::Image);
    r.relativePath = q.value(3).toString();
    r.sha256 = q.value(4).toString();
    r.sizeBytes = q.value(5).toLongLong();
    r.sourcePath = q.value(6).toString();
    r.importedUtc = QDateTime::fromString(q.value(7).toString(), Qt::ISODateWithMs).toUTC();
    r.favorite = q.value(8).toInt() != 0;
    const QString tags = q.value(9).toString();
    r.tags = tags.isEmpty() ? QStringList() : tags.split(QLatin1Char(','));
    return r;
}

QString escapeLike(QString text)
{
    text.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    text.replace(QLatin1Char('%'), QStringLiteral("\\%"));
    text.replace(QLatin1Char('_'), QStringLiteral("\\_"));
    return QLatin1Char('%') + text + QLatin1Char('%');
}

QString native(const QString& p) { return QDir::toNativeSeparators(p); }

QString stagingDir(const QString& root)
{
    return QDir(root).filePath(format::kCacheDir + QStringLiteral("/import"));
}

Status checkImportable(const QFileInfo& src, const QString& sourcePath)
{
    if (!src.exists())
        return Status::failure(QStringLiteral("File not found: \"%1\".").arg(native(sourcePath)));
    if (!src.isFile())
        return Status::failure(QStringLiteral("\"%1\" is not a file.").arg(native(sourcePath)));
    if (!AssetManager::categoryForFile(src.fileName())) {
        return Status::failure(QStringLiteral("\"%1\" has an unsupported file type. Supported types: %2.")
                                   .arg(src.fileName(), AssetManager::supportedExtensions().join(QStringLiteral(", "))));
    }
    return Status::success();
}

} // namespace

AssetManager::AssetManager(QString projectRoot, ProjectDatabase& database)
    : m_root(std::move(projectRoot))
    , m_db(database)
{
}

std::optional<AssetCategory> AssetManager::categoryForFile(const QString& fileName)
{
    const QString suffix = QFileInfo(fileName).suffix().toLower();
    for (const auto& entry : extensionMap()) {
        if (entry.extension == suffix)
            return entry.category;
    }
    return std::nullopt;
}

QStringList AssetManager::supportedExtensions()
{
    QStringList out;
    for (const auto& entry : extensionMap())
        out << entry.extension;
    return out;
}

QString AssetManager::fileDialogFilter()
{
    QStringList all;
    QStringList groups;
    for (AssetCategory c : allAssetCategories()) {
        QStringList patterns;
        for (const auto& entry : extensionMap()) {
            if (entry.category == c)
                patterns << QStringLiteral("*.") + entry.extension;
        }
        all << patterns;
        groups << QStringLiteral("%1 (%2)").arg(displayName(c), patterns.join(QLatin1Char(' ')));
    }
    return QStringLiteral("Supported files (%1);;%2").arg(all.join(QLatin1Char(' ')), groups.join(QStringLiteral(";;")));
}

QStringList AssetManager::normalizeTags(const QStringList& tags)
{
    QStringList out;
    for (QString tag : tags) {
        tag.remove(QLatin1Char(','));
        tag = tag.simplified().toLower();
        if (!tag.isEmpty() && !out.contains(tag))
            out << tag;
    }
    return out;
}

QString AssetManager::absolutePath(const AssetRecord& record) const
{
    if (record.relativePath.isEmpty())
        return {};
    const QString abs = QDir::cleanPath(QDir(m_root).filePath(record.relativePath));
    return fs::isPathInside(m_root, abs) ? abs : QString();
}

bool AssetManager::isMissing(const AssetRecord& record) const
{
    const QString abs = absolutePath(record);
    return abs.isEmpty() || !QFileInfo(abs).isFile();
}

Result<QString> AssetManager::destinationFor(const QString& sourceName, AssetCategory category) const
{
    const QFileInfo src(sourceName);
    const QString destDir =
        QDir(m_root).filePath(format::kImportedAssetsDir + QLatin1Char('/') + folderFor(category));
    if (auto st = fs::ensureDir(destDir); !st.ok())
        return st;

    QString base = fs::sanitizeFileName(src.completeBaseName());
    if (base.isEmpty())
        base = QStringLiteral("asset");
    const QString suffix = src.suffix().toLower();

    QString candidate = QDir(destDir).filePath(base + QLatin1Char('.') + suffix);
    for (int i = 2; QFileInfo::exists(candidate); ++i)
        candidate = QDir(destDir).filePath(QStringLiteral("%1_%2.%3").arg(base).arg(i).arg(suffix));
    return candidate;
}

Result<QString> AssetManager::copyIntoProject(const QString& sourcePath, AssetCategory category) const
{
    const QFileInfo src(sourcePath);
    if (category == AssetCategory::Model) {
        // A .gltf and its files become one .glb (TD-033).
        auto glb = model3d::packAsGlb(src.absoluteFilePath());
        if (!glb.ok())
            return glb.status();
        auto dest = destinationFor(src.completeBaseName() + QStringLiteral(".glb"), category);
        if (!dest.ok())
            return dest.status();
        QSaveFile out(dest.value());
        if (!out.open(QIODevice::WriteOnly) || out.write(glb.value()) != glb.value().size() || !out.commit())
            return Status::failure(QStringLiteral("Could not copy \"%1\" into the project. Check free disk space.")
                                       .arg(native(src.absoluteFilePath())));
        return dest.value();
    }
    auto dest = destinationFor(src.fileName(), category);
    if (!dest.ok())
        return dest.status();
    const QString candidate = dest.value();

    if (!QFile::copy(src.absoluteFilePath(), candidate)) {
        return Status::failure(QStringLiteral("Could not copy \"%1\" into the project. Check free disk space and "
                                              "permissions.")
                                   .arg(native(src.absoluteFilePath())));
    }
    QFile copied(candidate);
    copied.setPermissions(copied.permissions() | QFileDevice::WriteOwner | QFileDevice::ReadOwner);
    return candidate;
}

Result<ImportResult> AssetManager::importFile(const QString& sourcePath)
{
    auto prepared = prepareImport(m_root, sourcePath);
    if (!prepared.ok())
        return prepared.status();
    return commitImport(prepared.value());
}

Result<PreparedImport> AssetManager::prepareImport(const QString& projectRoot, const QString& sourcePath,
                                                   const std::atomic_bool* cancel,
                                                   const std::function<void(qint64)>& progress)
{
    const QFileInfo src(sourcePath);
    if (auto st = checkImportable(src, sourcePath); !st.ok())
        return st;
    if (*categoryForFile(src.fileName()) == AssetCategory::Model)
        return prepareModelImport(projectRoot, src);

    QFile in(src.absoluteFilePath());
    if (!in.open(QIODevice::ReadOnly))
        return Status::failure(QStringLiteral("Could not open \"%1\": %2").arg(native(sourcePath), in.errorString()));

    const QString dir = stagingDir(projectRoot);
    if (auto st = fs::ensureDir(dir); !st.ok())
        return st;
    const QString staged =
        QDir(dir).filePath(QUuid::createUuid().toString(QUuid::WithoutBraces) + QStringLiteral(".part"));
    QFile out(staged);
    if (!out.open(QIODevice::WriteOnly)) {
        return Status::failure(QStringLiteral("Could not copy \"%1\" into the project: %2")
                                   .arg(native(sourcePath), out.errorString()));
    }

    auto fail = [&](const QString& message) -> Status {
        out.close();
        QFile::remove(staged);
        return Status::failure(message);
    };

    QCryptographicHash hash(QCryptographicHash::Sha256);
    QByteArray buffer;
    constexpr qint64 kChunk = 1024 * 1024;
    qint64 total = 0;
    while (!in.atEnd()) {
        if (cancel && cancel->load())
            return fail(QStringLiteral("Import cancelled."));
        buffer = in.read(kChunk);
        if (buffer.isEmpty() && in.error() != QFileDevice::NoError)
            return fail(QStringLiteral("Could not read \"%1\": %2").arg(native(sourcePath), in.errorString()));
        hash.addData(buffer);
        if (out.write(buffer) != buffer.size()) {
            return fail(QStringLiteral("Could not copy \"%1\" into the project. Check free disk space and "
                                       "permissions.")
                            .arg(native(sourcePath)));
        }
        total += buffer.size();
        if (progress)
            progress(total);
    }
    if (!out.flush())
        return fail(QStringLiteral("Could not finish copying \"%1\".").arg(native(sourcePath)));
    out.close();

    PreparedImport p;
    p.sourcePath = src.absoluteFilePath();
    p.stagedPath = staged;
    p.sha256 = QString::fromLatin1(hash.result().toHex());
    p.sizeBytes = total;
    p.category = *categoryForFile(src.fileName());
    return p;
}

Result<PreparedImport> AssetManager::prepareModelImport(const QString& projectRoot, const QFileInfo& src)
{
    // Checked and packed (a .gltf with its files becomes one .glb) before
    // anything is added to the project.
    auto glb = model3d::packAsGlb(src.absoluteFilePath());
    if (!glb.ok())
        return glb.status();
    const QString dir = stagingDir(projectRoot);
    if (auto st = fs::ensureDir(dir); !st.ok())
        return st;
    const QString staged =
        QDir(dir).filePath(QUuid::createUuid().toString(QUuid::WithoutBraces) + QStringLiteral(".part"));
    QFile out(staged);
    if (!out.open(QIODevice::WriteOnly) || out.write(glb.value()) != glb.value().size()) {
        out.close();
        QFile::remove(staged);
        return Status::failure(QStringLiteral("Could not copy \"%1\" into the project. Check free disk space.")
                                   .arg(native(src.absoluteFilePath())));
    }
    out.close();
    PreparedImport p;
    p.sourcePath = src.absoluteFilePath();
    p.stagedPath = staged;
    p.sha256 = QString::fromLatin1(QCryptographicHash::hash(glb.value(), QCryptographicHash::Sha256).toHex());
    p.sizeBytes = glb.value().size();
    p.category = AssetCategory::Model;
    return p;
}

void AssetManager::clearStaging(const QString& projectRoot)
{
    QDir dir(stagingDir(projectRoot));
    if (dir.exists() && !dir.removeRecursively())
        qCWarning(lcAssets) << "Could not remove leftover import files in" << dir.path();
}

Result<ImportResult> AssetManager::commitImport(const PreparedImport& prepared)
{
    struct StagedGuard {
        QString path;
        ~StagedGuard()
        {
            if (!path.isEmpty() && QFileInfo::exists(path))
                QFile::remove(path);
        }
    } guard{prepared.stagedPath};

    if (!QFileInfo(prepared.stagedPath).isFile())
        return Status::failure(QStringLiteral("The imported copy of \"%1\" disappeared before it could be added.")
                                   .arg(native(prepared.sourcePath)));

    auto existing = findBySha256(prepared.sha256);
    if (!existing.ok())
        return existing.status();

    if (existing.value().has_value()) {
        ImportResult result;
        result.record = *existing.value();
        result.duplicate = true;
        if (isMissing(result.record)) {
            const QString target = absolutePath(result.record);
            if (target.isEmpty())
                return Status::failure(QStringLiteral("The existing asset record has an invalid path."));
            if (auto st = fs::ensureDir(QFileInfo(target).absolutePath()); !st.ok())
                return st;
            if (!QFile::rename(prepared.stagedPath, target))
                return Status::failure(QStringLiteral("Could not restore the missing file \"%1\".").arg(native(target)));
            result.restoredMissingFile = true;
            qCInfo(lcAssets) << "Restored missing asset file" << target;
        }
        return result;
    }

    const QFileInfo source(prepared.sourcePath);
    // 3D models are kept as .glb whatever they were imported from.
    auto dest = destinationFor(prepared.category == AssetCategory::Model
                                   ? source.completeBaseName() + QStringLiteral(".glb")
                                   : source.fileName(),
                               prepared.category);
    if (!dest.ok())
        return dest.status();
    if (!QFile::rename(prepared.stagedPath, dest.value())) {
        return Status::failure(QStringLiteral("Could not move \"%1\" into the project's asset folder.")
                                   .arg(native(prepared.sourcePath)));
    }
    QFile moved(dest.value());
    moved.setPermissions(moved.permissions() | QFileDevice::WriteOwner | QFileDevice::ReadOwner);

    const QFileInfo src(prepared.sourcePath);
    AssetRecord record;
    record.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    record.name = src.completeBaseName().isEmpty() ? src.fileName() : src.completeBaseName();
    record.category = prepared.category;
    record.relativePath = QDir(m_root).relativeFilePath(dest.value());
    record.sha256 = prepared.sha256;
    record.sizeBytes = prepared.sizeBytes;
    record.sourcePath = prepared.sourcePath;
    record.importedUtc = QDateTime::currentDateTimeUtc();

    QSqlQuery q(m_db.connection());
    q.prepare(QStringLiteral("INSERT INTO assets (%1) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)").arg(kColumns));
    q.addBindValue(record.id);
    q.addBindValue(record.name);
    q.addBindValue(toString(record.category));
    q.addBindValue(record.relativePath);
    q.addBindValue(record.sha256);
    q.addBindValue(record.sizeBytes);
    q.addBindValue(record.sourcePath);
    q.addBindValue(record.importedUtc.toString(Qt::ISODateWithMs));
    q.addBindValue(0);
    q.addBindValue(QStringLiteral("")); // a null QString would bind as SQL NULL
    if (!q.exec()) {
        const QString error = dbError(q);
        QFile::remove(dest.value());
        return Status::failure(error);
    }

    qCInfo(lcAssets) << "Imported asset" << record.name << "->" << record.relativePath;
    return ImportResult{record, false, false};
}

Result<QList<AssetRecord>> AssetManager::list(const AssetFilter& filter) const
{
    QString sql = QStringLiteral("SELECT %1 FROM assets WHERE 1 = 1").arg(kColumns);
    if (filter.category)
        sql += QStringLiteral(" AND category = :category");
    if (filter.favoritesOnly)
        sql += QStringLiteral(" AND favorite = 1");
    const QString text = filter.text.trimmed();
    if (!text.isEmpty())
        sql += QStringLiteral(" AND (name LIKE :t1 ESCAPE '\\' OR tags LIKE :t2 ESCAPE '\\')");
    sql += QStringLiteral(" ORDER BY name COLLATE NOCASE, imported_utc");

    QSqlQuery q(m_db.connection());
    q.prepare(sql);
    if (filter.category)
        q.bindValue(QStringLiteral(":category"), toString(*filter.category));
    if (!text.isEmpty()) {
        q.bindValue(QStringLiteral(":t1"), escapeLike(text));
        q.bindValue(QStringLiteral(":t2"), escapeLike(text));
    }
    if (!q.exec())
        return Status::failure(dbError(q));

    QList<AssetRecord> out;
    while (q.next())
        out << recordFromQuery(q);
    return out;
}

Result<std::optional<AssetRecord>> AssetManager::find(const QString& id) const
{
    QSqlQuery q(m_db.connection());
    q.prepare(QStringLiteral("SELECT %1 FROM assets WHERE id = ?").arg(kColumns));
    q.addBindValue(id);
    if (!q.exec())
        return Status::failure(dbError(q));
    if (!q.next())
        return std::optional<AssetRecord>();
    return std::optional<AssetRecord>(recordFromQuery(q));
}

Result<std::optional<AssetRecord>> AssetManager::findBySha256(const QString& sha256) const
{
    QSqlQuery q(m_db.connection());
    q.prepare(QStringLiteral("SELECT %1 FROM assets WHERE sha256 = ? LIMIT 1").arg(kColumns));
    q.addBindValue(sha256);
    if (!q.exec())
        return Status::failure(dbError(q));
    if (!q.next())
        return std::optional<AssetRecord>();
    return std::optional<AssetRecord>(recordFromQuery(q));
}

Result<int> AssetManager::count() const
{
    QSqlQuery q(m_db.connection());
    if (!q.exec(QStringLiteral("SELECT COUNT(*) FROM assets")) || !q.next())
        return Status::failure(dbError(q));
    return q.value(0).toInt();
}

Status AssetManager::remove(const QString& id)
{
    auto found = find(id);
    if (!found.ok())
        return found.status();
    if (!found.value())
        return Status::failure(QStringLiteral("The asset no longer exists."));

    const AssetRecord& record = *found.value();
    const QString path = absolutePath(record);
    if (!path.isEmpty() && QFileInfo::exists(path) && !QFile::remove(path)) {
        return Status::failure(QStringLiteral("Could not delete \"%1\". It may be open in another program.")
                                   .arg(native(path)));
    }

    QSqlQuery q(m_db.connection());
    q.prepare(QStringLiteral("DELETE FROM assets WHERE id = ?"));
    q.addBindValue(id);
    if (!q.exec())
        return Status::failure(dbError(q));
    qCInfo(lcAssets) << "Removed asset" << record.name;
    return Status::success();
}

Result<QList<AssetRecord>> AssetManager::findMissing() const
{
    auto all = list();
    if (!all.ok())
        return all.status();
    QList<AssetRecord> missing;
    for (const AssetRecord& r : all.value()) {
        if (isMissing(r))
            missing << r;
    }
    return missing;
}

Status AssetManager::relocate(const QString& id, const QString& newSourcePath)
{
    auto found = find(id);
    if (!found.ok())
        return found.status();
    if (!found.value())
        return Status::failure(QStringLiteral("The asset no longer exists."));
    const AssetRecord record = *found.value();

    const QFileInfo src(newSourcePath);
    if (!src.isFile())
        return Status::failure(QStringLiteral("File not found: \"%1\".").arg(native(newSourcePath)));
    const auto category = categoryForFile(src.fileName());
    if (category != record.category) {
        return Status::failure(QStringLiteral("The replacement must be a file of the same kind (%1).")
                                   .arg(displayName(record.category).toLower()));
    }

    auto copied = copyIntoProject(src.absoluteFilePath(), *category);
    if (!copied.ok())
        return copied.status();
    auto hash = fs::sha256OfFile(copied.value());
    if (!hash.ok()) {
        QFile::remove(copied.value());
        return hash.status();
    }
    auto other = findBySha256(hash.value());
    if (!other.ok())
        return other.status();
    if (other.value() && other.value()->id != id) {
        QFile::remove(copied.value());
        return Status::failure(
            QStringLiteral("This file is already in the library as \"%1\".").arg(other.value()->name));
    }

    QSqlQuery q(m_db.connection());
    q.prepare(QStringLiteral("UPDATE assets SET rel_path = ?, sha256 = ?, size_bytes = ?, source_path = ? WHERE id = ?"));
    q.addBindValue(QDir(m_root).relativeFilePath(copied.value()));
    q.addBindValue(hash.value());
    q.addBindValue(QFileInfo(copied.value()).size());
    q.addBindValue(src.absoluteFilePath());
    q.addBindValue(id);
    if (!q.exec()) {
        const QString error = dbError(q);
        QFile::remove(copied.value());
        return Status::failure(error);
    }

    // The previous file is replaced; delete it if it still exists.
    const QString oldPath = absolutePath(record);
    if (!oldPath.isEmpty() && QFileInfo::exists(oldPath) && !QFile::remove(oldPath))
        qCWarning(lcAssets) << "Relocated asset but could not delete the previous file" << oldPath;

    qCInfo(lcAssets) << "Relocated asset" << record.name << "to" << copied.value();
    return Status::success();
}

Status AssetManager::updateRow(const QString& id, const QString& column, const QVariant& value)
{
    QSqlQuery q(m_db.connection());
    q.prepare(QStringLiteral("UPDATE assets SET %1 = ? WHERE id = ?").arg(column));
    q.addBindValue(value);
    q.addBindValue(id);
    if (!q.exec())
        return Status::failure(dbError(q));
    if (q.numRowsAffected() == 0)
        return Status::failure(QStringLiteral("The asset no longer exists."));
    return Status::success();
}

Status AssetManager::setFavorite(const QString& id, bool favorite)
{
    return updateRow(id, QStringLiteral("favorite"), favorite ? 1 : 0);
}

Status AssetManager::setTags(const QString& id, const QStringList& tags)
{
    const QString joined = normalizeTags(tags).join(QLatin1Char(','));
    // A null QString binds as SQL NULL, which the NOT NULL column rejects.
    return updateRow(id, QStringLiteral("tags"), joined.isNull() ? QStringLiteral("") : joined);
}

Status AssetManager::rename(const QString& id, const QString& newName)
{
    const QString name = newName.simplified();
    if (name.isEmpty())
        return Status::failure(QStringLiteral("An asset name cannot be empty."));
    return updateRow(id, QStringLiteral("name"), name);
}

} // namespace cf
