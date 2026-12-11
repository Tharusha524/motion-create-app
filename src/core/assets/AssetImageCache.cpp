#include "core/assets/AssetImageCache.h"

#include "core/assets/AssetManager.h"
#include "core/util/Logging.h"

#include <QImageReader>

namespace cf {

AssetImageCache::AssetImageCache(const AssetManager& assets, int maxEdge, qint64 maxBytes)
    : m_assets(assets)
    , m_maxEdge(std::max(16, maxEdge))
    , m_cache(int(std::max<qint64>(1, maxBytes / 1024)))
{
}

QImage AssetImageCache::image(const QString& assetId)
{
    if (assetId.isEmpty())
        return {};
    if (const QImage* cached = m_cache.object(assetId))
        return *cached;

    QImage img = load(assetId);
    const qint64 costKiB = std::max<qint64>(1, img.sizeInBytes() / 1024);
    m_cache.insert(assetId, new QImage(img), int(std::min<qint64>(costKiB, m_cache.maxCost())));
    return img;
}

void AssetImageCache::invalidate(const QString& assetId) { m_cache.remove(assetId); }

void AssetImageCache::clear() { m_cache.clear(); }

QImage AssetImageCache::load(const QString& assetId) const
{
    auto found = m_assets.find(assetId);
    if (!found.ok() || !found.value().has_value())
        return {};
    const AssetRecord& record = *found.value();
    if (record.category != AssetCategory::Image && record.category != AssetCategory::Vector)
        return {};
    const QString path = m_assets.absolutePath(record);
    if (path.isEmpty())
        return {};

    QImageReader reader(path);
    reader.setAutoTransform(true);
    QSize size = reader.size();
    if (record.category == AssetCategory::Vector && size.isValid()) {
        // Vector art: rasterize at a generous size so it stays sharp.
        size.scale(1024, 1024, Qt::KeepAspectRatio);
        reader.setScaledSize(size);
    } else if (size.isValid() && (size.width() > m_maxEdge || size.height() > m_maxEdge)) {
        size.scale(m_maxEdge, m_maxEdge, Qt::KeepAspectRatio);
        reader.setScaledSize(size);
    }
    QImage img = reader.read();
    if (img.isNull()) {
        qCWarning(lcAssets) << "Could not decode image asset" << path << ":" << reader.errorString();
        return {};
    }
    return img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

} // namespace cf
