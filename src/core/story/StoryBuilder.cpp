#include "core/story/StoryBuilder.h"

#include "core/character/CharacterLibrary.h"
#include "core/project/Project.h"
#include "core/scene/AnimationPresets.h"
#include "core/scene/SceneAnimation.h"
#include "core/scene/SceneLibrary.h"
#include "core/scene/SceneTemplates.h"

#include <QHash>
#include <QObject>
#include <QRandomGenerator>
#include <QSet>
#include <QUndoStack>
#include <QUuid>

#include <cmath>

namespace cf::story {

namespace {

QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }

quint32 stableHash(const QString& text)
{
    quint32 h = 2166136261u; // FNV-1a
    for (QChar c : text.toLower()) {
        h ^= c.unicode();
        h *= 16777619u;
    }
    return h;
}

QString uniqueName(const QString& base, QSet<QString>& taken)
{
    const QString trimmed = base.trimmed().left(scene::kMaxSceneNameLength - 5);
    QString name = trimmed.isEmpty() ? QObject::tr("Story scene") : trimmed;
    if (taken.contains(name.toLower())) {
        for (int i = 2; i < 100000; ++i) {
            const QString candidate = QStringLiteral("%1 %2").arg(name).arg(i);
            if (!taken.contains(candidate.toLower())) {
                name = candidate;
                break;
            }
        }
    }
    taken.insert(name.toLower());
    return name;
}

bool hasExpression(const character::Character& c, const QString& id)
{
    for (const character::Expression& e : c.allExpressions()) {
        if (e.id == id)
            return true;
    }
    return false;
}

void keyExpression(scene::Scene& s, const QString& objectId, int frame, const QString& expression)
{
    anim::Track& track = s.animation.ensureTrack(objectId, anim::Property::Expression);
    if (frame > 0 && (track.keys.isEmpty() || track.keys.first().frame > 0)) {
        anim::Keyframe hold;
        hold.frame = 0;
        hold.interpolation = anim::Interpolation::Step;
        hold.text = track.keys.isEmpty() ? s.object(objectId)->expressionId : track.keys.first().text;
        track.setKey(hold);
    }
    anim::Keyframe k;
    k.frame = frame;
    k.text = expression;
    k.interpolation = anim::Interpolation::Step;
    track.setKey(k);
}

/// Walks and runs travel far; shortens the travel of one moment so the
/// character stays inside the camera frame (the motion itself is kept).
void keepInFrame(scene::Scene& s, const QString& objectId, int start, int frames, const QRectF& cam)
{
    anim::Track* track = s.animation.track(objectId, anim::Property::PositionX);
    if (!track)
        return;
    const int end = start + frames;
    const double x0 = track->valueAt(start);
    const double x1 = track->valueAt(end);
    const double margin = cam.width() * 0.08;
    const double limit = x1 > x0 ? cam.right() - margin : cam.left() + margin;
    const double travel = x1 - x0;
    if (travel == 0 || (x1 > x0 ? x1 <= limit : x1 >= limit))
        return;
    const double factor = std::clamp((limit - x0) / travel, 0.0, 1.0);
    for (anim::Keyframe& k : track->keys) {
        if (k.frame > start && k.frame <= end)
            k.value = x0 + (k.value - x0) * factor;
    }
    // Keys after this moment were placed relative to the old end point.
    const double shift = (x0 + travel * factor) - x1;
    for (anim::Keyframe& k : track->keys) {
        if (k.frame > end)
            k.value += shift;
    }
}

audio::AudioTrack& soundTrack(scene::Scene& s, const QString& name)
{
    for (audio::AudioTrack& t : s.audio.tracks) {
        if (t.name == name)
            return t;
    }
    s.audio.tracks << audio::makeTrack(name);
    return s.audio.tracks.last();
}

/// Characters of a storyboard scene in order: the listed ones, then any
/// that only appear in its moments.
QStringList sceneCharacters(const StoryScene& scene)
{
    QStringList names = scene.characters;
    for (const StoryBeat& b : scene.beats) {
        if (b.character.isEmpty())
            continue;
        if (!std::any_of(names.begin(), names.end(), [&](const QString& n) { return sameName(n, b.character); }))
            names << b.character;
    }
    return names;
}

/// Characters blink now and then, and during a line the others look at
/// the speaker while the speaker looks at the nearest one (TD-028).
void addFaceLife(scene::Scene& s, const StoryScene& story, const QList<std::pair<int, int>>& timing,
                 const QHash<QString, QString>& objectIds,
                 const QHash<QString, const character::Character*>& cast, double fps)
{
    auto hasFace = [&](const QString& objectId) {
        const scene::SceneObject* o = s.object(objectId);
        if (!o || o->kind != scene::SceneObjectKind::Character)
            return false;
        const character::Character* c = cast.value(o->name.toLower());
        return c && c->kind == character::CharacterKind::Parts;
    };
    auto xAt = [&s](const QString& objectId, int frame) {
        if (const anim::Track* t = s.animation.track(objectId, anim::Property::PositionX))
            return t->valueAt(frame);
        const scene::SceneObject* o = s.object(objectId);
        return o ? scene::propertyValue(*o, anim::Property::PositionX) : 0.0;
    };
    QStringList faces;
    for (const QString& id : objectIds) {
        if (hasFace(id))
            faces << id;
    }
    faces.sort(); // QHash order is random; keep builds repeatable
    if (faces.isEmpty())
        return;

    constexpr double kGlance = 0.6;
    for (int i = 0; i < story.beats.size(); ++i) {
        const StoryBeat& b = story.beats.at(i);
        const QString speaker = objectIds.value(b.character.toLower());
        if (b.kind != BeatKind::Dialogue || speaker.isEmpty() || faces.size() < 2)
            continue;
        const int start = timing.at(i).first;
        const double speakerX = xAt(speaker, start);
        auto lookToward = [&](const QString& who, double targetX) {
            const scene::SceneObject* o = s.object(who);
            const double d = targetX >= xAt(who, start) ? 1.0 : -1.0; // screen direction
            s = scene::keyLook(s, who, start, (o->flipped ? -d : d) * kGlance, 0.0);
        };
        QString nearest;
        double nearestGap = 0;
        for (const QString& id : faces) {
            if (id == speaker)
                continue;
            const double gap = std::abs(xAt(id, start) - speakerX);
            if (nearest.isEmpty() || gap < nearestGap) {
                nearest = id;
                nearestGap = gap;
            }
            lookToward(id, speakerX);
        }
        if (hasFace(speaker) && !nearest.isEmpty())
            lookToward(speaker, xAt(nearest, start));
    }

    const int last = s.animation.durationFrames - 1;
    for (const QString& id : faces)
        s = scene::addBlinks(s, id, 0, last, fps, stableHash(story.title + s.object(id)->name));
}

Result<scene::Scene> buildScene(const StoryScene& story, const QString& sceneId, const QString& name,
                                const QHash<QString, const character::Character*>& cast, const BuildContext& ctx,
                                QStringList& warnings)
{
    scene::Scene s = scene::makeSceneFromTemplate(story.setting, name, ctx.videoSize);
    s.id = sceneId;
    const QRectF cam = scene::cameraRect(s.camera, ctx.videoSize);

    // Place the characters side by side on the ground, facing the middle.
    QHash<QString, QString> objectIds; // lower-case story name → object id
    const QStringList names = sceneCharacters(story);
    const int n = int(names.size());
    for (int i = 0; i < n; ++i) {
        const character::Character* c = cast.value(names.at(i).toLower());
        if (!c) {
            warnings << QObject::tr("Scene \"%1\": %2 has no character and was left out.").arg(name, names.at(i));
            continue;
        }
        const QPointF feet(cam.left() + cam.width() * (i + 1) / (n + 1), cam.top() + cam.height() * 0.88);
        scene::SceneObject o = scene::makeCharacterObject(*c, feet, ctx.videoSize.height());
        o.name = names.at(i);
        o.flipped = n > 1 && feet.x() > cam.center().x();
        if (n > 4)
            o.scale = std::max(scene::kMinObjectScale, o.scale * 4.0 / n);
        objectIds.insert(names.at(i).toLower(), o.id);
        s.objects << o;
    }

    // Timing: each moment starts after the ones before it, or together
    // with the previous one.
    const int lead = int(std::lround(0.5 * ctx.fps));
    QList<std::pair<int, int>> timing; // start, frames
    int cursor = lead;
    int previousStart = lead;
    for (int i = 0; i < story.beats.size(); ++i) {
        const StoryBeat& b = story.beats.at(i);
        const int start = (b.withPrevious && i > 0) ? previousStart : cursor;
        const int frames = std::max(1, int(std::lround(b.seconds * ctx.fps)));
        timing << std::pair{start, frames};
        previousStart = start;
        cursor = std::max(cursor, start + frames);
    }
    s.animation.durationFrames = std::clamp(cursor + lead, 1, anim::kMaxDurationFrames);

    for (int i = 0; i < story.beats.size(); ++i) {
        const StoryBeat& b = story.beats.at(i);
        const auto [start, frames] = timing.at(i);
        const QString objectId = objectIds.value(b.character.toLower());
        const character::Character* c = cast.value(b.character.toLower());
        if (!objectId.isEmpty() && c) {
            if (!b.motion.isEmpty()) {
                auto moved = scene::applyAnimationPreset(s, objectId, b.motion, start, frames, ctx.fps, c);
                if (moved.ok()) {
                    s = std::move(moved).value();
                    if (b.motion == QLatin1String("walk") || b.motion == QLatin1String("run"))
                        keepInFrame(s, objectId, start, frames, cam);
                } else
                    warnings << QObject::tr("Scene \"%1\": %2 could not %3 (%4).")
                                    .arg(name, b.character, b.motion, moved.error());
            }
            if (!b.expression.isEmpty()) {
                if (c->kind == character::CharacterKind::Parts && hasExpression(*c, b.expression))
                    keyExpression(s, objectId, start, b.expression);
                else
                    warnings << QObject::tr("Scene \"%1\": %2 has no \"%3\" expression.")
                                    .arg(name, b.character, b.expression);
            }
        }
        if (b.kind != BeatKind::Action && !b.text.trimmed().isEmpty()) {
            // A placeholder shows where the line goes; record it in the
            // Audio Studio.
            const bool narrator = b.kind == BeatKind::Narration;
            audio::AudioClip clip;
            clip.id = newId();
            clip.name = (narrator ? QObject::tr("Narrator: %1").arg(b.text)
                                  : QStringLiteral("%1: %2").arg(b.character, b.text))
                            .left(200);
            clip.speaker = narrator ? QString() : b.character;
            clip.line = b.text.trimmed().left(audio::kMaxLineLength);
            clip.startFrame = start;
            clip.lengthMs = std::max<qint64>(1, qint64(std::llround(frames * 1000.0 / ctx.fps)));
            soundTrack(s, narrator ? QObject::tr("Narrator") : QObject::tr("Dialogue")).clips << clip;
        }
    }
    addFaceLife(s, story, timing, objectIds, cast, ctx.fps);
    s.audio.sortClips();
    if (auto st = scene::validateScene(s); !st.ok())
        return Status::failure(QObject::tr("Scene \"%1\" could not be made: %2").arg(name, st.error()));
    return s;
}

} // namespace

BuildContext buildContext(const Project& project)
{
    BuildContext ctx;
    const VideoSettings& v = project.manifest().video;
    ctx.videoSize = QSizeF(v.width, v.height);
    ctx.fps = v.fps;
    const character::CharacterLibrary* characters = &project.characters();
    const scene::SceneLibrary* scenes = &project.scenes();
    ctx.findCharacter = [characters](const QString& id) { return characters->find(id); };
    ctx.findScene = [scenes](const QString& id) { return scenes->find(id); };
    for (const scene::Scene& s : scenes->scenes())
        ctx.sceneNames << s.name;
    return ctx;
}

QStringList storyWarnings(const Storyboard& board,
                          const std::function<const character::Character*(const QString&)>& findCharacter)
{
    QStringList out;
    if (board.scenes.isEmpty())
        out << QObject::tr("The storyboard is empty. Write a story and click Make Storyboard.");
    for (const CastMember& m : board.cast) {
        if (m.characterId.isEmpty())
            out << QObject::tr("%1 is not in the character library; a new character will be made.").arg(m.name);
        else if (!findCharacter || !findCharacter(m.characterId))
            out << QObject::tr("The character chosen for %1 no longer exists; a new one will be made.").arg(m.name);
    }
    for (int i = 0; i < board.scenes.size(); ++i) {
        const StoryScene& s = board.scenes.at(i);
        const QString title = s.title.isEmpty() ? QObject::tr("Scene %1").arg(i + 1) : s.title;
        if (s.beats.isEmpty())
            out << QObject::tr("\"%1\" has nothing happening in it.").arg(title);
        if (s.setting == QLatin1String("blank"))
            out << QObject::tr("\"%1\" has a blank background; choose one if you like.").arg(title);
        for (const StoryBeat& b : s.beats) {
            if (!b.note.isEmpty())
                out << QStringLiteral("\"%1\": %2").arg(title, b.note);
            else if (b.kind != BeatKind::Narration && !b.character.isEmpty() && !board.castMember(b.character))
                out << QObject::tr("\"%1\": %2 is not in the cast list.").arg(title, b.character);
        }
    }
    return out;
}

character::Character makeStoryCharacter(const QString& name)
{
    character::Character c = character::makeCharacter(name.left(kMaxNameLength));
    c.category = QObject::tr("Story");
    QRandomGenerator random(stableHash(name));
    character::randomizeDesign(c.design, random);
    return c;
}

Result<BuildPlan> planBuild(const Storyboard& board, const BuildContext& context)
{
    if (auto st = validateStory(StoryDocument{{}, board, {}}); !st.ok())
        return st;
    if (board.scenes.isEmpty())
        return Status::failure(QObject::tr("The storyboard is empty. Make a storyboard first."));
    if (context.videoSize.isEmpty() || context.fps <= 0)
        return Status::failure(QObject::tr("The project's video settings are not valid."));

    BuildPlan plan;
    plan.board = board;

    // Cast: keep chosen characters that still exist, make the rest.
    QHash<QString, const character::Character*> cast;
    auto ensureCast = [&](const QString& name) {
        CastMember* m = plan.board.castMember(name);
        if (!m) {
            plan.board.cast << CastMember{name, {}};
            m = &plan.board.cast.last();
        }
        const character::Character* existing =
            (!m->characterId.isEmpty() && context.findCharacter) ? context.findCharacter(m->characterId) : nullptr;
        if (existing) {
            cast.insert(name.toLower(), existing);
            return;
        }
        plan.newCharacters << makeStoryCharacter(m->name);
        m->characterId = plan.newCharacters.last().id;
    };
    for (const CastMember& m : board.cast)
        ensureCast(m.name);
    for (const StoryScene& s : board.scenes) {
        for (const QString& n : sceneCharacters(s)) {
            if (!plan.board.castMember(n))
                ensureCast(n);
        }
    }
    if (plan.board.cast.size() > kMaxCastMembers)
        return Status::failure(QObject::tr("The story has more than %1 characters.").arg(kMaxCastMembers));
    // Pointers into newCharacters are taken only now that the list is complete.
    for (const character::Character& c : plan.newCharacters) {
        for (const CastMember& m : plan.board.cast) {
            if (m.characterId == c.id)
                cast.insert(m.name.toLower(), &c);
        }
    }

    // Scene names: those of scenes that are not rebuilt are taken.
    QSet<QString> rebuilt;
    for (const StoryScene& s : board.scenes) {
        if (!s.sceneId.isEmpty() && context.findScene && context.findScene(s.sceneId))
            rebuilt.insert(s.sceneId);
    }
    QSet<QString> taken;
    for (const QString& n : context.sceneNames)
        taken.insert(n.toLower());
    for (const QString& id : rebuilt)
        taken.remove(context.findScene(id)->name.toLower());

    for (int i = 0; i < plan.board.scenes.size(); ++i) {
        StoryScene& story = plan.board.scenes[i];
        const bool replace = rebuilt.contains(story.sceneId);
        const QString id = replace ? story.sceneId : newId();
        const QString title = story.title.isEmpty() ? QObject::tr("Scene %1").arg(i + 1) : story.title;
        auto built = buildScene(story, id, uniqueName(title, taken), cast, context, plan.warnings);
        if (!built.ok())
            return built.status();
        scene::Scene s = std::move(built).value();
        if (replace) {
            s.createdUtc = context.findScene(id)->createdUtc;
            plan.replacedScenes << s;
        } else {
            plan.newScenes << s;
        }
        story.sceneId = id;
    }
    return plan;
}

Status applyBuild(Project& project, const BuildPlan& plan)
{
    QUndoStack* undo = project.undoStack();
    undo->beginMacro(QObject::tr("Build scenes from story"));
    Status result = Status::success();
    for (const character::Character& c : plan.newCharacters) {
        if (auto r = project.characters().add(c); !r.ok()) {
            result = r.status();
            break;
        }
    }
    if (result.ok()) {
        for (const scene::Scene& s : plan.replacedScenes) {
            if (auto st = project.scenes().update(s, QObject::tr("Rebuild scene \"%1\"").arg(s.name)); !st.ok()) {
                result = st;
                break;
            }
        }
    }
    if (result.ok()) {
        for (const scene::Scene& s : plan.newScenes) {
            if (auto r = project.scenes().add(s); !r.ok()) {
                result = r.status();
                break;
            }
        }
    }
    if (result.ok()) {
        StoryDocument doc = project.story();
        doc.board = plan.board;
        result = project.setStory(doc, QObject::tr("Update storyboard"));
    }
    undo->endMacro();
    if (!result.ok()) {
        // Roll back whatever part of the macro was applied.
        undo->undo();
    }
    return result;
}

} // namespace cf::story
