# Development Status

_Last updated: 2026-12-11 — version 0.7.0_

## Current phase: Phase 7 — AI Integration 🚧 (text-to-speech done)

| Item | Status | Notes |
|---|---|---|
| Speech engine plugins | ✅ Done | `speech::SpeechEngine` / `SpeechRegistry` (TD-024): voices with language, size, memory and licence; thread-safe; offline only |
| Windows voices | ✅ Done | SAPI 5, Desktop and OneCore voices (here: David, Mark, Zira + Desktop David/Zira); ~30–300 ms per line |
| Voice models | ✅ Done | Optional VITS ONNX voices described by `voice.json` (letters, romanize tables, blanks); ONNX Runtime loaded only when used; tokens checked against the models' own test files (Sinhala Roshan and Sanuki: 6/6 lines each); ~3–4 s for the first line (model load) |
| Voice manager | ✅ Done | Settings → Voices: table, try a voice, default voice, speed, models folder, ONNX Runtime path, status |
| Story Studio | ✅ Done | Voice per cast member and for the narrator (Automatic = different voices in turn); **Make Voices** fills the placeholders of the built scenes in one undo step, or makes them again; chosen voices survive a new storyboard |
| Audio Studio | ✅ Done | **Speak…** dialog (line, voice, Listen) replaces the selected line or adds one at the playhead; **Voice All Lines** for the scene; recording a placeholder clears its voice |
| Lines | ✅ Done | Clips keep `speaker`, `line`, `voice`; longer lines push the following lines on the same track and lengthen the scene |
| Tests | ✅ 280/280 | Core 215, UI 65. See TEST_REPORT |
| Next in Phase 7 | Planned | Optional local LLM story parser; whisper.cpp speech recognition (subtitles from recordings) |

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

## Next

1. Optional local LLM that turns free-form stories into the same storyboard
   data as the rule-based parser (which stays the default).
2. Optional whisper.cpp speech recognition (e.g. subtitles from
   recordings).
3. Later: lip sync from spoken lines (KI-045) and retiming story beats to
   the spoken lengths (KI-044).
