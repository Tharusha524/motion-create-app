# Development Status

_Last updated: 2026-12-11 — version 0.2.0_

## Current phase: Phase 2 — Character Studio ✅ complete

| Item | Status | Notes |
|---|---|---|
| Undo/redo framework | ✅ Done | Project-wide `QUndoStack`; Edit → Undo/Redo; unsaved state follows the undo history (TD-011) |
| Character model and format | ✅ Done | `characters/<id>.json`, format 1, forward-compatible (unknown options fall back, unknown fields kept) |
| Original part library | ✅ Done | 5 heads, 4 bodies, 3 leg lengths, 2 hand styles, 4 eye styles, 4 brow styles, 5 noses, 3 mouth sizes, 7 hair styles, 5 tops, 3 bottoms, 4 shoes, 4 accessories — all drawn in code (TD-012) |
| Colours | ✅ Done | Skin, eyes, hair, top, bottom, shoes, accessories: palettes plus any custom colour |
| Expressions | ✅ Done | 10 built-in (neutral, happy, sad, angry, surprised, scared, laughing, crying, confused, sleeping) + custom per character + default expression |
| Rig-ready pose | ✅ Done (model) | Joint angles for head, shoulders, elbows, hips, knees; pose preview in the studio. Bone editing is Phase 4 |
| Image characters | ✅ Done | PNG/SVG/JPEG layers from the Asset Library; order, position, size; missing images shown as placeholders with a warning |
| Character library | ✅ Done | New, rename, duplicate, delete (undoable), categories, search, category filter |
| Export / import | ✅ Done | `.cfchar` with embedded images (SHA-256 verified) |
| Save, autosave, recovery, Save As | ✅ Done | Characters included in all four |
| Asset safety | ✅ Done | Removing an asset used by characters warns first |
| Debug preset and headless UI run (old KI-010) | ✅ Done | See TEST_REPORT |
| Tests | ✅ 129/129 passing | See TEST_REPORT |

## Workspaces

| Workspace | State |
|---|---|
| Dashboard | Working |
| Character Studio | Working |
| Asset Library | Working (foundation) |
| Settings | Working |
| Scene Studio | Planned — Phase 3 |
| Animation Studio | Planned — Phase 4 |
| Audio Studio / Production Studio | Planned — Phase 5 |
| Story Studio | Planned — Phase 6 |

## Next: Phase 3 — Scene Studio

Planned first steps:

1. Scene document model (`scenes/<id>.json`) on the same undo stack, in
   autosave and Save As.
2. 2D canvas with zoom/pan; place characters (drawn with
   `paintCharacter`), images and backgrounds; move, rotate, resize.
3. Layers: order, lock, hide, opacity; duplicate, align.
4. Drag and drop from the Asset Library and the character list.
5. Camera rectangle (position, zoom) matching the project video size.
6. Move asset import to a background worker with progress (KI-001).
