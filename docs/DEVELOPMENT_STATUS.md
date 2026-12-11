# Development Status

_Last updated: 2026-12-11 — version 0.6.0_

## Current phase: Phase 6 — Story Generation ✅ complete

| Item | Status | Notes |
|---|---|---|
| Story storage | ✅ Done | Text and storyboard in `project.json` (`story`), undoable, saved, autosaved, recovered, copied by Save As; an unreadable story is kept unchanged (TD-022) |
| Parser | ✅ Done | Rule-based and offline: scene headings (incl. screenplay `INT./EXT.`), `Characters:` / `Setting:` lines, `Name:` and `Name (mood):` dialogue, screenplay cues, quoted prose dialogue, motion and feeling words, he/she/they, several motions per sentence, several characters together; unknown verbs become notes. 250 scenes parse in ~15 ms |
| Storyboard editor | ✅ Done | Story Studio: scenes and moments in a tree; edit title, background, who, text, motion, face, length, "together"; remove; cast table; warnings list |
| Matching | ✅ Done | Cast from the character library (name, or first word of the name); otherwise a new character whose look comes from the name. Backgrounds from words in the heading/text → the 4 templates |
| Building | ✅ Done | Plan first, then one undo step: new characters, scenes with characters placed and facing the middle, motion presets in time, expression keys, walks kept in frame; dialogue/narration placeholders on sound tracks (TD-023). Building again updates the same scenes |
| Placeholders | ✅ Done | Scene format 4: clips without a sound; dashed in the Audio Studio; silent in playback and export; recording while one is selected replaces it |
| Tests | ✅ 263/263 | Core 202, UI 61. See TEST_REPORT |

## Workspaces

| Workspace | State |
|---|---|
| Dashboard | Working |
| Character Studio | Working |
| Scene Studio | Working |
| Animation Studio | Working |
| Audio Studio | Working |
| Production Studio | Working |
| Asset Library | Working (foundation) |
| Settings | Working |
| Story Studio | Working |

## Next: Phase 7 — AI Integration (optional)

Planned first steps:

1. Plugin interface and a model manager page (name, version, size,
   licence, RAM needed, execution provider); nothing installed by default,
   nothing sent online.
2. Optional local text-to-speech that fills dialogue placeholders.
3. Optional local LLM that turns free-form stories into the same storyboard
   data as the rule-based parser (which stays the default).
4. Optional whisper.cpp speech recognition (e.g. subtitles from
   recordings).
