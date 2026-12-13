// Check Story (TD-043): people named by who they are, things a story names,
// and the list of what the app can do, will make, or is missing.

#include "core/story/StoryBuilder.h"
#include "core/story/StoryCheck.h"
#include "core/story/StoryParser.h"
#include "core/story/StoryRoles.h"

#include <gtest/gtest.h>

using namespace cf;
using namespace cf::story;

namespace {

QString s(const char* text) { return QString::fromUtf8(text); }

const CheckItem* find(const StoryCheck& c, CheckKind kind, const QString& name)
{
    for (const CheckItem& i : c.items) {
        if (i.kind == kind && i.name == name)
            return &i;
    }
    return nullptr;
}

} // namespace

TEST(StoryRoles, PeopleNamedByWhoTheyAre)
{
    EXPECT_EQ(rolesInText(s("The kid asks the shop owner for a biscuit packet.")),
              (QStringList{s("Kid"), s("Shop owner")}));
    EXPECT_EQ(rolesInText(s("Grandma smiles. Her old man waves at a little girl.")),
              (QStringList{s("Grandma"), s("Old man"), s("Girl")}));
    EXPECT_EQ(rolesInText(s("A police officer stops the taxi driver.")), (QStringList{s("Police officer"), s("Driver")}));
    // Names and other words are not roles.
    EXPECT_TRUE(rolesInText(s("Mia walks to Manchester. Boys will be boys? No: kidding.")).isEmpty() ||
                !rolesInText(s("Mia walks to Manchester.")).contains(s("Man")));
    EXPECT_TRUE(rolesInText(s("Mia walks to Manchester.")).isEmpty());
    // Sinhala keeps the Sinhala word, without its case ending.
    EXPECT_EQ(rolesInText(s("ළමයා මුදලාලිගෙන් බිස්කට් පැකට් එකක් ඉල්ලනවා.")), (QStringList{s("ළමයා"), s("මුදලාලි")}));
    const QRegularExpression re = rolePattern(*roleForName(s("මුදලාලි")));
    const auto m = re.match(s("මුදලාලිගෙන් ඉල්ලනවා"));
    ASSERT_TRUE(m.hasMatch());
    EXPECT_EQ(m.captured(), s("මුදලාලි"));

    ASSERT_NE(roleForName(s("the Shop Owner")), nullptr);
    EXPECT_EQ(roleForName(s("shopkeeper"))->name, s("Shop owner"));
    EXPECT_EQ(roleForName(s("Mia")), nullptr);
}

TEST(StoryRoles, TheyBecomeCharactersWithAFittingLook)
{
    const ParseResult r = parseStory(s("The kid walks to the shop. The kid asks the shop owner for a biscuit packet. "
                                       "The shop owner smiles."));
    QStringList cast;
    for (const CastMember& m : r.board.cast)
        cast << m.name;
    EXPECT_TRUE(cast.contains(s("Kid"))) << cast.join(u',').toStdString();
    EXPECT_TRUE(cast.contains(s("Shop owner"))) << cast.join(u',').toStdString();
    ASSERT_FALSE(r.board.scenes.isEmpty());
    const QList<StoryBeat>& beats = r.board.scenes.first().beats;
    ASSERT_GE(beats.size(), 3);
    EXPECT_EQ(beats.at(0).character, s("Kid"));
    EXPECT_EQ(beats.at(0).motion, s("walk"));
    EXPECT_EQ(beats.at(2).character, s("Shop owner"));
    EXPECT_EQ(beats.at(2).expression, s("happy"));

    const character::Character grandpa = makeStoryCharacter(s("Grandpa"));
    EXPECT_TRUE(grandpa.design.has(character::Accessory::Glasses));
    EXPECT_GT(grandpa.design.hairColor.lightness(), 180); // grey or white
    EXPECT_EQ(makeStoryCharacter(s("Kid")).design.legs, character::LegLength::Short);
    const character::Character police = makeStoryCharacter(s("Police officer"));
    EXPECT_EQ(police.design.top, character::TopStyle::Jacket);
    EXPECT_TRUE(police.design.has(character::Accessory::Cap));
    const character::Character mother = makeStoryCharacter(s("Mother"));
    EXPECT_NE(mother.design.hair, character::HairStyle::Bald);
    EXPECT_NE(mother.design.hair, character::HairStyle::Short);
    // An ordinary name keeps its own look.
    EXPECT_EQ(makeStoryCharacter(s("Mia")).design, makeStoryCharacter(s("Mia")).design);
}

TEST(StoryCheck, ThingsAStoryNames)
{
    EXPECT_EQ(objectsInText(s("He buys a biscuit packet and two cups of tea.")),
              (QStringList{s("biscuit packet"), s("cup"), s("tea")}));
    EXPECT_EQ(objectsInText(s("Mia eats ice cream under the trees.")), (QStringList{s("ice cream"), s("tree")}));
    EXPECT_TRUE(objectsInText(s("Mia walks home.")).isEmpty());
    EXPECT_EQ(objectsInText(s("ළමයා බිස්කට් පැකට් එකක් ගන්නවා.")), (QStringList{s("biscuit packet")}));
}

TEST(StoryCheck, NearestMotions)
{
    EXPECT_EQ(closestMotion(s("gives")), s("give"));
    EXPECT_EQ(closestMotion(s("pays")), s("give"));
    EXPECT_EQ(closestMotion(s("hugged")), s("hug"));
    EXPECT_EQ(closestMotion(s("stopped")), s("idle"));
    EXPECT_EQ(closestMotion(s("drinking")), s("eat"));
    EXPECT_EQ(closestMotion(s("picks up")), s("pick"));
    EXPECT_EQ(closestMotion(s("knocks")), s("point"));
    EXPECT_TRUE(closestMotion(s("xyzzy")).isEmpty());
}

TEST(StoryCheck, ListsWhatIsReadyMadeOrMissing)
{
    const ParseResult r = parseStory(s("Characters: Mia\n"
                                       "Mia walks to the shop. The kid pays money to the shop owner. "
                                       "The shop owner gives the kid a biscuit packet. Mia waves."));
    // Mia is in the library already.
    character::Character mia = character::makeCharacter(s("Mia"));
    Storyboard board = r.board;
    if (CastMember* m = board.castMember(s("Mia")))
        m->characterId = mia.id;
    const StoryCheck c = checkStory(board, [&](const QString& id) { return id == mia.id ? &mia : nullptr; });

    ASSERT_NE(find(c, CheckKind::Character, s("Mia")), nullptr);
    EXPECT_EQ(find(c, CheckKind::Character, s("Mia"))->state, CheckState::Ready);
    ASSERT_NE(find(c, CheckKind::Character, s("Shop owner")), nullptr);
    EXPECT_EQ(find(c, CheckKind::Character, s("Shop owner"))->state, CheckState::WillMake);
    EXPECT_TRUE(find(c, CheckKind::Character, s("Shop owner"))->detail.contains(s("shop owner")));

    // The shop has no background yet.
    const CheckItem* place = nullptr;
    for (const CheckItem& i : c.items)
        if (i.kind == CheckKind::Place)
            place = &i;
    ASSERT_NE(place, nullptr);
    EXPECT_EQ(place->state, CheckState::Missing);
    EXPECT_EQ(place->fix, s("shop"));

    // Things to draw.
    ASSERT_NE(find(c, CheckKind::Object, s("biscuit packet")), nullptr);
    EXPECT_EQ(find(c, CheckKind::Object, s("biscuit packet"))->state, CheckState::Missing);
    ASSERT_NE(find(c, CheckKind::Object, s("money")), nullptr);

    // "pays" has no motion: giving comes nearest; walking and waving are fine.
    const CheckItem* gives = find(c, CheckKind::Action, s("pays"));
    ASSERT_NE(gives, nullptr);
    EXPECT_EQ(gives->state, CheckState::Missing);
    EXPECT_EQ(gives->fix, s("give"));
    EXPECT_NE(find(c, CheckKind::Action, s("Give")), nullptr); // "gives" is a motion now
    EXPECT_GE(gives->scene, 0);
    EXPECT_GE(gives->beat, 0);
    EXPECT_NE(find(c, CheckKind::Action, s("Walk")), nullptr);
    EXPECT_GE(c.count(CheckState::Missing), 4);

    // Choosing the motion fixes the moment.
    const Storyboard fixed = withMotion(board, gives->scene, gives->beat, gives->fix);
    const StoryBeat& b = fixed.scenes.at(gives->scene).beats.at(gives->beat);
    EXPECT_EQ(b.motion, s("give"));
    EXPECT_TRUE(b.note.isEmpty());
    const StoryCheck again = checkStory(fixed, [&](const QString& id) { return id == mia.id ? &mia : nullptr; });
    EXPECT_LT(again.count(CheckKind::Action, CheckState::Missing), c.count(CheckKind::Action, CheckState::Missing));
}

// Drawn things (TD-049): what each scene shows, one picture for a thing in
// every scene that names it, and Check Story counts it as ready.
TEST(StoryCheck, DrawnThings)
{
    const ParseResult r = parseStory(s("Scene 1: The shop\nCharacters: Mia, Leo\n"
                                       "Mia gives a biscuit packet to Leo.\n\n"
                                       "Scene 2: The park\nSetting: park\nCharacters: Leo\n"
                                       "Leo eats the biscuit packet on the bench.\n\n"
                                       "Scene 3: Home\nCharacters: Mia\nMia reads a book.\n"));
    ASSERT_EQ(r.board.scenes.size(), 3);
    EXPECT_EQ(thingsToShow(r.board.scenes.at(0)), (QStringList{s("biscuit packet")}));
    // The park has a bench already.
    EXPECT_EQ(thingsToShow(r.board.scenes.at(1)), (QStringList{s("biscuit packet")}));
    EXPECT_EQ(thingsToShow(r.board.scenes.at(2)), (QStringList{s("book")}));

    auto missingThings = [](const Storyboard& b) {
        const StoryCheck c = checkStory(b, [](const QString&) { return nullptr; });
        return c.count(CheckKind::Object, CheckState::Missing);
    };
    EXPECT_EQ(missingThings(r.board), 3);

    Storyboard drawn = withThingPicture(r.board, s("Biscuit Packet"), s("asset-1"));
    EXPECT_EQ(thingPicture(drawn.scenes.at(0), s("biscuit packet")), s("asset-1"));
    EXPECT_EQ(thingPicture(drawn.scenes.at(1), s("biscuit packet")), s("asset-1"));
    EXPECT_TRUE(drawn.scenes.at(2).props.isEmpty());
    EXPECT_EQ(missingThings(drawn), 1);
    const StoryCheck c = checkStory(drawn, [](const QString&) { return nullptr; });
    for (const CheckItem& i : c.items) {
        if (i.kind == CheckKind::Object && i.name == s("biscuit packet"))
            EXPECT_TRUE(i.detail.contains(s("drawn by AI"))) << i.detail.toStdString();
    }

    // Drawing again replaces it; an empty id goes back to a shape.
    drawn = withThingPicture(drawn, s("biscuit packet"), s("asset-2"));
    ASSERT_EQ(drawn.scenes.at(0).props.size(), 1);
    EXPECT_EQ(drawn.scenes.at(0).props.first().assetId, s("asset-2"));
    drawn = withThingPicture(drawn, s("biscuit packet"), QString());
    EXPECT_TRUE(drawn.scenes.at(0).props.isEmpty());
    EXPECT_EQ(drawn, r.board);
}
