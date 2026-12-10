#include "core/assets/ThumbnailCache.h"

#include "core/util/FileUtils.h"

#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QSaveFile>

namespace cf {

ThumbnailCache::ThumbnailCache(QString cacheDir, int maxEdge)
    : m_dir(std::move(cacheDir))
    , m_maxEdge(maxEdge > 0 ? maxEdge : 160)
{
}

QString ThumbnailCache::pathFor(const QString& key) const
{
    return QDir(m_dir).filePath(QStringLiteral("%1_%2.png").arg(key).arg(m_maxEdge));
}

std::optional<QImage> ThumbnailCache::loadCached(const QString& key) const
{
    const QString path = pathFor(key);
    if (!QFileInfo::exists(path))
        return std::nullopt;
    QImage image(path);
    if (image.isNull())
        return std::nullopt;
    return image;
}

Result<QImage> ThumbnailCache::render(const QString& sourceFile, int maxEdge)
{
    QImageReader reader(sourceFile);
    reader.setAutoTransform(true);
    if (!reader.canRead()) {
        return Status::failure(QStringLiteral("Cannot read image \"%1\": %2")
                                   .arg(QDir::toNativeSeparators(sourceFile), reader.errorString()));
    }

    const QSize full = reader.size();
    if (full.isValid() && (full.width() > maxEdge || full.height() > maxEdge))
        reader.setScaledSize(full.scaled(maxEdge, maxEdge, Qt::KeepAspectRatio));

    QImage image = reader.read();
    if (image.isNull()) {
        return Status::failure(QStringLiteral("Cannot decode image \"%1\": %2")
                                   .arg(QDir::toNativeSeparators(sourceFile), reader.errorString()));
    }
    if (image.width() > maxEdge || image.height() > maxEdge)
        image = image.scaled(maxEdge, maxEdge, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return image;
}

Result<QImage> ThumbnailCache::getOrCreate(const QString& key, const QString& sourceFile) const
{
    if (auto cached = loadCached(key))
        return *cached;

    auto rendered = render(sourceFile, m_maxEdge);
    if (!rendered.ok())
        return rendered.status();

    if (auto st = fs::ensureDir(m_dir); !st.ok())
        return rendered; // still usable, just not cached

    QSaveFile file(pathFor(key));
    if (file.open(QIODevice::WriteOnly) && rendered.value().save(&file, "PNG"))
        file.commit();
    else
        file.cancelWriting();
    return rendered;
}

} // namespace cf
