# Development Status

_Last updated: 2026-12-11 — version 0.5.0_

## Current phase: Phase 5 — Audio & Production ✅ complete

| Item | Status | Notes |
|---|---|---|
| Sound model | ✅ Done | Tracks of clips inside each scene (scene format 3): start frame, trim (in/length ms), volume 0–200 %, fades, mute; track volume and mute. Older scene files open unchanged |
| Decoding | ✅ Done | miniaudio for WAV/MP3/FLAC (TD-020); OGG and video sound through FFmpeg. Background decoding, waveform peaks, 1 GB LRU cache |
| Mixing | ✅ Done | One mixer (`mixScene()`) for playback and export; soft limiter |
| Audio Studio | ✅ Done | Sounds list and import, add at playhead, drag to move/trim, clip and track panels, waveforms, playback, microphone recording onto a Voice track; everything undoable |
| Animation Studio sound | ✅ Done | Play plays the scene's sound; the picture follows the sound clock |
| Production Studio | ✅ Done | Film order and exclusions (project.json `film`, undoable, TD-021); export of the whole film or one scene |
| Export | ✅ Done | `ffmpeg.exe` as a separate program (TD-019): MP4 (`h264_mf` default, `h264_qsv`) + AAC, GIF (per-frame palette), PNG sequence, WAV. Presets and custom size/fps, letterboxing. Background job with progress, frames/s, time left, Cancel; `.part` files renamed only on success; log per export; history |
| Settings | ✅ Done | FFmpeg location (or automatic) with the version found |
| Tests | ✅ 240/240 | Core 185, UI 55. See TEST_REPORT |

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
| Story Studio | Planned — Phase 6 |

## Next: Phase 6 — Story Generation

Planned first steps:

1. Rule-based story parser (offline): characters, places, scenes, dialogue
   and actions into a structured, editable story.
2. Storyboard editor in the Story Studio.
3. Matching against the character and asset libraries, with clear warnings
   for anything missing.
4. Action → animation preset mapping; assembly into normal scenes (with
   dialogue placeholders on the sound tracks) that stay fully editable.
