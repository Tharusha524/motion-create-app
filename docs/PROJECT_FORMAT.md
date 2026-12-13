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
│   ├── characters.json   all characters (snapshot)
│   ├── scenes.json       all scenes (snapshot)
│   └── project.json      manifest (written last: marks a complete autosave)
├── .backup/project.db.bak database copy made on each save
├── .cache/thumbnails/    regenerable preview images
├── .cache/import/        files being imported (deleted when the project opens)
├── .cache/recordings/    microphone takes while recording (moved into the library when stopped)
├── characters/<id>.json  one file per character (format 1, see below)
├── scenes/<id>.json      one file per scene (scene format 4, or 5 with 3D models; see below)
├── renders/              exports (MP4, GIF, PNG frames, WAV) and renders/logs/
├── backgrounds/  animations/  audio/
└── imported_assets/
    ├── images/  vector/  audio/  video/  models/   (models: always .glb, TD-033)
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
  "video": { "width": 1920, "height": 1080, "fps": 24 },
  "film": {                                  // optional (Phase 5); absent = all scenes in Scenes-list order
    "order": ["<scene id>", "<scene id>"],   // play order; scenes not listed follow at the end
    "excluded": ["<scene id>"]               // left out of the film export
  },
  "episodes": [                              // optional (TD-050); absent = only the whole film
    { "id": "<uuid>", "name": "Episode 1",
      "scenes": ["<scene id>", "<scene id>"] }  // play order; only these scenes are in it
  ],
  "story": {                                 // optional (Phase 6); absent = no story yet
    "text": "Scene 1: The park\nMia waves. …",   // the written story, up to 200 000 characters
    "storyboard": {
      "scenes": [
        { "title": "The park", "setting": "park",  // scene template id: blank, park, night, room, beach
          "characters": ["Mia", "Leo"],
          "scene": "<scene id>",                // the scene built from it (absent = not built)
          "beats": [
            { "kind": "action", "character": "Mia", "text": "Mia waves.",
              "motion": "wave", "seconds": 2 },
            { "kind": "dialogue", "character": "Leo", "text": "Hi!", "motion": "talk",
              "expression": "happy", "seconds": 1.4, "withPrevious": true },
            { "kind": "narration", "text": "It was spring.", "seconds": 2.1 },
            { "kind": "action", "character": "Mia", "text": "Mia climbs.", "seconds": 1,
              "note": "No motion for “climbs”; Mia stays still." } ] } ],
      "cast": [ { "name": "Mia", "character": "<character id>",   // absent = make a new character
                  "voice": "windows:HKEY_…\\MSTTS_V110_enUS_ZiraM" },  // optional (0.7); absent = automatic
                { "name": "Leo" } ]
    },
    "narratorVoice": "vits:voice-si-roshan"  // optional (0.7); absent = the default voice
  }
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
  `fps`: 1–120. Animation time is counted in whole frames at this rate.
- `story` (TD-022): `kind` is `action`, `dialogue` or `narration`;
  `motion` is a motion preset id, `expression` an expression id; `seconds`
  0.25–60; `withPrevious` = starts together with the moment before;
  `lightChange` (since 0.8.8, TD-035) = a light change id (`light-sunrise`,
  `light-day`, `light-sunset`, `light-night`, `light-off`, `light-on`,
  `light-plain`), absent = none. Limits:
  200 scenes, 500 moments per scene, 100 cast names (unique, ignoring case),
  2000 characters of text per moment, each built scene used once. Changing
  the story is an undoable step. A `story` this build cannot read is kept
  unchanged in the file and the Story Studio starts empty. Voice ids
  (`voice`, `narratorVoice`, 0.7) name a voice of this computer:
  `windows:<SAPI token id>` or `vits:<folder name>`; a voice that is not
  installed is treated as automatic. Older builds ignore them.
- `film` is written only when the order was changed or a scene excluded.
- `episodes` is written only when the project has episodes. An entry
  without an id, or with an id used before, is skipped when opening; a
  missing name becomes "Episode N". Ids of deleted scenes are ignored.
  Ids of deleted scenes are ignored. Changing it is an undoable step.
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

## characters/<id>.json (character format 1)

One JSON file per character, named after its id. Characters are kept in
memory while the project is open and written on **Save** (only changed
files are rewritten; files of deleted characters are removed on Save).
Defined in `src/core/character/Character.h`.

```json
{
  "format": "cartoonforge-character",
  "formatVersion": 1,
  "id": "3f0c…",                     // UUID
  "name": "Mila",
  "category": "Heroes",              // free text, may be empty
  "kind": "parts",                   // parts | image
  "createdUtc": "…", "modifiedUtc": "…",
  "defaultExpression": "happy",      // built-in id or a custom expression id
  "design": {                        // used when kind = parts
    "head": "round", "body": "regular", "legs": "regular", "hands": "mitten",
    "skin": "#f2c9a0", "eyes": "round", "eyeColor": "#5b3a29",
    "brows": "thin", "nose": "button", "mouth": "medium",
    "hair": "short", "hairColor": "#4a2f1e",
    "top": "tshirt", "topColor": "#4f8cff",
    "bottom": "pants", "bottomColor": "#2e3a59",
    "shoes": "sneakers", "shoeColor": "#e54b4b",
    "accessories": ["glasses"], "accessoryColor": "#ffc107"
  },
  "layers": [                        // used when kind = image, back to front
    { "assetId": "…", "name": "Body", "offsetX": 0, "offsetY": 0, "scale": 1.0 }
  ],
  "expressions": [                   // custom expressions only
    { "id": "custom-1a2b3c4d5e6f", "name": "Wink",
      "eyes": "happy", "brows": "raised", "mouth": "smirk", "extras": ["blush"] }
  ]
}
```

Rules:

- Option values are stable string ids. An **unknown id falls back to the
  default** for that option, so a file from a newer version still opens.
  Unknown top-level fields are preserved.
- A newer `formatVersion` is refused for that file only.
- Built-in expression ids: `neutral, happy, sad, angry, surprised, scared,
  laughing, crying, confused, sleeping`.
- Image layers: the bottom centre of the image sits at (`offsetX`,
  `offsetY`) in character units (y grows downward, 0 = ground). `scale` 1.0
  = 400 units tall (the standard character height); allowed 0.05–4.0.
- A file that cannot be read is **skipped with a warning and never changed
  or deleted**. Save As copies it unchanged.

### .cfchar export files

One JSON file: `{"format": "cartoonforge-character-export",
"formatVersion": 1, "character": {…}, "images": [{"assetId", "name",
"fileName", "sha256", "data": base64}]}`. On import every image is checked
against its SHA-256 before anything changes, added to the Asset Library
(duplicates reused), and the character gets a new id and, if needed, a
unique name.

## scenes/<id>.json (scene format 4; 5 with 3D models)

```jsonc
{
  "format": "cartoonforge-scene",
  "formatVersion": 4,
  "id": "3b0c…",                     // UUID, also the file name
  "name": "Park walk",               // 1–100 characters
  "background": "#eef3fa",
  "camera": { "center": [640, 360], "zoom": 1.0 },   // zoom 0.1–10
  "lighting": { "tint": "#5069be", "tintAmount": 0.4, "brightness": 0.8,   // optional (0.8.2)
                "shadows": true, "shadowAngle": -25, "shadowLength": 0.9, "shadowOpacity": 0.22 },
  "weather": { "kind": "rain", "amount": 0.6, "wind": 0.3 },   // optional (0.8.21)
  "effects": { "glow": 0.4, "blur": 0 },                        // optional (0.8.21)
  "transition": { "kind": "fade", "seconds": 0.5 },             // optional (0.8.21)
  "createdUtc": "2026-12-11T10:00:00.000Z",
  "modifiedUtc": "2026-12-11T10:05:00.000Z",
  "objects": [                       // back to front = layer order
    { "id": "…", "name": "Mia", "kind": "character", "ref": "<character id>",
      "position": [480, 640], "rotation": 0, "scale": 0.99, "flipped": false,
      "opacity": 1, "visible": true, "locked": false,
      "depth": 0.4,                  // optional (0.8.1): parallax 0–3, absent = 1
      "shadow": true,                // optional (0.8.2): casts a shadow; absent = true for characters only
      "glow": 0.8,                   // optional (0.8.2): 0–1, the object is a light
      "expression": "happy",         // optional; empty = character's default
      "pose": { "rightShoulder": 90, "bodyOffset": [0, 0] } },   // optional, non-zero joints only
    { "id": "…", "name": "Tree", "kind": "image", "ref": "<asset id>",
      "position": [900, 360], "rotation": 0, "scale": 1, "size": [300, 500], … },
    { "id": "…", "name": "Sky", "kind": "shape", "shape": "rectangle",
      "fill": "#ff7ec8f8", "fill2": "#ffd6f0ff",   // ARGB; fill2 = optional bottom colour of a vertical gradient
      "position": [640, 220], "size": [1536, 648], … },
    { "id": "…", "name": "Robot", "kind": "model", "ref": "<model asset id>",   // format 5 (0.8.5)
      "position": [640, 518], "size": [192, 324], …,
      "model": { "yaw": 90, "pitch": 15, "clip": "Wave",     // optional; absent values = 0, 0, standing still
                 "style": "soft", "outline": false } }       // style: toon (absent), soft, flat; outline absent = true
  ],
  "animation": {                     // optional (format 2); absent = no animation
    "duration": 120,                 // frames at the project fps, 1–100000
    "tracks": [
      { "target": "<object id>", "property": "x",
        "keys": [ { "f": 0, "v": 480 },                       // default curve: ease-in-out
                  { "f": 24, "v": 900, "i": "linear" },
                  { "f": 48, "v": 700, "i": "bezier", "b": [0.25, 0.1, 0.25, 1.0] } ] },
      { "target": "<object id>", "property": "expression",
        "keys": [ { "f": 0, "t": "happy" }, { "f": 30, "t": "sad" } ] },
      { "target": "camera", "property": "cameraZoom", "keys": [ … ] },
      { "target": "light", "property": "lightBrightness", "keys": [ … ] }   // since 0.8.8 (TD-035)
    ]
  },
  "audio": [                         // optional (format 3); absent = silent scene
    { "id": "…", "name": "Voice", "volume": 1.0, "muted": false,
      "clips": [
        { "id": "…", "asset": "<audio asset id>", "name": "hello",
          "start": 24,               // scene frame where the clip starts
          "in": 250,                 // ms skipped at the start of the file (trim)
          "length": 1800,            // ms played
          "volume": 1.0,             // 0–2 (200 %)
          "fadeIn": 100, "fadeOut": 300,   // ms, linear; together ≤ length
          "muted": false },
        { "id": "…", "name": "Mia: Hello!", "start": 36, "length": 1500,  // no "asset": placeholder (format 4)
          "speaker": "Mia", "line": "Hello!" },        // the spoken line (0.7; no speaker = narrator)
        { "id": "…", "asset": "<audio asset id>", "name": "Mia: Hi", "start": 80, "length": 900,
          "speaker": "Mia", "line": "Hi", "voice": "windows:…" }  // sound made by a voice (0.7)
      ] }
  ]
}
```

Rules:

- Units are pixels of the output video at camera zoom 1; y grows downward.
  The camera shows a `video width / zoom` × `video height / zoom` rectangle
  centred on `camera.center`.
- `position` is the feet of a character and the centre of an image or
  shape. Drawing order: translate to `position`, rotate by `rotation`
  degrees (clockwise), scale by `scale` (mirrored horizontally if
  `flipped`). A 3D model's `position` is the centre of its box; the model
  stands on the bottom edge of the box and may reach a quarter of the box
  beyond it while it moves (TD-033).
- Shapes: `rectangle`, `rounded-rect`, `ellipse`, `triangle`. Images and
  shapes need a `size` (> 0, ≤ 20000); characters do not. So do 3D models
  (`pitch` −80…80; `shadow` defaults to true for models, as for characters).
- Limits: 2000 objects, scale 0.01–20, coordinates within ±100000. Object
  ids must be unique within the scene. A file that breaks a limit is skipped
  with a warning (and kept unchanged), like a damaged file.
- An object whose character or asset no longer exists is kept and drawn as a
  red placeholder, so restoring the item brings it back.
- Unknown fields (scene and object level) are preserved. A newer
  `formatVersion` is refused for that file only. A scene with a 3D model is
  written as format 5 (so older builds refuse it instead of failing on the
  unknown kind); a scene without one is still written as format 4.
- **Animation.** The object fields above are the *base* values. A track
  overrides one value over time: before its first key the first value
  holds, after its last key the last value holds. Format 1 files (no
  `animation`) open unchanged.
  - Properties: `x`, `y`, `rotation`, `scale`, `opacity` (any object);
    `headTilt`, `leftShoulder`, `leftElbow`, `rightShoulder`, `rightElbow`,
    `leftHip`, `leftKnee`, `rightHip`, `rightKnee`, `bodyX`, `bodyY`,
    `mouthOpen`, `blink`, `lookX`, `lookY`, `expression`, `mouthShape`
    (characters); `cameraX`, `cameraY`,
    `cameraZoom` (target `camera`); since 0.8.4 also `flipped` (any object,
    0 = as placed, 1 = mirrored; always stepped, TD-032); since 0.8.5
    `modelYaw`, `modelPitch` and `modelClip` (3D models; `modelClip` keys
    hold the motion name in `t` and always step; the motion starts at the
    key that changes it and repeats, TD-033).
  - A key's `i` is the curve to the next key: `step`, `linear`, `ease-in`,
    `ease-out`, `ease-in-out` (default, omitted) or `bezier` with `b` =
    CSS-style control points `[x1, y1, x2, y2]`. `expression` and
    `mouthShape` keys hold text (`t`) and always step; `flipped` keys
    always step too.
  - **Face (0.8.0, TD-028).** A character's `pose` may also hold
    `mouthShape` (`a`, `e`, `o`, `u`, `f`, `m`; absent = automatic),
    `blink` (0–1) and `lookX` / `lookY` (−1–1); only non-default values are
    written. Bad values are corrected on load. Older builds ignore these
    keys and the new properties (no format change).
- **Story scene light and camera (0.8.3, TD-031).** A storyboard scene may
  have `"light"` (a lighting preset id: `day`, `morning`, `evening`,
  `night`, `indoor`; absent = the background's own) and `"camera":
  "still"` (absent = the camera follows the story). Older builds ignore
  them.
- **Depth (0.8.1, TD-029).** An object's optional `depth` (0–3, default 1,
  written only when not 1) sets how much it follows camera moves away from
  the camera at frame 0. Values outside 0–3 are clamped on load. Older
  builds ignore it (no format change).
- **Effects (0.8.21, TD-047).** `weather.kind` is `none`, `rain`, `snow`,
  `leaves`, `sparkles`, `fog`, `smoke` or `dust`; `amount` 0–1, `wind`
  −1–1. `effects.glow` and `effects.blur` 0–1. `transition.kind` is
  `cut`, `fade`, `dissolve`, `wipe-left` or `wipe-right`; `seconds` 0–5.
  Each is written only when set; unknown kinds read as none / cut and
  values are clamped. Older builds keep them as unknown fields (no format
  change). Story scenes may have `"weather"` (a kind id).
- **Lighting (0.8.2, TD-030).** `lighting` is written only when it is not
  the default (no tint, brightness 1, no shadows). Ranges: `tintAmount`
  0–1, `brightness` 0.2–1.5, `shadowAngle` −80–80 degrees (0 = straight
  back, positive = to the right), `shadowLength` 0.1–2, `shadowOpacity`
  0–1; values outside are clamped and a bad `tint` is dropped. Objects:
  `shadow` is written only when it differs from the default for the kind
  (characters cast shadows); `glow` 0–1 only when above 0. Older builds
  ignore these keys (no format change).
  - Limits: 5000 tracks, 20000 keys per track, one key per frame. Tracks
    whose object was deleted are removed with it.
- **Audio (format 3).** Tracks are mixed together (clip volume × track
  volume, then a soft limiter). Sound after the scene's last frame is not
  heard. Limits: 32 tracks, 1000 clips per track, start 0–100000 frames,
  clip length up to 6 hours, unique ids. A clip whose sound asset is missing
  is kept and stays silent. Format 1 and 2 files open unchanged; the
  `audio` key is written only when the scene has sound.
- **Placeholders (format 4).** A clip without `asset` marks where a line
  will go (made by the Story Studio). It plays nothing, is left out of
  exports without a warning, and a recording made while it is selected
  replaces it. Format 3 files open unchanged.
- **Lines (0.7).** `speaker` and `line` (up to 2000 characters) tell who
  says what; the Story Studio sets them on placeholders so a voice can be
  made later. `voice` is set when the sound was made by a voice, so Make
  Voices can make it again; recordings have no `voice` and are never
  replaced. These keys are optional and do not change the scene format:
  older builds ignore them. Since 0.7.2 `line` is also the clip's subtitle:
  it can be typed or transcribed for any clip, recordings included (no
  format change). The AI story writer (0.7.3) only changes the story text;
  nothing new is stored.

## Saving, autosave and recovery

| Event | What happens |
|---|---|
| Save | Changed characters and scenes written to `characters/` and `scenes/`, deleted ones removed; `project.json` → `project.json.bak`; new `project.json` written atomically; `project.db` copied to `.backup/` with `VACUUM INTO`; `.autosave/` deleted |
| Autosave timer (default 2 min, only when unsaved changes exist) | Snapshots written to `.autosave/characters.json` and `.autosave/scenes.json`, then `.autosave/project.json` |
| Close / open another project | The user has chosen Save or Don't Save; `.autosave/` is deleted |
| Crash | `.autosave/` remains → next open offers **Recover** or **Discard** |
| Save As | Folder copied (excluding lock, autosave, backup, cache, WAL files, `characters/` and `scenes/`), in-memory characters and scenes written (including unsaved edits), unreadable character and scene files copied unchanged, database copied with `VACUUM INTO`, new id and name written, copy opened |

"Unsaved changes" means the undo history is not at the saved point (or a
recovery was just applied). Undoing back to the saved state makes the
project clean again. Asset imports are written immediately and are not part
of undo (TD-006). An import first copies the file to `.cache/import/` and
then moves it into `imported_assets/` when it is registered; leftovers of an
interrupted import are deleted the next time the project opens.

## Compatibility policy

- Bump `kCurrentFormatVersion` / `kCurrentSchemaVersion` for every
  incompatible change and add a migration step. Never edit an existing step.
- Add a test that opens a project from each older version.
