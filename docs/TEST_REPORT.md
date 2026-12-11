# Test Report

## Run: 2026-12-11 — Phase 2, version 0.2.0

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
