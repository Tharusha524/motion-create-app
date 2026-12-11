# Development Status

_Last updated: 2026-12-11 — version 0.4.0_

## Current phase: Phase 4 — Animation Engine ✅ complete

| Item | Status | Notes |
|---|---|---|
| Animation model | ✅ Done | `anim::Animation`: duration + tracks of keyframes per object value or camera value; integer frames at the project fps; limits validated |
| Storage | ✅ Done | Inside each scene file (scene format 2, TD-017); format 1 files still open. On the same undo stack and in save, autosave, recovery and Save As as scenes |
| Interpolation | ✅ Done | Step, linear, ease-in, ease-out, ease-in-out (default), Bézier with a curve editor; expression keys always step |
| Editing rule | ✅ Done | Keyed value → key at the playhead; unkeyed value → new track with Auto-key (earlier frames keep the old value), otherwise the base value changes. One undo step per edit, drags and spin-box steps merge |
| Timeline | ✅ Done | Custom widget: ruler scrubbing, object and track rows, click/Ctrl/box select, drag keys (snap to playhead), copy/paste at the playhead, delete, curve type menu, zoom/scroll, keyboard control, Space play/pause |
| Bones and IK | ✅ Done | Character joints (head, shoulders, elbows, hips, knees, body offset, mouth) are animatable; with **Bones** on, dragging a hand or foot solves two-bone IK, keeping the bend closest to the current pose |
| Camera animation | ✅ Done | Camera centre and zoom keyed the same way (target `camera`) |
| Presets | ✅ Done | 12: idle, walk, run, jump, sit, stand, fall, wave, dance, talk, cry, laugh. They write ordinary keys relative to the pose at the playhead, so they chain and stay editable; sit keeps the feet on the ground |
| Playback | ✅ Done | Real-time (frame follows the clock; slow frames are skipped and counted), loop, Full/Half/Quarter preview quality |
| Drawing speed (old KI-020) | ✅ Done | Character sprite cache (TD-018): 20 characters 54 ms → 6.7 ms per frame, 12 MB |
| Scene Studio | ✅ Updated | Shows and edits frame 0 of animated scenes; camera edits go through the same rule |
| Tests | ✅ 204/204 | Core 164, UI 40. One timing test is flaky when the whole suite runs (KI-027). See TEST_REPORT |

## Workspaces

| Workspace | State |
|---|---|
| Dashboard | Working |
| Character Studio | Working |
| Scene Studio | Working |
| Animation Studio | Working |
| Asset Library | Working (foundation) |
| Settings | Working |
| Audio Studio / Production Studio | Planned — Phase 5 |
| Story Studio | Planned — Phase 6 |

## Next: Phase 5 — Audio & Production

Planned first steps:

1. Video export of a scene: render each frame with `renderCameraFrame()` at
   full quality in a background job, with progress, estimate and cancel.
2. FFmpeg (LGPL build, TD-008) for MP4 via `h264_mf` / `h264_qsv`; also PNG
   sequence and GIF.
3. Audio tracks per scene (miniaudio): import, trim, fades, volume, synced
   to the timeline; WAV export and muxing into the video.
4. Microphone recording.
