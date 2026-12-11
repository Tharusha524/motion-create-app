#include "core/character/Character.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QSet>

#include <gtest/gtest.h>

using namespace cf::character;

namespace {

template <typename E>
void expectUniqueIds()
{
    QSet<QString> ids;
    for (const auto& e : enumEntries<E>()) {
        EXPECT_FALSE(e.id.isEmpty());
        EXPECT_FALSE(e.label.isEmpty());
        EXPECT_FALSE(ids.contains(e.id)) << e.id.toStdString();
        ids.insert(e.id);
        EXPECT_EQ(enumFromId<E>(e.id, enumEntries<E>().constLast().value), e.value);
    }
}

Character sample()
{
    Character c = makeCharacter(QStringLiteral("Mila"));
    c.category = QStringLiteral("Heroes");
    c.design.head = HeadShape::Pear;
    c.design.hair = HairStyle::Ponytail;
    c.design.hairColor = QColor(0xC1, 0x44, 0x1E);
    c.design.setAccessory(Accessory::Glasses, true);
    c.design.setAccessory(Accessory::Bow, true);
    Expression e = makeCustomExpression(builtInExpressions().at(1), QStringLiteral("Cheeky"));
    e.mouth = MouthState::Smirk;
    e.extras = {FaceExtra::Blush};
    c.customExpressions << e;
    c.defaultExpressionId = e.id;
    return c;
}

} // namespace

TEST(CharacterModel, EnumIdsAreUniqueAndRoundTrip)
{
    expectUniqueIds<CharacterKind>();
    expectUniqueIds<HeadShape>();
    expectUniqueIds<BodyShape>();
    expectUniqueIds<LegLength>();
    expectUniqueIds<HandStyle>();
    expectUniqueIds<EyeStyle>();
    expectUniqueIds<BrowStyle>();
    expectUniqueIds<NoseStyle>();
    expectUniqueIds<MouthSize>();
    expectUniqueIds<HairStyle>();
    expectUniqueIds<TopStyle>();
    expectUniqueIds<BottomStyle>();
    expectUniqueIds<ShoeStyle>();
    expectUniqueIds<Accessory>();
    expectUniqueIds<EyeState>();
    expectUniqueIds<BrowState>();
    expectUniqueIds<MouthState>();
    expectUniqueIds<FaceExtra>();
}

TEST(CharacterModel, TenDistinctBuiltInExpressions)
{
    const auto& list = builtInExpressions();
    ASSERT_EQ(list.size(), 10);
    QSet<QString> ids;
    for (const Expression& e : list) {
        EXPECT_TRUE(e.builtIn);
        ids.insert(e.id);
        EXPECT_TRUE(isBuiltInExpressionId(e.id));
    }
    EXPECT_EQ(ids.size(), 10);
    for (int i = 0; i < list.size(); ++i) {
        for (int j = i + 1; j < list.size(); ++j) {
            const Expression& a = list.at(i);
            const Expression& b = list.at(j);
            EXPECT_FALSE(a.eyes == b.eyes && a.brows == b.brows && a.mouth == b.mouth && a.extras == b.extras)
                << a.id.toStdString() << " vs " << b.id.toStdString();
        }
    }
    EXPECT_EQ(list.constFirst().id, QStringLiteral("neutral"));
}

TEST(CharacterModel, JsonRoundTrip)
{
    const Character c = sample();
    ASSERT_TRUE(validateCharacter(c).ok());
    auto back = Character::fromJsonBytes(c.toJsonBytes());
    ASSERT_TRUE(back.ok()) << back.error().toStdString();
    EXPECT_EQ(back.value(), c);
    EXPECT_EQ(back.value().defaultExpression().name, QStringLiteral("Cheeky"));
}

TEST(CharacterModel, ImageLayersRoundTrip)
{
    Character c = makeCharacter(QStringLiteral("Paper cat"), CharacterKind::Image);
    c.layers << ImageLayer{QStringLiteral("asset-1"), QStringLiteral("Body"), 10.5, -4, 1.25};
    c.layers << ImageLayer{QStringLiteral("asset-2"), QStringLiteral("Hat"), 0, -380, 0.4};
    auto back = Character::fromJsonBytes(c.toJsonBytes());
    ASSERT_TRUE(back.ok()) << back.error().toStdString();
    EXPECT_EQ(back.value(), c);
}

TEST(CharacterModel, UnknownFieldsArePreserved)
{
    QJsonObject json = sample().toJson();
    json[QStringLiteral("futureRig")] = QJsonObject{{QStringLiteral("bones"), 12}};
    auto parsed = Character::fromJson(json);
    ASSERT_TRUE(parsed.ok());
    EXPECT_EQ(parsed.value().toJson().value(QStringLiteral("futureRig")).toObject().value(QStringLiteral("bones")).toInt(),
              12);
}

TEST(CharacterModel, UnknownOptionIdsFallBackToDefaults)
{
    QJsonObject json = sample().toJson();
    QJsonObject design = json.value(QStringLiteral("design")).toObject();
    design[QStringLiteral("hair")] = QStringLiteral("mohawk-from-the-future");
    design[QStringLiteral("skin")] = QStringLiteral("not a colour");
    design[QStringLiteral("accessories")] = QJsonArray{QStringLiteral("cape"), QStringLiteral("glasses")};
    json[QStringLiteral("design")] = design;
    json[QStringLiteral("defaultExpression")] = QStringLiteral("missing");

    auto parsed = Character::fromJson(json);
    ASSERT_TRUE(parsed.ok()) << parsed.error().toStdString();
    EXPECT_EQ(parsed.value().design.hair, CharacterDesign{}.hair);
    EXPECT_EQ(parsed.value().design.skin, CharacterDesign{}.skin);
    EXPECT_EQ(parsed.value().design.accessories, QList<Accessory>{Accessory::Glasses});
    EXPECT_EQ(parsed.value().defaultExpressionId, QStringLiteral("neutral"));
}

TEST(CharacterModel, RejectsWrongOrNewerFormat)
{
    QJsonObject json = sample().toJson();
    json[QStringLiteral("formatVersion")] = kCharacterFormatVersion + 1;
    auto newer = Character::fromJson(json);
    ASSERT_FALSE(newer.ok());
    EXPECT_TRUE(newer.error().contains(QStringLiteral("newer version")));

    json = sample().toJson();
    json[QStringLiteral("format")] = QStringLiteral("something-else");
    EXPECT_FALSE(Character::fromJson(json).ok());

    EXPECT_FALSE(Character::fromJsonBytes("{ not json").ok());
    EXPECT_FALSE(Character::fromJsonBytes("[1,2]").ok());
}

TEST(CharacterModel, ValidationRules)
{
    Character c = sample();
    c.name = QStringLiteral("   ");
    EXPECT_FALSE(validateCharacter(c).ok());

    c = sample();
    c.name = QString(kMaxNameLength + 1, QLatin1Char('a'));
    EXPECT_FALSE(validateCharacter(c).ok());

    c = sample();
    c.id = QStringLiteral("not-a-uuid");
    EXPECT_FALSE(validateCharacter(c).ok());

    c = sample();
    c.customExpressions << c.customExpressions.constFirst(); // duplicate id
    EXPECT_FALSE(validateCharacter(c).ok());

    c = sample();
    c.customExpressions.first().id = QStringLiteral("happy"); // clashes with a built-in
    c.defaultExpressionId = QStringLiteral("happy");
    EXPECT_FALSE(validateCharacter(c).ok());

    c = makeCharacter(QStringLiteral("Img"), CharacterKind::Image);
    c.layers << ImageLayer{QStringLiteral("a"), QStringLiteral("L"), 0, 0, 10.0};
    EXPECT_FALSE(validateCharacter(c).ok());
    c.layers.first().scale = 1.0;
    c.layers.first().offsetX = 1e6;
    EXPECT_FALSE(validateCharacter(c).ok());
    c.layers.first().offsetX = 0;
    EXPECT_TRUE(validateCharacter(c).ok());
}

TEST(CharacterModel, ExpressionLookupFallsBackToNeutral)
{
    const Character c = sample();
    EXPECT_EQ(c.expression(QStringLiteral("angry")).id, QStringLiteral("angry"));
    EXPECT_EQ(c.expression(QStringLiteral("nope")).id, QStringLiteral("neutral"));
    EXPECT_EQ(c.allExpressions().size(), 11);
}

TEST(CharacterModel, AccessoriesStaySortedWithoutDuplicates)
{
    CharacterDesign d;
    d.setAccessory(Accessory::Necklace, true);
    d.setAccessory(Accessory::Glasses, true);
    d.setAccessory(Accessory::Glasses, true);
    EXPECT_EQ(d.accessories, (QList<Accessory>{Accessory::Glasses, Accessory::Necklace}));
    d.setAccessory(Accessory::Glasses, false);
    EXPECT_EQ(d.accessories, QList<Accessory>{Accessory::Necklace});
}

TEST(CharacterModel, RandomizeIsDeterministicForASeedAndVaried)
{
    QRandomGenerator a(42);
    QRandomGenerator b(42);
    CharacterDesign da;
    CharacterDesign db;
    randomizeDesign(da, a);
    randomizeDesign(db, b);
    EXPECT_EQ(da, db);
    EXPECT_NE(da.topColor, da.bottomColor);

    QSet<QString> seen;
    QRandomGenerator r(7);
    for (int i = 0; i < 20; ++i) {
        CharacterDesign d;
        randomizeDesign(d, r);
        seen.insert(QString::fromUtf8(QJsonDocument(Character{.design = d}.toJson()).toJson()));
    }
    EXPECT_GT(seen.size(), 15);
}
