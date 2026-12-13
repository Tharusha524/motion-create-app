#pragma once

#include "core/character/Character.h"
#include "core/story/Story.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <functional>

/// Check Story (TD-043): before building, everything a story needs —
/// characters, places, objects and actions — with what the app can do
/// already, what it will make, and what is missing and how to fix it.
namespace cf::story {

enum class CheckKind { Character, Place, Object, Action };
enum class CheckState {
    Ready,    ///< The app can do it as it is
    WillMake, ///< The app makes it when building (a new character …)
    Missing   ///< The app cannot do it yet; a fix is offered
};

QString displayName(CheckKind kind);

struct CheckItem {
    CheckKind kind = CheckKind::Character;
    CheckState state = CheckState::Ready;
    QString name;   ///< "Shop owner", "shop", "biscuit packet", "asks"
    QString detail; ///< One plain sentence about it
    int scene = -1; ///< Storyboard scene where it first comes (-1 = all)
    int beat = -1;  ///< Moment in that scene (-1 = the scene as a whole)
    /// A fix: for an action the motion id to use; for an object or place
    /// what to draw.
    QString fix;

    friend bool operator==(const CheckItem&, const CheckItem&) = default;
};

struct StoryCheck {
    QList<CheckItem> items;

    int count(CheckState state) const;
    int count(CheckKind kind, CheckState state) const;
};

/// Checks a storyboard. findCharacter finds library characters by id.
StoryCheck checkStory(const Storyboard& board,
                      const std::function<const character::Character*(const QString&)>& findCharacter);

/// Things a text names ("He buys a biscuit packet and a cup of tea." →
/// "biscuit packet", "cup", "tea"): known object words, in English and
/// Sinhala; words that follow each other make one thing. Each once.
QStringList objectsInText(const QString& text);

/// Things a scene names that its background does not have (TD-049): what
/// building adds as a drawn picture or, without one, a simple shape.
QStringList thingsToShow(const StoryScene& scene);

/// The drawn picture (asset id) a scene has for a thing, or "".
QString thingPicture(const StoryScene& scene, const QString& thing);

/// The storyboard with a drawn picture for a thing in every scene that
/// shows it; an empty asset id takes the picture away (a simple shape).
Storyboard withThingPicture(Storyboard board, const QString& thing, const QString& assetId);

/// The motion that comes closest to a verb the story reader does not know
/// ("asks" → talk, "hugs" → hug, "gives" → point); "" when there is none.
QString closestMotion(const QString& verb);

/// The verb of a moment that has no motion (from its note), or "".
QString missingVerb(const StoryBeat& beat);

/// The storyboard with a motion chosen for a moment that had none.
Storyboard withMotion(Storyboard board, int scene, int beat, const QString& motionId);

} // namespace cf::story
