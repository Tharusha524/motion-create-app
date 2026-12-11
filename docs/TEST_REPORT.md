# Test Report

## Run: 2026-12-11 — Phase 3, version 0.3.0

**Environment:** Windows 10 Pro 19045, Intel i5-1135G7, 16 GB RAM, Intel
Iris Xe. MSVC 14.44, Qt 6.8.3. Project and test data on D: (HDD).

| Run | Command | Result |
|---|---|---|
| Release (RelWithDebInfo) | `ctest --preset msvc-release` | **167 / 167 passed** |
| Debug | `ctest --preset msvc-debug` (offscreen) | **165 / 165 passed** (before the 2 performance tests were added) |
| Headless UI | `QT_QPA_PLATFORM=offscreen` | All UI tests passed (28) |
| Desktop UI (real fonts) | `cf_ui_tests --gtest_filter=SceneStudio.*` | 11 / 11 passed, screenshots reviewed |
| Compiler warnings | MSVC `/W4 /permissive-` | 0 (one shadowing warning found and fixed) |

### New automated tests in Phase 3 (38)

| Suite | Tests | Covers |
|---|---|---|
| SceneModel | 6 | JSON round trip of all object kinds (pose, expression, ARGB colours, gradient); **unknown scene and object fields kept**; damaged, foreign, newer-version and unknown-kind files refused; validation limits (name, scale, coordinates, duplicate ids, 2000 objects); camera rectangle and image fitting; **every template valid at 16:9, 9:16 and 4:3, shapes only** |
| SceneRenderer | 7 | Shape bounds follow scale/rotation; **hit test picks the topmost, skips hidden and locked**; character feet anchor, image bounds, missing items detected; **camera frame pixels** (pan, opacity); missing character drawn as a red placeholder; template and busy-scene frame times |
| SceneLibrary | 9 | Add/update/remove **with undo/redo back to a clean project**; no-op edits are not undo steps; merged drag updates; natural name sort and unique names; invalid scenes refused; **save writes only changed files, deletes removed ones, reopen loads them**; damaged files skipped and never deleted; **autosave + recovery after a simulated crash**; **Save As includes unsaved scenes** and copies unreadable files; usage lookup for characters and assets |
| AssetImport | 5 | prepare + commit equals the old import; duplicates discard the staged copy; bad files and cancel leave no staged files; **background job imports 4 files + 1 error + 1 duplicate with progress**; cancel; deleting a running job waits safely and leftovers are removed on reopen; **event loop keeps running during a 256 MB import** |
| SceneStudio (UI) | 11 | Page without a project; templates menu, thumbnails, undo/redo of New Scene; **palette double-click and real drag-and-drop event place objects**; **mouse drag on the canvas = one undo step**, arrow nudges merge; **scale and rotate handles** (Shift snap); layers: order, visibility checkbox, lock blocks canvas clicks, duplicate (button and Ctrl+D), Delete key; **all property fields**, spin-box steps merge into one undo step, Fill camera, camera zoom/centre, rename, reset; **camera frame dragging**; save/reopen and missing-character warning; **background import from the Asset Library, then used in a scene**; screenshots |

Changed: `MainWindow.UnbuiltWorkspacesAreHonestPlaceholders` no longer
lists the Scene Studio. All 129 Phase 1–2 tests still pass after moving
character storage onto the shared `DocumentFileStore`.

### Measured performance (Release, D: HDD)

| Operation | Result |
|---|---|
| Night template, one 1920×1080 camera frame | 9 ms |
| Busy scene (park + 20 characters + 100 shapes), 1280×720 frame | **106 ms** — too slow for smooth dragging (KI-020) |
| Import a 256 MB file in the background | 4.4 s; the UI timer kept running (216 ticks of 20 ms, longest gap 97 ms) |
| App start, idle | Private memory 48.4 MB (Phase 2: 48.1 MB). Working set 111 MB, mostly shared Windows DLLs (shell, UI Automation); Phase 2's figure is not directly comparable |

### Manual / end-to-end checks

| Check | Result |
|---|---|
| Launch `CartoonForgeStudio.exe` 0.3.0, close via window | Title "CartoonForge Studio", exit code 0 |
| Visual review (desktop, real fonts): Scene Studio with park scene, two characters, selection handles, layer list, properties; camera at 160 % zoom with the outside area dimmed | Correct after the fixes below |

### Problems found and fixed during this run

1. Layer buttons were cut off ("F…d", "B…k") → normal buttons in two rows.
2. The canvas hint text was clipped → shorter text; details moved to tooltips.
3. A deleted object left the layer **Delete** button acting on nothing →
   selection is cleared and the button disabled (test added).
4. Window-level shortcuts do not fire in headless tests → the canvas also
   handles Ctrl+D itself (KI-026).
5. Signals that rebuild a list from inside that list's own signal could
   delete the item being reported → those edits are deferred or guarded.
6. Validation used a list for duplicate-id checks (slow at 2000 objects) →
   hash set.

### Not tested yet

- Native colour dialogs (shape colour, background) and the Import Files
  dialog: the code behind them is tested through the same functions.
- Real drag-and-drop with the mouse from the palette (the drop event itself
  is tested; Qt's drag loop cannot run in automated tests).
- Large SVG backgrounds and very large scenes (> 500 objects) on the canvas.
- Importing very large video files (> 2 GB).

---

## Previous run: 2026-12-11 — Phase 2, version 0.2.0

**Environment:** Windows 10 Pro 19045, Intel i5-1135G7, 16 GB RAM, Intel
Iris Xe. MSVC 14.44, Qt 6.8.3. Project and test data on D: (HDD).

| Run | Command | Result |
|---|---|---|
| Release (RelWithDebInfo) | `scripts\build.bat msvc-release` | **129 / 129 passed** (172 s wall time, one process per test) |
| Debug | `scripts\build.bat msvc-debug` | **129 / 129 passed** |
| Headless UI | `QT_QPA_PLATFORM=offscreen cf_ui_tests.exe` | **17 / 17 passed** |
| Compiler warnings | MSVC `/W4 /permissive-` | 0 |

### New automated tests in Phase 2 (46)

| Suite | Tests | Covers |
|---|---|---|
| CharacterModel | 11 | Unique, round-tripping option ids for all 18 option types; 10 distinct built-in expressions; JSON round trip (parts and image layers); unknown fields kept; **unknown option ids fall back to defaults**; wrong/newer format refused; validation (name, length, id, duplicate/clashing expression ids, layer scale/offset); expression fallback; accessory list rules; seeded randomizer is deterministic and varied |
| CharacterRenderer | 12 | **Every value of every body, face, hair/clothing option changes the drawing** (pairwise); every accessory and every colour changes it; **all 10 expressions look different from each other**; every eye state works with every eye style; bounds stable and growing with leg length; **poses move arms, legs and head**; image layers drawn at the right place and order (pixel check), missing image → placeholder; gallery images for review; thumbnail speed |
| CharacterLibrary | 11 | **Add/update/remove with undo/redo** back to a clean project; invalid input and no-op edits; merge of continuous edits into one undo step; sorting, search and categories; duplicate naming; **save writes files, deletes removed ones, reopen loads them**; **damaged files skipped and never deleted**; duplicate-id files; snapshot restore; **export/import across projects with images** (duplicate image reused, unique name, temp folder cleaned); tampered `.cfchar` refused without changes |
| ProjectUndo | 4 | Metadata edits undoable and drive the unsaved flag (including undo past a save); **characters autosaved and recovered after a simulated crash**; damaged character autosave changes nothing; **Save As includes unsaved characters** and copies unreadable files unchanged |
| CharacterStudio (UI) | 8 | Page without a project; New Character button, Edit → Undo/Redo through the window's actions, unsaved marker; **combo, colour swatch and accessory checkbox edits + undo/redo refresh the controls**; rename/category/empty name refused; category filter; expression preview linked between list and preview box; custom expression appears/undoes; Randomize and Duplicate; **image character with layers**, size spin box merges into one undo step, missing-image warning after asset removal; saved characters reappear after reopen |

Changed: `MainWindow.UnbuiltWorkspacesAreHonestPlaceholders` no longer
lists the Character Studio (it is now a working workspace).

### Measured performance (Release, D: HDD)

| Operation | Time |
|---|---|
| Create project | 422–1594 ms (HDD varies; includes loading the empty character library) |
| Import one 256 px PNG | 1.8–2.5 ms |
| Save | 160–919 ms |
| Open | 54–349 ms |
| Draw 100 character thumbnails (96×128) | 141–459 ms (1.4–4.6 ms each, warm vs cold) |
| App start, idle working set | 48.1 MB after 6 s (Phase 1: 42.6 MB) |

### Manual / end-to-end checks

| Check | Result |
|---|---|
| Launch `CartoonForgeStudio.exe` 0.2.0, close via window | Title "CartoonForge Studio", 48.1 MB, exit code 0 |
| Visual review: character gallery (12 random characters), all 10 expressions, Character Studio (Body tab, Hair & Clothes tab with waving pose + laughing, image character with layers) | Correct after the fixes below |

### Problems found and fixed during this run

1. Eyebrows were hidden under the hair fringe → fringe lines raised.
2. Colour swatches inherited the large button padding (only 5 of 8 fitted)
   → compact swatch style, 6 per row.
3. "New Character" button and the Category box were clipped; the preview
   expression box cut off "Laughing" → wider panels and combos.
4. The build failed with `C1069` because **C: is full**; temp files now go
   to `build\tmp` on D: (TD-013, KI-013).
5. Headless UI tests hung: the `qoffscreen` platform plugin was not
   deployed, so Qt showed a blocking error box. It is now copied next to the
   test executables (KI-019).
6. One shadowing warning (`id` parameter) fixed.

### Not tested yet

- Interactive file and colour dialogs (Import/Export `.cfchar`, From
  Images picker's "Import Images…", custom colour): the code paths behind
  them are tested through the library and picker APIs, not by clicking
  the native dialogs.
- Very large character libraries (> 500 characters).
- Large SVG artwork as image layers (only PNG tested automatically).

---

## Previous run: 2026-12-10 — Phase 1, version 0.1.0

**Environment:** Windows 10 Pro 19045, Intel i5-1135G7, 16 GB RAM, Intel
Iris Xe. MSVC 14.44, Qt 6.8.3, RelWithDebInfo build. Project and test data on
D: (5400 rpm HDD).

**Command:** `ctest --preset msvc-release`

**Result: 83 / 83 passed, 0 failed** (CTest wall time 30.7 s; each test runs
in its own process).

### Automated tests by area

| Suite | Tests | Covers |
|---|---|---|
| FileUtils | 10 | Atomic writes, size limits, SHA-256 known value, directory copy with excludes, Windows file name sanitizing (reserved names, forbidden characters, length), path containment |
| ProjectManifest / VideoSettings | 9 | Round trip, format id, damaged JSON, newer-version refusal, missing id/name, odd video sizes, preservation of unknown fields |
| ProjectDatabase | 5 | Schema creation, reopen keeps data, newer-schema refusal, backup with `VACUUM INTO` (path with apostrophe, overwrite), non-database file |
| Project | 14 | **Project creation**, standard folders, non-empty folder refusal, bad input, name sanitizing, **save + reopen**, open via project.json, backups on save, missing/foreign folders, corrupt manifest (with backup hint), missing database, **lock prevents double open**, repair of deleted folders, **Save As** (copy with assets and unsaved changes; original unchanged), Save As into itself refused |
| CrashRecovery / AutosaveService | 6 | **Simulated crash → recover → save clears recovery**, discard, autosave from a different project refused, writes only when dirty, timer-driven autosave, detaching stops autosave |
| ProjectManager | 6 | Create/open/close lifecycle and recent list, reopening the current project is a no-op, failed open keeps the current project, Save As switches to the copy, close discards autosave while destruction keeps it, autosave interval follows settings |
| AssetManager | 12 | **Import** (copy + metadata), duplicate detection, same name with different content, unsupported/missing/folder refusal, categories, **missing-file detection** and restore by re-import, relocate (and wrong-type refusal), remove, search/filter (LIKE wildcards escaped), rename validation, persistence across reopen, paths escaping the project treated as missing |
| ThumbnailCache | 4 | Aspect-preserving downscale, no upscaling, disk cache reused after source deletion, invalid image |
| AppSettings | 6 | Defaults, persistence, clamping, invalid video ignored, recent list order/dedupe (case-insensitive)/cap, change signals |
| MemoryMonitor | 1 | Working set, peak and total RAM are reported |
| PerformanceSmoke | 1 | Timings below (limits set about 5× higher to catch large regressions only) |
| MainWindow (UI) | 6 | All 9 workspaces in order, navigation, **planned workspaces contain no buttons**, title/dirty/dashboard follow the project lifecycle, asset library import + duplicate + unsupported file + background thumbnails written to cache, theme switching |
| Theme (UI) | 3 | No unresolved stylesheet tokens, text/background contrast, palette applied |

### Measured performance (PerformanceSmoke, D: HDD)

| Operation | Time |
|---|---|
| Create project | 896 ms |
| Import 20 × 256 px PNG | 36 ms total (1.8 ms each) |
| List assets | < 1 ms |
| Save | 473 ms (atomic manifest write + database backup) |
| Close | 387 ms (WAL checkpoint) |
| Open | 139 ms |

Before TD-007 (default rollback journal), one asset import took about 300 ms.

### Manual / end-to-end checks

| Check | Result |
|---|---|
| Launch `CartoonForgeStudio.exe` | Window "CartoonForge Studio" shown; **42.6 MB** working set after 6 s |
| Close via window close | Exit code 0; log shows start and exit lines |
| Open a project from the command line, where a hand-made project has a leftover `.autosave` (crash state) | "Recover Unsaved Changes" dialog shown over "Crash Test — CartoonForge Studio"; missing standard folders recreated |
| Kill the process (stale `.cartoonforge.lock`), then relaunch | Project opens normally (no "already open" error); recovery offered again |
| Visual review of screenshots (dashboard empty/with project, asset library, settings dark, dashboard light) | Layout correct after fixes (see below) |

### Problems found and fixed during this run

1. `NOT NULL constraint failed: assets.tags`: a null `QString` binds as SQL
   NULL in Qt 6. Fixed by binding empty strings (9 asset tests had failed).
2. Unresolved `@` token in the stylesheet comment, caught by a theme test.
3. Asset import took about 300 ms per file on the HDD. Fixed with WAL
   (TD-007).
4. Visual issues: clipped "Show File" button, invisible checkbox and spin-box
   indicators, thumbnail labels misaligned, unnecessary horizontal
   scrollbars. All fixed and re-checked in screenshots.

### Not tested yet

- Debug preset build
- Headless UI test run (`QT_QPA_PLATFORM=offscreen`)
- Interactive dialogs (New Project, Properties, Save As, file pickers):
  exercised indirectly through the core API, not by automated UI clicks
- Low-memory conditions, network drives, read-only folders
- Intel Quick Sync and video export (Phase 5)
