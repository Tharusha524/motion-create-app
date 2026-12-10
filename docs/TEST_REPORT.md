# Test Report

## Run: 2026-12-10 — Phase 1, version 0.1.0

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
