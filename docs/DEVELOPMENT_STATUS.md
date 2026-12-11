# Development Status

_Last updated: 2026-12-11 — version 0.3.0_

## Current phase: Phase 3 — Scene Studio ✅ complete

| Item | Status | Notes |
|---|---|---|
| Scene model and format | ✅ Done | `scenes/<id>.json`, scene format 1; objects = characters, images, shapes; unknown fields kept (TD-014) |
| Shared document storage | ✅ Done | `DocumentFileStore` + generic undo commands now used by characters **and** scenes |
| Undo, save, autosave, recovery, Save As | ✅ Done | Scenes are on the project undo stack and in all four, like characters |
| 2D canvas | ✅ Done | Custom `QPainter` widget (TD-015): zoom (wheel, buttons, Fit Camera), pan (Space/middle button); select, move, scale and rotate handles; Shift constrains/snaps; arrow-key nudge; one undo step per drag |
| Layers | ✅ Done | Order (forward/back), show/hide, lock, duplicate, delete; front at top of the list |
| Object properties | ✅ Done | Name, position, rotation, scale, opacity, mirror; character expression; image/shape size; shape type, colour, vertical gradient |
| Align | ✅ Done | Centre horizontally/vertically in the camera; Fill camera (images keep their aspect ratio) |
| Add palette | ✅ Done | Characters, Images (PNG/JPEG/SVG…), Shapes; drag onto the canvas or double-click |
| Camera | ✅ Done | Frame of the project video size; drag its edge on the canvas or set centre/zoom; outside area dimmed; `renderCameraFrame()` gives the exact video frame (for Phase 5) |
| Templates | ✅ Done | Blank, Sunny park, Night, Room, Beach — shapes only, drawn in code, fully editable (background shapes start locked) |
| Missing items | ✅ Done | Deleted characters/images show a red placeholder and a warning; deleting a character or asset used in scenes warns first |
| Background asset import (old KI-001) | ✅ Done | Worker thread copies + hashes in one pass into a staging folder; database work stays on the main thread; progress bar and Cancel (TD-016) |
| Tests | ✅ 167/167 passing | See TEST_REPORT. Known limit: busy scenes redraw slowly (KI-020) |

## Workspaces

| Workspace | State |
|---|---|
| Dashboard | Working |
| Character Studio | Working |
| Scene Studio | Working |
| Asset Library | Working (foundation) |
| Settings | Working |
| Animation Studio | Planned — Phase 4 |
| Audio Studio / Production Studio | Planned — Phase 5 |
| Story Studio | Planned — Phase 6 |

## Next: Phase 4 — Animation Engine

Planned first steps:

1. Timeline document per scene (frames at the project fps) on the same undo
   stack, in autosave and Save As.
2. Tracks and keyframes for object position, rotation, scale, opacity and
   the camera; linear and ease interpolation first, then Bézier.
3. Character bones: animate the existing `Pose` joints; simple IK for arms
   and legs.
4. Presets (idle, walk, wave, talk, …) as keyframe generators.
5. Preview playback in the Scene Studio canvas with a quality setting.
