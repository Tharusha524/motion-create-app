# Technical Decisions

Format: context → decision → consequences. Newest at the bottom.

## TD-001 — Qt 6.8.3 Widgets, dynamically linked (2026-12-10)
**Context:** The app needs a desktop UI framework. Qt 6.8.3 (MSVC 2022 kit)
was already installed on the target machine. Qt is LGPL-3.0 for the modules
used.
**Decision:** Use Qt Widgets (not Qt Quick) for the editor UI, linked
dynamically against the official shared Qt build. Use only LGPL modules:
Core, Gui, Widgets, Sql, Svg and Concurrent. Qt Test is used by tests only.
**Consequences:** LGPL compliance is satisfied by shipping Qt DLLs unmodified,
the licence texts, a source offer, and a Help → About Qt entry. GPL-only Qt
modules (for example Qt Charts or Qt Virtual Keyboard in the open-source
edition) must not be added without approval. Widgets suit dense editor UIs
and run well on Iris Xe.

## TD-002 — MSVC + Ninja + CMake presets (2026-12-10)
**Decision:** Build with MSVC 14.44 (VS 2022 Build Tools), CMake ≥ 3.25 and
Ninja, through `CMakePresets.json` and `scripts/build.bat`. Tool paths are
configurable with `CF_QT_DIR` and `CF_VS_DIR`.
**Consequences:** Qt's MSVC kit matches the compiler ABI.
`windeployqt` runs after each build so executables start straight from
`build/<preset>/bin`.

## TD-003 — GoogleTest for tests, QSignalSpy for signals (2026-12-10)
**Decision:** GoogleTest 1.15.2 (BSD-3-Clause), fetched with FetchContent and
pinned by SHA-256. It can also come from a local archive (`CF_GTEST_ARCHIVE`),
because the network on the dev machine is very slow. `QSignalSpy` from
Qt Test is used to check signals.
**Consequences:** Test-only dependencies are never shipped. Each test runs as
its own CTest process (`gtest_discover_tests`, PRE_TEST discovery).

## TD-004 — Project = folder with JSON manifest + SQLite database (2026-12-10)
**Decision:** `project.json` holds human-readable, versioned metadata, and
`project.db` (SQLite) holds indexed collections (assets now; characters and
scenes later). Imported files are **copied into** the project folder.
**Consequences:** Projects are self-contained and portable (copy the folder),
diff-friendly where it matters, and fast to query. The cost is duplicate disk
usage for imported files, which is accepted for robustness. See
PROJECT_FORMAT.md.

## TD-005 — Autosave writes a separate recovery copy (2026-12-10)
**Decision:** Autosave never overwrites the user's saved project. It writes
`.autosave/project.json` when there are unsaved changes, and the folder is
deleted on save or on a deliberate close. On open, an existing autosave means
the previous session ended unexpectedly, so the user is offered Recover or
Discard. `QLockFile` (stale time 0, dead-process detection) prevents the same
project being opened twice and recovers automatically after a crash.
**Consequences:** No surprise overwrites, and recovery is tested at both the
unit and end-to-end level. Each editor added later must add its unsaved state
to the autosave snapshot.

## TD-006 — Asset operations are committed immediately (2026-12-10)
**Context:** Importing copies a file into the project folder at once, so
treating the database row as "unsaved" would leave the folder and database
inconsistent after Don't Save.
**Decision:** Asset import, removal, tagging, favourites and renaming are
written to `project.db` immediately. They are not part of manual Save, and
they do not set the dirty flag.
**Consequences:** Simple and consistent. Undo for asset operations (Phase 3)
must be implemented as compensating actions.

## TD-007 — SQLite WAL with synchronous=NORMAL (2026-12-10)
**Context:** Projects default to D:, which on the target laptop is a 5400 rpm
HDD (Seagate ST1000LM024). A synced write takes about 70 ms there. In
SQLite's default rollback-journal mode each transaction needs several syncs,
so measured asset imports took about 300 ms each.
**Decision:** Open project databases with `journal_mode=WAL` and
`synchronous=NORMAL`.
**Consequences:** Import dropped to about 1.8 ms per file (measured, see
TEST_REPORT). The database cannot be corrupted by an application crash. After
a power loss the most recent transactions may roll back. `-wal` and `-shm`
files exist while a project is open; "Save As" and backups use `VACUUM INTO`,
which produces a consistent single file.

## TD-008 — H.264 export path stays LGPL-clean (2026-12-10, for Phase 5)
**Context:** libx264 is GPL. The FFmpeg 8.1 build on the dev machine is an
LGPL shared build (`--disable-libx264`) that offers `h264_mf` (Windows Media
Foundation), `h264_qsv` (Intel Quick Sync) and `libopenh264`. Cisco's
OpenH264 patent licence covers only Cisco-distributed binaries, and in this
build OpenH264 is compiled into `avcodec`.
**Decision (proposed):** Default MP4 encoder is `h264_mf`, using the encoder
built into Windows. Offer `h264_qsv` when Intel Quick Sync is detected. Do
not ship a build with OpenH264 compiled in. Load FFmpeg DLLs dynamically and
only when exporting.
**Consequences:** To be confirmed in Phase 5 after testing `h264_mf` quality
and speed on Iris Xe and reviewing licence obligations.

## TD-009 — Unbuilt workspaces are information pages, not mock UIs (2026-12-10)
**Decision:** Workspaces from later phases appear in navigation as
`PlannedWorkspace` pages. These describe what is coming and in which phase,
and contain **no** buttons. A UI test enforces this.
**Consequences:** Users and testers never meet controls that do nothing.

## TD-010 — Data locations (2026-12-10)
**Decision:**
- Default projects folder: `D:\CartoonForge\Projects` when a writable D:
  exists, otherwise `Documents\CartoonForge Projects`. It is configurable.
- Settings: `%APPDATA%\CartoonForge\CartoonForge Studio.ini` (a few KB).
- Logs: `%LOCALAPPDATA%\CartoonForge\CartoonForge Studio\logs`, rotated at
  2 MB (at most about 4 MB).
- Test data: inside the build tree.

**Consequences:** Large data stays off the nearly full C: drive. Only small
settings and log files live on C:.

## TD-011 — Characters as JSON files in memory; undo stack drives "unsaved" (2026-12-11)
**Context:** Phase 2 needs undo/redo, autosave of editor state and a
character format. The Phase 1 plan was to index characters in `project.db`
(schema 2).
**Decision:** Characters are stored as one JSON file each in `characters/`
and fully loaded into memory on open (they are small: about 2 KB each). No
database index for now, so the schema stays at 1. All edits go through the
project's `QUndoStack`; commands keep complete before/after copies.
"Unsaved changes" = the stack is not at its clean index, or a recovery was
just applied. Autosave writes a snapshot of all characters to
`.autosave/characters.json` before the manifest.
**Consequences:** Undo back to the saved state makes the project clean
again. Files are readable, diff-friendly and easy to recover by hand; a
damaged file affects only one character (it is skipped, never deleted).
Opening very large libraries (thousands of characters) would read many
files; an index can be added later through a schema migration without
changing the files.

## TD-012 — Procedural vector parts drawn with QPainter (2026-12-11)
**Context:** Characters need many interchangeable, recolourable parts, and
the project must not include copyrighted artwork.
**Decision:** All built-in parts (head shapes, bodies, eyes, brows, noses,
mouths, hair, clothing, shoes, accessories, expression extras) are original
shapes generated in code (`CharacterRenderer.cpp`) instead of SVG files.
Joint angles (`Pose`) are applied during drawing.
**Consequences:** No third-party art and no licence questions; every colour
is a parameter; output is resolution-independent and fast (about 4.6 ms per
thumbnail). Adding a part means writing drawing code, not drawing a file.
Tests check that every option and expression changes the image.

## TD-013 — Build temp files on D: (2026-12-11)
**Context:** The C: drive became full and MSVC failed with
`C1069: cannot read compiler command line` (it writes temp files to %TEMP%).
**Decision:** `scripts\build.bat` sets `TEMP`/`TMP` to `build\tmp` (or
`CF_TEMP`). Test executables also get the `qoffscreen` platform plugin so UI
tests can run headless (`QT_QPA_PLATFORM=offscreen`).
**Consequences:** Builds no longer depend on free space on C:.

## TD-014 — Scenes as JSON documents; whole-scene undo (2026-12-11)

**Decision:** Each scene is one `scenes/<id>.json` file, loaded into memory
with the project, exactly like characters (TD-011). Storage and undo code
was moved out of `CharacterLibrary` into a shared `DocumentFileStore` and
generic `document::Add/Remove/UpdateCommand` templates that both libraries
use. An undo command stores the whole scene before and after the edit.

**Why:** One proven path for saving, autosave, recovery and Save As instead
of a second copy. Whole-scene snapshots are simple and cannot get out of
step; a scene with 100 objects is about 40 KB of JSON, so even 500 undo
steps stay small. Objects keep their list position as layer order, so
reordering is just a list move.

**Alternatives:** per-object commands (smaller, but many command types and
ordering bugs); scenes in SQLite (harder to diff, back up and merge, and a
second persistence path).

## TD-015 — Custom QPainter canvas instead of QGraphicsView (2026-12-11)

**Decision:** `SceneCanvas` is a plain `QWidget` that draws the scene with
the same `paintScene()` used for thumbnails and (later) video frames, and
does its own hit testing with `objectAt()` and handle maths.

**Why:** One drawing path for editor, thumbnails and export, so what you
see is what renders. The scene data stays the single source of truth (no
mirrored `QGraphicsItem` tree to keep in sync with undo). Characters are
already procedural `QPainter` drawings. Scenes are small (tens to hundreds
of objects), so redrawing everything is fast enough (see TEST_REPORT).

**Trade-off:** no built-in spatial index or item caching; if very large
scenes become slow, add per-object picture caching or a BSP index (KI-020).

## TD-016 — Asset import split into a worker "prepare" and a main-thread "commit" (2026-12-11)

**Decision:** `AssetManager::prepareImport()` (static, no database) copies
the source file into `.cache/import/<uuid>.part` and computes SHA-256 in
the same pass, 1 MB at a time, checking a cancel flag between chunks.
`AssetImportJob` runs it on one low-priority `QThread` and posts each
result to the main thread, where `commitImport()` checks for duplicates,
renames the staged file into `imported_assets/` (same volume, instant) and
inserts the database row. The synchronous `importFile()` is now
`prepare` + `commit`, so both paths share the code.

**Why:** The source file is read once (before: once to hash, once to
copy), the SQLite connection stays on its thread, and the UI never waits on
disk. A crash mid-import leaves only a `.part` file in the cache, which is
deleted the next time the project opens.

**Trade-off:** a duplicate is detected only after it has been copied (the
copy is then deleted). Acceptable: duplicates are rare and the window
stays responsive.


## TD-017 — Animation stored inside each scene; base values + tracks (2026-12-11)

**Decision:** a scene's animation (`anim::Animation`) is a field of the
scene document (`"animation"` in `scenes/<id>.json`, scene format 2), not a
separate timeline file. Object fields stay the *base* values; a track
overrides one value over time. `sceneAtFrame()` applies all tracks to a copy
of the scene, and every view (Animation Studio, Scene Studio at frame 0,
future export) draws that copy with the existing renderer.

**Why:** the scene already has whole-document undo, autosave, recovery and
Save As (TD-014), so animation gets all of them for free; deleting or
duplicating an object can move its tracks in the same undo step; and old
format 1 files simply have no tracks. A separate file would need its own
consistency rules with the scene.

**Editing rule:** an edit made while viewing a frame is turned back into a
new base scene by `applyObjectEdit()` / `applyCameraEdit()`: keyed values
get a key at that frame; unkeyed values get a new track only with Auto-key
(plus a key at frame 0 holding the old value, so earlier frames do not
change), otherwise the base changes.

**Trade-off:** each edit snapshots the whole scene for undo. Scenes are
small (tens of KB with thousands of keys), so this is fine; revisit if
scenes reach megabytes.

## TD-018 — Character sprite cache for the editing canvas (2026-12-11)

**Decision:** `CharacterSpriteCache` keeps ready-drawn images of characters,
keyed by character id + version, expression, pose and the on-screen scale
rounded up to a quarter octave. An image is cached only the second time the
same key is drawn (LRU, 64 MB default, images up to 2048 px). The canvas
uses it; final video frames are drawn directly.

**Why:** vector characters were about 85 % of the frame cost (KI-020: park 3.9 ms, 20 characters 51 ms, 100 shapes 4.5 ms). With the
cache, 20 characters draw in 6.7 ms instead of 54 ms per frame (12 MB).
Caching on the second draw means animation playback, where poses change
every frame, does not fill the cache with images used once.

**Trade-off:** rounding the scale up means a cached image can be slightly
larger than needed; it is drawn scaled down, so quality is unchanged.
