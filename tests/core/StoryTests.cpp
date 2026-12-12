#include "core/audio/AudioCache.h"
#include "core/audio/AudioMixer.h"
#include "core/character/CharacterLibrary.h"
#include "core/project/Project.h"
#include "core/scene/AnimationPresets.h"
#include "core/scene/SceneAnimation.h"
#include "core/scene/SceneLibrary.h"
#include "core/story/StoryBuilder.h"
#include "core/story/StoryParser.h"
#include "core/util/FileUtils.h"
#include "support/TestSupport.h"

#include <QDir>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QUndoStack>

#include <gtest/gtest.h>

#include <iostream>

using namespace cf;
using namespace cf::story;

namespace {

QString s(const char* text) { return QString::fromUtf8(text); }

std::string str(const QString& text) { return text.toStdString(); }

/// "kind character motion expression [+]" for compact comparisons.
QString describe(const StoryBeat& b)
{
    QString out = toString(b.kind);
    if (!b.character.isEmpty())
        out += QLatin1Char(' ') + b.character;
    if (!b.motion.isEmpty())
        out += QLatin1Char(' ') + b.motion;
    if (!b.expression.isEmpty())
        out += QStringLiteral(" :") + b.expression;
    if (b.withPrevious)
        out += QStringLiteral(" +");
    return out;
}

QStringList describe(const StoryScene& scene)
{
    QStringList out;
    for (const StoryBeat& b : scene.beats)
        out << describe(b);
    return out;
}

void printScene(const StoryScene& scene)
{
    for (const QString& line : describe(scene))
        std::cout << "    " << str(line) << "\n";
}

} // namespace

// ---- Parser ------------------------------------------------------------

TEST(StoryParser, ExampleStoryBecomesThreeScenes)
{
    const ParseResult r = parseStory(exampleStory());
    EXPECT_TRUE(r.warnings.isEmpty()) << str(r.warnings.join(QLatin1Char('\n')));
    ASSERT_EQ(r.board.scenes.size(), 3);
    ASSERT_EQ(r.board.cast.size(), 2);
    EXPECT_EQ(r.board.cast.at(0).name, s("Mia"));
    EXPECT_EQ(r.board.cast.at(1).name, s("Leo"));
    EXPECT_TRUE(r.board.cast.at(0).characterId.isEmpty()); // nothing in the library

    const StoryScene& park = r.board.scenes.at(0);
    EXPECT_EQ(park.title, s("A windy day in the park"));
    EXPECT_EQ(park.setting, s("park"));
    printScene(park);
    EXPECT_EQ(describe(park), (QStringList{s("action Mia run"), s("action Leo wave"), s("dialogue Mia talk"),
                                           s("dialogue Leo talk :sad"), s("action Mia sit"), s("action Mia cry")}));
    EXPECT_EQ(park.beats.at(2).text, s("Have you seen my kite?"));
    EXPECT_EQ(park.beats.at(3).text, s("No. I only found this string."));

    const StoryScene& beach = r.board.scenes.at(1);
    EXPECT_EQ(beach.setting, s("beach"));
    printScene(beach);
    // "Suddenly he jumps" → Leo; the quote is Leo's; narration at the end.
    EXPECT_EQ(describe(beach), (QStringList{s("action Leo walk"), s("action Leo jump"), s("dialogue Leo talk"),
                                            s("action Mia laugh"), s("action Mia dance"), s("narration")}));
    EXPECT_EQ(beach.beats.at(2).text, s("I see it!"));
    EXPECT_TRUE(beach.beats.last().text.startsWith(s("The kite was caught")));

    const StoryScene& home = r.board.scenes.at(2);
    EXPECT_EQ(home.setting, s("room")); // "home" beats "night"
    printScene(home);
    EXPECT_EQ(describe(home), (QStringList{s("action Mia sit"), s("action Leo sit +"), s("dialogue Mia talk :happy"),
                                           s("action Leo :sleeping")}));
    EXPECT_EQ(home.characters, (QStringList{s("Mia"), s("Leo")}));
}

TEST(StoryParser, ScreenplayFormat)
{
    const QString text = s("INT. KITCHEN - NIGHT\n"
                           "\n"
                           "SAM\n"
                           "(angrily)\n"
                           "Who ate my cake?\n"
                           "\n"
                           "JO (V.O.)\n"
                           "Not me!\n"
                           "\n"
                           "EXT. GARDEN - DAY\n"
                           "Sam runs outside.\n");
    const ParseResult r = parseStory(text);
    ASSERT_EQ(r.board.scenes.size(), 2);
    EXPECT_EQ(r.board.scenes.at(0).title, s("Kitchen - Night"));
    EXPECT_EQ(r.board.scenes.at(0).setting, s("room"));
    EXPECT_EQ(describe(r.board.scenes.at(0)), (QStringList{s("dialogue Sam talk :angry"), s("dialogue Jo talk")}));
    EXPECT_EQ(r.board.scenes.at(0).beats.at(0).text, s("Who ate my cake?"));
    EXPECT_EQ(r.board.scenes.at(1).setting, s("park"));
    EXPECT_EQ(describe(r.board.scenes.at(1)), QStringList{s("action Sam run")});
    ASSERT_EQ(r.board.cast.size(), 2);
}

TEST(StoryParser, ProseDialogueAndPronouns)
{
    const QString text = s("\"Hello,\" said Tom. Ann smiles. \"Hi!\" she replies. They dance together.\n"
                           "Tom waves and says \"Bye!\"");
    const ParseResult r = parseStory(text);
    ASSERT_EQ(r.board.scenes.size(), 1);
    const StoryScene& sc = r.board.scenes.first();
    EXPECT_EQ(sc.title, s("Scene 1"));
    printScene(sc);
    EXPECT_EQ(describe(sc), (QStringList{s("dialogue Tom talk"), s("action Ann :happy"), s("dialogue Ann talk"),
                                         s("action Ann dance"), s("action Tom wave"), s("dialogue Tom talk +")}));
    EXPECT_EQ(sc.beats.at(0).text, s("Hello,"));
    EXPECT_EQ(sc.beats.at(2).text, s("Hi!"));
    // "They" after Ann's line refers to her only (the last subject).
    EXPECT_EQ(sc.beats.at(3).character, s("Ann"));
}

TEST(StoryParser, UnknownVerbsAreNotedNotGuessed)
{
    const ParseResult r = parseStory(s("Mia polishes the old lamp. Mia is a painter."));
    ASSERT_EQ(r.board.scenes.size(), 1);
    const StoryScene& sc = r.board.scenes.first();
    ASSERT_EQ(sc.beats.size(), 2);
    EXPECT_TRUE(sc.beats.at(0).motion.isEmpty());
    EXPECT_TRUE(sc.beats.at(0).note.contains(s("polishes"))) << str(sc.beats.at(0).note);
    EXPECT_TRUE(sc.beats.at(1).note.contains(s("Nothing to animate"))) << str(sc.beats.at(1).note);
    const QStringList warnings = storyWarnings(r.board, {});
    EXPECT_TRUE(warnings.join(QLatin1Char('\n')).contains(s("polishes")));
}

TEST(StoryParser, MoreActionWords)
{
    const ParseResult r = parseStory(
        s("Characters: Mia, Leo\nMia claps. Leo nods. Mia shakes her head. Leo lies down. Mia looks around. "
          "Leo tiptoes. Mia hugs Leo. Leo climbs. Mia shrugs. Leo kicks. Mia bows. Leo cheers. Mia thinks. "
          "Leo shivers. Mia eats. Leo throws. Mia points. Leo jogs. Mia yawns. Leo is worried."));
    ASSERT_EQ(r.board.scenes.size(), 1);
    const StoryScene& sc = r.board.scenes.first();
    printScene(sc);
    EXPECT_EQ(describe(sc),
              (QStringList{s("action Mia clap"), s("action Leo nod"), s("action Mia shake"), s("action Leo lie"),
                           s("action Mia look"), s("action Leo sneak"), s("action Mia hug"), s("action Leo climb"),
                           s("action Mia shrug"), s("action Leo kick"), s("action Mia bow"), s("action Leo cheer"),
                           s("action Mia think"), s("action Leo shiver :scared"), s("action Mia eat"), s("action Leo throw"),
                           s("action Mia point"), s("action Leo run"), s("action Mia :sleeping"),
                           s("action Leo :scared")}));
}

TEST(StoryParser, EveryMotionHasAnAnimation)
{
    QSet<QString> presets;
    for (const scene::AnimationPreset& p : scene::animationPresets())
        presets.insert(p.id);
    const ParseResult r = parseStory(
        s("Characters: Mia, Leo\nMia walks. Mia runs. Mia jumps. Mia sits. Mia stands up. Mia falls. Mia waves. "
          "Mia dances. Mia cries. Mia laughs. Mia waits. Mia turns around. Mia claps. Mia nods. Mia shakes her head. "
          "Mia lies down. Mia looks around. Mia sneaks. Mia hugs Leo. Mia climbs. Mia shrugs. Mia kicks. Mia bows. "
          "Mia cheers. Mia thinks. Mia shivers. Mia eats. Mia throws. Mia points. Mia: Hello.\n"
          "මියා දුවනවා. මියා ලියෝ ළඟට ඇවිදිනවා. මියා නටනවා. මියා හිනා වෙනවා. මියා අත වනනවා. මියා ඔළුව වනනවා."));
    int motions = 0;
    for (const StoryBeat& b : r.board.scenes.first().beats) {
        if (b.motion.isEmpty())
            continue;
        ++motions;
        EXPECT_TRUE(presets.contains(b.motion)) << str(b.motion);
    }
    EXPECT_GE(motions, 35);
}

TEST(StoryParser, SinhalaStory)
{
    const ParseResult r = parseStory(
        s("මාතෘකාව: නැතිවූ සරුංගලය\n"
          "චරිත: මියා, ලියෝ\n\n"
          "දර්ශනය 1: උද්‍යානයේ\n"
          "මියා දුවනවා.\n"
          "ලියෝ අත වනනවා.\n"
          "මියා: ඔයා මගේ සරුංගලය දැක්කද?\n"
          "ලියෝ (sad): නැහැ.\n"
          "මියා ලියෝ ළඟට ඇවිදිනවා.\n"
          "ඇය අඬනවා.\n"
          "මියා සහ ලියෝ නටනවා.\n\n"
          "දර්ශනය 2: වෙරළ\n"
          "ලියෝ පනිනවා. මියා සතුටින් හිනා වෙනවා.\n"
          "කථකයා: සරුංගලය ගසක හිරවෙලා තිබුණා.\n"));
    EXPECT_TRUE(r.warnings.isEmpty()) << str(r.warnings.join(QLatin1Char('\n')));
    ASSERT_EQ(r.board.cast.size(), 2);
    EXPECT_EQ(r.board.cast.at(0).name, s("මියා"));
    EXPECT_EQ(r.board.cast.at(1).name, s("ලියෝ"));
    ASSERT_EQ(r.board.scenes.size(), 2);

    const StoryScene& park = r.board.scenes.at(0);
    EXPECT_EQ(park.title, s("උද්‍යානයේ"));
    EXPECT_EQ(park.setting, s("park"));
    printScene(park);
    // "ලියෝ ළඟට" (to Leo): Mia walks, not Leo. "ඇය" (she) is Mia.
    EXPECT_EQ(describe(park), (QStringList{s("action මියා run"), s("action ලියෝ wave"), s("dialogue මියා talk"),
                                           s("dialogue ලියෝ talk :sad"), s("action මියා walk"),
                                           s("action මියා cry"), s("action මියා dance"),
                                           s("action ලියෝ dance +")}));

    const StoryScene& beach = r.board.scenes.at(1);
    EXPECT_EQ(beach.setting, s("beach"));
    printScene(beach);
    EXPECT_EQ(describe(beach), (QStringList{s("action ලියෝ jump"), s("action මියා laugh :happy"), s("narration")}));
}

TEST(StoryParser, SinhalaNamesFoundWithoutCastLine)
{
    // No "චරිත:" line: names come from the dialogue and from sentences
    // with a known verb; a case ending ("මියාට") is still the same name.
    const ParseResult r = parseStory(s("මියා: ආයුබෝවන්!\nලියෝ දුවනවා. ලියෝ මියාට අත වනනවා.\n"));
    QStringList names;
    for (const CastMember& c : r.board.cast)
        names << c.name;
    EXPECT_EQ(names, (QStringList{s("මියා"), s("ලියෝ")}));
    ASSERT_EQ(r.board.scenes.size(), 1);
    printScene(r.board.scenes.first());
    EXPECT_EQ(describe(r.board.scenes.first()),
              (QStringList{s("dialogue මියා talk"), s("action ලියෝ run"), s("action ලියෝ wave")}));
}

TEST(StoryParser, SinhalaLightAndSettings)
{
    EXPECT_EQ(settingForText(s("මුහුදු වෙරළ")), s("beach"));
    EXPECT_EQ(settingForText(s("ගෙදර කාමරය")), s("room"));
    EXPECT_EQ(settingForText(s("කැලේ")), s("park"));
    EXPECT_EQ(lightForText(s("හවස උද්‍යානයේ")), s("evening"));
    EXPECT_EQ(lightChangeForText(s("ඉර බැස ගියා.")), s("light-sunset"));
    EXPECT_EQ(lightChangeForText(s("මියා ලයිට් එක නිවුවා.")), s("light-off"));
    EXPECT_EQ(lightChangeForText(s("රෑ වුණා.")), s("light-night"));
}

TEST(StoryParser, NamesNarrationAndSettings)
{
    // "Dogs" is not a name: the word is also used in lower case.
    const ParseResult r = parseStory(s("It was a quiet morning. Dogs run. The dogs bark loudly."));
    ASSERT_EQ(r.board.scenes.size(), 1);
    EXPECT_TRUE(r.board.cast.isEmpty());
    ASSERT_EQ(r.board.scenes.first().beats.size(), 1); // narration merged into one moment
    EXPECT_EQ(r.board.scenes.first().beats.first().kind, BeatKind::Narration);
    EXPECT_EQ(r.board.scenes.first().setting, s("blank"));

    EXPECT_EQ(settingForText(s("A moonlit beach")), s("night"));
    EXPECT_EQ(settingForText(s("The kitchen at night")), s("room"));
    EXPECT_EQ(settingForText(s("By the sea")), s("beach"));
    EXPECT_EQ(settingForText(s("Deep in the forest")), s("park"));
    EXPECT_TRUE(settingForText(s("Somewhere")).isEmpty());

    // "Setting:" overrides the heading.
    const ParseResult r2 = parseStory(s("# Arrival\nSetting: on the beach\nRex jumps."));
    ASSERT_EQ(r2.board.scenes.size(), 1);
    EXPECT_EQ(r2.board.scenes.first().title, s("Arrival"));
    EXPECT_EQ(r2.board.scenes.first().setting, s("beach"));

    EXPECT_LT(speakingSeconds(s("Hi")), speakingSeconds(s("This line has quite a few more words in it")));
    EXPECT_DOUBLE_EQ(speakingSeconds(s("Hi")), 1.2);
    EXPECT_DOUBLE_EQ(speakingSeconds(QString(s("word ")).repeated(200)), 15.0);

    const ParseResult empty = parseStory(s("  \n "));
    EXPECT_TRUE(empty.board.isEmpty());
    EXPECT_FALSE(empty.warnings.isEmpty());
}

TEST(StoryParser, CastsLibraryCharacters)
{
    const QList<CastMember> library = {{s("Mia Rose"), s("id-mia")}, {s("Captain Rex"), s("id-rex")}};
    const ParseResult r = parseStory(s("Mia waves. Captain Rex jumps over the wall.\nZoe: Wow!"), library);
    ASSERT_EQ(r.board.cast.size(), 3);
    EXPECT_EQ(r.board.cast.at(0).name, s("Mia"));
    EXPECT_EQ(r.board.cast.at(0).characterId, s("id-mia")); // first word of "Mia Rose"
    EXPECT_EQ(r.board.cast.at(1).name, s("Captain Rex"));
    EXPECT_EQ(r.board.cast.at(1).characterId, s("id-rex"));
    EXPECT_EQ(r.board.cast.at(2).name, s("Zoe"));
    EXPECT_TRUE(r.board.cast.at(2).characterId.isEmpty());
    EXPECT_EQ(describe(r.board.scenes.first()),
              (QStringList{s("action Mia wave"), s("action Captain Rex jump"), s("dialogue Zoe talk")}));
}

TEST(StoryParser, LongStoryIsFastAndLimited)
{
    QString text = s("Characters: Mia, Leo\n");
    for (int i = 1; i <= 250; ++i)
        text += s("Scene %1: In the park\nMia walks. Leo: Hello there! \"Hi,\" says Mia. Leo laughs.\n\n").arg(i);
    QElapsedTimer clock;
    clock.start();
    const ParseResult r = parseStory(text);
    std::cout << "[ perf ] parse 250 scenes (" << text.size() << " chars): " << clock.elapsed() << " ms\n";
    EXPECT_LT(clock.elapsed(), 3000);
    EXPECT_EQ(r.board.scenes.size(), kMaxStoryScenes);
    EXPECT_TRUE(r.warnings.join(QLatin1Char(' ')).contains(QString::number(kMaxStoryScenes)));
    EXPECT_TRUE(validateStory(StoryDocument{text, r.board, {}}).ok());
}

// ---- Model -------------------------------------------------------------

TEST(StoryModel, JsonRoundTripAndValidation)
{
    StoryDocument d;
    d.text = exampleStory();
    d.board = parseStory(d.text).board;
    d.board.scenes[0].sceneId = s("scene-1");
    d.board.cast[0].characterId = s("char-1");
    d.board.scenes[1].beats[0].note = s("A note");
    d.unknownFields.insert(s("future"), 42);
    auto back = StoryDocument::fromJson(d.toJson());
    ASSERT_TRUE(back.ok()) << str(back.error());
    EXPECT_EQ(back.value(), d);

    StoryDocument bad = d;
    bad.board.scenes[0].beats[0].seconds = 0;
    EXPECT_FALSE(validateStory(bad).ok());
    bad = d;
    bad.board.scenes[0].setting = s("moon base");
    EXPECT_FALSE(validateStory(bad).ok());
    bad = d;
    bad.board.cast << CastMember{s("MIA"), {}};
    EXPECT_FALSE(validateStory(bad).ok()) << "names are compared ignoring case";
    bad = d;
    bad.board.scenes[1].sceneId = s("scene-1");
    EXPECT_FALSE(validateStory(bad).ok()) << "two storyboard scenes cannot share a scene";
    bad = d;
    bad.board.scenes[0].beats[0].character.clear();
    EXPECT_FALSE(validateStory(bad).ok());

    StoryScene timing;
    timing.beats = {StoryBeat{BeatKind::Action, s("A"), {}, {}, {}, 2.0, false, {}},
                    StoryBeat{BeatKind::Action, s("B"), {}, {}, {}, 3.0, true, {}},
                    StoryBeat{BeatKind::Action, s("A"), {}, {}, {}, 1.0, false, {}}};
    EXPECT_DOUBLE_EQ(timing.seconds(), 4.0); // 0–2 and 0–3 together, then 3–4
}

TEST(StoryModel, PlaceholderClipsAreValidAndSilent)
{
    audio::SceneAudio a;
    audio::AudioTrack t = audio::makeTrack(s("Dialogue"));
    audio::AudioClip c;
    c.id = s("clip-1");
    c.name = s("Mia: Hello");
    c.startFrame = 12;
    c.lengthMs = 1500;
    EXPECT_TRUE(c.isPlaceholder());
    t.clips << c;
    a.tracks << t;
    EXPECT_TRUE(audio::validateSceneAudio(a).ok());
    auto back = audio::SceneAudio::fromJson(a.toJson());
    ASSERT_TRUE(back.ok()) << str(back.error());
    EXPECT_EQ(back.value(), a);
    // Even a careless lookup that returns a sound for any id stays silent.
    auto loud = std::make_shared<audio::AudioBuffer>();
    loud->samples.assign(size_t(audio::kSampleRate) * 4, 0.5f);
    std::vector<float> out(size_t(audio::kSampleRate) * 2 * 2, 0.0f);
    audio::mixScene(a, 24, [&](const QString&) { return loud; }, audio::sampleForFrame(12, 24), out.data(),
                    qint64(out.size() / 2));
    for (float v : out)
        ASSERT_EQ(v, 0.0f);
}

// ---- Builder -----------------------------------------------------------

TEST(StoryBuilder, BuildsAnimatedScenesWithPlaceholders)
{
    const ParseResult r = parseStory(exampleStory());
    BuildContext ctx;
    ctx.videoSize = QSizeF(1280, 720);
    ctx.fps = 24;
    auto plan = planBuild(r.board, ctx);
    ASSERT_TRUE(plan.ok()) << str(plan.error());
    const BuildPlan& p = plan.value();
    EXPECT_TRUE(p.warnings.isEmpty()) << str(p.warnings.join(QLatin1Char('\n')));
    ASSERT_EQ(p.newCharacters.size(), 2);
    EXPECT_EQ(p.newCharacters.at(0).name, s("Mia"));
    EXPECT_EQ(p.board.cast.at(0).characterId, p.newCharacters.at(0).id);
    EXPECT_TRUE(p.replacedScenes.isEmpty());
    ASSERT_EQ(p.newScenes.size(), 3);
    for (int i = 0; i < 3; ++i)
        EXPECT_EQ(p.board.scenes.at(i).sceneId, p.newScenes.at(i).id);

    const scene::Scene& park = p.newScenes.at(0);
    EXPECT_EQ(park.name, s("A windy day in the park"));
    // Template shapes + the two characters, the right one facing left.
    QList<const scene::SceneObject*> people;
    for (const scene::SceneObject& o : park.objects) {
        if (o.kind == scene::SceneObjectKind::Character)
            people << &o;
    }
    ASSERT_EQ(people.size(), 2);
    EXPECT_EQ(people.at(0)->name, s("Mia"));
    EXPECT_FALSE(people.at(0)->flipped);
    EXPECT_TRUE(people.at(1)->flipped);
    EXPECT_LT(people.at(0)->position.x(), people.at(1)->position.x());

    // Length = lead-in + every moment one after the other + end pause.
    const int expected = 12 + int(std::lround(r.board.scenes.at(0).seconds() * 24)) + 12;
    EXPECT_NEAR(park.animation.durationFrames, expected, 6);
    // Mia runs: her x changes during the first moment.
    const double x0 = scene::sceneAtFrame(park, 12).object(people.at(0)->id)->position.x();
    const double x1 = scene::sceneAtFrame(park, 12 + 40).object(people.at(0)->id)->position.x();
    EXPECT_NE(x0, x1);

    // Dialogue placeholders where the lines are spoken.
    ASSERT_EQ(park.audio.tracks.size(), 1);
    EXPECT_EQ(park.audio.tracks.first().name, s("Dialogue"));
    ASSERT_EQ(park.audio.tracks.first().clips.size(), 2);
    const audio::AudioClip& line = park.audio.tracks.first().clips.first();
    EXPECT_TRUE(line.isPlaceholder());
    EXPECT_EQ(line.name, s("Mia: Have you seen my kite?"));
    EXPECT_GT(line.startFrame, 12);

    const scene::Scene& beach = p.newScenes.at(1);
    QStringList trackNames;
    for (const audio::AudioTrack& t : beach.audio.tracks)
        trackNames << t.name;
    EXPECT_EQ(trackNames, (QStringList{s("Dialogue"), s("Narrator")}));

    // Leo falls asleep at the end of scene 3; before that he keeps his face.
    const scene::Scene& home = p.newScenes.at(2);
    const scene::SceneObject* leo = nullptr;
    for (const scene::SceneObject& o : home.objects) {
        if (o.name == s("Leo"))
            leo = &o;
    }
    ASSERT_NE(leo, nullptr);
    const anim::Track* face = home.animation.track(leo->id, anim::Property::Expression);
    ASSERT_NE(face, nullptr);
    EXPECT_EQ(face->textAt(0), leo->expressionId);
    EXPECT_EQ(face->textAt(home.animation.durationFrames - 1), s("sleeping"));
}

TEST(StoryBuilder, WalkersStayInTheCameraFrame)
{
    // A long run and walk to the right, then back to the left.
    Storyboard board;
    StoryScene sc;
    sc.title = s("Race");
    sc.characters = {s("Mia")};
    sc.beats << StoryBeat{BeatKind::Action, s("Mia"), s("runs"), s("run"), {}, 6.0, false, {}}
             << StoryBeat{BeatKind::Action, s("Mia"), s("walks"), s("walk"), {}, 6.0, false, {}};
    board.scenes << sc;
    BuildContext ctx;
    ctx.videoSize = QSizeF(1280, 720);
    auto plan = planBuild(board, ctx);
    ASSERT_TRUE(plan.ok()) << str(plan.error());
    const scene::Scene& built = plan.value().newScenes.first();
    const QRectF cam = scene::cameraRect(built.camera, ctx.videoSize);
    QString mia;
    for (const scene::SceneObject& o : built.objects) {
        if (o.kind == scene::SceneObjectKind::Character)
            mia = o.id;
    }
    ASSERT_FALSE(mia.isEmpty());
    double maxX = -1e9;
    for (int f = 0; f < built.animation.durationFrames; f += 3)
        maxX = std::max(maxX, scene::sceneAtFrame(built, f).object(mia)->position.x());
    EXPECT_LE(maxX, cam.right() - cam.width() * 0.08 + 0.5);
    EXPECT_GT(maxX, cam.center().x()); // it still moved
}

TEST(StoryBuilder, StoryCharactersLookTheSameEveryTime)
{
    const character::Character a = makeStoryCharacter(s("Mia"));
    const character::Character b = makeStoryCharacter(s("mia"));
    const character::Character c = makeStoryCharacter(s("Leo"));
    EXPECT_EQ(a.design, b.design);
    EXPECT_NE(a.design, c.design);
    EXPECT_NE(a.id, b.id);
    EXPECT_TRUE(character::validateCharacter(a).ok());
}

TEST(StoryBuilder, ManyCharactersAndBadInput)
{
    Storyboard board;
    StoryScene crowd;
    crowd.title = s("Crowd");
    for (int i = 0; i < 8; ++i) {
        const QString name = s("Kid%1").arg(i);
        crowd.characters << name;
        crowd.beats << StoryBeat{BeatKind::Action, name, s("dances"), s("dance"), {}, 1.0, i > 0, {}};
    }
    board.scenes << crowd;
    BuildContext ctx;
    auto plan = planBuild(board, ctx);
    ASSERT_TRUE(plan.ok()) << str(plan.error());
    EXPECT_EQ(plan.value().newCharacters.size(), 8);
    EXPECT_EQ(plan.value().board.cast.size(), 8);
    // All together: one second of dancing.
    EXPECT_EQ(plan.value().newScenes.first().animation.durationFrames, 12 + 24 + 12);

    EXPECT_FALSE(planBuild(Storyboard{}, ctx).ok());
    BuildContext broken;
    broken.fps = 0;
    EXPECT_FALSE(planBuild(board, broken).ok());
}

// ---- Project -----------------------------------------------------------

namespace {

struct StoryProject {
    std::unique_ptr<QTemporaryDir> dir = test::makeTempDir();
    std::unique_ptr<Project> project;

    StoryProject()
    {
        auto created = Project::create(dir->path(), s("Story Test"), {640, 360, 24});
        EXPECT_TRUE(created.ok()) << str(created.error());
        project = std::move(created).value();
    }
    Project& p() { return *project; }
    void reopen()
    {
        const QString root = project->rootPath();
        project.reset();
        auto opened = Project::open(root);
        ASSERT_TRUE(opened.ok()) << str(opened.error());
        project = std::move(opened).value();
    }
};

} // namespace

TEST(StoryProject, StoryIsUndoableSavedAndRecovered)
{
    StoryProject f;
    Project& p = f.p();
    StoryDocument d;
    d.text = s("Mia walks.");
    ASSERT_TRUE(p.setStory(d, s("Edit story"), 1).ok());
    d.text = s("Mia walks. Leo runs.");
    ASSERT_TRUE(p.setStory(d, s("Edit story"), 1).ok()); // typing merges
    EXPECT_EQ(p.undoStack()->count(), 1);
    d.board = parseStory(d.text).board;
    ASSERT_TRUE(p.setStory(d, s("Make storyboard")).ok());
    EXPECT_EQ(p.undoStack()->count(), 2);
    EXPECT_TRUE(p.isDirty());

    p.undoStack()->undo();
    EXPECT_TRUE(p.story().board.isEmpty());
    EXPECT_EQ(p.story().text, s("Mia walks. Leo runs."));
    p.undoStack()->undo();
    EXPECT_TRUE(p.story().isEmpty());
    EXPECT_FALSE(p.isDirty());
    p.undoStack()->redo();
    p.undoStack()->redo();
    EXPECT_EQ(p.story(), d);

    StoryDocument invalid = d;
    invalid.text = QString(kMaxStoryTextLength + 1, QLatin1Char('x'));
    EXPECT_FALSE(p.setStory(invalid, s("Too long")).ok());
    EXPECT_EQ(p.story(), d);

    ASSERT_TRUE(p.save().ok());
    f.reopen();
    EXPECT_EQ(f.p().story(), d);

    // Autosave keeps unsaved story changes for crash recovery.
    StoryDocument later = d;
    later.text += s(" The end.");
    ASSERT_TRUE(f.p().setStory(later, s("Edit story")).ok());
    ASSERT_TRUE(f.p().writeAutosave().ok());
    const QString root = f.p().rootPath();
    f.project.reset(); // "crash": the autosave stays
    auto opened = Project::open(root);
    ASSERT_TRUE(opened.ok());
    ASSERT_TRUE(opened.value()->hasRecoverableAutosave());
    ASSERT_TRUE(opened.value()->recoverFromAutosave().ok());
    EXPECT_EQ(opened.value()->story(), later);
}

TEST(StoryProject, UnreadableStoryIsKeptUnchanged)
{
    StoryProject f;
    StoryDocument d;
    d.text = s("Once upon a time.");
    ASSERT_TRUE(f.p().setStory(d, s("Edit")).ok());
    ASSERT_TRUE(f.p().save().ok());
    const QString manifest = f.p().manifestPath();
    f.project.reset();

    // A storyboard written by a future version with a kind this one does not know.
    auto bytes = fs::readFile(manifest);
    ASSERT_TRUE(bytes.ok());
    QJsonObject json = QJsonDocument::fromJson(bytes.value()).object();
    QJsonObject story = json.value(s("story")).toObject();
    story[s("storyboard")] = QJsonObject{
        {s("scenes"), QJsonArray{QJsonObject{{s("title"), s("X")},
                                             {s("setting"), s("blank")},
                                             {s("beats"), QJsonArray{QJsonObject{{s("kind"), s("song")}}}}}}}};
    json[s("story")] = story;
    ASSERT_TRUE(fs::writeFileAtomic(manifest, QJsonDocument(json).toJson()).ok());

    auto opened = Project::open(f.dir->path() + s("/Story Test"));
    ASSERT_TRUE(opened.ok()) << str(opened.error());
    EXPECT_TRUE(opened.value()->story().isEmpty());
    ProjectMetadata m = opened.value()->metadata();
    m.description = s("changed");
    ASSERT_TRUE(opened.value()->setMetadata(m, s("Describe")).ok());
    ASSERT_TRUE(opened.value()->save().ok());
    opened.value().reset();
    auto after = fs::readFile(manifest);
    ASSERT_TRUE(after.ok());
    EXPECT_EQ(QJsonDocument::fromJson(after.value()).object().value(s("story")).toObject(), story);
}

TEST(StoryProject, BuildIsOneUndoStepAndRebuildReplaces)
{
    StoryProject f;
    Project& p = f.p();
    // An existing library character plays Mia.
    character::Character mia = character::makeCharacter(s("Mia"));
    ASSERT_TRUE(p.characters().add(mia).ok());
    p.undoStack()->clear();

    StoryDocument d;
    d.text = exampleStory();
    QList<CastMember> library{{mia.name, mia.id}};
    d.board = parseStory(d.text, library).board;
    ASSERT_EQ(d.board.cast.at(0).characterId, mia.id);
    ASSERT_TRUE(p.setStory(d, s("Make storyboard")).ok());

    auto plan = planBuild(p.story().board, buildContext(p));
    ASSERT_TRUE(plan.ok()) << str(plan.error());
    EXPECT_EQ(plan.value().newCharacters.size(), 1); // only Leo is new
    ASSERT_TRUE(applyBuild(p, plan.value()).ok());
    EXPECT_EQ(p.scenes().count(), 3);
    EXPECT_EQ(p.characters().characters().size(), 2);
    EXPECT_FALSE(p.story().board.scenes.first().sceneId.isEmpty());
    EXPECT_EQ(p.filmSceneIds().size(), 3);
    EXPECT_EQ(p.undoStack()->count(), 2); // storyboard + one build step

    p.undoStack()->undo();
    EXPECT_EQ(p.scenes().count(), 0);
    EXPECT_EQ(p.characters().characters().size(), 1);
    EXPECT_TRUE(p.story().board.scenes.first().sceneId.isEmpty());
    p.undoStack()->redo();
    EXPECT_EQ(p.scenes().count(), 3);
    const QStringList firstIds = {p.story().board.scenes.at(0).sceneId, p.story().board.scenes.at(1).sceneId,
                                  p.story().board.scenes.at(2).sceneId};

    // Change a moment and build again: the same scenes are replaced.
    StoryDocument edited = p.story();
    edited.board.scenes[0].beats[0].motion = s("jump");
    edited.board.scenes[0].setting = s("night");
    ASSERT_TRUE(p.setStory(edited, s("Edit moment")).ok());
    auto again = planBuild(p.story().board, buildContext(p));
    ASSERT_TRUE(again.ok()) << str(again.error());
    EXPECT_TRUE(again.value().newCharacters.isEmpty());
    EXPECT_EQ(again.value().replacedScenes.size(), 3);
    EXPECT_TRUE(again.value().newScenes.isEmpty());
    ASSERT_TRUE(applyBuild(p, again.value()).ok());
    EXPECT_EQ(p.scenes().count(), 3);
    for (const QString& id : firstIds)
        EXPECT_TRUE(p.scenes().contains(id));
    EXPECT_EQ(p.scenes().find(firstIds.at(0))->name, s("A windy day in the park"));
    EXPECT_EQ(p.scenes().find(firstIds.at(0))->objects.first().name, s("Night sky"));

    // A deleted scene is made again as a new one.
    ASSERT_TRUE(p.scenes().remove(firstIds.at(1)).ok());
    auto third = planBuild(p.story().board, buildContext(p));
    ASSERT_TRUE(third.ok());
    EXPECT_EQ(third.value().newScenes.size(), 1);
    EXPECT_EQ(third.value().replacedScenes.size(), 2);
    ASSERT_TRUE(applyBuild(p, third.value()).ok());

    ASSERT_TRUE(p.save().ok());
    f.reopen();
    EXPECT_EQ(f.p().scenes().count(), 3);
    const scene::Scene* park = f.p().scenes().find(firstIds.at(0));
    ASSERT_NE(park, nullptr);
    EXPECT_FALSE(park->audio.isEmpty()); // placeholders survive save and reopen
}

TEST(StoryProject, PlaceholdersAreSkippedBySoundLoading)
{
    StoryProject f;
    EXPECT_EQ(f.p().sounds().buffer(QString()), nullptr);
    EXPECT_FALSE(f.p().sounds().load(QString()).ok());
}
