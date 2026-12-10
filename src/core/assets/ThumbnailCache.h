#pragma once

#include "core/util/Result.h"

#include <QImage>
#include <QString>

#include <optional>

namespace cf {

/// Disk cache of small preview images, keyed by content hash.
///
/// Thumbnails are decoded at reduced size (QImageReader::setScaledSize) so a
/// large source image never has to be fully loaded into memory. All methods
/// are safe to call from worker threads as long as two threads do not create
/// the same key at the same time.
class ThumbnailCache {
public:
    explicit ThumbnailCache(QString cacheDir, int maxEdge = 160);

    QString cacheDir() const { return m_dir; }
    int maxEdge() const { return m_maxEdge; }
    QString pathFor(const QString& key) const;

    std::optional<QImage> loadCached(const QString& key) const;

    /// Returns the cached thumbnail or renders, stores and returns it.
    Result<QImage> getOrCreate(const QString& key, const QString& sourceFile) const;

    /// Decodes sourceFile so that its longest edge is at most maxEdge.
    static Result<QImage> render(const QString& sourceFile, int maxEdge);

private:
    QString m_dir;
    int m_maxEdge;
};

} // namespace cf
