#include "core/story/StoryBuilder.h"
#include "core/story/StoryCheck.h"
#include "core/story/StoryRoles.h"

#include "core/assets/AssetManager.h"
#include "core/character/CharacterLibrary.h"
#include "core/character/CharacterPictures.h"
#include "core/project/Project.h"
#include "core/scene/AnimationPresets.h"
#include "core/scene/SceneAnimation.h"
#include "core/scene/SceneLibrary.h"
#include "core/scene/SceneRenderer.h"
#include "core/scene/SceneTemplates.h"

#include <QHash>
#include <QImageReader>
#include <QObject>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>
#include <QUndoStack>
#include <QUuid>

#include <cmath>
#include <optional>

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

/// A light change during the scene (TD-035). Lights off / on switch in the
/// middle of the moment; the sky changes over the whole moment, and the sun
/// sinks at sunset and sets (fades out) when night falls.
void changeStoryLight(scene::Scene& s, const QString& change, int start, int frames, const QRectF& cam,
                      QStringList& warnings, const QString& sceneName)
{
    const bool quick = change == QLatin1String("light-off") || change == QLatin1String("light-on");
    const int at = quick ? start + frames / 2 : start;
    const int length = quick ? 1 : frames;
    auto lit = scene::applyLightChange(s, change, at, length);
    if (!lit.ok()) {
        warnings << QObject::tr("Scene \"%1\": the light could not change (%2).").arg(sceneName, lit.error());
        return;
    }
    s = std::move(lit).value();
    const bool sunset = change == QLatin1String("light-sunset");
    const bool night = change == QLatin1String("light-night");
    if (!sunset && !night)
        return;
    for (scene::SceneObject& o : s.objects) {
        if (o.name != QLatin1String("Sun") || !o.visible)
            continue;
        const scene::Scene now = scene::sceneAtFrame(s, at);
        const scene::SceneObject* sun = now.object(o.id);
        if (!sun)
            continue;
        auto key = [&](anim::Property p, double from, double to) {
            anim::Track& t = s.animation.ensureTrack(o.id, p);
            if (t.keys.isEmpty() && at > 0) {
                anim::Keyframe hold;
                hold.frame = 0;
                hold.value = from;
                hold.interpolation = anim::Interpolation::Step;
                t.setKey(hold);
            }
            anim::Keyframe k;
            k.frame = at;
            k.value = from;
            k.interpolation = anim::Interpolation::EaseInOut;
            t.setKey(k);
            k.frame = at + length;
            k.value = to;
            t.setKey(k);
        };
        const double low = cam.top() + cam.height() * (night ? 0.62 : 0.42);
        key(anim::Property::PositionY, sun->position.y(), std::max(sun->position.y(), low));
        if (night)
            key(anim::Property::Opacity, sun->opacity, 0.0);
    }
}

/// The scene's light (TD-031): a story light replaces the background's,
/// keeping its shadow direction. The sun sets lower in the morning and
/// evening and is hidden at night.
void applyStoryLight(scene::Scene& s, const QString& light, const QSizeF& videoSize)
{
    if (light.isEmpty())
        return;
    const double angle = s.lighting.shadowAngle;
    s.lighting = scene::lightingPreset(light);
    s.lighting.shadowAngle = angle;
    const QRectF cam = scene::cameraRect(s.camera, videoSize);
    for (scene::SceneObject& o : s.objects) {
        if (o.name != QLatin1String("Sun"))
            continue;
        if (light == QLatin1String("night"))
            o.visible = false;
        else if (light == QLatin1String("evening") || light == QLatin1String("morning"))
            o.position.setY(cam.top() + cam.height() * 0.42); // low, near the hills
    }
}

/// True when the moment's text names the object ("walks to the bench").
bool mentions(const QString& text, const QString& objectName)
{
    const QString name = objectName.trimmed().toLower();
    if (name.isEmpty())
        return false;
    // Sinhala vowel signs are marks (\\p{M}) and need the zero-width joiner.
    static const QRegularExpression nonWord(QStringLiteral("[^\\p{L}\\p{M}\\p{N}\\x{200D}]+"));
    const QStringList words = text.toLower().split(nonWord, Qt::SkipEmptyParts);
    const QStringList nameWords = name.split(nonWord, Qt::SkipEmptyParts);
    if (nameWords.isEmpty())
        return false;
    // "Tree top 2" is mentioned by "tree"; "Bench" by "bench" or "benches".
    const QString head = nameWords.first();
    // Sinhala names for common props, matched by their start so endings
    // ("බංකුවට" = to the bench) still count.
    static const QList<std::pair<QString, QString>> sinhala = {
        {QString::fromUtf8("බංකුව"), QStringLiteral("bench")}, {QString::fromUtf8("බංකු"), QStringLiteral("bench")},
        {QString::fromUtf8("ගස"), QStringLiteral("tree")},     {QString::fromUtf8("ගහ"), QStringLiteral("tree")},
        {QString::fromUtf8("මේස"), QStringLiteral("table")},   {QString::fromUtf8("පුටුව"), QStringLiteral("chair")},
        {QString::fromUtf8("පුටු"), QStringLiteral("chair")},  {QString::fromUtf8("සෝෆා"), QStringLiteral("sofa")},
        {QString::fromUtf8("ඇඳ"), QStringLiteral("bed")},      {QString::fromUtf8("දොර"), QStringLiteral("door")},
        {QString::fromUtf8("ඔන්චිල්ල"), QStringLiteral("swing")}, {QString::fromUtf8("ලාම්පු"), QStringLiteral("lamp")},
    };
    return std::any_of(words.begin(), words.end(), [&](const QString& w) {
        if (w == head || w == head + QLatin1Char('s') || w == head + QStringLiteral("es"))
            return true;
        return std::any_of(sinhala.begin(), sinhala.end(),
                           [&](const auto& p) { return p.second == head && w.startsWith(p.first); });
    });
}

double xAtFrame(const scene::Scene& s, const QString& objectId, int frame)
{
    if (const anim::Track* t = s.animation.track(objectId, anim::Property::PositionX); t && !t->keys.isEmpty())
        return t->valueAt(frame);
    const scene::SceneObject* o = s.object(objectId);
    return o ? o->position.x() : 0.0;
}

/// Where a character should stop for a thing or person its sentence names
/// ("walks to the bench", "runs to Mia"), measured from x0. Things win over
/// people; the nearest one is used. Seats are stood on, anything else is
/// stopped in front of.
std::optional<double> findTarget(const scene::Scene& s, const QString& objectId, const QString& text, int frame,
                                 double stopGap, double personGap)
{
    const double x0 = xAtFrame(s, objectId, frame);
    static const QStringList seats = {QStringLiteral("bench"), QStringLiteral("sofa"), QStringLiteral("chair"),
                                      QStringLiteral("seat"), QStringLiteral("bed"), QStringLiteral("swing")};
    std::optional<double> best;
    for (bool people : {false, true}) {
        for (const scene::SceneObject& o : s.objects) {
            const bool person = o.kind == scene::SceneObjectKind::Character;
            if (o.id == objectId || person != people || !o.visible || !mentions(text, o.name))
                continue;
            const double x = person ? xAtFrame(s, o.id, frame) : o.position.x();
            if (std::abs(x - x0) < 1.0)
                continue;
            const double direction = x > x0 ? 1.0 : -1.0;
            const bool seat = std::any_of(seats.begin(), seats.end(),
                                          [&](const QString& w) { return o.name.toLower().startsWith(w); });
            double stop = x - direction * (person ? personGap : seat ? 0.0 : stopGap);
            if ((stop - x0) * direction <= 0)
                stop = x0 + direction; // already close: a step is enough
            if (!best || std::abs(stop - x0) < std::abs(*best - x0))
                best = stop;
        }
        if (best)
            break;
    }
    return best;
}

/// Scales the travel of a walk or run so it ends at stopX (15 %–250 % of
/// its own length; the stop must be in the walking direction).
void walkTo(scene::Scene& s, const QString& objectId, double stopX, int start, int frames)
{
    anim::Track* track = s.animation.track(objectId, anim::Property::PositionX);
    if (!track)
        return;
    const int end = start + frames;
    const double x0 = track->valueAt(start);
    const double x1 = track->valueAt(end);
    const double travel = x1 - x0;
    if (travel == 0 || (stopX - x0) * travel <= 0)
        return;
    const double factor = std::clamp((stopX - x0) / travel, 0.15, 2.5);
    for (anim::Keyframe& k : track->keys) {
        if (k.frame > start && k.frame <= end)
            k.value = x0 + (k.value - x0) * factor;
    }
    const double shift = (x0 + travel * factor) - x1;
    for (anim::Keyframe& k : track->keys) {
        if (k.frame > end)
            k.value += shift;
    }
}

/// The middle of the other characters at a frame, if there are any.
std::optional<double> othersCentre(const scene::Scene& s, const QString& objectId, int frame)
{
    double sum = 0;
    int n = 0;
    for (const scene::SceneObject& o : s.objects) {
        if (o.kind == scene::SceneObjectKind::Character && o.id != objectId && o.visible) {
            sum += xAtFrame(s, o.id, frame);
            ++n;
        }
    }
    return n ? std::optional<double>(sum / n) : std::nullopt;
}

/// Moves that change the picture a lot: the camera goes wide for them.
bool isBigMove(const QString& motion)
{
    static const QStringList big = {QStringLiteral("walk"), QStringLiteral("run"),  QStringLiteral("jump"),
                                    QStringLiteral("dance"), QStringLiteral("fall")};
    return big.contains(motion);
}

/// The camera follows the story (TD-031): wide for big moves and the
/// narrator, a gentle push-in toward whoever speaks. Moves take up to
/// 0.8 s and ease in and out; between them the camera holds still.
void addStoryCamera(scene::Scene& s, const StoryScene& story, const QList<std::pair<int, int>>& timing,
                    const QHash<QString, QString>& objectIds, const QSizeF& videoSize, double fps)
{
    if (story.stillCamera || story.beats.isEmpty())
        return;
    const scene::Camera rest = s.camera;
    const QRectF cam = scene::cameraRect(rest, videoSize);
    constexpr double kTalkZoom = 1.12;
    struct Shot {
        double x;
        double zoom;
    };
    const Shot wide{rest.center.x(), rest.zoom};
    auto talkShot = [&](const QString& speakerId, int frame) {
        double x = rest.center.x();
        if (const anim::Track* t = s.animation.track(speakerId, anim::Property::PositionX))
            x = t->valueAt(frame);
        else if (const scene::SceneObject* o = s.object(speakerId))
            x = o->position.x();
        const double shift = std::clamp((x - rest.center.x()) * 0.35, -cam.width() * 0.06, cam.width() * 0.06);
        return Shot{rest.center.x() + shift, rest.zoom * kTalkZoom};
    };

    QList<std::pair<int, Shot>> cuts; // frame where a move starts, and where it goes
    Shot current = wide;
    int lastStart = -1;
    for (int i = 0; i < story.beats.size(); ++i) {
        const StoryBeat& b = story.beats.at(i);
        const int start = timing.at(i).first;
        if (start == lastStart)
            continue; // moments together: the first one chooses
        lastStart = start;
        std::optional<Shot> next;
        const QString speaker = objectIds.value(b.character.toLower());
        if (b.kind == BeatKind::Dialogue && !speaker.isEmpty())
            next = talkShot(speaker, start);
        else if (b.kind == BeatKind::Narration || isBigMove(b.motion))
            next = wide;
        // Later moments that start together may still be big moves.
        for (int j = i + 1; j < story.beats.size() && timing.at(j).first == start; ++j) {
            if (isBigMove(story.beats.at(j).motion))
                next = wide;
        }
        if (!next || (std::abs(next->x - current.x) < 0.5 && std::abs(next->zoom - current.zoom) < 1e-6))
            continue;
        cuts << std::pair{start, *next};
        current = *next;
    }
    if (cuts.isEmpty())
        return;

    const int moveFrames = std::max(1, int(std::lround(0.8 * fps)));
    anim::Track& tx = s.animation.ensureTrack(anim::kCameraTarget, anim::Property::CameraX);
    anim::Track& tz = s.animation.ensureTrack(anim::kCameraTarget, anim::Property::CameraZoom);
    auto key = [](anim::Track& t, int frame, double value) {
        anim::Keyframe k;
        k.frame = frame;
        k.value = value;
        k.interpolation = anim::Interpolation::EaseInOut;
        t.setKey(k);
    };
    key(tx, 0, wide.x);
    key(tz, 0, wide.zoom);
    Shot from = wide;
    for (int c = 0; c < cuts.size(); ++c) {
        const auto [start, to] = cuts.at(c);
        const int limit = c + 1 < cuts.size() ? cuts.at(c + 1).first : s.animation.durationFrames - 1;
        const int length = std::min(moveFrames, limit - start);
        if (length < 1)
            continue;
        if (start > 0) {
            key(tx, start, from.x);
            key(tz, start, from.zoom);
        }
        key(tx, start + length, to.x);
        key(tz, start + length, to.zoom);
        from = to;
    }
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
        if (c && c->isPictureCharacter()) {
            // Picture characters blink and look only with face marks (TD-038).
            const character::CharacterPicture* main = character::findPicture(*c, character::kStandRole);
            return main && main->hasFace();
        }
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
            const double d = targetX >= xAt(who, start) ? 1.0 : -1.0; // screen direction
            s = scene::keyLook(s, who, start, (scene::flippedAt(s, who, start) ? -d : d) * kGlance, 0.0);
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

/// Things the moments name (TD-044): each one comes into the scene once —
/// its drawn picture, or a simple shape — and is held, given, taken, picked
/// up or eaten as the moments say.
void addHeldThings(scene::Scene& s, const StoryScene& story, const QList<std::pair<int, int>>& timing,
                   const QHash<QString, QString>& objectIds, const QHash<QString, const character::Character*>& cast,
                   const BuildContext& ctx)
{
    static const QSet<QString> holding = {QStringLiteral("give"), QStringLiteral("take"), QStringLiteral("hold"),
                                          QStringLiteral("pick"), QStringLiteral("eat")};
    static const QSet<QString> food = {QStringLiteral("biscuit"), QStringLiteral("cookie"), QStringLiteral("cake"),
                                       QStringLiteral("bread"), QStringLiteral("apple"), QStringLiteral("banana"),
                                       QStringLiteral("mango"), QStringLiteral("candy"), QStringLiteral("chocolate"),
                                       QStringLiteral("ice cream"), QStringLiteral("sandwich"), QStringLiteral("pizza"),
                                       QStringLiteral("egg"), QStringLiteral("fruit"), QStringLiteral("snack")};
    QHash<QString, QString> things; // thing → object id
    QHash<QString, QString> holder; // thing object id → holding object id ("" = none)

    auto characterNamed = [&](const QString& text, const QString& except) {
        // Another character the moment names ("gives it to the shop owner").
        for (auto it = objectIds.constBegin(); it != objectIds.constEnd(); ++it) {
            if (it.value() != except && text.contains(it.key(), Qt::CaseInsensitive))
                return it.value();
        }
        return QString();
    };
    auto sceneHasThing = [&](const QString& thing) {
        const QString head = thing.section(QLatin1Char(' '), -1);
        return std::any_of(s.objects.begin(), s.objects.end(), [&](const scene::SceneObject& o) {
            const QString n = o.name.toLower();
            return o.kind != scene::SceneObjectKind::Character && (n == thing || n.startsWith(head)) &&
                   !things.values().contains(o.id);
        });
    };
    auto setHeld = [&](const QString& thingId, int frame, const QString& by) {
        if (holder.value(thingId, QStringLiteral("?")) == by)
            return;
        const bool isNew = s.animation.track(thingId, anim::Property::HeldBy) == nullptr;
        anim::Track& t = s.animation.ensureTrack(thingId, anim::Property::HeldBy);
        if (isNew && frame > 0) {
            anim::Keyframe k0;
            k0.frame = 0;
            k0.text = holder.value(thingId);
            k0.interpolation = anim::Interpolation::Step;
            t.setKey(k0);
        }
        anim::Keyframe k;
        k.frame = frame;
        k.text = scene::heldByText(by);
        k.interpolation = anim::Interpolation::Step;
        t.setKey(k);
        holder.insert(thingId, by);
    };
    auto placeKey = [&](const QString& thingId, int frame, const QPointF& at) {
        for (auto [p, v] : {std::pair{anim::Property::PositionX, at.x()}, std::pair{anim::Property::PositionY, at.y()}}) {
            const bool isNew = s.animation.track(thingId, p) == nullptr;
            anim::Track& t = s.animation.ensureTrack(thingId, p);
            if (isNew && frame > 0) {
                anim::Keyframe k0;
                k0.frame = 0;
                k0.value = scene::propertyValue(*s.object(thingId), p);
                k0.interpolation = anim::Interpolation::Step;
                t.setKey(k0);
            }
            anim::Keyframe k;
            k.frame = frame;
            k.value = v;
            k.interpolation = anim::Interpolation::Step;
            t.setKey(k);
        }
    };
    // Where a thing put down near a character lands: on the ground in front.
    auto groundBeside = [&](const QString& actorId, int frame, const QSizeF& size) {
        const scene::Scene at = scene::sceneAtFrame(s, frame);
        const scene::SceneObject* a = at.object(actorId);
        const double h = a ? character::kStandardHeight * a->scale : 300.0;
        const double side = (a && a->flipped) ? -1.0 : 1.0;
        return QPointF((a ? a->position.x() : 0.0) + side * h * 0.28, (a ? a->position.y() : 0.0) - size.height() / 2);
    };
    auto ensureThing = [&](const QString& thing, const QString& actorId, int frame) -> QString {
        if (const QString id = things.value(thing); !id.isEmpty())
            return id;
        const scene::SceneObject* actor = s.object(actorId);
        const double h = (actor ? character::kStandardHeight * actor->scale : 300.0) * 0.14;
        scene::SceneObject o;
        QString asset;
        for (const StoryProp& p : story.props) {
            if (p.name.compare(thing, Qt::CaseInsensitive) == 0)
                asset = p.assetId;
        }
        const QSize pixels = (!asset.isEmpty() && ctx.pictureSize) ? ctx.pictureSize(asset) : QSize();
        if (!pixels.isEmpty()) {
            o = scene::makeImageObject(asset, thing, pixels, QPointF(), ctx.videoSize);
            o.size = QSizeF(pixels).scaled(QSizeF(h * 3, h), Qt::KeepAspectRatio);
        } else {
            // No picture yet: a simple coloured shape of about the right size.
            QRandomGenerator random(stableHash(thing));
            o = scene::makeShapeObject(scene::ShapeType::RoundedRect, thing, QRectF(-h * 0.4, -h * 0.5, h * 0.8, h),
                                       QColor::fromHsv(int(random.bounded(360)), 150, 225));
            o.size = QSizeF(h * 0.8, h);
        }
        o.name = thing;
        o.scale = 1.0;
        o.castShadow = false;
        o.position = groundBeside(actorId, frame, o.size);
        things.insert(thing, o.id);
        holder.insert(o.id, QString());
        s.objects << o;
        return o.id;
    };

    for (int i = 0; i < story.beats.size(); ++i) {
        const StoryBeat& b = story.beats.at(i);
        const QString actorId = objectIds.value(b.character.toLower());
        if (actorId.isEmpty())
            continue;
        QStringList named = objectsInText(b.text);
        named.removeIf([&](const QString& t) { return sceneHasThing(t); });
        if (named.isEmpty())
            continue;
        const QString thing = named.first();
        const auto [start, frames] = timing.at(i);
        const int handOver = start + int(frames * 0.55);
        const QString id = ensureThing(thing, actorId, start);
        if (!holding.contains(b.motion))
            continue;
        if (b.motion == QLatin1String("give")) {
            setHeld(id, start, actorId);
            const QString receiver = characterNamed(b.text, actorId);
            if (!receiver.isEmpty()) {
                // Face each other: the right hand reaches out towards them.
                const double ax = xAtFrame(s, actorId, start), rx = xAtFrame(s, receiver, start);
                s = scene::keyFacing(s, actorId, start, rx < ax);
                s = scene::keyFacing(s, receiver, start, ax < rx);
                const scene::SceneObject* r = s.object(receiver);
                const character::Character* rc = nullptr;
                for (auto it = objectIds.constBegin(); it != objectIds.constEnd(); ++it) {
                    if (it.value() == receiver)
                        rc = cast.value(it.key());
                }
                if (r && rc) {
                    if (auto taken = scene::applyAnimationPreset(s, receiver, QStringLiteral("take"), start, frames,
                                                                 ctx.fps, rc);
                        taken.ok())
                        s = taken.value();
                }
                setHeld(id, handOver, receiver);
            } else {
                setHeld(id, handOver, QString());
                placeKey(id, handOver, groundBeside(actorId, handOver, s.object(id)->size));
            }
        } else if (b.motion == QLatin1String("take") || b.motion == QLatin1String("pick")) {
            setHeld(id, b.motion == QLatin1String("pick") ? start + frames / 2 : handOver, actorId);
        } else if (b.motion == QLatin1String("hold")) {
            setHeld(id, start, actorId);
        } else if (b.motion == QLatin1String("eat")) {
            setHeld(id, start, actorId);
            if (food.contains(thing) || food.contains(thing.section(QLatin1Char(' '), 0, 0))) {
                // Eaten: gone at the end of the moment.
                anim::Track& t = s.animation.ensureTrack(id, anim::Property::Opacity);
                anim::Keyframe on, off;
                on.frame = start;
                on.value = 1.0;
                on.interpolation = anim::Interpolation::Step;
                off.frame = start + frames - 1;
                off.value = 0.0;
                off.interpolation = anim::Interpolation::Step;
                if (start > 0) {
                    anim::Keyframe k0 = on;
                    k0.frame = 0;
                    t.setKey(k0);
                }
                t.setKey(on);
                t.setKey(off);
            }
        }
    }
}

Result<scene::Scene> buildScene(const StoryScene& story, const QString& sceneId, const QString& name,
                                const QHash<QString, const character::Character*>& cast, const BuildContext& ctx,
                                QStringList& warnings)
{
    scene::Scene s = scene::makeSceneFromTemplate(story.setting, name, ctx.videoSize);
    s.id = sceneId;
    const QRectF cam = scene::cameraRect(s.camera, ctx.videoSize);

    // A style gives scenes without a light of their own the video's light.
    applyStoryLight(s, story.light.isEmpty() && !ctx.style.isEmpty() ? ctx.style.light : story.light, ctx.videoSize);
    style::styleScene(s, ctx.style);
    // Weather from the story's words, and a soft start (TD-047).
    s.weather.kind = scene::weatherFromString(story.weather);
    if (s.weather.kind == scene::WeatherKind::Rain || s.weather.kind == scene::WeatherKind::Snow)
        s.weather.amount = 0.6;
    s.transitionIn = {scene::TransitionKind::Fade, 0.5};

    // A background drawn by AI (TD-037) takes the place of the template's
    // shapes; the scene keeps the template's light. It covers the frame
    // with room to spare for the camera's small moves.
    const QSize pixels = (!story.picture.isEmpty() && ctx.pictureSize) ? ctx.pictureSize(story.picture) : QSize();
    if (!pixels.isEmpty()) {
        scene::SceneObject bg =
            scene::makeImageObject(story.picture, QObject::tr("Background"), pixels, cam.center(), ctx.videoSize);
        bg.size = QSizeF(pixels).scaled(cam.size() * 1.12, Qt::KeepAspectRatioByExpanding);
        bg.locked = true;
        s.objects = {bg};
    } else if (!story.picture.isEmpty()) {
        warnings << QObject::tr("Scene \"%1\": the drawn background is missing, so the simple one is used.").arg(name);
    }

    // Place the characters side by side on the ground, facing the middle.
    // A conversation without walking brings them closer together.
    QHash<QString, QString> objectIds; // lower-case story name → object id
    const QStringList names = sceneCharacters(story);
    const int n = int(names.size());
    const bool talking = std::any_of(story.beats.begin(), story.beats.end(),
                                     [](const StoryBeat& b) { return b.kind == BeatKind::Dialogue; });
    const bool moving = std::any_of(story.beats.begin(), story.beats.end(), [](const StoryBeat& b) {
        return b.motion == QLatin1String("walk") || b.motion == QLatin1String("run");
    });
    const double gap = (talking && !moving && n >= 2) ? std::min(1.0 / (n + 1), 0.24) : 1.0 / (n + 1);
    for (int i = 0; i < n; ++i) {
        const character::Character* c = cast.value(names.at(i).toLower());
        if (!c) {
            warnings << QObject::tr("Scene \"%1\": %2 has no character and was left out.").arg(name, names.at(i));
            continue;
        }
        const double across = 0.5 + gap * (i - (n - 1) / 2.0); // centred row
        const QPointF feet(cam.left() + cam.width() * across, cam.top() + cam.height() * 0.88);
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
            const bool walking = b.motion == QLatin1String("walk") || b.motion == QLatin1String("run");
            const bool turning = b.motion == QLatin1String("turn");
            std::optional<double> target;
            if (walking || turning)
                target = findTarget(s, objectId, b.text, start, cam.width() * 0.07, cam.width() * 0.12);
            if (turning && target) {
                // "turns to Mia": face her (nothing to do if already).
                s = scene::keyFacing(s, objectId, start, *target < xAtFrame(s, objectId, start));
            } else if (!b.motion.isEmpty()) {
                // Walking to something behind: turn round first (TD-032).
                bool turnedAway = false;
                if (walking && target) {
                    const bool faceLeft = *target < xAtFrame(s, objectId, start);
                    if (faceLeft != scene::flippedAt(s, objectId, start)) {
                        s = scene::keyFacing(s, objectId, start, faceLeft);
                        turnedAway = true;
                    }
                }
                const scene::Scene before = s;
                auto moved = scene::applyAnimationPreset(s, objectId, b.motion, start, frames, ctx.fps, c);
                if (moved.ok()) {
                    s = std::move(moved).value();
                    int walkFrames = frames;
                    if (walking && target) {
                        // A short trip is a shorter walk, then standing
                        // still, rather than tiny steps for the whole time.
                        const double x0 = xAtFrame(s, objectId, start);
                        const double travel = xAtFrame(s, objectId, start + frames) - x0;
                        const double part = travel != 0 ? (*target - x0) / travel : 1.0;
                        if (part > 0 && part < 0.6) {
                            const int shorter =
                                std::max(int(std::lround(frames * part)), int(std::lround(ctx.fps * 0.5)));
                            auto again =
                                scene::applyAnimationPreset(before, objectId, b.motion, start, shorter, ctx.fps, c);
                            if (again.ok() && shorter < frames) {
                                s = std::move(again).value();
                                walkFrames = shorter;
                            }
                        }
                        walkTo(s, objectId, *target, start, walkFrames);
                    }
                    if (walking) {
                        keepInFrame(s, objectId, start, walkFrames, cam);
                        // Arrived: face the others again.
                        const int arrived = start + walkFrames;
                        if (const auto centre = othersCentre(s, objectId, arrived); turnedAway && centre)
                            s = scene::keyFacing(s, objectId, arrived, *centre < xAtFrame(s, objectId, arrived));
                    }
                } else
                    warnings << QObject::tr("Scene \"%1\": %2 could not %3 (%4).")
                                    .arg(name, b.character, b.motion, moved.error());
            }
            if (!b.expression.isEmpty()) {
                const bool canShow =
                    c->isPictureCharacter()
                        ? character::findPicture(*c, character::faceRole(b.expression)) != nullptr
                        : c->kind == character::CharacterKind::Parts && hasExpression(*c, b.expression);
                if (canShow)
                    keyExpression(s, objectId, start, b.expression);
                else
                    warnings << QObject::tr("Scene \"%1\": %2 has no \"%3\" expression.")
                                    .arg(name, b.character, b.expression);
            }
        }
        if (!b.light.isEmpty())
            changeStoryLight(s, b.light, start, frames, cam, warnings, name);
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
    addHeldThings(s, story, timing, objectIds, cast, ctx);
    addFaceLife(s, story, timing, objectIds, cast, ctx.fps);
    // A video whose camera hardly moves gives still scenes too.
    if (ctx.style.isEmpty() || !ctx.style.stillCamera)
        addStoryCamera(s, story, timing, objectIds, ctx.videoSize, ctx.fps);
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
    ctx.style = project.story().style;
    const character::CharacterLibrary* characters = &project.characters();
    const scene::SceneLibrary* scenes = &project.scenes();
    ctx.findCharacter = [characters](const QString& id) { return characters->find(id); };
    ctx.findScene = [scenes](const QString& id) { return scenes->find(id); };
    const AssetManager* assets = &project.assets();
    ctx.pictureSize = [assets](const QString& id) {
        const auto record = assets->find(id);
        if (!record.ok() || !record.value() || assets->isMissing(*record.value()))
            return QSize();
        return QImageReader(assets->absolutePath(*record.value())).size();
    };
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

character::Character makeStoryCharacter(const QString& name, const style::VideoStyle& style)
{
    character::Character c = character::makeCharacter(name.left(kMaxNameLength));
    c.category = QObject::tr("Story");
    QRandomGenerator random(stableHash(name));
    character::randomizeDesign(c.design, random);
    style::styleCharacter(c.design, style, random);
    // "The shop owner", "grandpa": a look that fits who they are (TD-043).
    applyRoleLook(name, c.design);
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
        plan.newCharacters << makeStoryCharacter(m->name, context.style);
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
