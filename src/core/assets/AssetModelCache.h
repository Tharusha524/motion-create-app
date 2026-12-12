#pragma once

#include "model3d/Model.h"

#include <QCache>
#include <QHash>
#include <QString>

#include <memory>

namespace cf {

class AssetManager;

/// Loaded 3D models of project assets (TD-033). A model is read the first
/// time a scene shows it; the least recently used ones are dropped above
/// maxBytes. Loaded models never change, so they can be shared with an
/// export running on another thread.
///
/// Threading: main thread only.
class AssetModelCache {
public:
    explicit AssetModelCache(const AssetManager& assets, qint64 maxBytes = 512LL * 1024 * 1024);

    /// The model, or nullptr if the asset is missing or cannot be read
    /// (see error()).
    std::shared_ptr<const model3d::Model> model(const QString& assetId);
    /// Why the model could not be read (empty if it could).
    QString error(const QString& assetId) const { return m_errors.value(assetId); }
    void invalidate(const QString& assetId);
    void clear();

private:
    const AssetManager& m_assets;
    QCache<QString, std::shared_ptr<const model3d::Model>> m_cache; ///< Cost in KiB
    QHash<QString, QString> m_errors;
};

} // namespace cf
