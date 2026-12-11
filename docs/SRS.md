# Software Requirements Specification — CartoonForge Studio

Version 0.1 (2026-12-10). Status of each requirement: **Done**, **Planned
(Phase N)**.

## 1. Purpose and scope

CartoonForge Studio is a free, offline-first Windows desktop application for
creating 2D cartoons:

- by hand (characters, scenes, animation, audio, export);
- automatically from a written story, producing a normal, fully editable
  project.

## 2. Users

- **Beginners** (default): need guidance, presets and simple controls.
- **Advanced users**: need rigging, detailed keyframes and technical details.

## 3. Target environment and constraints

| ID | Requirement | Status |
|---|---|---|
| C-1 | Windows 10/11 64-bit | Done |
| C-2 | Runs on i5-1135G7, 16 GB RAM, Intel Iris Xe; no NVIDIA/CUDA dependency | Done (Phase 1 scope) |
| C-3 | Works fully offline; no mandatory online services, accounts or paid APIs | Done |
| C-4 | No telemetry; user data never uploaded | Done |
| C-5 | Typical editing memory target 4–8 GB, to be re-benchmarked | Phase 1 idle: 43 MB |
| C-6 | Large data defaults to D: | Done |
| C-7 | Dependencies: permissive or LGPL (dynamically linked); no GPL without approval | Done |

## 4. Functional requirements

### 4.1 Projects (Phase 1)
| ID | Requirement | Status |
|---|---|---|
| P-1 | Create a project (name, location, resolution, fps, description) | Done |
| P-2 | Open, save, save as (copy), close; recent projects list | Done |
| P-3 | Documented, versioned format; refuse newer versions with a clear message | Done |
| P-4 | Autosave without overwriting the user's save; configurable interval | Done |
| P-5 | Crash recovery prompt on reopen | Done |
| P-6 | Backups of the previous save | Done |
| P-7 | Prevent opening the same project twice | Done |
| P-8 | Missing asset detection and relocation | Done |
| P-9 | Project duplication | Done (Save As) |

### 4.2 Assets (Phase 1 foundation)
| ID | Requirement | Status |
|---|---|---|
| A-1 | Import images, SVG, audio and video (dialog and drag-and-drop) | Done; runs in the background with progress and Cancel (Phase 3) |
| A-2 | Search, filter by type, favourites, tags, rename | Done |
| A-3 | Duplicate detection | Done |
| A-4 | Thumbnails generated in the background and cached | Done |
| A-5 | Asset usage information | Done: removing an asset lists the characters and scenes that use it (Phase 3) |
| A-6 | Global (cross-project) asset library | Partly: characters move between projects as `.cfchar` files (Phase 2); shared asset library Planned (3) |

### 4.3 Workspaces
| ID | Requirement | Status |
|---|---|---|
| W-1 | Dashboard, Character, Scene, Animation, Story, Audio, Production, Asset Library, Settings | Done (all studios working, Phase 6) |
| W-2 | Character customization, expressions, library, PNG/SVG import, rigging | Done (Phase 2), except rigging/bone editing: the model is rig-ready (joint pose), bones Planned (4) |
| W-3 | Scene composition with layers, camera, templates | Done (Phase 3): characters, images and shapes; move/rotate/scale/flip/opacity; layers with order, hide, lock; align; camera frame; 4 templates. Parallax and lighting Planned (8) |
| W-4 | Timeline, keyframes, interpolation, presets, bones and IK | Planned (4) |
| W-5 | Audio tracks, recording, fades, sync | Planned (5) |
| W-6 | Export MP4/GIF/PNG sequence/WAV with background render, progress and cancel | Planned (5) |
| W-7 | Story → storyboard → editable project; action→animation mapping with warnings | Done (Phase 6): rule-based parser, editable storyboard, casting from the character library, backgrounds from templates, dialogue placeholders; see KI-037–042 |
| W-8 | Optional AI plugins with model information; removable without breaking editing | Done (7): text-to-speech done (0.7.0, TD-024) — voice manager with size/licence/RAM, Windows voices and optional ONNX voice models; speech recognition done (0.7.2, TD-026) — optional whisper.cpp models listed with size/licence/RAM; AI story writer done (0.7.3, TD-027) — optional GGUF models listed with size/licence/RAM, run in a separate helper; the app works the same without any |

### 4.4 User experience
| ID | Requirement | Status |
|---|---|---|
| U-1 | Dark theme (plus light), tooltips, keyboard shortcuts | Done |
| U-2 | Clear error messages; no silent failures | Done |
| U-3 | Beginner / Advanced interface levels | Done (switch); content grows per phase |
| U-4 | Dockable, resizable panels; layout remembered | Done (navigation dock) |
| U-5 | Undo/redo | Done for characters, scenes and project properties; later editors use the same stack |
| U-6 | First-run wizard, samples, tutorials | Planned (9) |

## 5. Non-functional requirements

| ID | Requirement | Measure (Phase 1) |
|---|---|---|
| N-1 | UI never blocked by thumbnail generation | Worker pool (2 threads) |
| N-2 | Project save cannot leave a half-written manifest | Atomic write; tested |
| N-3 | Startup under 3 s | About 1 s to window |
| N-4 | Asset import ≤ 50 ms per typical image on HDD | 1.8 ms |
| N-5 | All features covered by automated tests before being marked done | 167 tests (Phase 3) |
| N-6 | Character thumbnail drawing fast enough for the UI thread | 4.6 ms per 96×128 thumbnail |
| N-7 | Window stays usable while large files are imported | Import runs on a worker thread (Phase 3); see TEST_REPORT |
