#include "core/scene/CharacterSpriteCache.h"

#include <QDataStream>
#include <QIODevice>
#include <QPainter>

#include <cmath>

namespace cf::scene {

namespace {

constexpr int kMaxSeen = 4096;

/// On-screen size of one character unit, rounded up to a quarter octave so
/// small zoom changes reuse the same image and it is never blurrier.
double scaleBucket(const QTransform& t)
{
    const double s = std::sqrt(std::abs(t.m11() * t.m22() - t.m12() * t.m21()));
    if (!(s > 1e-6) || !std::isfinite(s))
        return 0.0;
    return std::exp2(std::ceil(std::log2(s) * 4.0) / 4.0);
}

QRectF spriteRect(const character::Character& c, const character::Pose& pose, const character::ImageResolver& images)
{
    QRectF r = character::characterBounds(c, images);
    r |= r.translated(pose.bodyOffset);
    if (c.kind == character::CharacterKind::Parts) {
        for (character::LimbId limb : character::kAllLimbs) {
            const character::LimbPoints lp = character::limbPoints(c, pose, limb);
            const QRectF bones = QRectF(lp.root, lp.end).normalized() | QRectF(lp.joint, QSizeF(0, 0));
            r |= bones.adjusted(-40, -40, 40, 40);
        }
    }
    return r.adjusted(-4, -4, 4, 4);
}

} // namespace

CharacterSpriteCache::CharacterSpriteCache(qint64 maxBytes)
    : m_maxBytes(maxBytes)
{
}

void CharacterSpriteCache::paint(QPainter& p, const character::Character& c, const character::Expression& e,
                                 const character::Pose& pose, const character::ImageResolver& images)
{
    const double scale = scaleBucket(p.combinedTransform());
    if (scale <= 0.0) {
        character::paintCharacter(p, c, e, pose, images);
        return;
    }

    QByteArray key;
    {
        QDataStream s(&key, QIODevice::WriteOnly);
        s << c.id << c.modifiedUtc.toMSecsSinceEpoch() << e.id << scale << pose.headTilt << pose.leftShoulder
          << pose.leftElbow << pose.rightShoulder << pose.rightElbow << pose.leftHip << pose.leftKnee << pose.rightHip
          << pose.rightKnee << pose.bodyOffset << pose.mouthOpen << pose.mouthShape << pose.blink << pose.lookX
          << pose.lookY;
    }

    if (auto it = m_index.find(key); it != m_index.end()) {
        ++m_hits;
        m_entries.splice(m_entries.begin(), m_entries, it.value());
        const Entry& entry = m_entries.front();
        p.drawImage(entry.rect, entry.image);
        return;
    }
    ++m_misses;

    if (!m_seen.contains(key)) {
        if (m_seen.size() >= kMaxSeen)
            m_seen.clear();
        m_seen.insert(key);
        character::paintCharacter(p, c, e, pose, images);
        return;
    }

    const QRectF rect = spriteRect(c, pose, images);
    const QSize size(int(std::ceil(rect.width() * scale)), int(std::ceil(rect.height() * scale)));
    if (size.isEmpty() || size.width() > kMaxSide || size.height() > kMaxSide ||
        qint64(size.width()) * size.height() * 4 > m_maxBytes / 4) {
        character::paintCharacter(p, c, e, pose, images);
        return;
    }
    m_seen.remove(key);

    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    {
        QPainter ip(&image);
        ip.setRenderHint(QPainter::Antialiasing, true);
        ip.setRenderHint(QPainter::SmoothPixmapTransform, true);
        ip.scale(scale, scale);
        ip.translate(-rect.topLeft());
        character::paintCharacter(ip, c, e, pose, images);
    }
    // The image covers exactly size/scale units, which is slightly larger
    // than rect because of rounding up.
    const QRectF target(rect.topLeft(), QSizeF(size.width() / scale, size.height() / scale));
    p.drawImage(target, image);
    insert(Entry{key, image, target});
}

void CharacterSpriteCache::insert(Entry entry)
{
    m_bytes += entry.image.sizeInBytes();
    const QByteArray key = entry.key;
    m_entries.push_front(std::move(entry));
    m_index.insert(key, m_entries.begin());
    while (m_bytes > m_maxBytes && m_entries.size() > 1) {
        m_bytes -= m_entries.back().image.sizeInBytes();
        m_index.remove(m_entries.back().key);
        m_entries.pop_back();
    }
}

void CharacterSpriteCache::clear()
{
    m_entries.clear();
    m_index.clear();
    m_seen.clear();
    m_bytes = 0;
    m_hits = 0;
    m_misses = 0;
}

} // namespace cf::scene
