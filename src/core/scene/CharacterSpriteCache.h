#pragma once

#include "core/character/CharacterRenderer.h"

#include <QByteArray>
#include <QHash>
#include <QImage>
#include <QSet>

#include <list>

class QPainter;

namespace cf::scene {

/// Keeps ready-drawn images of characters so a scene with many characters
/// repaints quickly (KI-020).
///
/// The key is the character (id + last change), expression, pose and the
/// on-screen scale rounded up to a quarter octave. A character is cached
/// only the second time the same key is drawn, so frames where every pose
/// is new (animation playback) cost nothing extra. Used for the editing
/// canvas; final video frames are drawn directly.
class CharacterSpriteCache {
public:
    explicit CharacterSpriteCache(qint64 maxBytes = 64ll * 1024 * 1024);

    /// Draws like character::paintCharacter, using a cached image if one fits.
    void paint(QPainter& painter, const character::Character& character, const character::Expression& expression,
               const character::Pose& pose, const character::ImageResolver& images);

    void clear();
    qint64 bytes() const { return m_bytes; }
    int count() const { return int(m_entries.size()); }
    int hits() const { return m_hits; }
    int misses() const { return m_misses; }

    /// Largest side of a cached image; larger characters are drawn directly.
    static constexpr int kMaxSide = 2048;

private:
    struct Entry {
        QByteArray key;
        QImage image;
        QRectF rect; ///< Where the image goes, in character units
    };
    using List = std::list<Entry>;

    void insert(Entry entry);

    qint64 m_maxBytes;
    qint64 m_bytes = 0;
    List m_entries; ///< Most recently used first
    QHash<QByteArray, List::iterator> m_index;
    QSet<QByteArray> m_seen; ///< Keys drawn once but not cached yet
    int m_hits = 0;
    int m_misses = 0;
};

} // namespace cf::scene
