#include "core/story/StoryCheck.h"

#include "core/scene/AnimationPresets.h"
#include "core/scene/SceneTemplates.h"
#include "core/story/StoryParser.h"
#include "core/story/StoryRoles.h"

#include <QHash>
#include <QObject>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>

namespace cf::story {

namespace {

QString u(const char* s) { return QString::fromUtf8(s); }

/// Everyday things a story can name.
const QSet<QString>& objectWords()
{
    static const QSet<QString> words = {
        // food and drink
        QStringLiteral("biscuit"), QStringLiteral("cookie"), QStringLiteral("cake"), QStringLiteral("bread"),
        QStringLiteral("rice"), QStringLiteral("apple"), QStringLiteral("banana"), QStringLiteral("mango"),
        QStringLiteral("orange"), QStringLiteral("candy"), QStringLiteral("chocolate"),
        QStringLiteral("ice cream"), QStringLiteral("sandwich"), QStringLiteral("pizza"), QStringLiteral("egg"),
        QStringLiteral("milk"), QStringLiteral("tea"), QStringLiteral("coffee"), QStringLiteral("juice"),
        QStringLiteral("water"), QStringLiteral("soda"), QStringLiteral("lunch"), QStringLiteral("dinner"),
        QStringLiteral("breakfast"), QStringLiteral("food"), QStringLiteral("fruit"), QStringLiteral("snack"),
        // containers
        QStringLiteral("packet"), QStringLiteral("box"), QStringLiteral("bag"), QStringLiteral("basket"),
        QStringLiteral("bottle"), QStringLiteral("cup"), QStringLiteral("glass"), QStringLiteral("mug"),
        QStringLiteral("plate"), QStringLiteral("bowl"), QStringLiteral("pot"), QStringLiteral("jar"),
        QStringLiteral("parcel"), QStringLiteral("package"), QStringLiteral("gift"),
        QStringLiteral("envelope"), QStringLiteral("suitcase"), QStringLiteral("wallet"),
        QStringLiteral("purse"), QStringLiteral("schoolbag"), QStringLiteral("backpack"),
        // things held or used
        QStringLiteral("ball"), QStringLiteral("toy"), QStringLiteral("doll"), QStringLiteral("kite"),
        QStringLiteral("book"), QStringLiteral("notebook"), QStringLiteral("letter"), QStringLiteral("paper"),
        QStringLiteral("newspaper"), QStringLiteral("pen"), QStringLiteral("pencil"), QStringLiteral("phone"),
        QStringLiteral("camera"), QStringLiteral("laptop"), QStringLiteral("computer"), QStringLiteral("key"),
        QStringLiteral("money"), QStringLiteral("coin"), QStringLiteral("ticket"), QStringLiteral("map"),
        QStringLiteral("umbrella"), QStringLiteral("hat"), QStringLiteral("flower"), QStringLiteral("flowers"),
        QStringLiteral("balloon"), QStringLiteral("broom"), QStringLiteral("bucket"),
        QStringLiteral("spoon"), QStringLiteral("fork"), QStringLiteral("knife"), QStringLiteral("torch"),
        QStringLiteral("flashlight"), QStringLiteral("candle"), QStringLiteral("clock"), 
        QStringLiteral("necklace"), QStringLiteral("medicine"), QStringLiteral("pill"),
        QStringLiteral("guitar"), QStringLiteral("drum"), QStringLiteral("trophy"), QStringLiteral("medal"),
        QStringLiteral("picture"), QStringLiteral("photo"), QStringLiteral("rope"),
        QStringLiteral("ladder"), QStringLiteral("tool"), QStringLiteral("hammer"),
        // larger things
        QStringLiteral("table"), QStringLiteral("chair"), QStringLiteral("bench"), QStringLiteral("sofa"),
        QStringLiteral("bed"), QStringLiteral("door"), QStringLiteral("window"), QStringLiteral("lamp"),
        QStringLiteral("tree"), QStringLiteral("swing"), QStringLiteral("car"), QStringLiteral("bus"),
        QStringLiteral("bicycle"), QStringLiteral("bike"), QStringLiteral("taxi"), QStringLiteral("cart"),
        QStringLiteral("boat"), QStringLiteral("counter"), QStringLiteral("shelf"), QStringLiteral("fridge"),
        QStringLiteral("tv"), QStringLiteral("television"), QStringLiteral("desk"), QStringLiteral("board"),
        QStringLiteral("blackboard"), QStringLiteral("stall"), QStringLiteral("tent"),
        // animals
        QStringLiteral("dog"), QStringLiteral("cat"), QStringLiteral("bird"), QStringLiteral("fish"),
        QStringLiteral("cow"), QStringLiteral("goat"), QStringLiteral("chicken"), QStringLiteral("puppy"),
        QStringLiteral("kitten"), QStringLiteral("elephant"), QStringLiteral("monkey"),
    };
    return words;
}

/// Sinhala word starts and the thing in English (for drawing).
const QList<std::pair<QString, QString>>& sinhalaObjects()
{
    static const QList<std::pair<QString, QString>> list = {
        {u("බිස්කට්"), QStringLiteral("biscuit")}, {u("පැකට්"), QStringLiteral("packet")},
        {u("බෝල"), QStringLiteral("ball")},        {u("පොත"), QStringLiteral("book")},
        {u("ෆෝන්"), QStringLiteral("phone")},       {u("දුරකථන"), QStringLiteral("phone")},
        {u("බෑග"), QStringLiteral("bag")},          {u("කෝප්ප"), QStringLiteral("cup")},
        {u("තේ"), QStringLiteral("tea")},           {u("වතුර"), QStringLiteral("water")},
        {u("බත්"), QStringLiteral("rice")},         {u("පාන්"), QStringLiteral("bread")},
        {u("කේක්"), QStringLiteral("cake")},        {u("ඇපල්"), QStringLiteral("apple")},
        {u("කෙසෙල්"), QStringLiteral("banana")},    {u("අඹ"), QStringLiteral("mango")},
        {u("මල"), QStringLiteral("flower")},        {u("සල්ලි"), QStringLiteral("money")},
        {u("මුදල්"), QStringLiteral("money")},      {u("යතුර"), QStringLiteral("key")},
        {u("කුඩ"), QStringLiteral("umbrella")},     {u("බයිසිකල්"), QStringLiteral("bicycle")},
        {u("කාර්"), QStringLiteral("car")},         {u("බස්"), QStringLiteral("bus")},
        {u("පෑන"), QStringLiteral("pen")},          {u("පැන්සල"), QStringLiteral("pencil")},
        {u("ලියුම"), QStringLiteral("letter")},      {u("තෑග්ග"), QStringLiteral("gift")},
        {u("අයිස්ක්‍රීම්"), QStringLiteral("ice cream")}, {u("බෝතල"), QStringLiteral("bottle")},
        {u("පිඟාන"), QStringLiteral("plate")},      {u("හැන්ද"), QStringLiteral("spoon")},
        {u("කිරි"), QStringLiteral("milk")},        {u("රසකැවිලි"), QStringLiteral("sweets")},
        {u("සෙල්ලම් බඩු"), QStringLiteral("toy")},  {u("බල්ල"), QStringLiteral("dog")},
        {u("බළල"), QStringLiteral("cat")},          {u("කුරුල්ල"), QStringLiteral("bird")},
    };
    return list;
}

QString singular(const QString& w)
{
    if (objectWords().contains(w))
        return w;
    for (const QString& end : {QStringLiteral("ies"), QStringLiteral("es"), QStringLiteral("s")}) {
        if (w.endsWith(end)) {
            QString base = w.left(w.size() - end.size());
            if (end == QLatin1String("ies"))
                base += QLatin1Char('y');
            if (objectWords().contains(base))
                return base;
        }
    }
    return {};
}

/// Verbs the story reader does not know, and the motion nearest to them.
const QHash<QString, QString>& nearestMotions()
{
    static const QHash<QString, QString> map = [] {
        QHash<QString, QString> m;
        auto add = [&m](const QString& motion, std::initializer_list<const char*> verbs) {
            for (const char* v : verbs)
                m.insert(QString::fromLatin1(v), motion);
        };
        add(QStringLiteral("talk"), {"ask", "beg", "request", "buy", "order", "call", "shout", "yell", "whisper",
                                     "sing", "tell", "reply", "answer", "explain", "greet", "pray", "argue",
                                     "complain", "promise", "scold", "warn", "invite", "introduce"});
        add(QStringLiteral("give"), {"pay", "sell", "deliver", "return", "share", "lend", "donate", "serve"});
        add(QStringLiteral("take"), {"catch", "collect", "get", "buy", "borrow", "steal", "fetch"});
        add(QStringLiteral("hold"), {"bring", "lift", "keep"});
        add(QStringLiteral("pick"), {"gather"});
        add(QStringLiteral("point"), {"show", "open", "close", "push", "pull", "knock", "touch", "press", "put",
                                      "place", "drop"});
        add(QStringLiteral("hug"), {"embrace", "kiss", "cuddle"});
        add(QStringLiteral("eat"), {"drink", "taste", "bite", "chew", "sip", "swallow", "lick", "feed"});
        add(QStringLiteral("look"), {"see", "watch", "stare", "search", "find", "notice", "peek", "glance",
                                     "observe", "check", "examine", "spot"});
        add(QStringLiteral("think"), {"wonder", "remember", "read", "write", "study", "plan", "decide",
                                      "imagine", "dream", "count", "learn"});
        add(QStringLiteral("lie"), {"sleep", "rest", "nap"});
        add(QStringLiteral("jump"), {"play", "skip", "hop", "bounce", "leap"});
        add(QStringLiteral("throw"), {"toss"});
        add(QStringLiteral("sneak"), {"tiptoe", "creep", "hide"});
        add(QStringLiteral("cry"), {"sob", "weep"});
        add(QStringLiteral("laugh"), {"giggle", "chuckle"});
        add(QStringLiteral("cheer"), {"celebrate", "applaud"});
        add(QStringLiteral("bow"), {"thank", "apologise", "apologize"});
        add(QStringLiteral("nod"), {"agree"});
        add(QStringLiteral("shake"), {"refuse", "deny", "disagree"});
        add(QStringLiteral("shiver"), {"tremble"});
        add(QStringLiteral("walk"), {"come", "go", "leave", "enter", "arrive", "visit", "move", "follow",
                                     "approach", "stroll", "wander", "step", "cross", "head"});
        add(QStringLiteral("run"), {"hurry", "rush", "chase", "flee", "escape", "race"});
        add(QStringLiteral("fall"), {"trip", "slip", "faint"});
        add(QStringLiteral("idle"), {"wait", "stay", "stop", "pause"});
        // The motions' own names ("hugged" → hug).
        for (const scene::AnimationPreset& p : scene::animationPresets()) {
            if (!m.contains(p.id))
                m.insert(p.id, p.id);
        }
        return m;
    }();
    return map;
}

QString verbBase(const QString& verb)
{
    QString v = verb.trimmed().toLower();
    if (v.contains(QLatin1Char(' ')))
        v = v.section(QLatin1Char(' '), 0, 0); // "picks up" → "picks"
    const auto& map = nearestMotions();
    if (map.contains(v))
        return v;
    struct Ending {
        const char* end;
        const char* add;
    };
    for (const Ending e : {Ending{"ies", "y"}, Ending{"ied", "y"}, Ending{"es", ""}, Ending{"ed", ""}, Ending{"ed", "e"},
                           Ending{"ing", ""}, Ending{"ing", "e"}, Ending{"s", ""}, Ending{"d", ""}}) {
        const QString end = QString::fromLatin1(e.end);
        if (v.endsWith(end)) {
            QString base = v.left(v.size() - end.size()) + QString::fromLatin1(e.add);
            if (map.contains(base))
                return base;
            // "stopped" → "stop"
            if (base.size() > 2 && base.at(base.size() - 1) == base.at(base.size() - 2) &&
                map.contains(base.left(base.size() - 1)))
                return base.left(base.size() - 1);
        }
    }
    return v;
}

QString motionName(const QString& id)
{
    for (const scene::AnimationPreset& p : scene::animationPresets()) {
        if (p.id == id)
            return p.name;
    }
    return id;
}

QString sceneTitle(const StoryScene& s, int index)
{
    return s.title.isEmpty() ? QObject::tr("Scene %1").arg(index + 1) : s.title;
}

/// Names of the things a scene template puts in the scene.
QStringList templateObjects(const QString& setting)
{
    static QHash<QString, QStringList> cache;
    if (auto it = cache.constFind(setting); it != cache.constEnd())
        return *it;
    QStringList names;
    const scene::Scene s = scene::makeSceneFromTemplate(setting, QStringLiteral("check"), QSizeF(1920, 1080));
    for (const scene::SceneObject& o : s.objects)
        names << o.name.toLower();
    cache.insert(setting, names);
    return names;
}

bool sceneHas(const QStringList& objects, const QString& thing)
{
    const QString head = thing.section(QLatin1Char(' '), -1); // "park bench" → "bench"
    return std::any_of(objects.begin(), objects.end(), [&](const QString& o) {
        return o == thing || o.startsWith(thing) || o.startsWith(head + QLatin1Char(' ')) || o == head;
    });
}

} // namespace

QString displayName(CheckKind kind)
{
    switch (kind) {
    case CheckKind::Character: return QObject::tr("Characters");
    case CheckKind::Place: return QObject::tr("Places");
    case CheckKind::Object: return QObject::tr("Things");
    case CheckKind::Action: return QObject::tr("Actions");
    }
    return {};
}

int StoryCheck::count(CheckState state) const
{
    return int(std::count_if(items.begin(), items.end(), [&](const CheckItem& i) { return i.state == state; }));
}

int StoryCheck::count(CheckKind kind, CheckState state) const
{
    return int(std::count_if(items.begin(), items.end(),
                             [&](const CheckItem& i) { return i.kind == kind && i.state == state; }));
}

QStringList objectsInText(const QString& text)
{
    QStringList out;
    auto add = [&out](const QString& thing) {
        if (!thing.isEmpty() && !out.contains(thing))
            out << thing;
    };
    // English: known words; words next to each other make one thing
    // ("biscuit packet", "ice cream").
    static const QRegularExpression wordRe(QStringLiteral("[A-Za-z]+"));
    QList<std::pair<QString, qsizetype>> words; // singular, end position
    QList<qsizetype> starts;
    for (auto it = wordRe.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        words << std::pair{m.captured().toLower(), m.capturedEnd()};
        starts << m.capturedStart();
    }
    for (int i = 0; i < words.size(); ++i) {
        QStringList run;
        int j = i;
        while (j < words.size() && run.size() < 3) {
            // "ice cream" is one word in the list.
            if (j + 1 < words.size() && starts.at(j + 1) == words.at(j).second + 1) {
                const QString two = words.at(j).first + QLatin1Char(' ') + words.at(j + 1).first;
                const QString one = two.endsWith(QLatin1Char('s')) ? two.chopped(1) : two;
                if (objectWords().contains(two) || objectWords().contains(one)) {
                    run << (objectWords().contains(two) ? two : one);
                    j += 2;
                    continue;
                }
            }
            const QString s = singular(words.at(j).first);
            if (s.isEmpty())
                break;
            // Only words right next to each other (no comma between).
            if (!run.isEmpty() && starts.at(j) != words.at(j - 1).second + 1)
                break;
            run << s;
            ++j;
        }
        if (!run.isEmpty()) {
            add(run.join(QLatin1Char(' ')));
            i = j - 1;
        }
    }
    // Sinhala: by the start of a word; the English goes with it.
    static const QRegularExpression sinhalaWord(QStringLiteral("[\\x{0D80}-\\x{0DFF}\\x{200D}]+"));
    QString previous;
    qsizetype previousEnd = -10;
    for (auto it = sinhalaWord.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        QString found;
        for (const auto& [start, english] : sinhalaObjects()) {
            if (m.captured().startsWith(start)) {
                found = english;
                break;
            }
        }
        if (found.isEmpty()) {
            previous.clear();
            continue;
        }
        // "බිස්කට් පැකට්" = biscuit packet.
        if (!previous.isEmpty() && m.capturedStart() == previousEnd + 1) {
            out.removeAll(previous);
            found = previous + QLatin1Char(' ') + found;
        }
        add(found);
        previous = found;
        previousEnd = m.capturedEnd();
    }
    return out;
}

QStringList thingsToShow(const StoryScene& scene)
{
    QString text = scene.title;
    for (const StoryBeat& b : scene.beats)
        text += QLatin1Char(' ') + b.text;
    const QStringList inScene = scene.picture.isEmpty() ? templateObjects(scene.setting) : QStringList();
    QStringList out;
    for (const QString& thing : objectsInText(text)) {
        if (!sceneHas(inScene, thing))
            out << thing;
    }
    return out;
}

QString thingPicture(const StoryScene& scene, const QString& thing)
{
    for (const StoryProp& p : scene.props) {
        if (p.name.compare(thing, Qt::CaseInsensitive) == 0 && !p.assetId.isEmpty())
            return p.assetId;
    }
    return {};
}

Storyboard withThingPicture(Storyboard board, const QString& thing, const QString& assetId)
{
    const QString name = thing.simplified().toLower();
    if (name.isEmpty())
        return board;
    for (StoryScene& s : board.scenes) {
        if (!thingsToShow(s).contains(name))
            continue;
        s.props.removeIf([&](const StoryProp& p) { return p.name.compare(name, Qt::CaseInsensitive) == 0; });
        if (!assetId.isEmpty())
            s.props << StoryProp{name, assetId};
    }
    return board;
}

QString closestMotion(const QString& verb)
{
    return nearestMotions().value(verbBase(verb));
}

QString missingVerb(const StoryBeat& beat)
{
    static const QRegularExpression quoted(QStringLiteral("[“\"]([^”\"]+)[”\"]"));
    const auto m = quoted.match(beat.note);
    return m.hasMatch() ? m.captured(1).trimmed() : QString();
}

Storyboard withMotion(Storyboard board, int scene, int beat, const QString& motionId)
{
    if (scene < 0 || scene >= board.scenes.size() || beat < 0 || beat >= board.scenes.at(scene).beats.size())
        return board;
    StoryBeat& b = board.scenes[scene].beats[beat];
    b.motion = motionId;
    b.note.clear();
    if (!motionId.isEmpty())
        b.seconds = std::max(b.seconds, motionSeconds(motionId));
    return board;
}

StoryCheck checkStory(const Storyboard& board,
                      const std::function<const character::Character*(const QString&)>& findCharacter)
{
    StoryCheck check;

    // Characters.
    for (const CastMember& m : board.cast) {
        CheckItem item;
        item.kind = CheckKind::Character;
        item.name = m.name;
        const character::Character* c =
            (!m.characterId.isEmpty() && findCharacter) ? findCharacter(m.characterId) : nullptr;
        if (c) {
            item.state = CheckState::Ready;
            item.detail = QObject::tr("Played by \"%1\" from your characters.").arg(c->name);
        } else {
            item.state = CheckState::WillMake;
            item.detail = roleForName(m.name)
                              ? QObject::tr("A new character is made that looks like a %1.").arg(roleForName(m.name)->name.toLower())
                              : QObject::tr("A new character is made.");
        }
        check.items << item;
    }
    for (int si = 0; si < board.scenes.size(); ++si) {
        for (int bi = 0; bi < board.scenes.at(si).beats.size(); ++bi) {
            const StoryBeat& b = board.scenes.at(si).beats.at(bi);
            if (b.kind == BeatKind::Narration || b.character.isEmpty() || board.castMember(b.character))
                continue;
            if (std::any_of(check.items.begin(), check.items.end(), [&](const CheckItem& i) {
                    return i.kind == CheckKind::Character && sameName(i.name, b.character);
                }))
                continue;
            check.items << CheckItem{CheckKind::Character, CheckState::Missing, b.character,
                                     QObject::tr("Not in the cast list: add the character to the cast."), si, bi, {}};
        }
    }

    // Places, things and actions, scene by scene.
    QHash<QString, int> readyMotions;
    for (int si = 0; si < board.scenes.size(); ++si) {
        const StoryScene& s = board.scenes.at(si);
        QString text = s.title;
        for (const StoryBeat& b : s.beats)
            text += QLatin1Char(' ') + b.text;

        CheckItem place;
        place.kind = CheckKind::Place;
        place.scene = si;
        place.name = sceneTitle(s, si);
        if (!s.picture.isEmpty()) {
            place.detail = QObject::tr("A background drawn by AI.");
        } else {
            QString name = s.setting;
            for (const scene::SceneTemplate& t : scene::sceneTemplates()) {
                if (t.id == s.setting)
                    name = t.name;
            }
            const QString where = placeForText(text);
            // A named place the backgrounds do not have ("shop" shown as a
            // plain room) can be drawn.
            const bool standIn = !where.isEmpty() && where != s.setting &&
                                 !name.contains(where, Qt::CaseInsensitive) &&
                                 !(s.setting == QLatin1String("night") && where == QLatin1String("night"));
            if (standIn) {
                place.state = CheckState::Missing;
                place.detail = s.setting == QLatin1String("blank")
                                   ? QObject::tr("No background for \"%1\" yet: draw one.").arg(where)
                                   : QObject::tr("\"%1\" stands in for \"%2\": draw a real one.").arg(name, where);
                place.fix = where;
            } else if (s.setting != QLatin1String("blank")) {
                place.detail = QObject::tr("Background: %1.").arg(name);
            } else {
                place.detail = QObject::tr("A plain background (no place is named).");
            }
        }
        check.items << place;

        const QStringList toShow = thingsToShow(s);
        for (const QString& thing : objectsInText(text)) {
            CheckItem item;
            item.kind = CheckKind::Object;
            item.scene = si;
            item.name = thing;
            if (!toShow.contains(thing)) {
                item.detail = QObject::tr("Already in the scene.");
            } else if (!thingPicture(s, thing).isEmpty()) {
                item.detail = QObject::tr("A picture drawn by AI.");
            } else {
                item.state = CheckState::Missing;
                item.detail = QObject::tr("A simple shape for now: draw it.");
                item.fix = thing;
            }
            check.items << item;
        }

        for (int bi = 0; bi < s.beats.size(); ++bi) {
            const StoryBeat& b = s.beats.at(bi);
            if (!b.motion.isEmpty()) {
                ++readyMotions[b.motion];
                continue;
            }
            const QString verb = missingVerb(b);
            if (verb.isEmpty())
                continue;
            CheckItem item;
            item.kind = CheckKind::Action;
            item.state = CheckState::Missing;
            item.scene = si;
            item.beat = bi;
            item.name = verb;
            item.fix = closestMotion(verb);
            item.detail = item.fix.isEmpty()
                              ? QObject::tr("%1 has no motion for \"%2\": choose one.").arg(b.character, verb)
                              : QObject::tr("%1 has no motion for \"%2\"; the nearest is %3.")
                                    .arg(b.character, verb, motionName(item.fix).toLower());
            check.items << item;
        }
    }
    QStringList motions = readyMotions.keys();
    std::sort(motions.begin(), motions.end());
    for (const QString& m : motions) {
        check.items << CheckItem{CheckKind::Action, CheckState::Ready, motionName(m),
                                 QObject::tr("Used %n time(s).", nullptr, readyMotions.value(m)), -1, -1, m};
    }
    return check;
}

} // namespace cf::story
