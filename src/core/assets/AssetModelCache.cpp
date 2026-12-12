#include "core/assets/AssetModelCache.h"

#include "core/assets/AssetManager.h"
#include "core/util/Logging.h"

namespace cf {

AssetModelCache::AssetModelCache(const AssetManager& assets, qint64 maxBytes)
    : m_assets(assets)
    , m_cache(int(std::max<qint64>(1, maxBytes / 1024)))
{
}

std::shared_ptr<const model3d::Model> AssetModelCache::model(const QString& assetId)
{
    if (assetId.isEmpty())
        return nullptr;
    if (auto* cached = m_cache.object(assetId))
        return *cached;
    if (m_errors.contains(assetId))
        return nullptr;

    auto found = m_assets.find(assetId);
    if (!found.ok() || !found.value().has_value() || found.value()->category != AssetCategory::Model) {
        m_errors.insert(assetId, QStringLiteral("The 3D model is no longer in the project."));
        return nullptr;
    }
    const QString path = m_assets.absolutePath(*found.value());
    auto loaded = path.isEmpty() ? Result<model3d::Model>::failure(QStringLiteral("The 3D model file is missing."))
                                 : model3d::loadModelFile(path);
    if (!loaded.ok()) {
        qCWarning(lcAssets) << "Could not read 3D model" << path << ":" << loaded.error();
        m_errors.insert(assetId, loaded.error());
        return nullptr;
    }
    auto model = std::make_shared<const model3d::Model>(std::move(loaded).value());
    const qint64 costKiB = std::max<qint64>(1, model->approxBytes() / 1024);
    m_cache.insert(assetId, new std::shared_ptr<const model3d::Model>(model),
                   int(std::min<qint64>(costKiB, m_cache.maxCost())));
    return model;
}

void AssetModelCache::invalidate(const QString& assetId)
{
    m_cache.remove(assetId);
    m_errors.remove(assetId);
}

void AssetModelCache::clear()
{
    m_cache.clear();
    m_errors.clear();
}

} // namespace cf
