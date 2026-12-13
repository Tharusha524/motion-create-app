#pragma once

#include "core/character/Character.h"

#include <QList>
#include <QRegularExpression>
#include <QString>
#include <QStringList>

/// People a story names by who they are instead of a name — "the kid",
/// "the shop owner", "grandpa", "ගුරුතුමා" (TD-043). They become characters
/// like named ones, with a look that fits (a child is short, a grandpa has
/// grey hair, a police officer wears a dark jacket and cap).
namespace cf::story {

struct StoryRole {
    QString name;          ///< Character name: "Shop owner"
    QStringList english;   ///< Words for it: "shop owner", "shopkeeper" …
    QStringList sinhala;   ///< Sinhala word starts: "මුදලාලි" …
};

/// All roles the story reader knows.
const QList<StoryRole>& storyRoles();

/// The role a character name is ("Kid", "kid", "the kid", "ළමයා" …), or
/// nullptr for an ordinary name.
const StoryRole* roleForName(const QString& name);

struct RoleMention {
    QString name;     ///< "Shop owner"; for Sinhala the Sinhala word ("මුදලාලි")
    qsizetype pos = 0;
};

/// Roles a text mentions ("The kid asks the shop owner …" → Kid, Shop
/// owner): English words after "the", "a", "an", "his", "her", "their",
/// "my", "our", "your" or at the start of a sentence; Sinhala words by their
/// start. Each once, in order of first mention.
QList<RoleMention> roleMentions(const QString& text);
QStringList rolesInText(const QString& text);

/// A pattern that finds a role in text in any letter case, with Sinhala
/// endings ("ළමයාට").
QRegularExpression rolePattern(const StoryRole& role);

/// Gives a character the look of its role (age, clothes, hair, accessories);
/// colours chosen before stay where they fit. Does nothing for other names.
void applyRoleLook(const QString& name, character::CharacterDesign& design);

} // namespace cf::story
