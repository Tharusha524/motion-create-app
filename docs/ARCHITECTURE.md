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
  cf_ui     │ MainWindow, Workspaces, Dialogs, Theme, Tour │  Qt Widgets
            └──────────────────────────────────────────────┘
            ┌──────────────────────────────────────────────┐
  cf_core   │ project/ assets/ character/ scene/ document/ │  Qt Core/Gui/Sql
            │ animation/ audio/ render/ story/ speech/     │  + miniaudio
            │ settings/ system/ util/                      │  + SAPI (Windows)
            └──────────────────────────────────────────────┘
            ┌──────────────────────────────────────────────┐
  cf_model3d│ glTF reader, cartoon renderer, sample models │  Qt Gui (TD-033)
            └──────────────────────────────────────────────┘
            ┌──────────────────────────────────────────────┐
  external  │ ffmpeg.exe — separate process, found at run  │  optional (TD-019)
            │ time; only MP4/GIF and some decoding need it │
            └──────────────────────────────────────────────┘
            ┌──────────────────────────────────────────────┐
  plugins   │ Speech engines (Phase 7, TD-024): Windows    │  optional
            │ voices; voice models via onnxruntime.dll,    │
            │ loaded only when a model voice first speaks  │
            └──────────────────────────────────────────────┘
```

Rules: a layer may only depend on layers below it. `cf_core` must not
include any `QtWidgets` header.

## cf_core modules

| Module | Responsibility | Key types |
|---|---|---|
| `util/` | Errors and file helpers | `Status`, `Result<T>`, `fs::writeFileAtomic`, `fs::sha256OfFile`, `fs::copyDirectory`, `fs::sanitizeFileName` |
| `project/` | Project format, lifecycle and recovery | `ProjectManifest`, `ProjectDatabase`, `Project`, `ProjectManager`, `AutosaveService` |
| `assets/` | Imported files and previews | `AssetManager`, `AssetRecord`, `ThumbnailCache` (also pictures of 3D models), `AssetImageCache` (decoded images for drawing, LRU, ≤ 256 MB), `AssetModelCache` (loaded 3D models, shared read-only, ≤ 512 MB, TD-033) |
| `character/` | Character model, drawing and library | `Character`, `CharacterDesign`, `Expression`, `Pose`, `CharacterLibrary` (undoable edits, save, snapshot, `.cfchar`), `paintCharacter()` / `renderCharacter()` |
| `document/` | Shared storage for "one JSON file per document" libraries | `DocumentFileStore` (read all, save only changed files, delete removed ones, never touch unreadable files), `document::Add/Remove/UpdateCommand<Library, Doc>` |
| `scene/` | Scene model, drawing, library, templates and scene animation | `Scene`, `SceneObject`, `Camera`, `SceneLibrary`, `SceneContext`, `paintScene()`, `objectAt()` (hit test), `renderCameraFrame()` (with lighting passes and `shadowTransform()`, TD-030), `Lighting` / `lightingPresets()`, `makeSceneFromTemplate()`; `sceneAtFrame()`, parallax (TD-029): `restCamera()`, `withParallax()` / `withoutParallax()`, `sceneToDraw()`; `applyObjectEdit()` / `applyCameraEdit()` (TD-017), `applyAnimationPreset()`, `addBlinks()` / `keyLook()` (TD-028), `applyCameraMove()` (TD-029), `lightingValue()` / `applyLightingEdit()` / `applyLightChange()` (light changes, TD-035), `keyFacing()` / `flippedAt()` (TD-032), `CharacterSpriteCache` (TD-018), `makeModelObject()` and `ModelSpriteCache` (TD-033) |
| `animation/` | Timeline data, independent of scenes | `anim::Animation`, `Track`, `Keyframe`, `Interpolation`, `Property`, `ease()` |
| `audio/` | Scene sound: model, decoding, mixing, devices (TD-020) | `SceneAudio` / `AudioTrack` / `AudioClip`, `AudioBuffer` (48 kHz stereo float), `decodeAudioFile()`, `WavWriter`, `mixScene()` + `limit()`, `AudioCache` (decoded sounds + waveform peaks, background decoding, LRU ≤ 1 GB), `AudioPlayer`, `AudioRecorder` |
| `render/` | Export (TD-019) | `ffmpeg::find/version/run`, `ExportSettings` / presets, `filmTiming()`, `renderFilmFrame()`, `writeFilmAudio()`, `ExportJob` (worker thread, progress, cancel, log), `makeExportInput()`; subtitles (TD-026): `filmSubtitles()`, `toSrt()` / `toVtt()`, `subtitleAt()`, `drawSubtitle()` |
| `story/` | Story → storyboard → scenes (TD-022) | `StoryDocument` / `Storyboard` / `StoryScene` / `StoryBeat` / `CastMember`; `parseStory()` (rule-based, offline; `lightForText()` for time of day); `planBuild()` (works out new characters and scenes without changing anything), `applyBuild()` (one undo macro; staging, walking to named things and the story camera, TD-031); `storyWarnings()`; AI writer (TD-027): `findLanguageModels()`, `writerRequest()`, `cleanScript()`, `StoryWriterJob` (runs the `cf_llm` helper with `QProcess`, streams text, Stop) |
| `speech/` | Text-to-speech, offline (TD-024) | `SpeechEngine` (plugin interface: voices, speak, unload), `SpeechRegistry` (all engines, thread-safe, one engine call at a time), `WindowsVoices` (SAPI 5: Desktop + OneCore voices), `VitsVoices` + `VitsTokenizer` (VITS ONNX models described by `voice.json`, ONNX Runtime C API loaded with `LoadLibrary`), `autoVoices()` / `storyVoices()`, `voiceLines()`, `SpeechJob` (worker thread), `placeSpokenLine()`, `applySpokenLines()` (one undo macro); lip sync and timing (TD-025): `loudness()`, `mouthShapes()`, `applyMouth()`, `insertTime()`, `lipSyncClip()`; mouth shapes from the words (TD-028): `mouthShapesForText()`, `frameMouthShapes()`; speech recognition (TD-026): `SpeechRecognizer` (plugin interface), `WhisperRecognizer` (whisper.cpp C API loaded with `LoadLibrary`, model header check), `toMono16k()` |
| `settings/` | User preferences (INI) | `AppSettings` |

`cf_ui/tour` (TD-034): `TourOverlay` (a see-through widget over the main window that draws a cursor, plays a list of moves, clicks, drags and captions, swallows mouse input, Faster / Skip / Esc) and `startBuildTour()` (the script that replays a Story Studio build through the real studios).

`cf_model3d` (below `cf_core`, TD-033): `model3d::Model` (meshes, materials, nodes, skins, clips, framing), `loadModel()` / `loadModelFile()`, `packAsGlb()`, `nodeMatrices()` / `posePrimitive()` (motions and skinning), `renderModel()` (software z-buffer, cartoon / soft / flat looks, outline), `ModelBuilder` and `sampleModels()`.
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
  `ThumbnailCache`, `AssetImageCache`, `QUndoStack`, `CharacterLibrary` and
  `SceneLibrary`, and destroys them in dependency order (the undo stack is
  cleared before the libraries its commands point to).
- An `AssetImportJob` refers to the project's `AssetManager`; the Asset
  Library deletes the job (cancel + wait) before it lets go of the project.

### Undo and dirty state (TD-011)

Every change that is written by **Save** goes through the project's
`QUndoStack` as a `QUndoCommand` (`ProjectMetadataCommand` and the generic
`document::Add/Remove/UpdateCommand` used by characters and scenes). Commands store whole before/after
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

### Scenes (TD-014, TD-015)

A scene is a list of objects drawn back to front (the list order *is* the
layer order) plus a background colour and a camera. Scene units are pixels
of the output video at camera zoom 1. Each object has a position (the feet
of a character, the centre of images and shapes), rotation, uniform scale,
mirror flag, opacity, visible and locked flags. The transform is always
translate → rotate → scale, so hit testing and drawing share
`objectTransform()`. `SceneContext` supplies the video size and callbacks
that look up characters and decoded images, so `cf_core` never depends on
the UI. An edit replaces the whole scene in one undo command; dragging on
the canvas previews locally and pushes one command on mouse release.

## Threading

| Work | Thread | Notes |
|---|---|---|
| UI, project and database access | Main | A SQLite connection belongs to the thread that opened it |
| Thumbnail decoding | `QThreadPool`, max 2 threads | The job receives copies of paths and never touches `Project`; results are discarded if a generation counter changed (project closed or list reloaded) |
| Autosave | Main (timer) | Writes one small JSON file |
| Asset import: copy + SHA-256 | One `QThread` per import job, low priority | `AssetManager::prepareImport()` is static and touches no database; it copies into `.cache/import/` in 1 MB chunks and checks the cancel flag between chunks (TD-016) |
| Asset import: register | Main (queued call per file) | `commitImport()` does the duplicate check, moves the staged file into `imported_assets/` and inserts the database row |
| Palette and scene thumbnails | Image palette: `QThreadPool` (1 thread); scene list: main | Scene thumbnails are 96×54 `renderCameraFrame()` images cached per modification time |
| Sound decoding | `AudioCache`'s own `QThreadPool`, max 2 threads | Result handed back with a queued call; a generation counter drops results after `clear()`; cancelled and waited for on destruction |
| Sound playback / recording | miniaudio's device thread | The callback only mixes from an immutable snapshot (replaced while the device is stopped) or copies input into a locked buffer; a 100 ms main-thread timer writes recordings to disk |
| Text-to-speech | One `QThread` per `SpeechJob`, low priority | Speaks lines one by one through `SpeechRegistry` into WAV files in `.cache/voices/`; never touches `Project`. Cancel flag checked between lines (and by SAPI every 100 ms). The main thread imports the WAVs and updates the scenes (`applySpokenLines()`). SAPI gets COM per call (MTA; the UI thread's STA is reused) |
| Export | One `QThread` per `ExportJob`, low priority | Receives copies of scenes, characters, images and decoded sounds (`ExportInput`); never touches `Project`. Pipes raw frames to `ffmpeg.exe` (blocking `QProcess` in the worker); cancel flag checked every frame; outputs written as `.part` and renamed only on success |

## UI structure

`MainWindow` holds a navigation dock (workspace list) and a
`QStackedWidget` of `Workspace` subclasses:

| Workspace | Class | State |
|---|---|---|
| Dashboard | `DashboardWorkspace` | Working |
| Character Studio | `CharacterStudioWorkspace` (+ `CharacterCanvas`, `CharacterEditorPanel`, `ColorSwatchRow`, `ExpressionEditorDialog`, `AssetPickerDialog`) | Working. The editor panel never edits directly: it emits `editRequested(after, undoText, mergeKey)` and the workspace applies it through the library, then refreshes from the library's signals, so Undo/Redo and the UI cannot get out of step. |
| Scene Studio | `SceneStudioWorkspace` (+ `SceneCanvas`) | Working. The canvas never edits the project: it emits `objectEdited` / `cameraEdited` / `itemDropped`, and the workspace applies them through `SceneLibrary`, then refreshes from the library's signals. |
| Animation Studio | `AnimationStudioWorkspace` (+ `SceneCanvas`, `TimelineWidget`, `CurveEditor`) | Working. Shows `sceneAtFrame()` of the current scene at the playhead; every edit goes through `applyObjectEdit()` / `applyCameraEdit()` and `SceneLibrary::update()`. The timeline only reports requests (move, delete, paste…); the workspace applies them. |
| Audio Studio | `AudioStudioWorkspace` (+ `AudioTimelineWidget`) | Working. The timeline reports requests (move, trim, delete); the workspace applies them with `SceneLibrary::update()`. Waveforms come from `AudioCache::peaks()`. |
| Production Studio | `ProductionStudioWorkspace` | Working. Film order is project metadata (`Project::setFilm()`, undoable); exports run as `ExportJob`s. |
| Story Studio | `StoryStudioWorkspace` | Working. The story lives in `project.json` (`Project::setStory()`, undoable; typing is stored 0.4 s after it stops and merges into one step). Building goes through `story::planBuild()` / `applyBuild()`, so the result is ordinary characters and scenes. |
| Asset Library | `AssetLibraryWorkspace` | Working |
| Settings | `SettingsWorkspace` (+ `VoicesPanel`, the voice manager) | Working |

`VoiceService` (owned by `MainWindow`) wraps the `SpeechRegistry`, follows
the voice settings and is handed to the Story Studio (cast voices, Make
Voices), the Audio Studio (Speak…, `SpeakDialog`, Voice All Lines) and
Settings. Without it (null) those controls are hidden.

Workspaces raise intents as signals (for example
`DashboardWorkspace::newProjectRequested`), and `MainWindow` runs the
interactive flow. This keeps the unsaved-changes and recovery prompts in one
place.

Theme: Fusion style + palette + one stylesheet template
(`resources/themes/base.qss`). `@token` placeholders in the template are
replaced from `ThemeColors`, and a unit test fails if any are left
unresolved.

## Planned extension points

- **Document model (Phase 2–4):** characters and scenes (done), timelines
  stored as JSON documents under their folders, loaded into memory while
  open, and edited through the project's `QUndoStack`, which also drives
  dirty state; each document type adds itself to the autosave snapshot.
- **Time:** an integer frame number at the project fps is the only time unit
  in the engine. Audio is converted at the boundary.
- **Render pipeline (Phase 5):** scene graph → QPainter (CPU) or OpenGL 3.3
  (optional) → frame queue → FFmpeg (LGPL build, loaded on demand).
- **Plugins (Phase 7):** text-to-speech uses `speech::SpeechEngine`
  (TD-024); each engine lists its voices with name, licence, size and RAM
  needs. Speech recognition uses `speech::SpeechRecognizer` (TD-026,
  whisper.cpp). The AI story writer (TD-027) runs llama.cpp in a separate
  helper program, `cf_llm.exe` (`src/llm`), so a model problem cannot close
  the editor.
