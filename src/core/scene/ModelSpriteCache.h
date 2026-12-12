#pragma once

#include "model3d/ModelRenderer.h"

#include <QCache>
#include <QImage>
#include <QString>

namespace cf::scene {

/// Recently drawn pictures of 3D models (TD-033), so an editing canvas does
/// not draw a model again while nothing about it changes. Keyed by model,
/// view, motion time and picture size.
///
/// Threading: one thread at a time (each canvas has its own).
class ModelSpriteCache {
public:
    explicit ModelSpriteCache(qint64 maxBytes = 128LL * 1024 * 1024);

    QImage image(const model3d::Model& model, const model3d::RenderOptions& options, const QSize& size);
    void clear() { m_cache.clear(); }

private:
    QCache<QString, QImage> m_cache; ///< Cost in KiB
};

} // namespace cf::scene
