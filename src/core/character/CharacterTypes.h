#pragma once

#include <QList>
#include <QString>

#include <optional>

/// Option types for built-in ("parts") characters and expressions.
///
/// Every enum has a stable string id (stored in files) and a display label.
/// Unknown ids read from a file fall back to a default, so a project saved
/// by a newer version with extra options still opens.
namespace cf::character {

enum class CharacterKind { Parts, Image };

enum class HeadShape { Round, Oval, Square, Pear, Long };
enum class BodyShape { Slim, Regular, Broad, Round };
enum class LegLength { Short, Regular, Long };
enum class HandStyle { Mitten, Cartoon };
enum class EyeStyle { Round, Oval, Dot, Almond };
enum class BrowStyle { None, Thin, Thick, Bushy };
enum class NoseStyle { None, Button, Round, Pointy, Line };
enum class MouthSize { Small, Medium, Wide };
enum class HairStyle { Bald, Short, Spiky, Long, Ponytail, Curly, Bob };
enum class TopStyle { TShirt, LongSleeve, Tank, Dress, Jacket };
enum class BottomStyle { Pants, Shorts, Skirt };
enum class ShoeStyle { Barefoot, Sneakers, Boots, Sandals };
enum class Accessory { Glasses, Cap, Bow, Necklace };

enum class EyeState { Normal, Wide, Happy, Closed, Narrow, Down };
enum class BrowState { Neutral, Raised, Angry, Sad, Confused };
enum class MouthState { Neutral, Smile, Laugh, Frown, OpenO, Wavy, Smirk, Cry, Small };
enum class FaceExtra { Blush, Tears, Sweat, Sleep };

template <typename E>
struct EnumEntry {
    E value;
    QString id;    ///< Stable identifier stored in files
    QString label; ///< Text shown in the UI
};

/// All values of E in display order. Specialized for every enum above.
template <typename E>
const QList<EnumEntry<E>>& enumEntries();

#define CF_DECLARE_ENUM_ENTRIES(E) template <> const QList<EnumEntry<E>>& enumEntries<E>();
CF_DECLARE_ENUM_ENTRIES(CharacterKind)
CF_DECLARE_ENUM_ENTRIES(HeadShape)
CF_DECLARE_ENUM_ENTRIES(BodyShape)
CF_DECLARE_ENUM_ENTRIES(LegLength)
CF_DECLARE_ENUM_ENTRIES(HandStyle)
CF_DECLARE_ENUM_ENTRIES(EyeStyle)
CF_DECLARE_ENUM_ENTRIES(BrowStyle)
CF_DECLARE_ENUM_ENTRIES(NoseStyle)
CF_DECLARE_ENUM_ENTRIES(MouthSize)
CF_DECLARE_ENUM_ENTRIES(HairStyle)
CF_DECLARE_ENUM_ENTRIES(TopStyle)
CF_DECLARE_ENUM_ENTRIES(BottomStyle)
CF_DECLARE_ENUM_ENTRIES(ShoeStyle)
CF_DECLARE_ENUM_ENTRIES(Accessory)
CF_DECLARE_ENUM_ENTRIES(EyeState)
CF_DECLARE_ENUM_ENTRIES(BrowState)
CF_DECLARE_ENUM_ENTRIES(MouthState)
CF_DECLARE_ENUM_ENTRIES(FaceExtra)
#undef CF_DECLARE_ENUM_ENTRIES

template <typename E>
QString enumId(E value)
{
    for (const auto& e : enumEntries<E>()) {
        if (e.value == value)
            return e.id;
    }
    return enumEntries<E>().constFirst().id;
}

template <typename E>
QString enumLabel(E value)
{
    for (const auto& e : enumEntries<E>()) {
        if (e.value == value)
            return e.label;
    }
    return enumEntries<E>().constFirst().label;
}

template <typename E>
std::optional<E> tryEnumFromId(const QString& id)
{
    for (const auto& e : enumEntries<E>()) {
        if (e.id == id)
            return e.value;
    }
    return std::nullopt;
}

template <typename E>
E enumFromId(const QString& id, E fallback)
{
    return tryEnumFromId<E>(id).value_or(fallback);
}

} // namespace cf::character
