#include "core/story/StoryParser.h"
#include "core/story/StoryRoles.h"

#include "core/scene/AnimationPresets.h"

#include <QHash>
#include <QObject>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace cf::story {

namespace {

using WordMap = QHash<QString, QString>;

void addForms(WordMap& map, const char* value, std::initializer_list<const char*> forms)
{
    for (const char* f : forms)
        map.insert(QString::fromLatin1(f), QString::fromLatin1(value));
}

QSet<QString> wordSet(std::initializer_list<const char*> words)
{
    QSet<QString> s;
    for (const char* w : words)
        s.insert(QString::fromLatin1(w));
    return s;
}

/// Verb forms → motion preset id.
const WordMap& motionWords()
{
    static const WordMap map = [] {
        WordMap m;
        addForms(m, "walk", {"walk", "walks", "walked", "walking", "stroll", "strolls", "strolled", "wander",
                             "wanders", "wandered", "go", "goes", "went", "come", "comes", "came", "step", "steps",
                             "stepped", "march", "marches", "marched"});
        addForms(m, "run", {"run", "runs", "ran", "running", "rush", "rushes", "rushed", "hurry", "hurries", "hurried",
                            "dash", "dashes", "dashed", "race", "races", "raced", "chase", "chases", "chased", "sprint",
                            "sprints", "sprinted"});
        addForms(m, "jump", {"jump", "jumps", "jumped", "jumping", "hop", "hops", "hopped", "leap", "leaps", "leapt",
                             "leaped", "bounce", "bounces", "bounced"});
        addForms(m, "sit", {"sit", "sits", "sat", "sitting"});
        addForms(m, "stand", {"stand", "stands", "stood", "rise", "rises", "rose"});
        addForms(m, "fall", {"fall", "falls", "fell", "falling", "trip", "trips", "tripped", "slip", "slips", "slipped",
                             "tumble", "tumbles", "tumbled"});
        addForms(m, "wave", {"wave", "waves", "waved", "waving", "greet", "greets", "greeted"});
        addForms(m, "dance", {"dance", "dances", "danced", "dancing"});
        addForms(m, "turn", {"turn", "turns", "turned", "turning"});
        addForms(m, "talk", {"talk", "talks", "talked", "talking", "chat", "chats", "chatted", "speak", "speaks",
                             "spoke"});
        addForms(m, "cry", {"cry", "cries", "cried", "crying", "sob", "sobs", "sobbed", "weep", "weeps", "wept"});
        addForms(m, "laugh", {"laugh", "laughs", "laughed", "laughing", "giggle", "giggles", "giggled", "chuckle",
                              "chuckles", "chuckled"});
        addForms(m, "idle", {"wait", "waits", "waited", "waiting", "rest", "rests", "rested", "stay", "stays",
                             "stayed"});
        // More words (fixable limits, step 2).
        addForms(m, "walk", {"stride", "strides", "strode", "pace", "paces", "paced", "trudge", "trudges", "trudged",
                             "stomp", "stomps", "stomped", "approach", "approaches", "approached", "follow", "follows",
                             "followed", "return", "returns", "returned", "enter", "enters", "entered", "amble",
                             "ambles", "ambled", "waddle", "waddles", "waddled"});
        addForms(m, "run", {"jog", "jogs", "jogged", "jogging", "flee", "flees", "fled", "dart", "darts", "darted",
                            "zoom", "zooms", "zoomed", "scurry", "scurries", "scurried", "gallop", "gallops",
                            "galloped"});
        addForms(m, "jump", {"skip", "skips", "skipped", "skipping", "vault", "vaults", "vaulted"});
        addForms(m, "sit", {"kneel", "kneels", "knelt", "kneeled", "squat", "squats", "squatted", "crouch", "crouches",
                            "crouched"});
        addForms(m, "fall", {"collapse", "collapses", "collapsed", "stumble", "stumbles", "stumbled", "faint",
                             "faints", "fainted"});
        addForms(m, "wave", {"salute", "salutes", "saluted", "beckon", "beckons", "beckoned"});
        addForms(m, "dance", {"twirl", "twirls", "twirled", "spin", "spins", "spun", "wiggle", "wiggles", "wiggled",
                              "boogie", "boogies"});
        addForms(m, "cry", {"sniffle", "sniffles", "sniffled", "bawl", "bawls", "bawled", "wail", "wails", "wailed"});
        addForms(m, "laugh", {"snicker", "snickers", "snickered", "cackle", "cackles", "cackled", "chortle",
                              "chortles", "chortled"});
        addForms(m, "idle", {"pause", "pauses", "paused", "linger", "lingers", "lingered", "relax", "relaxes",
                             "relaxed"});
        addForms(m, "talk", {"explain", "explains", "explained", "chatter", "chatters", "chattered"});
        addForms(m, "look", {"glance", "glances", "glanced", "peek", "peeks", "peeked", "peep", "peeps", "peeped",
                             "search", "searches", "searched"});
        addForms(m, "clap", {"clap", "claps", "clapped", "clapping", "applaud", "applauds", "applauded"});
        addForms(m, "point", {"point", "points", "pointed", "pointing"});
        addForms(m, "nod", {"nod", "nods", "nodded", "nodding"});
        addForms(m, "bow", {"bow", "bows", "bowed", "bowing", "curtsy", "curtsies", "curtsied"});
        addForms(m, "hug", {"hug", "hugs", "hugged", "hugging", "embrace", "embraces", "embraced", "cuddle", "cuddles",
                            "cuddled"});
        addForms(m, "cheer", {"cheer", "cheers", "cheered", "cheering", "celebrate", "celebrates", "celebrated",
                              "hooray", "hurray", "yay"});
        addForms(m, "think", {"think", "thinks", "thought", "thinking", "wonder", "wonders", "wondered", "ponder",
                              "ponders", "pondered"});
        addForms(m, "shrug", {"shrug", "shrugs", "shrugged", "shrugging"});
        addForms(m, "kick", {"kick", "kicks", "kicked", "kicking"});
        addForms(m, "climb", {"climb", "climbs", "climbed", "climbing", "clamber", "clambers", "clambered"});
        addForms(m, "sneak", {"sneak", "sneaks", "sneaked", "snuck", "sneaking", "tiptoe", "tiptoes", "tiptoed",
                              "creep", "creeps", "crept", "creeping"});
        addForms(m, "shiver", {"shiver", "shivers", "shivered", "shivering", "tremble", "trembles", "trembled",
                               "trembling", "shake", "shakes", "shook", "shaking", "quiver", "quivers", "quivered"});
        addForms(m, "eat", {"eat", "eats", "ate", "eating", "drink", "drinks", "drank", "drinking", "sip", "sips",
                            "sipped", "munch", "munches", "munched", "nibble", "nibbles", "nibbled", "gobble",
                            "gobbles", "gobbled"});
        addForms(m, "throw", {"throw", "throws", "threw", "thrown", "throwing", "toss", "tosses", "tossed"});
        // Holding things (TD-044).
        addForms(m, "give", {"give", "gives", "gave", "giving", "hand", "hands", "handed", "handing", "pass",
                             "passes", "passed", "passing", "offer", "offers", "offered", "offering"});
        addForms(m, "take", {"take", "takes", "took", "taking", "grab", "grabs", "grabbed", "grabbing", "receive",
                             "receives", "received", "receiving", "accept", "accepts", "accepted", "accepting"});
        addForms(m, "hold", {"hold", "holds", "held", "holding", "carry", "carries", "carried", "carrying"});
        addForms(m, "pick", {"pick", "picks", "picked", "picking"});
        return m;
    }();
    return map;
}

/// Words → expression id.
const WordMap& feelingWords()
{
    static const WordMap map = [] {
        WordMap m;
        addForms(m, "happy", {"smile", "smiles", "smiled", "smiling", "happy", "happily", "glad", "cheerful",
                              "cheerfully", "joyful", "joyfully", "delighted", "grin", "grins", "grinned", "grinning",
                              "excited", "excitedly", "proud", "proudly"});
        addForms(m, "sad", {"sad", "sadly", "unhappy", "upset", "sigh", "sighs", "sighed", "lonely", "gloomy"});
        addForms(m, "angry", {"angry", "angrily", "mad", "furious", "furiously", "frown", "frowns", "frowned",
                              "grumble", "grumbles", "grumbled"});
        addForms(m, "surprised", {"surprised", "shocked", "amazed", "gasp", "gasps", "gasped", "astonished",
                                  "stunned"});
        addForms(m, "scared", {"scared", "afraid", "frightened", "terrified", "scream", "screams", "screamed", "shiver",
                               "shivers", "shivered", "tremble", "trembles", "trembled", "nervous", "nervously"});
        addForms(m, "confused", {"confused", "puzzled"});
        addForms(m, "sleeping", {"asleep", "sleep", "sleeps", "slept", "sleeping", "sleepy", "nap", "naps", "napped",
                                 "yawn", "yawns", "yawned", "tired", "drowsy"});
        addForms(m, "sad", {"tearful", "miserable", "disappointed", "heartbroken"});
        addForms(m, "angry", {"annoyed", "grumpy", "cross", "huff", "huffs", "huffed"});
        addForms(m, "surprised", {"startled", "astounded"});
        addForms(m, "scared", {"worried", "anxious", "panic", "panics", "panicked"});
        addForms(m, "confused", {"unsure", "bewildered", "baffled"});
        addForms(m, "neutral", {"calm", "calmly"});
        return m;
    }();
    return map;
}

/// Verbs that introduce speech (no motion of their own except talking).
const QSet<QString>& sayWords()
{
    static const QSet<QString> s = wordSet(
        {"say", "says", "said", "ask", "asks", "asked", "reply", "replies", "replied", "answer", "answers", "answered",
         "whisper", "whispers", "whispered", "call", "calls", "called", "tell", "tells", "told", "add", "adds", "added",
         "exclaim", "exclaims", "exclaimed", "shout", "shouts", "shouted", "yell", "yells", "yelled", "mutter",
         "mutters", "muttered"});
    return s;
}

/// Words that may sit between a subject and its verb ("Mia is happy",
/// "Leo slowly walks", "she starts to dance").
const QSet<QString>& linkingWords()
{
    static const QSet<QString> s = wordSet(
        {"is", "are", "was", "were", "be", "been", "am", "feel", "feels", "felt", "look", "looks", "looked", "seem",
         "seems", "seemed", "become", "becomes", "became", "get", "gets", "got", "start", "starts", "started", "begin",
         "begins", "began", "then", "also", "still", "just", "suddenly", "again", "keep", "keeps", "kept", "try",
         "tries", "tried", "can", "could", "will", "would", "want", "wants", "wanted", "decide", "decides", "decided",
         "to", "not", "really", "very", "so", "too", "both", "all"});
    return s;
}

const QSet<QString>& skipWords()
{
    static const QSet<QString> s = wordSet({"the", "a", "an", "and", "or", "but", "he", "she", "they", "it", "his",
                                            "her", "their", "its", "him", "them", "this", "that", "there"});
    return s;
}

/// Capitalised words that are never character names.
const QSet<QString>& notNames()
{
    static const QSet<QString> s = wordSet(
        {"the", "a", "an", "and", "but", "or", "so", "then", "suddenly", "later", "after", "before", "when", "while",
         "once", "one", "two", "three", "it", "he", "she", "they", "we", "i", "you", "there", "this", "that", "these",
         "those", "everyone", "everybody", "nobody", "someone", "somebody", "finally", "meanwhile", "soon", "now",
         "today", "tomorrow", "yesterday", "morning", "evening", "night", "day", "scene", "chapter", "part", "title",
         "characters", "cast", "setting", "place", "location", "note", "narrator", "narration", "yes", "no", "oh",
         "hello", "hi", "hey", "okay", "ok", "well", "what", "why", "where", "who", "how", "wow", "please", "thank",
         "thanks", "let", "here", "at", "in", "on", "of", "to", "from", "with", "without", "by", "for", "into", "over",
         "under", "next", "last", "first", "again", "still", "just", "even", "only", "also", "all", "both", "each",
         "every", "some", "many", "much", "more", "most", "very", "mr", "mrs", "ms", "dr", "int", "ext", "end",
         "fade", "cut", "his", "her", "their", "my", "our", "your", "its", "if", "as", "because", "not", "maybe",
         "sometimes", "always", "never", "outside", "inside", "together", "slowly", "quickly", "time", "up", "down"});
    return s;
}

bool isSinhalaDictionaryWord(const QString& word);

bool isDictionaryWord(const QString& lower)
{
    return motionWords().contains(lower) || feelingWords().contains(lower) || sayWords().contains(lower) ||
           linkingWords().contains(lower) || notNames().contains(lower) || isSinhalaDictionaryWord(lower);
}

bool isAdverb(const QString& lower) { return lower.size() > 4 && lower.endsWith(QLatin1String("ly")); }

const QRegularExpression& wordRe()
{
    // Marks (Sinhala vowel signs, virama) and the zero-width joiner are part
    // of a word.
    static const QRegularExpression re(QStringLiteral("[\\p{L}][\\p{L}\\p{M}\\x{200C}\\x{200D}'’\\-]*"));
    return re;
}

struct Word {
    QString text;
    QString lower;
    qsizetype pos = 0;
    qsizetype end = 0;
};

QList<Word> words(const QString& text)
{
    QList<Word> out;
    auto it = wordRe().globalMatch(text);
    while (it.hasNext()) {
        const auto m = it.next();
        out << Word{m.captured(), m.captured().toLower(), m.capturedStart(), m.capturedEnd()};
    }
    return out;
}

// ---- Sinhala (fixable limits, step 2) ----------------------------------
//
// Sinhala has no capital letters and puts the verb last; words take endings
// ("මියාට" = to Mia, "ඇවිද්දා" = walked). Words are matched by their stem
// (the start of the word), names are known from a "චරිත:" line, dialogue
// lines or the library, and a name with a case ending or a following
// "ළඟට" (to), "එක්ක" (with) … is not the subject.

bool isSinhala(QChar c) { return c.unicode() >= 0x0D80 && c.unicode() <= 0x0DFF; }
bool hasSinhala(const QString& text) { return std::any_of(text.begin(), text.end(), isSinhala); }
bool sinhalaWord(const QString& word) { return !word.isEmpty() && isSinhala(word.at(0)); }

/// A letter a name can start with: a capital, or a letter of a script
/// without capitals (Sinhala).
bool nameStart(QChar c) { return c.isUpper() || c.category() == QChar::Letter_Other; }

struct Stem {
    QString stem;
    QString value;
};

/// Longest stems first, so "නැගිට" (stand up) wins over shorter ones.
QList<Stem> makeStems(std::initializer_list<std::pair<const char*, std::initializer_list<const char*>>> groups)
{
    QList<Stem> out;
    for (const auto& [value, list] : groups)
        for (const char* st : list)
            out << Stem{QString::fromUtf8(st), QString::fromUtf8(value)};
    std::sort(out.begin(), out.end(), [](const Stem& a, const Stem& b) { return a.stem.size() > b.stem.size(); });
    return out;
}

QString stemValue(const QList<Stem>& stems, const QString& word)
{
    for (const Stem& st : stems) {
        if (word.startsWith(st.stem))
            return st.value;
    }
    return {};
}

QSet<QString> utf8Set(std::initializer_list<const char*> list)
{
    QSet<QString> out;
    for (const char* w : list)
        out.insert(QString::fromUtf8(w));
    return out;
}

const QList<Stem>& sinhalaMotionStems()
{
    static const QList<Stem> stems = makeStems({
        {"walk", {"ඇවිද", "යනවා", "යයි", "ගියා", "ගියේ", "එනවා", "එයි", "ආවා", "ආවේ", "පැමිණ", "ගමන්", "යමින්"}},
        {"run", {"දුව", "දිව්", "දිවුව"}},
        {"jump", {"පනි", "පනින", "පැන්න", "පැනල", "පැනී", "පැන්"}},
        {"sit", {"වාඩි", "ඉඳගත්", "ඉඳගන්", "ඉඳගෙන", "හිඳ"}},
        {"stand", {"නැගිට", "නැඟිට", "නැගී සිට"}},
        {"fall", {"වැටෙ", "වැටුණ", "වැටුන", "වැටී", "ලිස්සා", "ලිස්සල"}},
        {"dance", {"නට", "නැටු", "නර්තන"}},
        {"cry", {"අඬ", "ඇඬු", "හඬ", "හැඬු"}},
        {"laugh", {"හිනා", "සිනා", "හිනැහු", "සිනාසු"}},
        {"idle", {"බලාගෙන", "රැඳී", "රැඳුණ", "ඉවසා"}},
        {"turn", {"හැරෙ", "හැරුණ", "හැරුන", "හැරිල", "හැරී"}},
        {"look", {"වටපිට"}},
        {"clap", {"අත්පුඩි"}},
        {"point", {"පෙන්නුව", "පෙන්වනවා", "පෙන්වයි", "ඇඟිල්ල"}},
        {"bow", {"නැමුණ", "නැමෙ", "වැන්ද", "වඳිනවා", "ආචාර"}},
        {"hug", {"බදා", "වැළඳ", "තුරුල්"}},
        {"cheer", {"ජයඝෝෂා", "සැමරු", "සමරනවා", "ඔල්වරසන්", "හුරේ"}},
        {"think", {"හිතන", "හිතුව", "හිතයි", "කල්පනා", "සිතන", "සිතුව"}},
        {"shrug", {"උරහිස්"}},
        {"kick", {"පයින්"}},
        {"climb", {"නගිනවා", "නගින", "නඟින", "නැග්ග", "නැගල", "නැඟල", "නැග්"}},
        {"sneak", {"හොරෙන්", "ඇඟිලි තුඩු", "සෙමින් සෙමින්"}},
        {"shiver", {"වෙව්ල", "ගැහෙනවා", "ගැහුණ"}},
        {"lie", {"හාන්සි", "වැතිර", "දිගා වෙ", "දිගා වු"}},
        {"eat", {"කනවා", "කෑවා", "කයි", "කෑම කන", "බොනවා", "බිව්වා", "බීවා", "බොයි"}},
        {"throw", {"විසි", "වීසි", "දමා ගැහ"}},
        {"give", {"දෙනවා", "දුන්න", "දෙයි", "දීල", "දුන්නා"}},
        {"take", {"ගන්නවා", "ගත්ත", "ගනී", "ගත්තා"}},
        {"hold", {"අල්ලාගෙන", "අල්ලගෙන", "රැගෙන", "අරගෙන"}},
        {"pick", {"අහුලන", "අහුලා", "අහුලු"}},
    });
    return stems;
}

const QList<Stem>& sinhalaFeelingStems()
{
    static const QList<Stem> stems = makeStems({
        {"happy", {"සතුට", "සතුටු", "ප්‍රීති", "සන්තෝස", "හිනාවෙන්"}},
        {"sad", {"දුක", "දුකි", "කනගාටු", "කනස්සල්ල", "ශෝක"}},
        {"angry", {"තරහ", "කේන්ති", "කෝප"}},
        {"surprised", {"පුදුම", "විස්මය", "මවිත"}},
        {"scared", {"බය", "භය", "බිය", "බියෙන්"}},
        {"confused", {"ව්‍යාකූල", "පැටලි", "අවුල්"}},
        {"sleeping", {"නිදා", "නින්ද", "නිදිමත", "නිදි", "නිදන"}},
    });
    return stems;
}

const QList<Stem>& sinhalaSayStems()
{
    static const QList<Stem> stems = makeStems({
        {"say", {"කිව්ව", "කියනවා", "කියයි", "කීව", "කීය", "ඇහුව", "අහනවා", "ඇසුව", "පිළිතුරු", "උත්තර", "කෑගැහුව",
                 "කෑ ගැහුව", "මිමිණු", "කොඳුරු"}},
    });
    return stems;
}

/// Sinhala words that are never character names (pronouns, common nouns
/// and words that start sentences).
const QSet<QString>& sinhalaNotNames()
{
    static const QSet<QString> set = utf8Set(
        {"ඔහු", "ඇය", "එයා", "ඌ", "ඈ", "ඔවුන්", "ඔවුහු", "එයාලා", "අපි", "මම", "ඔබ", "ඔයා", "මේ", "ඒ", "අර",
         "එක", "එකක්", "දවසක්", "දවසක", "එදා", "අද", "හෙට", "ඊයේ", "පස්සේ", "පසුව", "ඊට", "ඉතින්", "හදිසියේම",
         "ඉර", "හිරු", "සඳ", "රෑ", "උදේ", "හවස", "දවල්", "ලයිට්", "ලයිට", "ලාම්පුව", "විදුලිය", "කථකයා", "සහ", "හා",
         "ඔව්", "නැහැ", "නෑ", "කෝ", "ඇයි", "කවුද", "මොකද", "කොහෙද", "කොහොමද", "හරි", "ආයුබෝවන්", "හලෝ", "අනේ",
         "චරිත", "දර්ශනය", "පසුබිම", "ස්ථානය", "ලමයි", "ළමයි", "අම්මා", "තාත්තා"});
    return set;
}

const QSet<QString>& sinhalaPronouns(bool plural)
{
    static const QSet<QString> one = utf8Set({"ඔහු", "ඇය", "එයා", "ඌ", "ඈ"});
    static const QSet<QString> many = utf8Set({"ඔවුන්", "ඔවුහු", "එයාලා"});
    return plural ? many : one;
}

/// Words after a name that make it the object, not the subject:
/// "ලියෝ ළඟට" (to Leo), "ලියෝ එක්ක" (with Leo).
const QSet<QString>& sinhalaPostpositions()
{
    static const QSet<QString> set = utf8Set({"ළඟට", "ළඟ", "ළඟින්", "ගාවට", "ගාව", "වෙත", "වෙතට", "දිහාට", "දිහා",
                                              "එක්ක", "සමඟ", "සමග", "පස්සෙන්", "පිටුපසින්", "ඉස්සරහට", "ඉදිරියට"});
    return set;
}

/// Case endings a Sinhala name can carry ("මියාට", "මියාගේ", "මියාත්").
const QString& sinhalaNameEndings()
{
    static const QString re = QString::fromUtf8("(?:ටත්|ගෙන්|ගේ|ගෙ|ට|ත්|ව|ය|යි|ද|ලා)?");
    return re;
}

/// The name at h is followed by a case ending or a postposition.
bool sinhalaObject(const QString& text, qsizetype nameEnd)
{
    static const QStringList endings = {QString::fromUtf8("ටත්"), QString::fromUtf8("ගෙන්"), QString::fromUtf8("ගේ"),
                                        QString::fromUtf8("ගෙ"), QString::fromUtf8("ට"), QString::fromUtf8("ව")};
    const QString rest = text.mid(nameEnd);
    for (const QString& e : endings) {
        if (rest.startsWith(e))
            return true;
    }
    static const QRegularExpression next(QStringLiteral("^\\s+([\\p{L}\\p{M}\\x{200D}]+)"));
    const auto m = next.match(rest);
    return m.hasMatch() && sinhalaPostpositions().contains(m.captured(1));
}

/// Motion of a Sinhala word, looking at the words around it for phrases:
/// "අත වනනවා" (waves), "ඔළුව වනනවා" (nods), "ඔළුව දෙපැත්තට …" (shakes the
/// head), "කතා කරනවා" (talks).
QString sinhalaMotion(const QString& word, const QString& previous)
{
    static const QSet<QString> hand = utf8Set({"අත", "අතක්", "අත්", "අතින්"});
    static const QSet<QString> head = utf8Set({"ඔළුව", "හිස"});
    static const QStringList moveHead = {QString::fromUtf8("වන"), QString::fromUtf8("වැනු"), QString::fromUtf8("සල"),
                                         QString::fromUtf8("සැලු"), QString::fromUtf8("සොලව")};
    const bool moves = std::any_of(moveHead.begin(), moveHead.end(), [&](const QString& st) { return word.startsWith(st); });
    if (hand.contains(previous) && moves)
        return QStringLiteral("wave");
    if (head.contains(previous) && word.startsWith(QString::fromUtf8("දෙපැත්ත")))
        return QStringLiteral("shake");
    if (head.contains(previous) && moves)
        return QStringLiteral("nod");
    if (word == QString::fromUtf8("කතා"))
        return QStringLiteral("talk");
    return stemValue(sinhalaMotionStems(), word);
}

/// "MIA" → "Mia", "INT. KITCHEN" → "Int. Kitchen".
QString tidyCaps(const QString& text)
{
    bool hasLower = false;
    for (QChar c : text) {
        if (c.isLower()) {
            hasLower = true;
            break;
        }
    }
    if (hasLower)
        return text;
    QString out = text.toLower();
    bool start = true;
    for (QChar& c : out) {
        if (start && c.isLetter())
            c = c.toUpper();
        start = !c.isLetter() && c != QChar(u'\'') && c != QChar(u'’');
    }
    return out;
}

bool isSinhalaDictionaryWord(const QString& word)
{
    if (!sinhalaWord(word))
        return false;
    return sinhalaNotNames().contains(word) || sinhalaPostpositions().contains(word) ||
           !stemValue(sinhalaMotionStems(), word).isEmpty() || !stemValue(sinhalaFeelingStems(), word).isEmpty() ||
           !stemValue(sinhalaSayStems(), word).isEmpty();
}

bool looksLikeName(const QString& word)
{
    if (word.size() < 2 || word.size() > 30 || !nameStart(word.at(0)))
        return false;
    return !isDictionaryWord(word.toLower());
}

/// A multi-word name ("Captain Rex") is a name when every word could be one.
bool looksLikeFullName(const QString& name)
{
    const QStringList parts = name.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (parts.isEmpty() || parts.size() > 3 || name.size() > kMaxNameLength)
        return false;
    for (const QString& p : parts) {
        if (!looksLikeName(p))
            return false;
    }
    return true;
}

bool isNarratorName(const QString& name)
{
    const QString n = name.toLower();
    static const QSet<QString> sinhala = utf8Set({"කථකයා", "කථක", "කතන්දරකරු", "විස්තරය", "කථනය"});
    return n == QLatin1String("narrator") || n == QLatin1String("narration") || sinhala.contains(n);
}

// ---- Line forms -------------------------------------------------------

struct Heading {
    bool matched = false;
    QString title;
};

Heading matchHeading(const QString& line)
{
    static const QRegularExpression scene(
        QStringLiteral("^(?:scene|chapter|part)\\b\\s*(?:(?:\\d+|[ivxlc]+)\\b\\s*[:.)\\-–—]?\\s*(.*)|[:.\\-–—]\\s*(.*))?$"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression hash(QStringLiteral("^#{1,6}\\s*(.+)$"));
    static const QRegularExpression slug(QStringLiteral("^(?:INT|EXT|INT\\.?/EXT|I/E)[.\\s]\\s*(.+)$"));
    if (auto m = scene.match(line); m.hasMatch())
        return {true, (m.captured(1) + m.captured(2)).trimmed()};
    // Sinhala: "දර්ශනය 1: උද්‍යානයේ", "පරිච්ඡේදය 2", "කොටස 3".
    static const QRegularExpression sinhala(QString::fromUtf8(
        "^(?:දර්ශනය|දසුන|පරිච්ඡේදය|කොටස)\\s*(?:\\d+\\s*[:.)\\-–—]?\\s*(.*)|[:.\\-–—]\\s*(.*))?$"));
    if (auto m = sinhala.match(line); m.hasMatch())
        return {true, (m.captured(1) + m.captured(2)).trimmed()};
    if (auto m = hash.match(line); m.hasMatch())
        return {true, m.captured(1).trimmed()};
    if (auto m = slug.match(line); m.hasMatch())
        return {true, tidyCaps(m.captured(1).trimmed())};
    return {};
}

struct DialogueLine {
    bool matched = false;
    QString name;
    QString mood;
    QString speech;
};

DialogueLine matchDialogueLine(const QString& line)
{
    static const QRegularExpression re(
        QStringLiteral("^([\\p{Lu}\\p{Lo}][\\p{L}\\p{M}\\x{200D}'’\\-]*(?:\\s+[\\p{Lu}\\p{Lo}][\\p{L}\\p{M}\\x{200D}'’\\-]*){0,2})"
                       "\\s*(?:\\(([^)]{1,60})\\))?\\s*:\\s*(.+)$"));
    const auto m = re.match(line);
    if (!m.hasMatch())
        return {};
    const QString name = tidyCaps(m.captured(1).trimmed());
    if (!isNarratorName(name) && !looksLikeFullName(name))
        return {};
    return {true, name, m.captured(2).trimmed(), m.captured(3).trimmed()};
}

/// Screenplay character cue: "MIA", "LEO (V.O.)".
QString cueName(const QString& line)
{
    static const QRegularExpression re(QStringLiteral("^(\\p{Lu}[\\p{Lu} .'’\\-]{1,29}?)\\s*(\\([^)]*\\))?$"));
    const auto m = re.match(line);
    if (!m.hasMatch())
        return {};
    const QString name = tidyCaps(m.captured(1).trimmed());
    if (name.size() < 2 || matchHeading(line).matched)
        return {};
    if (!isNarratorName(name) && !looksLikeFullName(name))
        return {};
    return name;
}

struct MetaLine {
    QString key; ///< "title", "characters", "setting" or empty
    QString value;
};

MetaLine matchMetaLine(const QString& line)
{
    static const QRegularExpression re(
        QString::fromUtf8("^(title|characters|cast|setting|place|location|මාතෘකාව|චරිත|චරිතය|චරිත්‍ර|පසුබිම|ස්ථානය)"
                          "\\s*:\\s*(.*)$"),
        QRegularExpression::CaseInsensitiveOption);
    const auto m = re.match(line);
    if (!m.hasMatch())
        return {};
    QString k = m.captured(1).toLower();
    if (k == QString::fromUtf8("මාතෘකාව"))
        k = QStringLiteral("title");
    else if (k.startsWith(QString::fromUtf8("චරිත")))
        k = QStringLiteral("characters");
    else if (k == QString::fromUtf8("පසුබිම") || k == QString::fromUtf8("ස්ථානය"))
        k = QStringLiteral("setting");
    if (k == QLatin1String("cast"))
        k = QStringLiteral("characters");
    else if (k == QLatin1String("place") || k == QLatin1String("location"))
        k = QStringLiteral("setting");
    return {k, m.captured(2).trimmed()};
}

QStringList splitCastList(const QString& value)
{
    static const QRegularExpression paren(QStringLiteral("\\([^)]*\\)"));
    static const QRegularExpression sep(QString::fromUtf8("\\s*(?:,|;|&|\\band\\b|\\sසහ\\s|\\sහා\\s)\\s*"));
    QString v = value;
    v.remove(paren);
    QStringList out;
    for (const QString& part : v.split(sep, Qt::SkipEmptyParts)) {
        const QString name = tidyCaps(part.trimmed());
        if (!name.isEmpty() && name.size() <= kMaxNameLength && name.at(0).isLetter())
            out << name;
    }
    return out;
}

// ---- Sentences --------------------------------------------------------

QStringList splitSentences(const QString& paragraph)
{
    const bool trackQuotes = paragraph.count(QLatin1Char('"')) % 2 == 0;
    static const QSet<QString> abbreviations = wordSet({"mr.", "mrs.", "ms.", "dr.", "st.", "mt."});
    QStringList out;
    QString cur;
    bool inQuote = false;
    for (qsizetype i = 0; i < paragraph.size(); ++i) {
        const QChar c = paragraph.at(i);
        cur += c;
        if (trackQuotes && c == QLatin1Char('"'))
            inQuote = !inQuote;
        else if (c == QChar(u'“'))
            inQuote = true;
        else if (c == QChar(u'”'))
            inQuote = false;
        if (inQuote || (c != QLatin1Char('.') && c != QLatin1Char('!') && c != QLatin1Char('?')))
            continue;
        while (i + 1 < paragraph.size() && QStringLiteral(".!?’)").contains(paragraph.at(i + 1)))
            cur += paragraph.at(++i);
        if (i + 1 < paragraph.size() && !paragraph.at(i + 1).isSpace())
            continue;
        if (c == QLatin1Char('.')) {
            const QList<Word> w = words(cur);
            if (!w.isEmpty() && abbreviations.contains(w.last().lower + QLatin1Char('.')))
                continue;
        }
        if (!cur.trimmed().isEmpty())
            out << cur.trimmed();
        cur.clear();
    }
    if (!cur.trimmed().isEmpty())
        out << cur.trimmed();
    return out;
}

struct Quote {
    QString speech;
    QString outside; ///< The sentence with the quoted parts replaced by spaces
};

Quote splitQuotes(const QString& sentence)
{
    static const QRegularExpression re(QStringLiteral("\"([^\"]+)\"|“([^”]+)”"));
    Quote q;
    q.outside = sentence;
    QStringList parts;
    auto it = re.globalMatch(sentence);
    while (it.hasNext()) {
        const auto m = it.next();
        parts << (m.captured(1) + m.captured(2)).trimmed();
        for (qsizetype i = m.capturedStart(); i < m.capturedEnd(); ++i)
            q.outside[i] = QLatin1Char(' ');
    }
    q.speech = parts.join(QLatin1Char(' '));
    return q;
}

struct NameHit {
    QString name;
    qsizetype pos = 0;
    qsizetype end = 0;
};

struct NamePattern {
    QString name;
    QRegularExpression re;
    bool anyCase = false; ///< A role ("the kid") is written in lower case
};

/// Longest names first, so "Captain Rex" wins over "Rex".
QList<NamePattern> namePatterns(const QStringList& cast)
{
    QStringList byLength = cast;
    std::sort(byLength.begin(), byLength.end(), [](const QString& a, const QString& b) { return a.size() > b.size(); });
    QList<NamePattern> out;
    for (const QString& name : byLength) {
        // People named by who they are ("the shop owner", TD-043).
        if (const StoryRole* role = roleForName(name)) {
            out << NamePattern{name, rolePattern(*role), true};
            continue;
        }
        // A Sinhala name may carry a case ending ("මියාට").
        const QString after = hasSinhala(name) ? sinhalaNameEndings() + QStringLiteral("(?![\\p{L}\\p{M}])")
                                               : QStringLiteral("(?![\\p{L}])");
        QRegularExpression re(QStringLiteral("(?<![\\p{L}\\p{M}'’])%1(?=%2)").arg(QRegularExpression::escape(name), after),
                              QRegularExpression::CaseInsensitiveOption);
        re.optimize();
        out << NamePattern{name, re};
    }
    return out;
}

/// Cast names in text, in order; a name must start with a capital letter.
QList<NameHit> findNames(const QString& text, const QList<NamePattern>& patterns)
{
    QList<NameHit> hits;
    for (const NamePattern& p : patterns) {
        const QString& name = p.name;
        auto it = p.re.globalMatch(text);
        while (it.hasNext()) {
            const auto m = it.next();
            if (!p.anyCase && !nameStart(text.at(m.capturedStart())))
                continue;
            const bool overlaps = std::any_of(hits.begin(), hits.end(), [&](const NameHit& h) {
                return m.capturedStart() < h.end && h.pos < m.capturedEnd();
            });
            if (!overlaps)
                hits << NameHit{name, m.capturedStart(), m.capturedEnd()};
        }
    }
    std::sort(hits.begin(), hits.end(), [](const NameHit& a, const NameHit& b) { return a.pos < b.pos; });
    return hits;
}

// ---- Name discovery ---------------------------------------------------

class NameCollector {
public:
    explicit NameCollector(const QString& text)
        : m_text(text)
    {
        for (const Word& w : words(text)) {
            if (w.text.at(0).isLower())
                m_lowercase.insert(w.lower);
        }
    }

    /// strong = named on purpose (cast line, dialogue, library).
    void add(const QString& name, qsizetype pos, bool strong = true)
    {
        const QString n = name.trimmed();
        if (n.isEmpty() || isNarratorName(n))
            return;
        for (Found& f : m_found) {
            if (sameName(f.name, n)) {
                f.pos = std::min(f.pos, pos);
                f.strong = f.strong || strong;
                return;
            }
        }
        m_found.append({pos, n, strong});
    }

    /// A capitalised word that is used as a subject; ignored when the same
    /// word also appears in lower case ("Dogs run. The dogs bark.").
    void addSubject(const QString& word, qsizetype pos)
    {
        if (looksLikeName(word) && !m_lowercase.contains(word.toLower()))
            add(word, pos, false);
    }

    QStringList names() const
    {
        auto sorted = m_found;
        std::sort(sorted.begin(), sorted.end(), [](const Found& a, const Found& b) { return a.pos < b.pos; });
        QStringList out;
        for (const Found& f : sorted) {
            // "Rex" found as a subject is the "Captain Rex" named elsewhere.
            const bool partOfLonger = !f.strong && std::any_of(m_found.begin(), m_found.end(), [&](const Found& o) {
                return o.name.contains(QLatin1Char(' ')) &&
                       o.name.split(QLatin1Char(' ')).contains(f.name, Qt::CaseInsensitive);
            });
            if (!partOfLonger)
                out << f.name;
        }
        return out;
    }

private:
    struct Found {
        qsizetype pos = 0;
        QString name;
        bool strong = true;
    };
    QString m_text;
    QSet<QString> m_lowercase;
    QList<Found> m_found;
};

bool isVerbOrFeeling(const QString& lower)
{
    return motionWords().contains(lower) || feelingWords().contains(lower) || sayWords().contains(lower);
}

QStringList collectNames(const QString& text, const QList<CastMember>& library)
{
    NameCollector c(text);
    const QStringList lines = text.split(QLatin1Char('\n'));
    qsizetype offset = 0;
    for (int i = 0; i < lines.size(); ++i) {
        const QString line = lines.at(i).trimmed();
        if (const MetaLine meta = matchMetaLine(line); meta.key == QLatin1String("characters")) {
            for (const QString& n : splitCastList(meta.value))
                c.add(n, offset);
        } else if (const DialogueLine d = matchDialogueLine(line); d.matched && meta.key.isEmpty()) {
            c.add(d.name, offset);
        } else if (const QString cue = cueName(line); !cue.isEmpty() && i + 1 < lines.size() &&
                                                       !lines.at(i + 1).trimmed().isEmpty()) {
            c.add(cue, offset);
        }
        offset += lines.at(i).size() + 1;
    }

    for (const CastMember& m : library) {
        const QString first = m.name.section(QLatin1Char(' '), 0, 0);
        for (const QString& candidate : {m.name, first}) {
            if (candidate.size() < 2)
                continue;
            const auto hits = findNames(text, namePatterns({candidate}));
            if (!hits.isEmpty()) {
                c.add(candidate, hits.first().pos);
                break;
            }
        }
    }

    // "Tom walks", "Tom is happy", "Tom slowly sits", "Tom and Ann dance".
    const QList<Word> w = words(text);
    for (int i = 0; i < w.size(); ++i) {
        if (!w.at(i).text.at(0).isUpper())
            continue;
        int j = i + 1;
        QList<int> subjects{i};
        while (j + 1 < w.size() && w.at(j).lower == QLatin1String("and") && w.at(j + 1).text.at(0).isUpper()) {
            subjects << j + 1;
            j += 2;
        }
        if (j < w.size() && linkingWords().contains(w.at(j).lower))
            ++j;
        if (j < w.size() && isAdverb(w.at(j).lower) && !feelingWords().contains(w.at(j).lower))
            ++j;
        const bool verbLike = j < w.size() && !skipWords().contains(w.at(j).lower) &&
                              !isDictionaryWord(w.at(j).lower) && w.at(j).text.at(0).isLower() &&
                              (w.at(j).lower.endsWith(QLatin1Char('s')) || w.at(j).lower.endsWith(QLatin1String("ed")));
        // A known verb, or an unknown one that looks like a verb ("Mia climbs").
        if (j < w.size() && (isVerbOrFeeling(w.at(j).lower) || verbLike)) {
            for (int s : subjects)
                c.addSubject(w.at(s).text, w.at(s).pos);
        }
    }
    // Sinhala: the first word of a sentence that has a known Sinhala verb,
    // feeling or "said" ("ලියෝ දුවනවා."), and "මියා සහ ලියෝ නටනවා.".
    if (hasSinhala(text)) {
        for (const QString& line : lines) {
            for (const QString& sentence : splitSentences(line.trimmed())) {
                const QList<Word> sw = words(sentence);
                if (sw.size() < 2 || !sinhalaWord(sw.first().text))
                    continue;
                const bool hasVerb = std::any_of(sw.begin() + 1, sw.end(), [](const Word& x) {
                    return !stemValue(sinhalaMotionStems(), x.text).isEmpty() ||
                           !stemValue(sinhalaFeelingStems(), x.text).isEmpty() ||
                           !stemValue(sinhalaSayStems(), x.text).isEmpty() || x.text == QString::fromUtf8("කතා");
                });
                if (!hasVerb)
                    continue;
                const qsizetype base = text.indexOf(sentence);
                c.addSubject(sw.at(0).text, base + sw.at(0).pos);
                if (sw.size() > 3 && (sw.at(1).text == QString::fromUtf8("සහ") || sw.at(1).text == QString::fromUtf8("හා")))
                    c.addSubject(sw.at(2).text, base + sw.at(2).pos);
            }
        }
    }
    // People named by who they are: "the kid", "the shop owner", "ළමයා"
    // (TD-043).
    for (const RoleMention& r : roleMentions(text))
        c.add(r.name, r.pos);
    // Inverted attribution: "said Tom".
    for (int i = 0; i + 1 < w.size(); ++i) {
        if (sayWords().contains(w.at(i).lower) && w.at(i + 1).text.at(0).isUpper())
            c.addSubject(w.at(i + 1).text, w.at(i + 1).pos);
    }
    return c.names();
}

// ---- Building the storyboard ------------------------------------------

struct SceneState {
    StoryScene scene;
    bool settingFixed = false;
    QString body;
    QStringList lastSubjects;
    QString lastSpeaker;
};

class Parser {
public:
    explicit Parser(QStringList cast)
        : m_cast(std::move(cast))
        , m_patterns(namePatterns(m_cast))
    {
    }

    void run(const QString& text)
    {
        const QStringList lines = text.split(QLatin1Char('\n'));
        QString paragraph;
        auto flush = [&] {
            if (!paragraph.trimmed().isEmpty())
                prose(paragraph.trimmed());
            paragraph.clear();
        };
        for (int i = 0; i < lines.size(); ++i) {
            const QString line = lines.at(i).trimmed();
            if (line.isEmpty()) {
                flush();
                continue;
            }
            if (const Heading h = matchHeading(line); h.matched) {
                flush();
                startScene(h.title);
                continue;
            }
            if (const MetaLine meta = matchMetaLine(line); !meta.key.isEmpty()) {
                flush();
                if (meta.key == QLatin1String("setting")) {
                    const QString s = settingForText(meta.value);
                    if (!s.isEmpty()) {
                        current().scene.setting = s;
                        current().settingFixed = true;
                    }
                    if (const QString light = lightForText(meta.value); !light.isEmpty())
                        current().scene.light = light;
                }
                continue;
            }
            if (const DialogueLine d = matchDialogueLine(line); d.matched) {
                flush();
                dialogue(d.name, d.mood, d.speech);
                continue;
            }
            if (const QString cue = cueName(line);
                !cue.isEmpty() && i + 1 < lines.size() && !lines.at(i + 1).trimmed().isEmpty()) {
                flush();
                QString mood;
                QStringList speech;
                while (i + 1 < lines.size()) {
                    const QString next = lines.at(i + 1).trimmed();
                    if (next.isEmpty() || matchHeading(next).matched || !cueName(next).isEmpty() ||
                        matchDialogueLine(next).matched)
                        break;
                    ++i;
                    if (next.startsWith(QLatin1Char('(')) && next.endsWith(QLatin1Char(')')))
                        mood += QLatin1Char(' ') + next.mid(1, next.size() - 2);
                    else
                        speech << next;
                }
                dialogue(cue, mood.trimmed(), speech.join(QLatin1Char(' ')));
                continue;
            }
            paragraph += line + QLatin1Char(' ');
        }
        flush();
    }

    ParseResult finish(const QList<CastMember>& library)
    {
        ParseResult r;
        for (SceneState& s : m_scenes) {
            if (!s.settingFixed) {
                const QString guess = settingForText(s.scene.title + QLatin1Char(' ') + s.body);
                s.scene.setting = guess.isEmpty() ? QStringLiteral("blank") : guess;
            }
            if (s.scene.light.isEmpty()) {
                // The night background is already lit for the night.
                const QString light = lightForText(s.scene.title + QLatin1Char(' ') + s.body);
                if (!(light == QLatin1String("night") && s.scene.setting == QLatin1String("night")))
                    s.scene.light = light;
            }
            if (s.scene.weather.isEmpty())
                s.scene.weather = weatherForText(s.scene.title + QLatin1Char(' ') + s.body);
            if (s.scene.title.isEmpty())
                s.scene.title = QObject::tr("Scene %1").arg(r.board.scenes.size() + 1);
            s.scene.title = s.scene.title.left(100);
            r.board.scenes << s.scene;
        }
        QStringList used;
        for (const StoryScene& s : r.board.scenes) {
            for (const QString& n : s.characters) {
                if (!std::any_of(used.begin(), used.end(), [&](const QString& u) { return sameName(u, n); }))
                    used << n;
            }
        }
        QStringList all = m_cast;
        for (const QString& n : used) {
            if (!std::any_of(all.begin(), all.end(), [&](const QString& u) { return sameName(u, n); }))
                all << n;
        }
        for (const QString& name : all) {
            if (r.board.cast.size() >= kMaxCastMembers) {
                r.warnings << QObject::tr("Only the first %1 characters were kept.").arg(kMaxCastMembers);
                break;
            }
            r.board.cast << CastMember{name, matchLibrary(name, library)};
        }
        if (m_sceneLimitHit)
            r.warnings << QObject::tr("The story has more than %1 scenes; the rest was left out.").arg(kMaxStoryScenes);
        if (m_beatLimitHit)
            r.warnings << QObject::tr("A scene has more than %1 moments; the rest of it was left out.")
                              .arg(kMaxBeatsPerScene);
        if (r.board.beatCount() == 0)
            r.warnings << QObject::tr("Nothing to put on the storyboard: the story has no sentences.");
        return r;
    }

private:
    static QString matchLibrary(const QString& name, const QList<CastMember>& library)
    {
        for (const CastMember& m : library) {
            if (sameName(m.name, name))
                return m.characterId;
        }
        for (const CastMember& m : library) {
            if (sameName(m.name.section(QLatin1Char(' '), 0, 0), name))
                return m.characterId;
        }
        return {};
    }

    void startScene(const QString& title)
    {
        if (m_scenes.size() >= kMaxStoryScenes) {
            m_sceneLimitHit = true;
            m_ignoring = true;
            return;
        }
        // Text before the first heading that produced nothing is dropped.
        if (m_scenes.size() == 1 && m_scenes.first().scene.beats.isEmpty() && m_implicitFirst) {
            m_scenes.clear();
        }
        m_implicitFirst = false;
        SceneState s;
        s.scene.title = title;
        if (const QString setting = settingForText(title); !setting.isEmpty()) {
            s.scene.setting = setting;
            s.settingFixed = true;
        }
        m_scenes << s;
    }

    SceneState& current()
    {
        if (m_scenes.isEmpty()) {
            m_scenes << SceneState{};
            m_implicitFirst = true;
        }
        return m_scenes.last();
    }

    void mention(const QString& name)
    {
        QStringList& c = current().scene.characters;
        if (!std::any_of(c.begin(), c.end(), [&](const QString& n) { return sameName(n, name); }))
            c << name;
    }

    void addBeat(StoryBeat beat)
    {
        if (m_ignoring)
            return;
        SceneState& s = current();
        if (s.scene.beats.size() >= kMaxBeatsPerScene) {
            m_beatLimitHit = true;
            return;
        }
        beat.text = beat.text.left(kMaxBeatTextLength);
        beat.seconds = std::clamp(beat.seconds, kMinBeatSeconds, kMaxBeatSeconds);
        if (s.scene.beats.isEmpty())
            beat.withPrevious = false;
        if (!beat.character.isEmpty())
            mention(beat.character);
        s.scene.beats << beat;
    }

    void narration(const QString& text)
    {
        if (m_ignoring)
            return;
        SceneState& s = current();
        if (!s.scene.beats.isEmpty() && s.scene.beats.last().kind == BeatKind::Narration &&
            s.scene.beats.last().text.size() + text.size() < 400) {
            StoryBeat& last = s.scene.beats.last();
            last.text += QLatin1Char(' ') + text;
            last.seconds = speakingSeconds(last.text);
            return;
        }
        StoryBeat b;
        b.kind = BeatKind::Narration;
        b.text = text;
        b.seconds = speakingSeconds(text);
        addBeat(b);
    }

    struct Verbs {
        QStringList motions;
        QString feeling;
        bool say = false;
        bool linking = false;
        qsizetype firstVerbPos = -1;
    };

    static Verbs findVerbs(const QString& text, const QList<NameHit>& names)
    {
        Verbs v;
        const QList<Word> w = words(text);
        auto inName = [&](const Word& word) {
            return std::any_of(names.begin(), names.end(),
                               [&](const NameHit& h) { return word.pos >= h.pos && word.pos < h.end; });
        };
        auto mark = [&](const Word& word) {
            if (v.firstVerbPos < 0)
                v.firstVerbPos = word.pos;
        };
        for (int i = 0; i < w.size(); ++i) {
            const Word& word = w.at(i);
            if (inName(word))
                continue;
            const QString next = i + 1 < w.size() ? w.at(i + 1).lower : QString();
            const QString next2 = i + 2 < w.size() ? w.at(i + 2).lower : QString();
            if (sinhalaWord(word.text)) {
                const QString previous = i > 0 ? w.at(i - 1).text : QString();
                if (const QString m = sinhalaMotion(word.text, previous); !m.isEmpty()) {
                    mark(word);
                    if (v.motions.isEmpty() || v.motions.last() != m)
                        v.motions << m;
                }
                if (const QString f = stemValue(sinhalaFeelingStems(), word.text); !f.isEmpty()) {
                    mark(word);
                    if (v.feeling.isEmpty())
                        v.feeling = f;
                }
                if (!stemValue(sinhalaSayStems(), word.text).isEmpty()) {
                    mark(word);
                    v.say = true;
                }
                continue;
            }
            // Phrases first.
            if ((word.lower == QLatin1String("get") || word.lower == QLatin1String("gets") ||
                 word.lower == QLatin1String("got")) &&
                next == QLatin1String("up")) {
                mark(word);
                v.motions << QStringLiteral("stand");
                ++i;
                continue;
            }
            if (motionWords().value(word.lower) == QLatin1String("fall") && next == QLatin1String("asleep")) {
                mark(word);
                if (v.feeling.isEmpty())
                    v.feeling = QStringLiteral("sleeping");
                ++i;
                continue;
            }
            if (motionWords().value(word.lower) == QLatin1String("walk") && next == QLatin1String("to") &&
                (next2 == QLatin1String("sleep") || next2 == QLatin1String("bed"))) {
                mark(word);
                if (v.feeling.isEmpty())
                    v.feeling = QStringLiteral("sleeping");
                i += 2;
                continue;
            }
            // "shakes his head" (no) is not shivering.
            if (motionWords().value(word.lower) == QLatin1String("shiver") && word.lower.startsWith(QLatin1String("sh")) &&
                (next == QLatin1String("head") || next2 == QLatin1String("head"))) {
                mark(word);
                v.motions << QStringLiteral("shake");
                i += next == QLatin1String("head") ? 1 : 2;
                continue;
            }
            static const QSet<QString> lieForms = wordSet({"lie", "lies", "lay", "lying", "lays"});
            if (lieForms.contains(word.lower) && next == QLatin1String("down")) {
                mark(word);
                v.motions << QStringLiteral("lie");
                ++i;
                continue;
            }
            static const QSet<QString> lookForms = wordSet({"look", "looks", "looked", "looking"});
            if (lookForms.contains(word.lower) &&
                (next == QLatin1String("around") || next == QLatin1String("round") || next == QLatin1String("about"))) {
                mark(word);
                v.motions << QStringLiteral("look");
                ++i;
                continue;
            }
            if (const auto m = motionWords().constFind(word.lower); m != motionWords().cend()) {
                mark(word);
                if (v.motions.isEmpty() || v.motions.last() != m.value())
                    v.motions << m.value();
            }
            if (const auto f = feelingWords().constFind(word.lower); f != feelingWords().cend()) {
                mark(word);
                if (v.feeling.isEmpty())
                    v.feeling = f.value();
            }
            if (sayWords().contains(word.lower)) {
                mark(word);
                v.say = true;
            }
            if (linkingWords().contains(word.lower) && word.lower != QLatin1String("to") &&
                word.lower != QLatin1String("then") && word.lower != QLatin1String("so")) {
                v.linking = true;
            }
        }
        return v;
    }

    /// First word after the subject that may be an (unknown) verb.
    static QString candidateVerb(const QString& text, const QList<NameHit>& names, qsizetype after,
                                 qsizetype* at = nullptr)
    {
        if (hasSinhala(text)) {
            // The verb comes last in Sinhala.
            const QList<Word> sw = words(text);
            for (auto it = sw.rbegin(); it != sw.rend(); ++it) {
                if (it->pos < after)
                    break;
                if (!std::any_of(names.begin(), names.end(), [&](const NameHit& h) { return it->pos >= h.pos && it->pos < h.end; }))
                    return it->text;
            }
            return {};
        }
        for (const Word& w : words(text)) {
            if (w.pos < after)
                continue;
            if (std::any_of(names.begin(), names.end(), [&](const NameHit& h) { return w.pos >= h.pos && w.pos < h.end; }))
                continue;
            if (linkingWords().contains(w.lower) || skipWords().contains(w.lower) || isAdverb(w.lower))
                continue;
            if (at)
                *at = w.pos;
            return w.text;
        }
        return {};
    }

    void dialogue(const QString& name, QString mood, QString speech)
    {
        if (isNarratorName(name)) {
            narration(speech);
            return;
        }
        static const QRegularExpression lead(QStringLiteral("^\\(([^)]*)\\)\\s*"));
        if (const auto m = lead.match(speech); m.hasMatch()) {
            mood += QLatin1Char(' ') + m.captured(1);
            speech = speech.mid(m.capturedLength());
        }
        static const QRegularExpression quotes(QStringLiteral("^[\"“](.*)[\"”]$"));
        if (const auto m = quotes.match(speech); m.hasMatch())
            speech = m.captured(1);
        const Verbs v = findVerbs(mood, {});
        bool first = true;
        for (const QString& motion : v.motions) {
            if (motion == QLatin1String("talk"))
                continue;
            StoryBeat a;
            a.character = name;
            a.text = QStringLiteral("(%1)").arg(mood.trimmed());
            a.motion = motion;
            a.expression = first ? v.feeling : QString();
            a.seconds = motionSeconds(motion);
            addBeat(a);
            first = false;
        }
        StoryBeat b;
        b.kind = BeatKind::Dialogue;
        b.character = name;
        b.text = speech.trimmed();
        b.motion = QStringLiteral("talk");
        b.expression = first ? v.feeling : QString();
        b.seconds = speakingSeconds(b.text);
        b.withPrevious = !first;
        addBeat(b);
        current().lastSpeaker = name;
        current().lastSubjects = {name};
    }

    void prose(const QString& paragraph)
    {
        if (m_ignoring)
            return;
        for (const QString& sentence : splitSentences(paragraph)) {
            // "Night falls." changes the light during the scene: it does not
            // choose the scene's background or starting light.
            if (lightChangeForText(sentence).isEmpty())
                current().body += sentence + QLatin1Char(' ');
            this->sentence(sentence);
        }
    }

    void sentence(const QString& text)
    {
        SceneState& s = current();
        const Quote q = splitQuotes(text);
        const QList<NameHit> names = findNames(q.outside, m_patterns);
        const Verbs v = findVerbs(q.outside, names);

        QStringList subjects;
        qsizetype subjectEnd = 0;
        const bool sinhala = hasSinhala(q.outside);
        for (const NameHit& h : names) {
            // Sinhala puts the verb last: a name with "to"/"with" after it
            // is not the one doing it ("මියා ලියෝ ළඟට දුවනවා").
            if (sinhala && sinhalaObject(q.outside, h.end))
                continue;
            if (v.firstVerbPos < 0 || h.pos < v.firstVerbPos) {
                if (!subjects.contains(h.name))
                    subjects << h.name;
                subjectEnd = std::max(subjectEnd, h.end);
            }
        }
        if (subjects.isEmpty() && sinhala && !s.lastSubjects.isEmpty()) {
            // "ඔහු", "ඇය", "එයා" = he / she; "ඔවුන්", "එයාලා" = they.
            const QList<Word> sw = words(q.outside);
            if (!sw.isEmpty() && sinhalaPronouns(false).contains(sw.first().text))
                subjects = {s.lastSubjects.first()};
            else if (!sw.isEmpty() && sinhalaPronouns(true).contains(sw.first().text))
                subjects = s.lastSubjects;
        }
        if (subjects.isEmpty()) {
            static const QRegularExpression pronoun(QStringLiteral("\\b(he|she|they)\\b"),
                                                    QRegularExpression::CaseInsensitiveOption);
            const auto p = pronoun.match(q.outside);
            if (p.hasMatch() && (v.firstVerbPos < 0 || p.capturedStart() < v.firstVerbPos) &&
                !s.lastSubjects.isEmpty()) {
                subjects = p.captured(1).compare(QLatin1String("they"), Qt::CaseInsensitive) == 0
                               ? s.lastSubjects
                               : QStringList{s.lastSubjects.first()};
                subjectEnd = p.capturedEnd();
            } else {
                for (const NameHit& h : names) {
                    if (!subjects.contains(h.name))
                        subjects << h.name;
                }
                if (!names.isEmpty())
                    subjectEnd = names.first().end;
            }
        }
        // A verb the reader does not know: the ones doing it are the names
        // before it ("The kid gives money to the shop owner": the kid), and
        // it is the word right after them (TD-043).
        if (v.firstVerbPos < 0 && !sinhala && subjects.size() > 1 && q.speech.isEmpty()) {
            // "Mia and Leo …": names joined by "and" do it together.
            qsizetype groupEnd = names.first().end;
            for (int i = 1; i < names.size(); ++i) {
                const QString between = q.outside.mid(groupEnd, names.at(i).pos - groupEnd).trimmed().toLower();
                if (between != QLatin1String("and") && between != QLatin1String("and the") && between != QLatin1String(","))
                    break;
                groupEnd = names.at(i).end;
            }
            qsizetype verbAt = -1;
            if (!candidateVerb(q.outside, names, groupEnd, &verbAt).isEmpty()) {
                QStringList before;
                for (const NameHit& h : names) {
                    if (h.pos < verbAt && !before.contains(h.name))
                        before << h.name;
                }
                if (!before.isEmpty()) {
                    subjects = before;
                    subjectEnd = groupEnd;
                }
            }
        }
        for (const NameHit& h : names)
            mention(h.name);

        // The light changes (TD-035): told by the narrator, or done by a
        // character ("Mia turns off the light.") without a motion.
        if (const QString change = lightChangeForText(q.outside); !change.isEmpty() && q.speech.isEmpty()) {
            const bool quick = change == QLatin1String("light-off") || change == QLatin1String("light-on");
            StoryBeat b;
            b.text = text;
            b.light = change;
            if (subjects.isEmpty()) {
                b.kind = BeatKind::Narration;
                b.seconds = std::max(speakingSeconds(text), quick ? 1.5 : 3.0);
            } else {
                b.character = subjects.first();
                b.expression = v.feeling;
                b.seconds = 1.0;
                s.lastSubjects = {subjects.first()};
            }
            addBeat(b);
            return;
        }

        if (!q.speech.isEmpty()) {
            QString speaker = subjects.isEmpty() ? QString() : subjects.first();
            if (speaker.isEmpty()) {
                if (s.scene.characters.size() == 2 && !s.lastSpeaker.isEmpty())
                    speaker = sameName(s.scene.characters.at(0), s.lastSpeaker) ? s.scene.characters.at(1)
                                                                                 : s.scene.characters.at(0);
                else if (!s.lastSubjects.isEmpty())
                    speaker = s.lastSubjects.first();
            }
            if (speaker.isEmpty()) {
                narration(q.speech);
                return;
            }
            bool first = true;
            for (const QString& motion : v.motions) {
                if (motion == QLatin1String("talk"))
                    continue;
                StoryBeat a;
                a.character = speaker;
                a.text = text;
                a.motion = motion;
                a.expression = first ? v.feeling : QString();
                a.seconds = motionSeconds(motion);
                a.withPrevious = !first;
                addBeat(a);
                first = false;
            }
            StoryBeat b;
            b.kind = BeatKind::Dialogue;
            b.character = speaker;
            b.text = q.speech;
            b.motion = QStringLiteral("talk");
            b.expression = first ? v.feeling : QString();
            b.seconds = speakingSeconds(q.speech);
            b.withPrevious = !first;
            addBeat(b);
            s.lastSpeaker = speaker;
            s.lastSubjects = {speaker};
            return;
        }

        if (subjects.isEmpty()) {
            narration(text);
            return;
        }

        if (v.motions.isEmpty() && v.feeling.isEmpty()) {
            if (v.say) {
                for (int i = 0; i < subjects.size(); ++i) {
                    StoryBeat b;
                    b.kind = BeatKind::Dialogue;
                    b.character = subjects.at(i);
                    b.text = text;
                    b.motion = QStringLiteral("talk");
                    b.seconds = speakingSeconds(text);
                    b.withPrevious = i > 0;
                    addBeat(b);
                }
                s.lastSpeaker = subjects.first();
            } else {
                const QString verb = v.linking ? QString() : candidateVerb(q.outside, names, subjectEnd);
                for (int i = 0; i < subjects.size(); ++i) {
                    StoryBeat b;
                    b.character = subjects.at(i);
                    b.text = text;
                    b.seconds = 1.0;
                    b.withPrevious = i > 0;
                    b.note = verb.isEmpty()
                                 ? QObject::tr("Nothing to animate here; %1 stays still.").arg(subjects.at(i))
                                 : QObject::tr("No motion for “%1”; %2 stays still.").arg(verb, subjects.at(i));
                    addBeat(b);
                }
            }
            s.lastSubjects = subjects;
            return;
        }

        // Each motion in order ("sits down and cries"); everyone named does
        // it together ("Mia and Leo dance").
        const QStringList motions = v.motions.isEmpty() ? QStringList{QString()} : v.motions;
        for (int m = 0; m < motions.size(); ++m) {
            for (int i = 0; i < subjects.size(); ++i) {
                StoryBeat b;
                b.character = subjects.at(i);
                b.text = text;
                b.motion = motions.at(m);
                b.expression = m == 0 ? v.feeling : QString();
                b.seconds = b.motion.isEmpty() ? 1.0 : motionSeconds(b.motion);
                b.withPrevious = i > 0;
                addBeat(b);
            }
        }
        s.lastSubjects = subjects;
    }

    QStringList m_cast;
    QList<NamePattern> m_patterns;
    QList<SceneState> m_scenes;
    bool m_implicitFirst = false;
    bool m_ignoring = false;
    bool m_sceneLimitHit = false;
    bool m_beatLimitHit = false;
};

} // namespace

double speakingSeconds(const QString& line)
{
    const double secs = 0.6 + 0.38 * double(words(line).size());
    return std::round(std::clamp(secs, 1.2, 15.0) * 10.0) / 10.0;
}

double motionSeconds(const QString& presetId)
{
    for (const scene::AnimationPreset& p : scene::animationPresets()) {
        if (p.id == presetId)
            return p.defaultSeconds;
    }
    return 2.0;
}

QString settingForText(const QString& text)
{
    static const QSet<QString> room = wordSet(
        {"room", "house", "home", "kitchen", "bedroom", "bathroom", "inside", "indoors", "classroom", "school",
         "office", "apartment", "hall", "hallway", "shop", "store", "cafe", "café", "restaurant", "int"});
    static const QSet<QString> night = wordSet(
        {"night", "midnight", "moon", "moonlight", "moonlit", "stars", "starry", "dark", "evening", "nighttime"});
    static const QSet<QString> beach = wordSet(
        {"beach", "sea", "ocean", "sand", "sandy", "shore", "seaside", "coast", "island"});
    static const QSet<QString> park = wordSet(
        {"park", "garden", "forest", "woods", "field", "meadow", "outside", "outdoors", "playground", "jungle", "tree",
         "trees", "village", "farm", "hill", "hills", "street", "road", "path", "yard", "lake", "river", "grass"});
    static const QList<Stem> sinhala = makeStems({
        {"room", {"කාමර", "ගෙදර", "නිවස", "නිවෙස", "කුස්සි", "මුළුතැන්ගෙ", "පන්ති", "පාසල", "ඉස්කෝල", "කඩේ", "කඩය",
                  "සාප්පු", "ශාලා", "ඇතුළ"}},
        {"night", {"රෑ", "රාත්‍රි", "සඳ", "තරු", "අඳුර"}},
        {"beach", {"වෙරළ", "මුහුද", "මුහුදු", "වැල්ල", "දූපත"}},
        {"park", {"පාර්ක", "උද්‍යාන", "වත්ත", "කැලේ", "කැලය", "වනය", "වනයේ", "වනාන්තර", "කෙත", "පිට්ටනි", "ගම",
                  "ගොවිපල", "කන්ද", "කඳු", "පාර", "මාවත", "ගඟ", "වැව", "තණකොළ", "එළිමහන"}},
    });
    bool hasRoom = false, hasNight = false, hasBeach = false, hasPark = false;
    for (const Word& w : words(text)) {
        if (sinhalaWord(w.text)) {
            const QString place = stemValue(sinhala, w.text);
            hasRoom = hasRoom || place == QLatin1String("room");
            hasNight = hasNight || place == QLatin1String("night");
            hasBeach = hasBeach || place == QLatin1String("beach");
            hasPark = hasPark || place == QLatin1String("park");
            continue;
        }
        hasRoom = hasRoom || room.contains(w.lower);
        hasNight = hasNight || night.contains(w.lower);
        hasBeach = hasBeach || beach.contains(w.lower);
        hasPark = hasPark || park.contains(w.lower);
    }
    if (hasRoom)
        return QStringLiteral("room");
    if (hasNight)
        return QStringLiteral("night");
    if (hasBeach)
        return QStringLiteral("beach");
    if (hasPark)
        return QStringLiteral("park");
    return {};
}

QString placeForText(const QString& text)
{
    // English words that name a place keep their own word (plurals become
    // singular); a few are named more clearly for a drawing.
    static const QHash<QString, QString> english = [] {
        QHash<QString, QString> h;
        for (const char* w : {"office", "kitchen", "bedroom", "bathroom", "classroom", "school", "hospital", "shop",
                              "store", "cafe", "restaurant", "market", "library", "garden", "forest", "park", "beach",
                              "street", "road", "village", "farm", "city", "town", "station", "airport", "river",
                              "lake", "mountain", "desert", "playground", "jungle", "field", "temple", "church",
                              "factory", "bakery", "bank", "zoo", "hall", "apartment", "house", "home", "room",
                              "yard", "bridge", "harbour", "harbor", "island", "sea", "ocean", "meadow", "hill",
                              "supermarket", "taxi", "bus", "train", "car", "boat", "ship", "plane", "rooftop",
                              "balcony", "stage", "studio", "gym", "pool", "castle", "palace", "cave", "space"})
            h.insert(QString::fromLatin1(w), QString::fromLatin1(w));
        h.insert(QStringLiteral("café"), QStringLiteral("cafe"));
        h.insert(QStringLiteral("woods"), QStringLiteral("forest"));
        h.insert(QStringLiteral("seaside"), QStringLiteral("beach"));
        h.insert(QStringLiteral("shore"), QStringLiteral("beach"));
        h.insert(QStringLiteral("living"), QStringLiteral("living room"));
        h.insert(QStringLiteral("lounge"), QStringLiteral("living room"));
        h.insert(QStringLiteral("hallway"), QStringLiteral("hall"));
        h.insert(QStringLiteral("mall"), QStringLiteral("shopping mall"));
        h.insert(QStringLiteral("hills"), QStringLiteral("hill"));
        h.insert(QStringLiteral("mountains"), QStringLiteral("mountain"));
        h.insert(QStringLiteral("streets"), QStringLiteral("street"));
        h.insert(QStringLiteral("roads"), QStringLiteral("road"));
        h.insert(QStringLiteral("shops"), QStringLiteral("shop"));
        h.insert(QStringLiteral("fields"), QStringLiteral("field"));
        return h;
    }();
    static const QList<Stem> sinhala = makeStems({
        {"office", {"කාර්යාල", "ඔෆිස්", "ඔෆීස්"}},
        {"kitchen", {"කුස්සි", "මුළුතැන්ගෙ"}},
        {"room", {"කාමර"}},
        {"house", {"ගෙදර", "නිවස", "නිවෙස"}},
        {"classroom", {"පන්ති"}},
        {"school", {"පාසල", "ඉස්කෝල"}},
        {"hospital", {"රෝහල", "ඉස්පිරිතාල"}},
        {"shop", {"කඩේ", "කඩය", "සාප්පු"}},
        {"market", {"පොළ", "වෙළඳපොළ"}},
        {"temple", {"පන්සල", "විහාර"}},
        {"park", {"පාර්ක", "උද්‍යාන"}},
        {"garden", {"වත්ත", "මිදුල"}},
        {"forest", {"කැලේ", "කැලය", "වනය", "වනයේ", "වනාන්තර"}},
        {"field", {"කෙත", "කුඹුර", "පිට්ටනි"}},
        {"village", {"ගම"}},
        {"farm", {"ගොවිපල"}},
        {"mountain", {"කන්ද", "කඳු"}},
        {"street", {"පාර", "මාවත", "වීදි"}},
        {"river", {"ගඟ"}},
        {"lake", {"වැව"}},
        {"beach", {"වෙරළ", "වැල්ල"}},
        {"sea", {"මුහුද", "මුහුදු"}},
        {"island", {"දූපත"}},
        {"city", {"නගර"}},
        {"bus", {"බස්"}},
        {"train", {"කෝච්චි", "දුම්රිය"}},
        {"taxi", {"ටැක්සි"}},
    });
    for (const Word& w : words(text)) {
        if (sinhalaWord(w.text)) {
            if (const QString place = stemValue(sinhala, w.text); !place.isEmpty())
                return place;
            continue;
        }
        if (const auto it = english.constFind(w.lower); it != english.constEnd())
            return *it;
    }
    return {};
}

QString lightForText(const QString& text)
{
    static const QSet<QString> morning = wordSet({"morning", "dawn", "sunrise", "daybreak", "breakfast"});
    static const QSet<QString> day = wordSet({"noon", "midday", "afternoon", "daytime", "sunny", "lunchtime"});
    static const QSet<QString> evening = wordSet({"evening", "sunset", "dusk", "twilight", "sundown"});
    static const QSet<QString> night = wordSet({"night", "midnight", "nighttime", "tonight", "moonlight", "moonlit"});
    static const QList<Stem> sinhala = makeStems({
        {"morning", {"උදේ", "උදෑසන", "පාන්දර", "අලුයම"}},
        {"day", {"දවල්", "මධ්‍යහ්න"}},
        {"evening", {"හවස", "සවස", "සන්ධ්‍යා"}},
        {"night", {"රෑ", "රාත්‍රි"}},
    });
    // The first time word wins: "In the morning … until night" is a morning.
    for (const Word& w : words(text)) {
        if (sinhalaWord(w.text)) {
            if (const QString t = stemValue(sinhala, w.text); !t.isEmpty())
                return t;
            continue;
        }
        if (morning.contains(w.lower))
            return QStringLiteral("morning");
        if (day.contains(w.lower))
            return QStringLiteral("day");
        if (evening.contains(w.lower))
            return QStringLiteral("evening");
        if (night.contains(w.lower))
            return QStringLiteral("night");
    }
    return {};
}

QString weatherForText(const QString& text)
{
    static const QHash<QString, QString> english = {
        {QStringLiteral("rain"), QStringLiteral("rain")},       {QStringLiteral("rains"), QStringLiteral("rain")},
        {QStringLiteral("raining"), QStringLiteral("rain")},    {QStringLiteral("rained"), QStringLiteral("rain")},
        {QStringLiteral("rainy"), QStringLiteral("rain")},      {QStringLiteral("drizzle"), QStringLiteral("rain")},
        {QStringLiteral("storm"), QStringLiteral("rain")},      {QStringLiteral("stormy"), QStringLiteral("rain")},
        {QStringLiteral("monsoon"), QStringLiteral("rain")},    {QStringLiteral("downpour"), QStringLiteral("rain")},
        {QStringLiteral("snow"), QStringLiteral("snow")},       {QStringLiteral("snows"), QStringLiteral("snow")},
        {QStringLiteral("snowing"), QStringLiteral("snow")},    {QStringLiteral("snowy"), QStringLiteral("snow")},
        {QStringLiteral("snowfall"), QStringLiteral("snow")},   {QStringLiteral("blizzard"), QStringLiteral("snow")},
        {QStringLiteral("leaves"), QStringLiteral("leaves")},   {QStringLiteral("autumn"), QStringLiteral("leaves")},
        {QStringLiteral("fog"), QStringLiteral("fog")},         {QStringLiteral("foggy"), QStringLiteral("fog")},
        {QStringLiteral("mist"), QStringLiteral("fog")},        {QStringLiteral("misty"), QStringLiteral("fog")},
        {QStringLiteral("haze"), QStringLiteral("fog")},        {QStringLiteral("smoke"), QStringLiteral("smoke")},
        {QStringLiteral("smoky"), QStringLiteral("smoke")},     {QStringLiteral("smoking"), QStringLiteral("smoke")},
        {QStringLiteral("magic"), QStringLiteral("sparkles")},
        {QStringLiteral("magical"), QStringLiteral("sparkles")}, {QStringLiteral("sparkle"), QStringLiteral("sparkles")},
        {QStringLiteral("sparkles"), QStringLiteral("sparkles")}, {QStringLiteral("sparkling"), QStringLiteral("sparkles")},
        {QStringLiteral("glitter"), QStringLiteral("sparkles")}, {QStringLiteral("dust"), QStringLiteral("dust")},
        {QStringLiteral("dusty"), QStringLiteral("dust")},      {QStringLiteral("sandstorm"), QStringLiteral("dust")},
    };
    static const QList<Stem> sinhala = makeStems({
        {"rain", {"වැස්ස", "වැස්සක්", "වහින", "වැහි", "වැස්සේ"}},
        {"snow", {"හිම"}},
        {"fog", {"මීදුම"}},
        {"smoke", {"දුම"}},
        {"dust", {"දූවිලි"}},
        {"sparkles", {"මැජික්", "ඉන්ද්‍රජාල"}},
    });
    for (const Word& w : words(text)) {
        if (sinhalaWord(w.text)) {
            if (const QString t = stemValue(sinhala, w.text); !t.isEmpty())
                return t;
            continue;
        }
        if (const auto it = english.constFind(w.lower); it != english.constEnd()) {
            // "leaves" alone is usually someone leaving: only falling leaves count.
            if (*it == QLatin1String("leaves") && w.lower == QLatin1String("leaves") &&
                !text.contains(QLatin1String("falling leaves"), Qt::CaseInsensitive) &&
                !text.contains(QLatin1String("leaves fall"), Qt::CaseInsensitive))
                continue;
            return *it;
        }
    }
    return {};
}

QString lightChangeForText(const QString& text)
{
    using RE = QRegularExpression;
    static const auto i = RE::CaseInsensitiveOption;
    static const QString light = QStringLiteral("(?:the\\s+|her\\s+|his\\s+|their\\s+|a\\s+)?(?:lights?|lamps?|torch)");
    static const QList<std::pair<RE, QString>> rules = {
        // Switches first: "turns off the light", "turns the lights off".
        {RE(QStringLiteral("\\b(?:turn|turns|turned|turning|switch|switches|switched|switching)\\s+off\\s+") + light +
                QStringLiteral("\\b|\\b(?:turn|turns|turned|switch|switches|switched)\\s+") + light +
                QStringLiteral("\\s+off\\b|\\blights?\\s+(?:go|goes|went|are|is)\\s+(?:out|off)\\b|"
                               "\\bblows?\\s+out\\s+the\\s+candles?\\b|\\bblew\\s+out\\s+the\\s+candles?\\b|"
                               "\\bpower\\s+(?:goes|went)\\s+out\\b"),
            i),
         QStringLiteral("light-off")},
        {RE(QStringLiteral("\\b(?:turn|turns|turned|turning|switch|switches|switched|switching)\\s+on\\s+") + light +
                QStringLiteral("\\b|\\b(?:turn|turns|turned|switch|switches|switched)\\s+") + light +
                QStringLiteral("\\s+on\\b|\\blights?\\s+(?:come|comes|came)\\s+(?:on|back)\\b|"
                               "\\blights?\\s+(?:the\\s+)?(?:lamp|candle)s?\\b|\\blit\\s+(?:the\\s+)?(?:lamp|candle)s?\\b"),
            i),
         QStringLiteral("light-on")},
        {RE(QStringLiteral("\\bsun\\s+(?:sets|set|is\\s+setting|goes\\s+down|went\\s+down|sinks|sank)\\b|"
                           "\\b(?:evening|dusk|twilight)\\s+(?:comes|came|falls|fell|arrives|arrived)\\b"),
            i),
         QStringLiteral("light-sunset")},
        {RE(QStringLiteral("\\bnight\\s+(?:falls|fell|comes|came|arrives|arrived)\\b|"
                           "\\b(?:it|the\\s+sky)\\s+(?:gets|got|grows|grew|is\\s+getting|turns|turned)\\s+dark\\b|"
                           "\\bdarkness\\s+(?:falls|fell|comes|came)\\b"),
            i),
         QStringLiteral("light-night")},
        {RE(QStringLiteral("\\bsun\\s+(?:rises|rose|is\\s+rising|comes\\s+up|came\\s+up)\\b|"
                           "\\b(?:dawn|day)\\s+(?:breaks|broke)\\b|\\bmorning\\s+(?:comes|came|arrives|arrived)\\b|"
                           "\\bit\\s+(?:gets|got|grows|grew)\\s+light\\b"),
            i),
         QStringLiteral("light-sunrise")},
        {RE(QStringLiteral("\\bsun\\s+(?:comes|came)\\s+out\\b|\\bclouds\\s+(?:clear|cleared|part|parted)\\b"), i),
         QStringLiteral("light-day")},
    };
    for (const auto& [re, change] : rules) {
        if (re.match(text).hasMatch())
            return change;
    }
    if (!hasSinhala(text))
        return {};
    static const QList<std::pair<RE, QString>> sinhala = {
        {RE(QString::fromUtf8("(?:ලයිට්|ලයිට|ලාම්පු|පහන|විදුලි)[^.!?]*(?:නිව|ඕෆ්|ගියා|නැති වුණා)")), QStringLiteral("light-off")},
        {RE(QString::fromUtf8("(?:ලයිට්|ලයිට|ලාම්පු|පහන)[^.!?]*(?:දැම්ම|දානවා|දමනවා|දැල්ව|පත්තු|ඔන්)")), QStringLiteral("light-on")},
        {RE(QString::fromUtf8("(?:ඉර|හිරු|සූර්යයා)[^.!?]*(?:බැස|බහින|බැහැ)|(?:හවස්|සවස්)\\s*(?:වුණා|වෙනවා|විය|වෙයි)")),
         QStringLiteral("light-sunset")},
        {RE(QString::fromUtf8("(?:රෑ|අඳුරු|කළුවර|අඳුර)\\s*(?:වුණා|වෙනවා|විය|වෙයි|වැටුණා|වැටෙනවා)")), QStringLiteral("light-night")},
        {RE(QString::fromUtf8("(?:ඉර|හිරු)[^.!?]*(?:පායන|පෑව|පායා|උදා)|එළි\\s*(?:වුණා|වෙනවා|විය)|උදේ\\s*(?:වුණා|විය)")),
         QStringLiteral("light-sunrise")},
    };
    for (const auto& [re, change] : sinhala) {
        if (re.match(text).hasMatch())
            return change;
    }
    return {};
}

ParseResult parseStory(const QString& text, const QList<CastMember>& libraryCast)
{
    QString normalized = text;
    normalized.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    normalized.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    if (normalized.trimmed().isEmpty()) {
        ParseResult r;
        r.warnings << QObject::tr("The story is empty. Write or paste a story first.");
        return r;
    }
    Parser parser(collectNames(normalized, libraryCast));
    parser.run(normalized);
    return parser.finish(libraryCast);
}

QString exampleStory()
{
    return QStringLiteral(
        "Title: The Lost Kite\n"
        "Characters: Mia, Leo\n"
        "\n"
        "Scene 1: A windy day in the park\n"
        "Mia runs across the grass. Leo waves at her.\n"
        "Mia: Have you seen my kite?\n"
        "Leo (sad): No. I only found this string.\n"
        "Mia sits on the bench and cries.\n"
        "\n"
        "Scene 2: The beach\n"
        "Leo walks along the sand. Suddenly he jumps.\n"
        "\"I see it!\" shouts Leo.\n"
        "Mia laughs and dances.\n"
        "Narrator: The kite was caught on a beach umbrella all along.\n"
        "\n"
        "Scene 3: Night at home\n"
        "Mia and Leo sit in the room.\n"
        "Mia (happy): Best day ever.\n"
        "Leo yawns and falls asleep.\n");
}

} // namespace cf::story
