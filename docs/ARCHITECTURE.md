# Architecture

## Goals that shape the design

1. **One engine, two ways in.** Manual editing and AI or automatic generation
   produce the *same* project data and use the *same* animation engine.
   Generated results are ordinary, editable projects.
2. **Core without UI.** Project, asset, animation and render logic live in
   libraries that do not depend on widgets, so they can be tested headless
   and reused by a future command-line renderer.
3. **Optional heavy parts.** FFmpeg export, ONNX models, speech and the 3D
   module are optional components that load on demand. Manual 2D editing
   never depends on them.
4. **Low-spec first.** Lazy loading, background workers with bounded thread
   counts, disk caches, and no work on the UI thread that can take longer
   than a frame (see KNOWN_ISSUES for the current exceptions).

## Layers (current and planned)

```
            ┌──────────────────────────────────────────────┐
  app       │ CartoonForgeStudio.exe (main.cpp)            │
            └──────────────────────────────────────────────┘
            ┌──────────────────────────────────────────────┐
  cf_ui     │ MainWindow, Workspaces, Dialogs, Theme       │  Qt Widgets
            └──────────────────────────────────────────────┘
            ┌──────────────┬───────────────┬───────────────┐
  planned   │ cf_animation │ cf_render     │ cf_story      │  Phases 2–6
            │ (timeline,   │ (scene render,│ (rule-based   │
            │  rigs)       │  FFmpeg out)  │  parser)      │
            └──────────────┴───────────────┴───────────────┘
            ┌──────────────────────────────────────────────┐
  cf_core   │ project/  assets/  settings/  system/  util/ │  Qt Core/Gui/Sql
            └──────────────────────────────────────────────┘
            ┌──────────────────────────────────────────────┐
  plugins   │ AI plugin interfaces (Phase 7), loaded only  │  optional
            │ if installed; core never requires them       │
            └──────────────────────────────────────────────┘
```

Rules: a layer may only depend on layers below it. `cf_core` must not
include any `QtWidgets` header.

## cf_core modules

| Module | Responsibility | Key types |
|---|---|---|
| `util/` | Errors and file helpers | `Status`, `Result<T>`, `fs::writeFileAtomic`, `fs::sha256OfFile`, `fs::copyDirectory`, `fs::sanitizeFileName` |
| `project/` | Project format, lifecycle and recovery | `ProjectManifest`, `ProjectDatabase`, `Project`, `ProjectManager`, `AutosaveService` |
| `assets/` | Imported files and previews | `AssetManager`, `AssetRecord`, `ThumbnailCache`, `AssetImageCache` (decoded images for drawing, LRU, ≤ 256 MB) |
| `character/` | Character model, drawing and library | `Character`, `CharacterDesign`, `Expression`, `Pose`, `CharacterLibrary` (undoable edits, save, snapshot, `.cfchar`), `paintCharacter()` / `renderCharacter()` |
| `settings/` | User preferences (INI) | `AppSettings` |
| `system/` | Diagnostics | `currentProcessMemory()` |

### Error handling

Operations that can fail return `cf::Status` or `cf::Result<T>`, both
`[[nodiscard]]`. Error messages are written for end users: what happened
and what to do. Nothing fails silently. Non-critical failures, such as a
backup that could not be written, are logged with `qCWarning` and the main
operation continues. Exceptions are not used for control flow.

### Ownership and lifetime

- `ProjectManager` owns at most one `Project` (`std::unique_ptr`).
  Before destroying it, it emits `projectAboutToClose`, and every workspace
  drops its pointer.
- `Project` owns its `QLockFile`, `ProjectDatabase`, `AssetManager`,
  `ThumbnailCache`, `AssetImageCache`, `QUndoStack` and `CharacterLibrary`,
  and destroys them in dependency order (the undo stack is cleared before
  the library its commands point to).

### Undo and dirty state (TD-011)

Every change that is written by **Save** goes through the project's
`QUndoStack` as a `QUndoCommand` (`ProjectMetadataCommand`,
`Add/Remove/UpdateCharacterCommand`). Commands store whole before/after
values, which keeps them simple and correct; continuous edits (spin boxes)
merge into one step with a merge key. "Unsaved changes" is
`!undoStack.isClean() || recoveredFromAutosave`. `MainWindow` puts the
current project's stack in a `QUndoGroup` that drives Edit → Undo/Redo.

### Characters (TD-012)

Characters built from parts are drawn procedurally with `QPainter` in
"character units" (origin = ground point between the feet, about 400 units
tall). Each body part, face feature and expression state is a small drawing
function; there are no bitmap parts. A `Pose` (joint angles for head,
shoulders, elbows, hips and knees) is applied while drawing, so the
animation engine (Phase 4) can animate characters without changing the
model. Image-based characters draw `ImageLayer`s through an
`ImageResolver` callback (the UI passes `AssetImageCache`).
- The UI resolves "save changes?" **before** asking the manager to close
  or replace a project. Therefore `closeProject()` always discards autosave
  data. Destroying the manager without closing (a crash path) keeps it.

## Threading

| Work | Thread | Notes |
|---|---|---|
| UI, project and database access | Main | A SQLite connection belongs to the thread that opened it |
| Thumbnail decoding | `QThreadPool`, max 2 threads | The job receives copies of paths and never touches `Project`; results are discarded if a generation counter changed (project closed or list reloaded) |
| Autosave | Main (timer) | Writes one small JSON file |
| Asset import (hash + copy) | Main | See KNOWN_ISSUES KI-001; moves to a worker in Phase 3 |
| Rendering/export (Phase 5) | Separate worker, low priority | The UI must stay usable while rendering |

## UI structure

`MainWindow` holds a navigation dock (workspace list) and a
`QStackedWidget` of `Workspace` subclasses:

| Workspace | Class | State |
|---|---|---|
| Dashboard | `DashboardWorkspace` | Working |
| Character Studio | `CharacterStudioWorkspace` (+ `CharacterCanvas`, `CharacterEditorPanel`, `ColorSwatchRow`, `ExpressionEditorDialog`, `AssetPickerDialog`) | Working. The editor panel never edits directly: it emits `editRequested(after, undoText, mergeKey)` and the workspace applies it through the library, then refreshes from the library's signals, so Undo/Redo and the UI cannot get out of step. |
| Scene / Animation / Story / Audio / Production Studio | `PlannedWorkspace` | Information page only. It has no controls by design, so nothing pretends to work. |
| Asset Library | `AssetLibraryWorkspace` | Working |
| Settings | `SettingsWorkspace` | Working |

Workspaces raise intents as signals (for example
`DashboardWorkspace::newProjectRequested`), and `MainWindow` runs the
interactive flow. This keeps the unsaved-changes and recovery prompts in one
place.

Theme: Fusion style + palette + one stylesheet template
(`resources/themes/base.qss`). `@token` placeholders in the template are
replaced from `ThemeColors`, and a unit test fails if any are left
unresolved.

## Planned extension points

- **Document model (Phase 2–4):** characters (done), scenes and timelines
  stored as JSON documents under their folders, loaded into memory while
  open, and edited through the project's `QUndoStack`, which also drives
  dirty state; each document type adds itself to the autosave snapshot.
- **Time:** an integer frame number at the project fps is the only time unit
  in the engine. Audio is converted at the boundary.
- **Render pipeline (Phase 5):** scene graph → QPainter (CPU) or OpenGL 3.3
  (optional) → frame queue → FFmpeg (LGPL build, loaded on demand).
- **Plugins (Phase 7):** abstract interfaces (`IStoryGenerator`,
  `ITextToSpeech`, …) in a header-only `cf_plugin_api`, implemented by
  DLLs that are discovered at runtime and listed with model name, licence,
  size, RAM needs and execution providers.
