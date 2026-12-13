#pragma once

#include "core/story/Story.h"

namespace cf::story {

struct ParseResult {
    Storyboard board;
    QStringList warnings; ///< Problems with the text as a whole (empty, cut short…)
};

/// Turns a written story into a storyboard with simple, predictable rules
/// (no AI, works offline). See docs/USER_GUIDE.md "Story Studio" for the
/// accepted forms:
///
/// - scenes start at headings: "Scene 2: The beach", "# The beach",
///   "INT. KITCHEN - NIGHT", "Chapter 3"; text before the first heading is
///   scene 1;
/// - "Characters: Mia, Leo" names the cast; "Setting: beach" sets the
///   background of the current scene;
/// - dialogue: "Mia: Hello!", "Mia (happy): Hello!", screenplay cues
///   (MIA on its own line, the line below), or prose with quotes
///   ("Hello," said Mia.);
/// - actions: sentences whose subject is a character and whose verb is a
///   known motion (walks, runs, jumps, sits, stands up, falls, waves, dances,
///   talks, cries, laughs, waits) or feeling (smiles, is sad, gets angry…);
///   he/she/they refer to the last characters mentioned;
/// - any other sentence is narration.
///
/// libraryCast lists the project's characters (name + id); story names
/// that match one (ignoring case, or the first word of the library name)
/// are cast with it, the others are left for "make a new character".
ParseResult parseStory(const QString& text, const QList<CastMember>& libraryCast = {});

/// Time to say or read a line aloud, rounded to 0.1 s (1.2–15 s).
double speakingSeconds(const QString& line);

/// Background (scene template id) suggested by words such as "beach",
/// "kitchen" or "night"; empty when nothing matches.
QString settingForText(const QString& text);
/// The place a text is about, in plain English for a drawing prompt
/// ("They work at the office." → "office", Sinhala "කාර්යාලයේ" → "office");
/// "" when no place word is found.
QString placeForText(const QString& text);
/// Lighting preset for time words ("sunset" → "evening"), or "".
QString lightForText(const QString& text);
/// Weather for words like "rain", "snowing", "fog", "වැස්ස" (TD-047):
/// a scene::WeatherKind id or "".
QString weatherForText(const QString& text);
/// A light change the sentence describes (TD-035): "The sun sets." →
/// "light-sunset", "Mia turns off the light." → "light-off"; "" if none.
QString lightChangeForText(const QString& text);

/// Default length of a motion preset in seconds (2 s if unknown).
double motionSeconds(const QString& presetId);

/// A short original example story that shows every accepted form.
QString exampleStory();

} // namespace cf::story
