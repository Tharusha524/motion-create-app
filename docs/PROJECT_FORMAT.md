# CartoonForge Project Format

Current versions: **manifest format 1**, **database schema 1**.
Defined in `src/core/project/ProjectFormat.h`.

A project is a folder:

```
<Project Name>/
├── project.json          manifest (metadata, format version)
├── project.json.bak      manifest from the previous save
├── project.db            SQLite database (assets; later characters, scenes…)
├── project.db-wal/-shm   SQLite WAL files, present only while open
├── .cartoonforge.lock    held while the project is open
├── .autosave/            recovery snapshot of unsaved changes
├── .backup/project.db.bak database copy made on each save
├── .cache/thumbnails/    regenerable preview images
├── characters/  scenes/  backgrounds/  animations/  audio/  renders/
└── imported_assets/
    ├── images/  vector/  audio/  video/
```

Folders starting with `.` are internal. `.cache` can be deleted at any time.

## project.json (format 1)

```json
{
  "format": "cartoonforge-project",
  "formatVersion": 1,
  "appVersion": "0.1.0",
  "id": "8d1f6c1e-6a52-4b8e-9a7b-3f1c2d0e9b11",
  "name": "Lost in the Jungle",
  "description": "",
  "createdUtc": "2026-12-10T10:00:00.000Z",
  "modifiedUtc": "2026-12-10T10:05:00.000Z",
  "video": { "width": 1920, "height": 1080, "fps": 24 }
}
```

Rules:

- `format` must be `cartoonforge-project`.
- `formatVersion` newer than the application supports → the project is
  refused with an "update the application" message. Older versions are
  migrated in memory (`ProjectManifest.cpp`, `migrate()`) and written in the
  new format on the next save.
- `id` is a UUID, kept for the life of the project; "Save As" makes a new one.
- `video.width`/`height`: 16–8192, even numbers (required by H.264);
  `fps`: 1–120. The animation engine will count time in whole frames at
  this rate.
- **Unknown top-level fields are preserved** when saving, so data added by a
  newer build is not dropped by an older one.
- Written atomically (temporary file + rename).

## project.db (schema 1)

The schema version is stored in `PRAGMA user_version`. Opening a database
with a newer version is refused. Older schemas are migrated inside a
transaction (`ProjectDatabase::applyMigration`). Journal mode is WAL
(TD-007).

```sql
CREATE TABLE assets (
  id           TEXT PRIMARY KEY,         -- UUID
  name         TEXT NOT NULL,
  category     TEXT NOT NULL,            -- image | vector | audio | video
  rel_path     TEXT NOT NULL UNIQUE,     -- e.g. imported_assets/images/tree.png
  sha256       TEXT NOT NULL,            -- duplicate detection
  size_bytes   INTEGER NOT NULL,
  source_path  TEXT NOT NULL DEFAULT '', -- original location (local only)
  imported_utc TEXT NOT NULL,            -- ISO-8601 UTC
  favorite     INTEGER NOT NULL DEFAULT 0,
  tags         TEXT NOT NULL DEFAULT ''  -- comma-separated, lower-case
);
```

Asset rows are written immediately. They are not part of the manual
"Save" (TD-006). A stored `rel_path` that resolves outside the project
folder is treated as missing, never followed.

## Saving, autosave and recovery

| Event | What happens |
|---|---|
| Save | `project.json` → `project.json.bak`; new `project.json` written atomically; `project.db` copied to `.backup/` with `VACUUM INTO`; `.autosave/` deleted |
| Autosave timer (default 2 min, only when unsaved changes exist) | Snapshot written to `.autosave/project.json` |
| Close / open another project | The user has chosen Save or Don't Save; `.autosave/` is deleted |
| Crash | `.autosave/` remains → next open offers **Recover** or **Discard** |
| Save As | Folder copied (excluding lock, autosave, backup, cache and WAL files), database copied with `VACUUM INTO`, new id and name written, copy opened |

In format 1 only the manifest has unsaved state. Later phases will add
their editable documents (scenes, characters, timelines) to the same
autosave and recovery mechanism.

## Compatibility policy

- Bump `kCurrentFormatVersion` / `kCurrentSchemaVersion` for every
  incompatible change and add a migration step. Never edit an existing step.
- Add a test that opens a project from each older version.
