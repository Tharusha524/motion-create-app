#include "core/story/StoryRoles.h"

#include <QHash>

#include <algorithm>

namespace cf::story {

namespace {

using character::Accessory;
using character::BodyShape;
using character::BottomStyle;
using character::CharacterDesign;
using character::HairStyle;
using character::LegLength;
using character::ShoeStyle;
using character::TopStyle;

QString u(const char* s) { return QString::fromUtf8(s); }

enum class Age { Any, Child, Adult, Old };
enum class Sex { Any, Male, Female };
enum class Outfit { Own, Police, Doctor, Nurse, Chef, Farmer, Teacher, Shop, Driver, Monk, Royal, Guard, Worker };

struct RoleInfo {
    StoryRole role;
    Age age = Age::Any;
    Sex sex = Sex::Any;
    Outfit outfit = Outfit::Own;
};

const QList<RoleInfo>& infos()
{
    // Longer words first within a role ("shop owner" before "owner").
    static const QList<RoleInfo> list = {
        {{QStringLiteral("Kid"), {QStringLiteral("kid"), QStringLiteral("child")},
          {u("ළමයා"), u("ළමය"), u("දරුවා"), u("දරුව")}},
         Age::Child},
        {{QStringLiteral("Boy"), {QStringLiteral("little boy"), QStringLiteral("boy")}, {u("කොල්ලා"), u("පුතා")}},
         Age::Child, Sex::Male},
        {{QStringLiteral("Girl"), {QStringLiteral("little girl"), QStringLiteral("girl")}, {u("කෙල්ල"), u("දියණිය")}},
         Age::Child, Sex::Female},
        {{QStringLiteral("Baby"), {QStringLiteral("baby")}, {u("බබා"), u("බබ")}}, Age::Child},
        {{QStringLiteral("Old man"), {QStringLiteral("old man")}, {u("සීයා")}}, Age::Old, Sex::Male},
        {{QStringLiteral("Old woman"), {QStringLiteral("old woman"), QStringLiteral("old lady")}, {u("ආච්චි")}},
         Age::Old, Sex::Female},
        {{QStringLiteral("Grandpa"), {QStringLiteral("grandpa"), QStringLiteral("grandfather"), QStringLiteral("granddad")}, {}},
         Age::Old, Sex::Male},
        {{QStringLiteral("Grandma"), {QStringLiteral("grandma"), QStringLiteral("grandmother"), QStringLiteral("granny")}, {}},
         Age::Old, Sex::Female},
        {{QStringLiteral("Mother"), {QStringLiteral("mother"), QStringLiteral("mom"), QStringLiteral("mum")},
          {u("අම්මා"), u("අම්ම")}},
         Age::Adult, Sex::Female},
        {{QStringLiteral("Father"), {QStringLiteral("father"), QStringLiteral("dad")}, {u("තාත්තා"), u("තාත්ත")}},
         Age::Adult, Sex::Male},
        {{QStringLiteral("Brother"), {QStringLiteral("brother")}, {u("අයියා"), u("මල්ලි")}}, Age::Any, Sex::Male},
        {{QStringLiteral("Sister"), {QStringLiteral("sister")}, {u("අක්කා"), u("නංගි")}}, Age::Any, Sex::Female},
        {{QStringLiteral("Uncle"), {QStringLiteral("uncle")}, {u("මාමා"), u("බාප්පා")}}, Age::Adult, Sex::Male},
        {{QStringLiteral("Aunt"), {QStringLiteral("aunty"), QStringLiteral("auntie"), QStringLiteral("aunt")},
          {u("නැන්දා")}},
         Age::Adult, Sex::Female},
        {{QStringLiteral("Man"), {QStringLiteral("man"), QStringLiteral("gentleman")}, {u("මිනිහා")}}, Age::Adult,
         Sex::Male},
        {{QStringLiteral("Woman"), {QStringLiteral("woman"), QStringLiteral("lady")}, {u("කාන්තාව"), u("ගෑනි")}},
         Age::Adult, Sex::Female},
        {{QStringLiteral("Teacher"), {QStringLiteral("teacher")}, {u("ගුරුතුමා"), u("ගුරුතුමිය"), u("ගුරුවරයා"), u("ටීචර්")}},
         Age::Adult, Sex::Any, Outfit::Teacher},
        {{QStringLiteral("Shop owner"),
          {QStringLiteral("shop owner"), QStringLiteral("store owner"), QStringLiteral("shopkeeper"),
           QStringLiteral("storekeeper"), QStringLiteral("seller"), QStringLiteral("vendor")},
          {u("මුදලාලි"), u("වෙළෙන්දා")}},
         Age::Adult, Sex::Male, Outfit::Shop},
        {{QStringLiteral("Doctor"), {QStringLiteral("doctor")}, {u("දොස්තර"), u("වෛද්‍ය")}}, Age::Adult, Sex::Any,
         Outfit::Doctor},
        {{QStringLiteral("Nurse"), {QStringLiteral("nurse")}, {u("හෙද")}}, Age::Adult, Sex::Female, Outfit::Nurse},
        {{QStringLiteral("Police officer"),
          {QStringLiteral("police officer"), QStringLiteral("policeman"), QStringLiteral("policewoman"),
           QStringLiteral("officer")},
          {u("පොලිස්")}},
         Age::Adult, Sex::Any, Outfit::Police},
        {{QStringLiteral("Driver"),
          {QStringLiteral("taxi driver"), QStringLiteral("bus driver"), QStringLiteral("driver")},
          {u("රියදුරා"), u("ඩ්‍රයිවර්")}},
         Age::Adult, Sex::Male, Outfit::Driver},
        {{QStringLiteral("Chef"), {QStringLiteral("chef"), QStringLiteral("cook")}, {u("කෝකියා")}}, Age::Adult,
         Sex::Any, Outfit::Chef},
        {{QStringLiteral("Farmer"), {QStringLiteral("farmer")}, {u("ගොවියා")}}, Age::Adult, Sex::Male, Outfit::Farmer},
        {{QStringLiteral("Waiter"), {QStringLiteral("waiter"), QStringLiteral("waitress")}, {}}, Age::Adult, Sex::Any,
         Outfit::Worker},
        {{QStringLiteral("Monk"), {QStringLiteral("monk")}, {u("හාමුදුරු"), u("භික්ෂු")}}, Age::Adult, Sex::Male,
         Outfit::Monk},
        {{QStringLiteral("King"), {QStringLiteral("king")}, {u("රජතුමා")}}, Age::Adult, Sex::Male, Outfit::Royal},
        {{QStringLiteral("Queen"), {QStringLiteral("queen")}, {u("රැජින")}}, Age::Adult, Sex::Female, Outfit::Royal},
        {{QStringLiteral("Prince"), {QStringLiteral("prince")}, {u("කුමාරයා")}}, Age::Child, Sex::Male, Outfit::Royal},
        {{QStringLiteral("Princess"), {QStringLiteral("princess")}, {u("කුමාරිය")}}, Age::Child, Sex::Female,
         Outfit::Royal},
        {{QStringLiteral("Guard"), {QStringLiteral("security guard"), QStringLiteral("guard"), QStringLiteral("soldier")},
          {u("මුරකරු"), u("සොල්දාදු")}},
         Age::Adult, Sex::Male, Outfit::Guard},
        {{QStringLiteral("Friend"), {QStringLiteral("friend")}, {u("යාළුවා"), u("යාලුවා"), u("මිතුරා")}}},
        {{QStringLiteral("Neighbour"), {QStringLiteral("neighbour"), QStringLiteral("neighbor")}, {u("අසල්වැසි")}},
         Age::Adult},
        {{QStringLiteral("Boss"), {QStringLiteral("boss"), QStringLiteral("manager")}, {}}, Age::Adult, Sex::Any,
         Outfit::Worker},
        {{QStringLiteral("Customer"), {QStringLiteral("customer")}, {u("පාරිභෝගික")}}, Age::Adult},
        {{QStringLiteral("Stranger"), {QStringLiteral("stranger")}, {}}, Age::Adult},
    };
    return list;
}

QString wordsAlternation(const QStringList& words)
{
    QStringList sorted = words;
    std::sort(sorted.begin(), sorted.end(), [](const QString& a, const QString& b) { return a.size() > b.size(); });
    QStringList escaped;
    for (const QString& w : sorted)
        escaped << QRegularExpression::escape(w).replace(QStringLiteral("\\ "), QStringLiteral("\\s+"));
    return escaped.join(QLatin1Char('|'));
}

const RoleInfo* infoFor(const QString& name)
{
    QString n = name.trimmed().toLower();
    for (const QString& article : {QStringLiteral("the "), QStringLiteral("a "), QStringLiteral("an ")}) {
        if (n.startsWith(article))
            n = n.mid(article.size()).trimmed();
    }
    n.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral(" "));
    for (const RoleInfo& r : infos()) {
        if (r.role.name.toLower() == n || r.role.english.contains(n))
            return &r;
        for (const QString& stem : r.role.sinhala) {
            if (n.startsWith(stem))
                return &r;
        }
    }
    return nullptr;
}

QColor grey(int v) { return QColor(v, v, v); }

} // namespace

const QList<StoryRole>& storyRoles()
{
    static const QList<StoryRole> roles = [] {
        QList<StoryRole> out;
        for (const RoleInfo& r : infos())
            out << r.role;
        return out;
    }();
    return roles;
}

const StoryRole* roleForName(const QString& name)
{
    const RoleInfo* info = infoFor(name);
    return info ? &info->role : nullptr;
}

QRegularExpression rolePattern(const StoryRole& role)
{
    QStringList alternatives;
    if (!role.english.isEmpty())
        alternatives << QStringLiteral("(?<![\\p{L}'’])(?:%1)(?![\\p{L}])").arg(wordsAlternation(role.english));
    if (!role.sinhala.isEmpty()) {
        // The word, without a case ending after it ("මුදලාලිගෙන්" = from
        // the shop owner), so the reader still sees the ending.
        alternatives << QStringLiteral("(?<![\\p{L}\\p{M}])(?:%1)[\\p{L}\\p{M}\\x{200D}]*?"
                                       "(?=(?:%2)?(?![\\p{L}\\p{M}\\x{200D}]))")
                            .arg(wordsAlternation(role.sinhala),
                                 QString::fromUtf8("ටත්|ගෙන්|ගේ|ගෙ|ට|ත්|ව|ය|යි|ද|ලා"));
    }
    QRegularExpression re(alternatives.join(QLatin1Char('|')), QRegularExpression::CaseInsensitiveOption);
    re.optimize();
    return re;
}

QList<RoleMention> roleMentions(const QString& text)
{
    using Hit = RoleMention;
    QList<Hit> hits;
    static const QString determiners =
        QStringLiteral("(?:the|a|an|his|her|their|my|our|your|this|that)\\s+(?:(?:old|young|little|kind|angry|tall|"
                       "small|big|new|friendly|nice|poor|rich|busy|sad|happy)\\s+)?");
    for (const RoleInfo& r : infos()) {
        QStringList patterns;
        if (!r.role.english.isEmpty()) {
            const QString words = wordsAlternation(r.role.english);
            // After a word like "the", or opening a sentence ("Grandma waves.").
            patterns << QStringLiteral("(?<![\\p{L}])%1(%2)(?![\\p{L}])").arg(determiners, words)
                     << QStringLiteral("(?:^|(?<=[.!?:]\\s)|(?<=\\n))\\s*(%1)(?![\\p{L}])").arg(words);
        }
        if (!r.role.sinhala.isEmpty())
            patterns << QStringLiteral("(?<![\\p{L}\\p{M}])((?:%1)[\\p{L}\\p{M}\\x{200D}]*)").arg(wordsAlternation(r.role.sinhala));
        for (int i = 0; i < patterns.size(); ++i) {
            const QRegularExpression re(patterns.at(i), QRegularExpression::CaseInsensitiveOption);
            const auto m = re.match(text);
            if (!m.hasMatch())
                continue;
            // A Sinhala story keeps the Sinhala word as the name.
            const bool sinhala = i == patterns.size() - 1 && !r.role.sinhala.isEmpty();
            QString name = r.role.name;
            if (sinhala) {
                for (const QString& stem : r.role.sinhala) {
                    if (m.captured(1).startsWith(stem)) {
                        name = stem;
                        break;
                    }
                }
            }
            hits << Hit{name, m.capturedStart(1)};
            break;
        }
    }
    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.pos < b.pos; });
    QList<Hit> out;
    for (const Hit& h : hits) {
        if (std::none_of(out.begin(), out.end(), [&](const Hit& o) { return o.name == h.name; }))
            out << h;
    }
    // "Old man" covers "man" said of the same person.
    auto drop = [&](const QString& longer, const QString& shorter) {
        if (std::any_of(out.begin(), out.end(), [&](const Hit& h) { return h.name == longer; }))
            out.removeIf([&](const Hit& h) { return h.name == shorter; });
    };
    drop(QStringLiteral("Old man"), QStringLiteral("Man"));
    drop(QStringLiteral("Old woman"), QStringLiteral("Woman"));
    return out;
}

QStringList rolesInText(const QString& text)
{
    QStringList out;
    for (const RoleMention& m : roleMentions(text))
        out << m.name;
    return out;
}

void applyRoleLook(const QString& name, CharacterDesign& d)
{
    const RoleInfo* r = infoFor(name);
    if (!r)
        return;
    // Age.
    if (r->age == Age::Child) {
        d.legs = LegLength::Short;
        d.body = BodyShape::Slim;
        d.setAccessory(Accessory::Glasses, false);
    } else if (r->age == Age::Old) {
        d.hairColor = grey(d.hairColor.lightness() % 2 ? 0xE8 : 0xC8);
        d.setAccessory(Accessory::Glasses, true);
        d.legs = LegLength::Regular;
        if (r->sex == Sex::Male && d.hair != HairStyle::Short)
            d.hair = HairStyle::Bald;
    } else if (r->age == Age::Adult) {
        d.legs = d.legs == LegLength::Short ? LegLength::Regular : d.legs;
    }
    // Man or woman.
    if (r->sex == Sex::Male) {
        if (d.hair == HairStyle::Long || d.hair == HairStyle::Ponytail || d.hair == HairStyle::Bob)
            d.hair = HairStyle::Short;
        if (d.bottom == BottomStyle::Skirt)
            d.bottom = BottomStyle::Pants;
        if (d.top == TopStyle::Dress)
            d.top = TopStyle::TShirt;
        d.setAccessory(Accessory::Bow, false);
    } else if (r->sex == Sex::Female) {
        if (d.hair == HairStyle::Bald || d.hair == HairStyle::Short || d.hair == HairStyle::Spiky)
            d.hair = r->age == Age::Old ? HairStyle::Bob : HairStyle::Long;
    }
    // Clothes for the job.
    switch (r->outfit) {
    case Outfit::Police:
        d.top = TopStyle::Jacket;
        d.topColor = QColor(0x1F, 0x2F, 0x5C);
        d.bottom = BottomStyle::Pants;
        d.bottomColor = QColor(0x1A, 0x22, 0x3D);
        d.shoes = ShoeStyle::Boots;
        d.shoeColor = QColor(0x15, 0x15, 0x18);
        d.setAccessory(Accessory::Cap, true);
        d.accessoryColor = QColor(0x1F, 0x2F, 0x5C);
        break;
    case Outfit::Doctor:
        d.top = TopStyle::Jacket;
        d.topColor = QColor(0xF4, 0xF6, 0xF8);
        d.setAccessory(Accessory::Glasses, true);
        break;
    case Outfit::Nurse:
        d.top = TopStyle::Dress;
        d.topColor = QColor(0xE8, 0xF1, 0xF8);
        break;
    case Outfit::Chef:
        d.top = TopStyle::LongSleeve;
        d.topColor = QColor(0xF8, 0xF8, 0xF4);
        d.bottomColor = QColor(0x33, 0x33, 0x38);
        break;
    case Outfit::Farmer:
        d.top = TopStyle::LongSleeve;
        d.topColor = QColor(0x6E, 0x8B, 0x3D);
        d.bottomColor = QColor(0x5A, 0x4A, 0x32);
        d.shoes = ShoeStyle::Boots;
        d.setAccessory(Accessory::Cap, true);
        d.accessoryColor = QColor(0xC9, 0xA2, 0x4A);
        break;
    case Outfit::Teacher:
        d.setAccessory(Accessory::Glasses, true);
        if (d.top == TopStyle::Tank)
            d.top = TopStyle::LongSleeve;
        break;
    case Outfit::Shop:
        d.top = TopStyle::LongSleeve;
        d.topColor = QColor(0xD9, 0xC6, 0xA5);
        d.bottom = BottomStyle::Pants;
        d.bottomColor = QColor(0x5B, 0x4A, 0x3A);
        d.body = BodyShape::Round;
        break;
    case Outfit::Driver:
        d.setAccessory(Accessory::Cap, true);
        break;
    case Outfit::Monk:
        d.hair = HairStyle::Bald;
        d.top = TopStyle::Dress;
        d.topColor = QColor(0xE0, 0x7B, 0x1A);
        d.bottomColor = QColor(0xE0, 0x7B, 0x1A);
        d.shoes = ShoeStyle::Sandals;
        d.accessories.clear();
        break;
    case Outfit::Royal:
        d.top = TopStyle::Jacket;
        d.topColor = QColor(0x7A, 0x1F, 0x5C);
        d.setAccessory(Accessory::Necklace, true);
        d.accessoryColor = QColor(0xF2, 0xC1, 0x2E);
        break;
    case Outfit::Guard:
        d.top = TopStyle::Jacket;
        d.topColor = QColor(0x3E, 0x4A, 0x2E);
        d.bottomColor = QColor(0x2E, 0x36, 0x22);
        d.shoes = ShoeStyle::Boots;
        d.setAccessory(Accessory::Cap, true);
        d.accessoryColor = QColor(0x3E, 0x4A, 0x2E);
        break;
    case Outfit::Worker:
        d.top = TopStyle::LongSleeve;
        break;
    case Outfit::Own: break;
    }
}

} // namespace cf::story
