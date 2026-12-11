#pragma once

#include <QCache>
#include <QImage>
#include <QString>

namespace cf {

class AssetManager;

/// Decoded images of project assets, kept in memory for drawing.
///
/// Large images are downscaled to maxEdge on load to bound memory use; the
/// cache evicts the least recently used images above maxBytes. Missing or
/// unreadable assets return a null image (and are remembered as such until
/// invalidate() or clear()).
///
/// Threading: main thread only.
class AssetImageCache {
public:
    explicit AssetImageCache(const AssetManager& assets, int maxEdge = 2048, qint64 maxBytes = 256LL * 1024 * 1024);

    QImage image(const QString& assetId);
    void invalidate(const QString& assetId);
    void clear();

    int maxEdge() const { return m_maxEdge; }

private:
    QImage load(const QString& assetId) const;

    const AssetManager& m_assets;
    int m_maxEdge;
    QCache<QString, QImage> m_cache; ///< Cost in KiB
};

} // namespace cf
