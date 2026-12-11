#include "core/document/DocumentFileStore.h"

#include "core/util/FileUtils.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace cf {

DocumentFileStore::DocumentFileStore(QString dir, qint64 maxFileBytes)
    : m_dir(std::move(dir))
    , m_maxFileBytes(maxFileBytes)
{
}

QList<DocumentFileStore::FileEntry> DocumentFileStore::readAll() const
{
    QList<FileEntry> out;
    const QDir dir(m_dir);
    for (const QString& fileName : dir.entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name)) {
        FileEntry e;
        e.fileName = fileName;
        e.path = dir.filePath(fileName);
        auto bytes = fs::readFile(e.path, m_maxFileBytes);
        if (bytes.ok())
            e.bytes = bytes.value();
        else
            e.error = bytes.error();
        out << e;
    }
    return out;
}

void DocumentFileStore::clearTracking()
{
    m_savedBytes.clear();
    m_paths.clear();
}

void DocumentFileStore::track(const QString& id, const QString& path, const QByteArray& bytes)
{
    m_paths.insert(id, path);
    m_savedBytes.insert(id, bytes);
}

Status DocumentFileStore::save(const QList<Document>& documents, const QString& kindLabel)
{
    if (auto st = fs::ensureDir(m_dir); !st.ok())
        return st;

    QStringList current;
    for (const Document& d : documents) {
        current << d.id;
        if (m_savedBytes.contains(d.id) && m_savedBytes.value(d.id) == d.bytes)
            continue;
        const QString path = m_paths.value(d.id, QDir(m_dir).filePath(d.id + QStringLiteral(".json")));
        if (auto st = fs::writeFileAtomic(path, d.bytes); !st.ok())
            return Status::failure(
                QStringLiteral("%1 \"%2\" could not be saved: %3").arg(kindLabel, d.displayName, st.error()));
        m_savedBytes.insert(d.id, d.bytes);
        m_paths.insert(d.id, path);
    }

    const QStringList tracked = m_paths.keys();
    for (const QString& id : tracked) {
        if (current.contains(id))
            continue;
        const QString path = m_paths.value(id);
        if (!path.isEmpty() && QFileInfo::exists(path) && !QFile::remove(path)) {
            return Status::failure(QStringLiteral("The file of a deleted %1 could not be removed: %2")
                                       .arg(kindLabel.toLower(), QDir::toNativeSeparators(path)));
        }
        m_savedBytes.remove(id);
        m_paths.remove(id);
    }
    return Status::success();
}

Status DocumentFileStore::writeAll(const QString& dir, const QList<Document>& documents)
{
    if (auto st = fs::ensureDir(dir); !st.ok())
        return st;
    for (const Document& d : documents) {
        if (auto st = fs::writeFileAtomic(QDir(dir).filePath(d.id + QStringLiteral(".json")), d.bytes); !st.ok())
            return st;
    }
    return Status::success();
}

QStringList DocumentFileStore::untrackedFiles() const
{
    QStringList managed;
    for (const QString& p : m_paths)
        managed << QFileInfo(p).fileName();
    QStringList out;
    const QDir dir(m_dir);
    for (const QString& name : dir.entryList(QDir::Files, QDir::Name)) {
        if (!managed.contains(name, Qt::CaseInsensitive))
            out << dir.filePath(name);
    }
    return out;
}

} // namespace cf
