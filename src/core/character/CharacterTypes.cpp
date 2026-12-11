#include "core/character/CharacterTypes.h"

namespace cf::character {

#define CF_E(value, id, label) {value, QStringLiteral(id), QStringLiteral(label)}

template <>
const QList<EnumEntry<CharacterKind>>& enumEntries<CharacterKind>()
{
    static const QList<EnumEntry<CharacterKind>> list = {
        CF_E(CharacterKind::Parts, "parts", "Built from parts"),
        CF_E(CharacterKind::Image, "image", "From images"),
    };
    return list;
}

template <>
const QList<EnumEntry<HeadShape>>& enumEntries<HeadShape>()
{
    static const QList<EnumEntry<HeadShape>> list = {
        CF_E(HeadShape::Round, "round", "Round"),   CF_E(HeadShape::Oval, "oval", "Oval"),
        CF_E(HeadShape::Square, "square", "Square"), CF_E(HeadShape::Pear, "pear", "Pear"),
        CF_E(HeadShape::Long, "long", "Long"),
    };
    return list;
}

template <>
const QList<EnumEntry<BodyShape>>& enumEntries<BodyShape>()
{
    static const QList<EnumEntry<BodyShape>> list = {
        CF_E(BodyShape::Slim, "slim", "Slim"),
        CF_E(BodyShape::Regular, "regular", "Regular"),
        CF_E(BodyShape::Broad, "broad", "Broad"),
        CF_E(BodyShape::Round, "round", "Round"),
    };
    return list;
}

template <>
const QList<EnumEntry<LegLength>>& enumEntries<LegLength>()
{
    static const QList<EnumEntry<LegLength>> list = {
        CF_E(LegLength::Short, "short", "Short"),
        CF_E(LegLength::Regular, "regular", "Regular"),
        CF_E(LegLength::Long, "long", "Long"),
    };
    return list;
}

template <>
const QList<EnumEntry<HandStyle>>& enumEntries<HandStyle>()
{
    static const QList<EnumEntry<HandStyle>> list = {
        CF_E(HandStyle::Mitten, "mitten", "Round"),
        CF_E(HandStyle::Cartoon, "cartoon", "Cartoon fingers"),
    };
    return list;
}

template <>
const QList<EnumEntry<EyeStyle>>& enumEntries<EyeStyle>()
{
    static const QList<EnumEntry<EyeStyle>> list = {
        CF_E(EyeStyle::Round, "round", "Round"),
        CF_E(EyeStyle::Oval, "oval", "Tall oval"),
        CF_E(EyeStyle::Dot, "dot", "Dot"),
        CF_E(EyeStyle::Almond, "almond", "Almond"),
    };
    return list;
}

template <>
const QList<EnumEntry<BrowStyle>>& enumEntries<BrowStyle>()
{
    static const QList<EnumEntry<BrowStyle>> list = {
        CF_E(BrowStyle::None, "none", "None"),   CF_E(BrowStyle::Thin, "thin", "Thin"),
        CF_E(BrowStyle::Thick, "thick", "Thick"), CF_E(BrowStyle::Bushy, "bushy", "Bushy"),
    };
    return list;
}

template <>
const QList<EnumEntry<NoseStyle>>& enumEntries<NoseStyle>()
{
    static const QList<EnumEntry<NoseStyle>> list = {
        CF_E(NoseStyle::None, "none", "None"),     CF_E(NoseStyle::Button, "button", "Button"),
        CF_E(NoseStyle::Round, "round", "Round"),  CF_E(NoseStyle::Pointy, "pointy", "Pointy"),
        CF_E(NoseStyle::Line, "line", "Small line"),
    };
    return list;
}

template <>
const QList<EnumEntry<MouthSize>>& enumEntries<MouthSize>()
{
    static const QList<EnumEntry<MouthSize>> list = {
        CF_E(MouthSize::Small, "small", "Small"),
        CF_E(MouthSize::Medium, "medium", "Medium"),
        CF_E(MouthSize::Wide, "wide", "Wide"),
    };
    return list;
}

template <>
const QList<EnumEntry<HairStyle>>& enumEntries<HairStyle>()
{
    static const QList<EnumEntry<HairStyle>> list = {
        CF_E(HairStyle::Bald, "bald", "Bald"),       CF_E(HairStyle::Short, "short", "Short"),
        CF_E(HairStyle::Spiky, "spiky", "Spiky"),    CF_E(HairStyle::Long, "long", "Long"),
        CF_E(HairStyle::Ponytail, "ponytail", "Ponytail"), CF_E(HairStyle::Curly, "curly", "Curly"),
        CF_E(HairStyle::Bob, "bob", "Bob"),
    };
    return list;
}

template <>
const QList<EnumEntry<TopStyle>>& enumEntries<TopStyle>()
{
    static const QList<EnumEntry<TopStyle>> list = {
        CF_E(TopStyle::TShirt, "tshirt", "T-shirt"),
        CF_E(TopStyle::LongSleeve, "longsleeve", "Long sleeves"),
        CF_E(TopStyle::Tank, "tank", "Tank top"),
        CF_E(TopStyle::Dress, "dress", "Dress"),
        CF_E(TopStyle::Jacket, "jacket", "Jacket"),
    };
    return list;
}

template <>
const QList<EnumEntry<BottomStyle>>& enumEntries<BottomStyle>()
{
    static const QList<EnumEntry<BottomStyle>> list = {
        CF_E(BottomStyle::Pants, "pants", "Trousers"),
        CF_E(BottomStyle::Shorts, "shorts", "Shorts"),
        CF_E(BottomStyle::Skirt, "skirt", "Skirt"),
    };
    return list;
}

template <>
const QList<EnumEntry<ShoeStyle>>& enumEntries<ShoeStyle>()
{
    static const QList<EnumEntry<ShoeStyle>> list = {
        CF_E(ShoeStyle::Barefoot, "barefoot", "Barefoot"),
        CF_E(ShoeStyle::Sneakers, "sneakers", "Sneakers"),
        CF_E(ShoeStyle::Boots, "boots", "Boots"),
        CF_E(ShoeStyle::Sandals, "sandals", "Sandals"),
    };
    return list;
}

template <>
const QList<EnumEntry<Accessory>>& enumEntries<Accessory>()
{
    static const QList<EnumEntry<Accessory>> list = {
        CF_E(Accessory::Glasses, "glasses", "Glasses"),
        CF_E(Accessory::Cap, "cap", "Cap"),
        CF_E(Accessory::Bow, "bow", "Hair bow"),
        CF_E(Accessory::Necklace, "necklace", "Necklace"),
    };
    return list;
}

template <>
const QList<EnumEntry<EyeState>>& enumEntries<EyeState>()
{
    static const QList<EnumEntry<EyeState>> list = {
        CF_E(EyeState::Normal, "normal", "Open"),   CF_E(EyeState::Wide, "wide", "Wide open"),
        CF_E(EyeState::Happy, "happy", "Happy (^ ^)"), CF_E(EyeState::Closed, "closed", "Closed"),
        CF_E(EyeState::Narrow, "narrow", "Narrowed"),  CF_E(EyeState::Down, "down", "Looking down"),
    };
    return list;
}

template <>
const QList<EnumEntry<BrowState>>& enumEntries<BrowState>()
{
    static const QList<EnumEntry<BrowState>> list = {
        CF_E(BrowState::Neutral, "neutral", "Relaxed"), CF_E(BrowState::Raised, "raised", "Raised"),
        CF_E(BrowState::Angry, "angry", "Angry"),       CF_E(BrowState::Sad, "sad", "Sad"),
        CF_E(BrowState::Confused, "confused", "Confused"),
    };
    return list;
}

template <>
const QList<EnumEntry<MouthState>>& enumEntries<MouthState>()
{
    static const QList<EnumEntry<MouthState>> list = {
        CF_E(MouthState::Neutral, "neutral", "Relaxed"), CF_E(MouthState::Smile, "smile", "Smile"),
        CF_E(MouthState::Laugh, "laugh", "Open laugh"),  CF_E(MouthState::Frown, "frown", "Frown"),
        CF_E(MouthState::OpenO, "open", "Open (O)"),     CF_E(MouthState::Wavy, "wavy", "Wavy"),
        CF_E(MouthState::Smirk, "smirk", "Smirk"),       CF_E(MouthState::Cry, "cry", "Crying"),
        CF_E(MouthState::Small, "small", "Small"),
    };
    return list;
}

template <>
const QList<EnumEntry<FaceExtra>>& enumEntries<FaceExtra>()
{
    static const QList<EnumEntry<FaceExtra>> list = {
        CF_E(FaceExtra::Blush, "blush", "Blush"),
        CF_E(FaceExtra::Tears, "tears", "Tears"),
        CF_E(FaceExtra::Sweat, "sweat", "Sweat drop"),
        CF_E(FaceExtra::Sleep, "sleep", "Sleeping Zz"),
    };
    return list;
}

#undef CF_E

} // namespace cf::character
