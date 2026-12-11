#pragma once

#include "core/util/Result.h"

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include <utility>

namespace cf {

/// Keeps a folder of "<id>.json" documents in step with documents held in
/// memory (characters, scenes, …).
///
/// It remembers which file belongs to which document and the bytes last
/// written, so save() only rewrites changed documents and removes the files
/// of deleted ones. Files it did not load successfully (damaged or foreign
/// files) are never modified or deleted.
class DocumentFileStore {
public:
    struct FileEntry {
        QString path;
        QString fileName;
        QByteArray bytes; ///< Empty if error is set
        QString error;    ///< Read error, if any
    };

    /// One in-memory document: id, serialized bytes, display name (for errors).
    struct Document {
        QString id;
        QByteArray bytes;
        QString displayName;
    };

    DocumentFileStore(QString dir, qint64 maxFileBytes);

    QString directory() const { return m_dir; }

    /// Reads every *.json file in the folder (sorted by name). Does not
    /// change tracking; call track() for each file that parsed.
    QList<FileEntry> readAll() const;

    void clearTracking();
    /// Records that the document is stored at path with these bytes.
    void track(const QString& id, const QString& path, const QByteArray& bytes);
    bool isTracked(const QString& id) const { return m_paths.contains(id); }

    /// Writes changed documents (atomically) and deletes the files of
    /// tracked documents that are no longer in the list.
    Status save(const QList<Document>& documents, const QString& kindLabel);

    /// Writes every document to dir/<id>.json.
    static Status writeAll(const QString& dir, const QList<Document>& documents);

    /// Files in the folder that are not tracked (for example damaged ones).
    QStringList untrackedFiles() const;

private:
    QString m_dir;
    qint64 m_maxFileBytes;
    QHash<QString, QByteArray> m_savedBytes; ///< id -> bytes on disk
    QHash<QString, QString> m_paths;         ///< id -> file path
};

} // namespace cf
