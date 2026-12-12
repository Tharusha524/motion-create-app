#include "core/scene/ModelSpriteCache.h"

#include <cmath>

namespace cf::scene {

ModelSpriteCache::ModelSpriteCache(qint64 maxBytes)
    : m_cache(int(std::max<qint64>(1, maxBytes / 1024)))
{
}

QImage ModelSpriteCache::image(const model3d::Model& model, const model3d::RenderOptions& o, const QSize& size)
{
    const double time = model3d::loopedTime(model, o.clip, o.seconds);
    const QString key = QStringLiteral("%1|%2|%3|%4|%5|%6|%7|%8|%9x%10")
                            .arg(quintptr(&model))
                            .arg(std::lround(o.yaw * 10))
                            .arg(std::lround(o.pitch * 10))
                            .arg(o.clip)
                            .arg(std::llround(time * 1000))
                            .arg(int(o.style))
                            .arg(o.outline ? 1 : 0)
                            .arg(std::lround(o.margin * 1000))
                            .arg(size.width())
                            .arg(size.height());
    if (const QImage* cached = m_cache.object(key))
        return *cached;
    QImage img = model3d::renderModel(model, o, size);
    const qint64 costKiB = std::max<qint64>(1, img.sizeInBytes() / 1024);
    m_cache.insert(key, new QImage(img), int(std::min<qint64>(costKiB, m_cache.maxCost())));
    return img;
}

} // namespace cf::scene
