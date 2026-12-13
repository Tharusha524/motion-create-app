#include "core/story/Story.h"

#include "core/scene/AnimationPresets.h"
#include "core/scene/Lighting.h"

#include "core/scene/SceneTemplates.h"

#include <QJsonArray>
#include <QObject>
#include <QSet>

#include <cmath>

namespace cf::story {

namespace key {
const QString text = QStringLiteral("text");
const QString board = QStringLiteral("storyboard");
const QString scenes = QStringLiteral("scenes");
const QString cast = QStringLiteral("cast");
const QString title = QStringLiteral("title");
const QString setting = QStringLiteral("setting");
const QString light = QStringLiteral("light");
const QString camera = QStringLiteral("camera");
const QString characters = QStringLiteral("characters");
const QString beats = QStringLiteral("beats");
const QString scene = QStringLiteral("scene");
const QString kind = QStringLiteral("kind");
const QString character = QStringLiteral("character");
const QString motion = QStringLiteral("motion");
const QString expression = QStringLiteral("expression");
const QString lightChange = QStringLiteral("lightChange");
const QString seconds = QStringLiteral("seconds");
const QString withPrevious = QStringLiteral("withPrevious");
const QString note = QStringLiteral("note");
const QString name = QStringLiteral("name");
const QString voice = QStringLiteral("voice");
const QString narratorVoice = QStringLiteral("narratorVoice");
const QString style = QStringLiteral("style");
const QString picture = QStringLiteral("picture");
} // namespace key

QString toString(BeatKind kind)
{
    switch (kind) {
    case BeatKind::Action: return QStringLiteral("action");
    case BeatKind::Dialogue: return QStringLiteral("dialogue");
    case BeatKind::Narration: return QStringLiteral("narration");
    }
    return {};
}

QString displayName(BeatKind kind)
{
    switch (kind) {
    case BeatKind::Action: return QObject::tr("Action");
    case BeatKind::Dialogue: return QObject::tr("Dialogue");
    case BeatKind::Narration: return QObject::tr("Narration");
    }
    return {};
}

std::optional<BeatKind> beatKindFromString(const QString& id)
{
    for (BeatKind k : {BeatKind::Action, BeatKind::Dialogue, BeatKind::Narration}) {
        if (toString(k) == id)
            return k;
    }
    return std::nullopt;
}

double StoryScene::seconds() const
{
    double total = 0;
    double start = 0;
    double end = 0;
    for (int i = 0; i < beats.size(); ++i) {
        const StoryBeat& b = beats.at(i);
        start = (b.withPrevious && i > 0) ? start : end;
        end = std::max(end, start + b.seconds);
        total = std::max(total, end);
    }
    return total;
}

bool sameName(const QString& a, const QString& b) { return a.compare(b, Qt::CaseInsensitive) == 0; }

const CastMember* Storyboard::castMember(const QString& name) const
{
    for (const CastMember& m : cast) {
        if (sameName(m.name, name))
            return &m;
    }
    return nullptr;
}

CastMember* Storyboard::castMember(const QString& name)
{
    for (CastMember& m : cast) {
        if (sameName(m.name, name))
            return &m;
    }
    return nullptr;
}

int Storyboard::beatCount() const
{
    int n = 0;
    for (const StoryScene& s : scenes)
        n += int(s.beats.size());
    return n;
}

QJsonObject StoryDocument::toJson() const
{
    QJsonObject json = unknownFields;
    json[key::text] = text;
    QJsonArray scenes;
    for (const StoryScene& s : board.scenes) {
        QJsonArray beats;
        for (const StoryBeat& b : s.beats) {
            QJsonObject o{{key::kind, toString(b.kind)}, {key::text, b.text}, {key::seconds, b.seconds}};
            if (!b.character.isEmpty())
                o[key::character] = b.character;
            if (!b.motion.isEmpty())
                o[key::motion] = b.motion;
            if (!b.expression.isEmpty())
                o[key::expression] = b.expression;
            if (!b.light.isEmpty())
                o[key::lightChange] = b.light;
            if (b.withPrevious)
                o[key::withPrevious] = true;
            if (!b.note.isEmpty())
                o[key::note] = b.note;
            beats.append(o);
        }
        QJsonObject o{{key::title, s.title},
                      {key::setting, s.setting},
                      {key::characters, QJsonArray::fromStringList(s.characters)},
                      {key::beats, beats}};
        if (!s.sceneId.isEmpty())
            o[key::scene] = s.sceneId;
        if (!s.light.isEmpty())
            o[key::light] = s.light;
        if (!s.weather.isEmpty())
            o[QStringLiteral("weather")] = s.weather;
        if (s.stillCamera)
            o[key::camera] = QStringLiteral("still");
        if (!s.picture.isEmpty())
            o[key::picture] = s.picture;
        if (!s.props.isEmpty()) {
            QJsonArray props;
            for (const StoryProp& p : s.props)
                props.append(QJsonObject{{QStringLiteral("name"), p.name}, {QStringLiteral("asset"), p.assetId}});
            o[QStringLiteral("props")] = props;
        }
        scenes.append(o);
    }
    QJsonArray cast;
    for (const CastMember& m : board.cast) {
        QJsonObject o{{key::name, m.name}};
        if (!m.characterId.isEmpty())
            o[key::character] = m.characterId;
        if (!m.voiceId.isEmpty())
            o[key::voice] = m.voiceId;
        cast.append(o);
    }
    json[key::board] = QJsonObject{{key::scenes, scenes}, {key::cast, cast}};
    if (!narratorVoice.isEmpty())
        json[key::narratorVoice] = narratorVoice;
    if (!style.isEmpty())
        json[key::style] = style.toJson();
    return json;
}

Result<StoryDocument> StoryDocument::fromJson(const QJsonObject& json)
{
    StoryDocument d;
    d.text = json.value(key::text).toString();
    d.narratorVoice = json.value(key::narratorVoice).toString();
    if (json.value(key::style).isObject())
        d.style = style::VideoStyle::fromJson(json.value(key::style).toObject());
    const QJsonObject board = json.value(key::board).toObject();
    for (const QJsonValue& sv : board.value(key::scenes).toArray()) {
        const QJsonObject so = sv.toObject();
        StoryScene s;
        s.title = so.value(key::title).toString();
        s.setting = so.value(key::setting).toString(QStringLiteral("blank"));
        s.light = so.value(key::light).toString();
        s.weather = so.value(QStringLiteral("weather")).toString();
        s.stillCamera = so.value(key::camera).toString() == QLatin1String("still");
        for (const QJsonValue& c : so.value(key::characters).toArray())
            s.characters << c.toString();
        s.characters.removeAll(QString());
        s.sceneId = so.value(key::scene).toString();
        s.picture = so.value(key::picture).toString();
        for (const QJsonValue& v : so.value(QStringLiteral("props")).toArray()) {
            const QJsonObject po = v.toObject();
            s.props << StoryProp{po.value(QStringLiteral("name")).toString(), po.value(QStringLiteral("asset")).toString()};
        }
        for (const QJsonValue& bv : so.value(key::beats).toArray()) {
            const QJsonObject bo = bv.toObject();
            StoryBeat b;
            const auto kind = beatKindFromString(bo.value(key::kind).toString());
            if (!kind)
                return Status::failure(QStringLiteral("The storyboard has a moment of an unknown kind."));
            b.kind = *kind;
            b.character = bo.value(key::character).toString();
            b.text = bo.value(key::text).toString();
            b.motion = bo.value(key::motion).toString();
            b.expression = bo.value(key::expression).toString();
            b.light = bo.value(key::lightChange).toString();
            b.seconds = bo.value(key::seconds).toDouble(2.0);
            b.withPrevious = bo.value(key::withPrevious).toBool();
            b.note = bo.value(key::note).toString();
            s.beats << b;
        }
        d.board.scenes << s;
    }
    for (const QJsonValue& cv : board.value(key::cast).toArray()) {
        const QJsonObject co = cv.toObject();
        d.board.cast << CastMember{co.value(key::name).toString(), co.value(key::character).toString(),
                                   co.value(key::voice).toString()};
    }
    for (auto it = json.begin(); it != json.end(); ++it) {
        if (it.key() != key::text && it.key() != key::board && it.key() != key::narratorVoice &&
            it.key() != key::style)
            d.unknownFields.insert(it.key(), it.value());
    }
    if (auto st = validateStory(d); !st.ok())
        return st;
    return d;
}

QStringList storySettings()
{
    QStringList ids;
    for (const scene::SceneTemplate& t : scene::sceneTemplates())
        ids << t.id;
    return ids;
}

QStringList storyLights()
{
    QStringList ids;
    for (const scene::LightingPreset& p : scene::lightingPresets()) {
        if (p.id != QLatin1String("none"))
            ids << p.id;
    }
    return ids;
}

QStringList storyLightChanges()
{
    QStringList out;
    for (const scene::AnimationPreset& p : scene::lightChanges())
        out << p.id;
    return out;
}

Status validateStory(const StoryDocument& story)
{
    if (story.text.size() > kMaxStoryTextLength)
        return Status::failure(QStringLiteral("The story is longer than %1 characters.").arg(kMaxStoryTextLength));
    const Storyboard& b = story.board;
    if (b.scenes.size() > kMaxStoryScenes)
        return Status::failure(QStringLiteral("A storyboard can have at most %1 scenes.").arg(kMaxStoryScenes));
    if (b.cast.size() > kMaxCastMembers)
        return Status::failure(QStringLiteral("A story can have at most %1 characters.").arg(kMaxCastMembers));
    QSet<QString> names;
    if (story.narratorVoice.size() > 1000)
        return Status::failure(QStringLiteral("The narrator has an invalid voice."));
    for (const CastMember& m : b.cast) {
        const QString n = m.name.trimmed().toLower();
        if (n.isEmpty() || m.name.size() > kMaxNameLength)
            return Status::failure(QStringLiteral("A story character has an empty or too long name."));
        if (m.voiceId.size() > 1000)
            return Status::failure(QStringLiteral("The story character \"%1\" has an invalid voice.").arg(m.name));
        if (names.contains(n))
            return Status::failure(QStringLiteral("The story character \"%1\" is listed twice.").arg(m.name));
        names.insert(n);
    }
    const QStringList settings = storySettings();
    QSet<QString> sceneIds;
    for (const StoryScene& s : b.scenes) {
        if (s.title.size() > 100)
            return Status::failure(QStringLiteral("A storyboard scene title is longer than 100 characters."));
        if (!settings.contains(s.setting))
            return Status::failure(QStringLiteral("Storyboard scene \"%1\" has an unknown background.").arg(s.title));
        if (!s.light.isEmpty() && !storyLights().contains(s.light))
            return Status::failure(QStringLiteral("Storyboard scene \"%1\" has an unknown light.").arg(s.title));
        if (s.beats.size() > kMaxBeatsPerScene)
            return Status::failure(
                QStringLiteral("Storyboard scene \"%1\" has more than %2 moments.").arg(s.title).arg(kMaxBeatsPerScene));
        if (s.picture.size() > 64)
            return Status::failure(QStringLiteral("Storyboard scene \"%1\" has an invalid picture.").arg(s.title));
        if (s.props.size() > 100)
            return Status::failure(QStringLiteral("Storyboard scene \"%1\" has too many things.").arg(s.title));
        for (const StoryProp& p : s.props) {
            if (p.name.trimmed().isEmpty() || p.name.size() > kMaxNameLength || p.assetId.isEmpty() ||
                p.assetId.size() > 64)
                return Status::failure(QStringLiteral("Storyboard scene \"%1\" has an invalid thing.").arg(s.title));
        }
        if (!s.sceneId.isEmpty()) {
            if (sceneIds.contains(s.sceneId))
                return Status::failure(QStringLiteral("Two storyboard scenes point to the same scene."));
            sceneIds.insert(s.sceneId);
        }
        for (const StoryBeat& beat : s.beats) {
            if (!std::isfinite(beat.seconds) || beat.seconds < kMinBeatSeconds || beat.seconds > kMaxBeatSeconds)
                return Status::failure(
                    QStringLiteral("A moment in \"%1\" has a length outside %2–%3 s.")
                        .arg(s.title)
                        .arg(kMinBeatSeconds)
                        .arg(kMaxBeatSeconds));
            if (beat.text.size() > kMaxBeatTextLength)
                return Status::failure(QStringLiteral("A moment in \"%1\" has too much text.").arg(s.title));
            if (!beat.light.isEmpty() && !storyLightChanges().contains(beat.light))
                return Status::failure(QStringLiteral("A moment in \"%1\" has an unknown light change.").arg(s.title));
            if (beat.kind != BeatKind::Narration && beat.character.trimmed().isEmpty())
                return Status::failure(QStringLiteral("A moment in \"%1\" has no character.").arg(s.title));
        }
    }
    return Status::success();
}

} // namespace cf::story
