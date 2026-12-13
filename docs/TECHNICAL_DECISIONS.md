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
**Decision:** Default MP4 encoder is `h264_mf`, using the encoder built into
Windows; `h264_qsv` can be chosen. Do not ship a build with OpenH264
compiled in. FFmpeg runs as a separate program (TD-019), not linked.
**Confirmed in Phase 5 (2026-12-11):** 10 s of 1080p24 from raw frames
encodes in 3.1 s with `h264_mf` and 18.7 s with `h264_qsv` on the Iris Xe
dev machine, so `h264_mf` is the default. The FFmpeg build used for
development still contains OpenH264, so it is only for development; the
build to ship is chosen in Phase 9 (KI-012).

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

## TD-019 — FFmpeg as a separate program (2026-12-11)

**Decision:** Export runs `ffmpeg.exe` with `QProcess` and pipes raw BGRA
frames to it (`-f rawvideo … -i pipe:0`); mixed sound goes in as a WAV
file. Decoding of OGG and video sound also uses `ffmpeg.exe`. The program is
found at run time: the path in Settings, the `CF_FFMPEG` environment
variable, `<app>/ffmpeg/ffmpeg.exe`, `<app>/ffmpeg.exe`.

**Why:** no FFmpeg headers or import libraries in the build, no ABI
coupling to one FFmpeg version, a crash in an encoder cannot take the app
down, and LGPL obligations are simple (an unmodified, replaceable program).
Without FFmpeg the app still works: PNG sequence and WAV export, and WAV/
MP3/FLAC sound, need nothing extra.

**Trade-offs:** raw frames cross a pipe (1080p: 8 MB per frame); measured
fast enough (encoding is 3× faster than real time). Errors are read from
FFmpeg's stderr; the last lines go into the user's message and the full
text into `renders/logs/`.

## TD-020 — miniaudio for sound; one internal format (2026-12-11)

**Decision:** Sound decoding (WAV, MP3, FLAC), playback and microphone
recording use miniaudio 0.11 (single header, public domain / MIT-0),
compiled once in `MiniaudioImpl.cpp` without its engine and node graph.
Inside the app all sound is 48 kHz stereo 32-bit float. Clips are placed in
scene frames, trimmed and faded in milliseconds; the mixer converts at the
boundary. The film's sound is mixed by the same `mixScene()` used for
playback, so export and preview match.

**Why:** small, no DLLs, permissive licence, WASAPI on Windows. A null
device (`CF_AUDIO_BACKEND=null`) makes playback and recording testable
without sound hardware.

**Trade-offs:** decoded sounds are kept in memory (about 23 MB per stereo
minute), limited by an LRU cache of 1 GB. During playback the picture
follows a clock started by the sound card's first request, so picture and
sound start together.

## TD-021 — Film order in project.json (2026-12-11)

**Decision:** The order of scenes in the film and which are left out are
stored in `project.json` (`film`), not in the scenes. Until the user
changes it, the film follows the Scenes list; once an order exists, new
scenes go at the end. Changes go through the project's undo stack like
other metadata.

**Why:** the order belongs to the film, not to any single scene, and the
manifest already holds project-level metadata with undo support.

## TD-022 — Story Studio: rule-based parser, storyboard as its own data (2026-12-11)

**Decision:** The story text and the storyboard are stored in
`project.json` under `story` and edited through the project's undo stack.
The storyboard is made from the text once (**Make Storyboard**) and is
then its own data that the user edits; it is not re-derived from the text.
The parser is rule-based (headings, `Name:` lines, screenplay cues, quotes,
a dictionary of motion and feeling words, he/she/they = last subject); a
sentence it cannot map becomes a still moment with a note instead of a
guess. **Build Scenes** first works out a plan (`planBuild()`) and then
applies it as one undo macro; each storyboard scene remembers the scene it
built, so building again replaces that scene (same id) instead of adding a
copy.

**Why:** offline, predictable and testable; the user sees and fixes what
was understood before anything is built. Keeping the storyboard separate
from the text means hand edits are not lost by typing. Remembering scene
ids keeps the film order and anything that refers to the scenes.

**Trade-offs:** English only, simple sentences. Rebuilding replaces hand
edits made to those scenes in other studios (the user is asked first and
can undo). Optional AI parsing (Phase 7) can produce the same storyboard
data.

## TD-023 — Dialogue placeholders on the sound tracks (2026-12-11)

**Decision:** Spoken and narrated lines become audio clips without a sound
(`asset` absent; scene format 4) on a **Dialogue** or **Narrator** track,
named with the line and as long as the line takes to say. They are silent
in playback and export. Recording while a placeholder is selected replaces
it in place.

**Why:** the timing of the scene depends on the lines; placeholders show
where to record and keep that timing, and later text-to-speech (Phase 7)
can fill the same clips.

## TD-024 — Text-to-speech: speech engine plugins, offline only (2026-12-11)

**Decision:** Voices are provided by `speech::SpeechEngine` plugins,
collected in a `SpeechRegistry`:

1. **Windows voices** through SAPI 5 COM (`sapi.lib`, part of Windows):
   the Desktop voices and the OneCore voices (listed from
   `Speech_OneCore\Voices`), spoken into a memory stream at 22.05 kHz.
   Nothing to ship or download.
2. **Voice models** (optional): VITS models exported to ONNX, one folder
   each with `model.onnx` and `voice.json` (name, language, licence,
   sample rate, noise/length scales, the `letters` → id table, `drop`,
   `romanize` tables applied longest match first, `add_blank`/`blank`).
   They run with ONNX Runtime's C API; `onnxruntime.dll` is loaded with
   `LoadLibraryEx` the first time a model speaks, by full path (never from
   the system folder), and only one model is kept in memory. Only the C API
   headers are vendored (`third_party/onnxruntime/include`, MIT).

Speech is cleaned (bracketed directions removed), trimmed of silence,
converted to 48 kHz stereo and written as WAV; the WAV is imported like a
recording, so projects stay self-contained and play without the voice.
Clips keep `speaker`, `line` and `voice` so lines can be made again;
recordings are never replaced. Voices are chosen per story character
(`autoVoices()`: narrator = default voice, characters = the other voices of
the same language in turn).

**Why:** works offline on the target laptops with no download and no
licence problem (Windows voices), while still allowing better or other
languages (e.g. Sinhala VITS voices) for users who add them. Piper's
phonemizer (espeak-ng) is GPL, which C-7 rules out, so model voices must
bring their own character tables (`voice.json`). Loading ONNX Runtime at
run time keeps it out of start-up and memory until it is used.

**Consequences:** the licence of every voice is shown in the voice manager
and is the user's responsibility when publishing. Model voices read only
their own alphabet (KI-043). A line longer than planned pushes later lines
on the same track and lengthens the scene; animation is not retimed
(KI-044).

## TD-025 — Lip sync from loudness; story lines make room (2026-12-11)

**Decision:** Lip sync writes stepped `MouthOpen` keys (0, 0.35, 0.65, 1)
from the loudness of the line in 10 ms steps: each frame takes its loudest
part, compared with the line's loud parts (90th percentile); quiet parts
(< −50 dB or < 12 %) close the mouth; one-frame flickers are smoothed; the
mouth closes after the line. It replaces the talk motion's mouth over the
line. The renderer draws the open mouth sized by the value (1 = as before,
so old talk motions look the same). When a story line's sound (voice or
recording) is longer than planned, everything in the scene at or after the
planned end — keys and clips — moves later by the difference
(`insertTime`); a line added by hand does not.

**Why:** loudness works for every language, voice and recording, needs no
phoneme model (Rhubarb-style shape recognition would add a dependency) and
reads well at cartoon frame rates. Moving everything after the line keeps
reactions and later lines in step with the words.

**Consequences:** no vowel shapes (KI-045). A shorter line leaves a pause.

## TD-026 — Subtitles from the lines; whisper.cpp fills in missing words (2026-12-11)

**Decision:** Subtitles come from the `line` of each sound clip; no new
data is stored. `filmSubtitles()` makes one cue per clip that has a sound
and words (not muted, track not muted), placed in film time and cut at the
end of its scene; long lines are split into cues of at most two lines of
42 characters, sharing the clip's time by length. Export can write a
SubRip file (`.srt`, next to the video, or `<folder>/<folder>.srt` for a
PNG sequence) and/or draw the words into the picture (white text with a
dark outline on a soft box, 5.5 % of the frame height). Words for recorded
or imported clips come from typing them (Audio Studio → **Words**) or from
**speech recognition**: `speech::SpeechRecognizer` (plugin interface like
TD-024) with `WhisperRecognizer`, which loads `whisper.dll` (whisper.cpp
1.9, MIT) at run time with `LoadLibraryEx` and only accepts 1.9.x, because
its parameter structs are passed by value. Models are ggml `.bin` files
(or `model.bin` in a folder, with an optional `model.json` for name,
language and licence). The header is checked before a model is offered,
because whisper.dll stops the whole program on one it cannot read. One
model stays loaded; CPU only, greedy decoding, threads = cores − 1 (≤ 8);
the clip is averaged to 16 kHz mono; runs on a worker thread with a Stop
button.

**Why:** the story and the voices already know every word, so subtitles
cost nothing for made lines; recognition is only needed for recordings.
whisper.cpp is MIT, offline, fast enough on a laptop CPU and has models
for many languages (including Sinhala fine-tunes). Loading it at run time
keeps it optional, like ONNX Runtime.

**Consequences:** a damaged model with a valid-looking header can still
close the app (KI-048). Recognition of a short line takes several seconds
the first time (model load). whisper.dll is not shipped yet (KI-047).

## TD-027 — AI story writer: a local model writes a script, the parser reads it (2026-12-11)

**Decision:** The optional AI writer does not make storyboard data itself.
A local language model (GGUF, run by llama.cpp on the CPU) writes a
**script** in the form the rule-based parser (TD-022) already reads —
`Scene 1: …`, `Setting: …`, `Characters: …`, `Mia (happy): …`, `Leo runs.`,
`Narrator: …` — using only the motions, feelings and backgrounds the app
can animate. The user sees the text appear, can stop, edit it, and only
**Use This Script** replaces the story text (one undo step); then **Make
Storyboard** runs as usual. Two modes: turn the user's story into a script
(temperature 0.3, fixed seed), or write a new story from an idea
(temperature 0.8, random seed, may use the project's characters). The
answer is cleaned (thinking blocks, markdown, bullets, "Narration:").
llama.cpp runs in a separate helper program, `cf_llm.exe`, linked
statically against llama.cpp (MIT) and Qt Core, started per request with
`QProcess`: JSON request on stdin, text streamed on stdout, progress lines
on stderr; Stop kills the process. ChatML models that think first (Qwen 3)
get an empty thinking block so they answer at once. Models are `*.gguf`
files in the story models folder (or one sub-folder each, with an optional
`model.json` or a LICENSE file for the licence); `mmproj` add-ons and
files under 50 MB are skipped.

**Why:** a script is short to write (a 4B model needs about a minute on a
laptop CPU), easy to check and edit, and the parser stays the single,
tested way stories become storyboards, so the AI cannot make data the app
does not understand. A separate process means a damaged model, an
out-of-memory model or a llama.cpp abort cannot close the editor (unlike
whisper.dll, KI-048), and llama's ggml cannot clash with whisper.cpp's
ggml DLLs in one process.

**Consequences:** writing is slow on a CPU (about 50 s warm, 2–3 minutes
when the model is read from disk for the first time; KI-050). Small models
sometimes ignore a rule (a wrong feeling, "she" instead of a name); the
parser copes and the result is shown for checking. Spoken lines can stay
in the story's language, but actions must be English for the parser.

## TD-028 — Face animation: mouth shapes from the words, blinks and eye looks (2026-12-12)

**Decision:** Characters get four new animatable face values in their
pose: **mouth shape** (`a`, `e`, `o`, `u`, `f`, `m`, or empty =
automatic), **blink** (0 open … 1 closed) and **look** left/right and
up/down (−1 … 1, in the character's own direction, so a flipped character
looks the other way on screen). They are ordinary animation properties
(`mouthShape` is a text track that always steps, like `expression`), so
the timeline, Auto-key, undo, save and export need nothing new. The
drawing is vector: six talking mouths (open "ah", wide "ee" with teeth,
round "oh", puckered "oo", teeth on the lip for f/v, pressed lips for
m/b/p), a lid that closes over the eye, and the pupils moved inside the eye
white.

Lip sync (TD-025) keeps the loudness for how far the mouth opens and adds
the shape from the **words of the line**: simple English spelling rules
turn the text into a list of shapes (vowels count twice because they last
longer; `oo`/`w` → u, `ee`/`ea`/`ai` → e, `ou`/`ow` → o, m/b/p → m, f/v/ph →
f, silent final e, "u" before a consonant sounds like "a"), and the open
frames of the sound share that list out in order. No phoneme model or
forced alignment is used.

The Story Studio adds life by itself: every drawn character blinks every
2.5–5 s (random but repeatable: seeded from the scene and character name),
and while someone speaks the others glance toward the speaker and the
speaker toward the nearest listener. **Blink** and **Look around** are new
motions (14 in all).

**Why:** a phoneme recogniser would need a large model per language and
still be off by a few frames; spelling rules are instant, need no model,
and give the mouth the right *kind* of shape most of the time, which is
what a cartoon viewer notices. Storing faces as animation keys keeps them
editable like everything else.

**Consequences:** the shapes come from English spelling, so words that do
not sound like they are written ("one", "though") get a near shape, and
lines without Latin letters only open and close (KI-053). Old builds ignore
the new properties and pose keys (no format change). Characters made from
imported artwork have no face to animate.

## TD-029 — Parallax: a depth per object, measured from the first frame's camera (2026-12-12)

**Decision:** Every scene object has a **depth** (0–3, default 1). The
camera at frame 0 is the *rest camera*: there every object is drawn exactly
where it was placed, so the Scene Studio (which shows frame 0) is not
affected. When the camera moves away from it during the animation, an
object of depth *d* is drawn as if its own camera had moved *d* times as far
and zoomed by the *d*-th power of the zoom change: depth 0 stays put in the
picture (sky), 0.2–0.8 drifts slowly (hills, mountains, the sea), 1 is
normal, above 1 moves faster (things close to the lens). This is a
per-object similarity transform (`parallaxTransform`) applied to position
and scale after the animation (`sceneToDraw` = `sceneAtFrame` +
`withParallax`); the export and the Animation Studio canvas use it, and
edits made by dragging on the canvas are turned back into real positions
(`withoutParallax`). The built-in backgrounds come with depths and wider,
taller ground and wall layers, and five **camera moves** (pan left/right,
zoom in/out, slow drift) are offered next to the character motions.

**Why:** a depth number is the simplest control a beginner can understand,
needs no separate layer system, and keeps parallax out of the stored
animation (keys hold real positions, so turning depth off restores the
original layout). Anchoring to frame 0 means scenes without camera moves
look exactly as before.

**Consequences:** depth is not animated. Objects with depth other than 1
are placed in the Scene Studio as seen at frame 0; in the Animation Studio
they are shown where the camera at that frame sees them. A far layer must
be wide enough for the camera's travel; the user's own backgrounds may show
their edges on long pans (KI-055). Old builds ignore `depth` and draw
without parallax (no format change).

## TD-030 — Lighting and shadows: a light per scene, drawn as 2D passes (2026-12-12)

**Decision:** Each scene has a **lighting**: a light colour and how
strongly it colours the picture, a brightness, and shadows on or off with
a direction, length and darkness. Six presets (None, Daylight, Morning,
Evening, Night, Indoor) fill these in; the shadow direction is kept when a
preset is chosen. Objects get two settings: **Casts a shadow** (on for new
characters, off for shapes and images) and **Glow** (0–100 %: the object is
a light). Drawing stays 2D and happens in passes inside `paintScene`:

1. each shadow-casting object first draws its **shadow**: its own outline
   laid on the ground by a shear-and-flatten transform around its ground
   point (feet, or the bottom of its bounds), painted into a small mask at
   a quarter of the resolution (which softens the edge) and filled dark;
2. the objects;
3. the **light colour**: a multiply wash plus a soft-light wash of the
   light's colour, then a brightness (black over, or white screen);
4. **glows**: a radial gradient in the object's colour, screened over the
   picture, so a lamp lights up whoever stands next to it.

The built-in backgrounds come lit (park and beach: daylight with the
shadows away from the sun; night: moonlight with a glowing lamp and moon;
room: indoor), so story scenes are lit without any work. The default
lighting changes nothing, so older scenes look the same.

**Why:** a 2D cartoon reads light mostly through colour, a contact shadow
and glows; real light simulation or normal maps would need artwork the app
does not have. Each pass is cheap (a lit full-HD frame with three
characters takes about 35 ms on the test laptop), works the same in the
editor, thumbnails and export, and needs no new animation types.

**Consequences:** lighting is not animated yet (no day-to-night change in
one scene). Shadows are the object's outline, so a floating object (a tree
top drawn separately from its trunk) casts a shadow from its own bottom;
the built-in trees do not cast shadows for this reason. Shadows fall on
whatever is drawn behind the object, also on walls and the sky when the
light comes from the front. A colour wash cannot turn a blue sky fully
orange at sunset (KI-056). Old builds ignore `lighting`, `shadow` and
`glow` (no format change).

## TD-031 — Smarter story scenes: time of day, staging, walking to things, a story camera (2026-12-12)

**Decision:** The story builder (TD-023) does more of a director's work,
with simple rules that the user can see and change:

- **Time of day.** Time words in a scene's heading or text ("sunset",
  "morning", "at night", "INT. KITCHEN - NIGHT") set the storyboard scene's
  **Light** (a lighting preset, TD-030); the first time word wins. The
  Story Studio shows it per scene (Automatic = the background's own light).
  Building applies the preset but keeps the background's shadow direction;
  the sun sinks towards the hills in the morning and evening and is hidden
  at night. A night background asks for no extra light.
- **Staging.** Characters still stand in a centred row facing the middle,
  but a scene with dialogue and no walking or running puts them closer
  (at most a quarter of the picture apart).
- **Walking to things.** A walk or run whose sentence names something in
  the background ("walks to the bench", "runs to the tree") ends there —
  on it for seats (bench, sofa, chair, bed, swing), just in front of
  anything else — when it is ahead of the character. The walk's travel is
  scaled (15 %–250 %); characters do not turn round, so a target behind
  them is ignored.
- **Story camera.** Unless the scene's **Keep the camera still** is
  ticked, the camera starts wide (frame 0 stays the parallax rest camera,
  TD-029), eases (0.8 s) to a 1.12× shot shifted a little toward whoever
  speaks, and back to wide for walks, runs, jumps, dances, falls and the
  narrator. Other moments keep the shot. The shift is at most 6 % of the
  picture so everyone stays in view.

**Why:** these are the habits of simple cartoon staging that make a scene
read better without the user doing anything, and each one is plain
keyframes or plain values that the user can change afterwards in the other
studios.

**Consequences:** time words are English; a story set "in the evening"
without a place still gets the night background (KI-040). "Sits on the
bench" only sits on it if the character walked there first. The camera
rules are fixed (no close-ups, no cuts).

## TD-032 — Turning round: facing is an animated value (2026-12-12)

**Decision:** Which way an object faces (`flipped`, "Mirror horizontally")
becomes an animation property, `flipped` (0 = as drawn, 1 = mirrored). Its
keys always step: a turn is instant. Motions read the facing at their
start, so a walk after a turn goes the new way. The Animation Studio has a
**Facing left (mirrored)** checkbox (keyed like any value) and a **Turn
around** motion. The story builder uses it: "turns around" flips, "turns to
Mia" faces Mia (nothing happens if she already does), and a walk or run to
something or someone behind the character first turns round, then walks
(a shorter walk for a short trip, then standing still), and on arrival
turns back to face the others. Walking to a person stops in front of them.

**Why:** without turning, characters could only walk the way they were
placed, and story moments like "Leo walks to the bench" behind him had to be
ignored (KI-040). A stepped value fits how 2D cartoons turn (one drawing to
the mirrored one) and needs no new drawing code.

**Consequences:** there is no in-between turning drawing (a quick bob hides
the jump). Older builds ignore `flipped` tracks and keep the base facing.

## TD-033 — The 3D module: glTF models drawn as cartoons (2026-12-12)

**Decision:** 3D models are a fourth kind of scene object (`"kind": "model"`)
that sits in a 2D scene like an image: a box with a position, size, layer,
shadow and glow. The model is drawn into that box by our own small software
renderer in a separate library, `cf_model3d` (Qt Gui only, no third-party
code):

- **Reading:** glTF 2.0 — `.glb`, or `.gltf` with its `.bin` and pictures
  (only files next to it or in folders below it; absolute paths, `..` and
  web addresses are refused). Meshes (triangles, strips, fans), base colours,
  base-colour textures, vertex colours, alpha (opaque, mask, blend),
  KHR_materials_unlit, node hierarchy, skins (4 bones per point) and node
  animations (linear, step, cubic). Every size and index is checked; limits:
  256 MB, 2 million triangles, 4 million points, 20 000 parts. Draco /
  meshopt compression and other required extensions are refused with a
  clear message; shape keys (morph targets), sparse data, lines and points
  are skipped with a warning.
- **Importing:** a model becomes an asset of the new category `model` and is
  always stored as one self-contained `.glb` (a `.gltf` and its files are
  packed together), so the project folder stays complete.
- **Drawing:** orthographic camera, light from the upper left, a z-buffer
  rasterizer at 2× resolution then smoothed, and three looks: *Cartoon*
  (three flat shades), *Soft shading* and *Flat colours*, with an optional
  dark outline (around the shape and where one part is in front of
  another). The model is framed by a vertical cylinder around its rest
  pose, so it keeps the same size whatever way it is turned; arms and legs
  that move outside it use a margin of a quarter of the box on every side.
- **Animating:** three new animatable values for models: `modelYaw` (turn
  round), `modelPitch` (seen from above or below) and `modelClip` (the
  model's own motion, stepped). A motion plays along the timeline from the
  key that started it and repeats; without keys it plays from frame 0.
- **Samples:** a robot (Idle, Wave, Walk) and a toy rocket (Hover, Spin) are
  made in code, so there is no asset licence to check; adding one copies it
  into the project like an imported file.
- **Loading on demand:** nothing is read until a scene shows a model. Loaded
  models are cached per project (≤ 512 MB) and shared read-only with the
  export thread; the editing canvas keeps recent pictures (≤ 128 MB).

**Why:** the roadmap asked for an optional module that brings 3D models into
the 2D cartoon. Software rendering keeps the app free of GPU and driver
issues, and the result is an ordinary picture, so lighting, shadows,
parallax, export and undo work unchanged. Qt Quick 3D was not used (GPL
for open-source use, C-7) and Qt 3D is deprecated; cgltf would have worked,
but glTF is JSON plus binary buffers, which Qt reads already.

**Consequences:** a 3D frame costs about 90 ms at 1920×1080 for the sample
robot on this machine (KI-058). Scenes with a model are saved as scene
format 5, which older builds refuse with "saved by a newer version"; scenes
without one stay format 4. Older builds list model assets as images that
cannot be drawn.

## TD-034 — A guided cursor tour of the story build (2026-12-12)

**Decision:** after **Build Scenes** in the Story Studio, a drawn cursor
walks through what was built, in the real studios: it clicks the Scene
Studio, drags each character from the *Add to scene* palette onto the
canvas, opens the Animation Studio, sweeps the timeline and plays the
scene, then visits the Audio Studio when the scene has lines. Captions say
what is happening. It is on by default (**Show me how it's built**, saved
as `story/showBuildTour`) and only runs after a build.

- **Replay, not real work:** the build is still done first, at once, as one
  undo step. The tour hides the built characters in the Scene Studio canvas
  (`setTourHidden`, a view-only filter) and shows each one as the cursor
  drops it. Skipping, Esc or closing the tour therefore never leaves a
  half-built project.
- **`TourOverlay`:** a transparent child widget covering the main window. It
  plays a queue of steps (move, click, press, release, caption, wait, run)
  with eased movement and click ripples, and swallows mouse and wheel input
  so the user cannot interfere. **Faster** cycles 1×/2×/4×; **Skip to end**
  and Esc run the remaining actions instantly, so the app ends in the same
  state (Animation Studio, first scene, frame 0).
- **The real OS cursor is not moved** (no `QCursor::setPos` or synthetic
  input): the user keeps their mouse, and the tour works the same in tests.

- **New characters (0.8.7):** before the scenes, the cursor clicks **New
  Character** for each character the build made and sets the body, face,
  then hair and clothes. The Character Studio leaves the characters not
  made yet out of its list (`setTourHidden`) and shows a look in progress
  (`setTourPreview`); both are view only, the saved characters are
  already finished. Characters picked from the library are not shown.

**Why:** the user asked to *see* how the automatic process makes a cartoon.
Replaying keeps the build fast, safe and undoable, while the tour teaches
where each part lives in the app.

**Consequences:** the tour takes about 15–25 s per scene at 1×, plus about
10 s per new character. Keyboard
shortcuts other than Esc are not blocked while it runs (KI-061).

## TD-035 — The light can change during a scene (2026-12-12)

**Decision:** the scene's light is animated like the camera: tracks on a
new target `"light"` with eight values — the light colour as three channels
(`lightRed`, `lightGreen`, `lightBlue`, 0–255, so a colour can fade into
another), `lightAmount`, `lightBrightness`, `shadowAngle`, `shadowLength`
and `shadowOpacity`. A darkness of 0 means no shadows, so shadows can fade
in and out; on/off itself is not animated. With no light colour the colour
reads as white.

- `sceneAtFrame` applies the light tracks, so the canvas, playback and
  export show the change without other changes.
- **Light changes** (`lightChanges()`, ids `light-…`): sunrise, full
  daylight, sunset, night falls, lights off, lights on, back to plain. Each
  fades from the light at the playhead to a lighting preset (lights off is
  its own dark blue light) and keeps the shadow direction; a change of one
  or two frames switches at once.
- **Editing:** the Scene Studio edits the light at frame 0
  (`applyLightingEdit`): values with keys get a key there, the rest change
  the scene's light. A note says when the light changes during the scene.
- **Story:** a sentence like "The sun sets.", "Night falls.", "It gets
  dark.", "The sun rises." or "Mia turns off the light." gives the moment a
  light change (`StoryBeat::light`, saved as `lightChange`; editable in the
  storyboard). Such sentences do not choose the scene's background or
  starting light. When built, the sky changes over the moment, light
  switches happen in its middle, and the background's sun sinks at sunset
  and fades out at night.

**Why:** the user asked to remove the limits that can be fixed; KI-056 (no
sunset during a scene) was the smallest. Keying the light like the camera
reuses the timeline, undo, copy/paste and export.

**Consequences:** scenes stay format 4. Older versions ignore the light
keys (unknown values are skipped by design) and show the starting light.

## TD-036 — Style from a video (2026-12-12)

**Decision:** Story Studio → **Style from Video…** studies a cartoon the
user chooses and keeps its *style* with the story (`StoryDocument::style`,
saved under `story.style`); nothing of the video is stored or copied.

- **Studying** (`style::analyzeVideo`): FFmpeg (as for export, TD-019)
  writes the pictures as PPM, 3 a second, 160 px wide, from the first 20
  minutes; they are studied one at a time, so memory stays small. The sound
  is not used. A first picture at full size gives the video's shape.
- **What is found:** cuts (the colours change a lot at once) and so the
  shots, their length, colour, brightness, colourfulness, warmth and how
  much the picture moves; a light preset per shot (night, evening, morning,
  indoor, day) and the one of most of the video; black flashes between shots
  are not shots. Colours are counted in 4096 bins by region: the **palette**
  is the most used; **clothes** are colours common in the middle and rare at
  the edges (the background), without outlines and skin; **skin** is the
  most common skin-like colour in the middle; **hair** a dark colour of the
  upper middle that the edges seldom have.
- **Using it:** new story characters keep their own shapes (chosen from the
  name) but take skin, hair and clothes colours from the style
  (`styleCharacter`); built scenes move their shape colours towards the
  style (`harmonize`: colourfulness and brightness of the video, hues part
  of the way to the nearest palette hue; lamps and the sun keep theirs) and
  their light colour towards the video's colour cast (`styleScene`); scenes
  without a light of their own get the video's light; a still video gives
  still cameras; moments take the video's pace (slow shots ×1.3, fast cuts
  ×0.8; spoken lines unchanged) when the storyboard is made or the style
  changes. Optionally the project's video takes the video's shape.

**Why:** the user wants to make their own stories with the look and feel
of cartoons they like. Step 1 uses only what the app already has (FFmpeg,
the parts characters and scene templates) and works offline on the target
laptops; a local image model for drawings closer to the video is a later,
optional step.

**Consequences:** only colours, light, pace, camera and shape are taken:
the drawings stay the app's simple style (KI-062). Old versions keep the
style as an unknown field and ignore it.

## TD-037 — AI-drawn backgrounds (2026-12-13)

**Decision:** Story Studio → **Draw Backgrounds…** draws one background
picture per storyboard scene with a local image model, as step 2 of the
style from a video (TD-036). Optional: without it the app works as before.

- **Program:** stable-diffusion.cpp's `sd-cli` (MIT), run as a separate
  process like FFmpeg (TD-019): it can be stopped at any time, a crash does
  not take the app down, and its CPU or Vulkan build can be swapped without
  rebuilding the app. It is looked for in the drawing folder
  (`D:\CartoonForge\Drawing`, Settings key `drawing/dir`), its `engine`
  sub-folder first. Progress is read from its "3/4 - 2.1s/it" lines.
- **Models:** `*.gguf`, `*.safetensors` and `*.ckpt` files of the drawing
  folder and its sub-folders; GGUF files that name a
  `general.architecture` are language models and are left out. A
  `model.json` can give name, licence, steps, cfg, sampler and size;
  "turbo" or "lcm" models default to 2 steps at cfg 1. A `taesd*` file
  beside the model (or named in model.json) is passed as `--taesd`: the
  tiny decoder (MIT) turns the drawing into pixels in 4 s instead of 48 s.
  Tested with SD-Turbo (Q8 GGUF, Stability AI Community License) on an
  i5-1135G7 laptop: 704 × 384 in about 25–35 s with the CPU build; the
  Vulkan build on its Intel Iris Xe was slower (3 min 20 s), so the CPU
  build is the one in `engine`.
- **What is drawn:** words only — the scene's place (`placeForText`:
  English and Sinhala place words in the title, then the moments; else the
  scene template), "empty background for a 2D cartoon, flat colours…",
  the light, and the style's colourfulness, brightness and three palette
  colour names. Nothing of the video's pictures goes to the model, so its
  characters, logo and backgrounds cannot be copied. The size keeps the
  video's shape at about the model's size (multiples of 64); the seed comes
  from the place, so the same place draws the same picture.
- **Using it:** the picture's colours are moved toward the style
  (`fitToStyle`, as `harmonize`), it is added to the project's assets, and
  `StoryScene::picture` (saved as `picture`) points to it — one undo step.
  Building a scene with a picture puts it, locked, behind the characters in
  place of the template's shapes, covering the frame with 12 % to spare for
  the camera's moves; the template's light stays. A missing picture gives
  the simple background and a warning. Pictures drawn but not used are
  removed from the assets again.

**Why:** the user wants their story to look more like the cartoons they
like; the app's shape backgrounds cannot. A local model keeps it offline
and private; words instead of the video's frames keep it to style only.

Testing real pictures showed that `harmonize` (TD-036) moved every hue
toward the nearest palette hue however far it was, so with a blue video an
orange table turned green; now a hue moves only toward a palette hue
within 60°, less the farther it is. This also changes step 1's shapes.

**Consequences:** drawing takes about half a minute a picture on a laptop
without a graphics card and the pictures are drawn small
and scaled up, so they are softer than the shapes; characters are still
the app's own (drawn characters need rigging first: fixable limit 3). The
program and models are not shipped (KI-063). Old versions keep `picture`
as an unknown field of the scene and draw the template.

## TD-038 — Picture characters (2026-12-13)

**Decision:** a character can be a set of pictures drawn elsewhere — one
per pose and per face — instead of the app's parts (`Character::pictures`,
kind Image; saved as `pictures` with role, asset, scale, offset and face
marks). Made with Character Studio → **Picture Character…**.

- **Choosing the picture:** `poseRoleFor` reads the pose each frame, so
  every motion works without new animation data: a lifted leg shows the
  walking picture ("walk2" for the other step, else the same one, so a
  walk alternates walking and standing), bent elbows while walking the
  running one, a lowered body (the "sit" motion) the sitting one (drawn on
  the ground, without the lowering), an arm above 100° the waving one, both
  arms the "both arms up" one; otherwise the standing one.
- **Sizes:** the standing picture is `kStandardHeight` × its scale tall;
  other pictures are scaled so the eyes are as far apart as on the
  standing picture when both are marked, else to a usual height (sitting
  74 %); each has its own size and offset.
- **Faces:** three clicks (both eyes, mouth) give the face. Blinking draws
  skin-coloured lids (the skin is the middle value of both cheeks) and a
  closed-eye line; talking covers the mouth with skin and draws the TD-028
  mouth shapes; an expression with a face picture of its own is drawn over
  the face, lined up by the eyes, faded at the edge of the face oval and
  moved toward the body picture's skin colour. Story building keys
  expressions that have a face picture and adds blinks and looks when the
  standing picture has face marks.
- **Getting pictures ready:** `removeBackground` follows the edge colour
  inward (so a white shirt inside an outline stays) and softens the edge;
  `findPictures` splits a sheet into its figures and heads (touching pixels,
  small parts inside a figure join it, wide-and-short labels, thin lines
  and specks are left out), in reading order. Pictures are added to the
  project's assets as PNG; character export/import carries them.

**Why:** the user wants characters that look like the cartoons they like
(real proportions, shading). The app's parts cannot, and the local image
model can neither repaint them into that shape nor draw the same character
twice; image makers such as the one the user tried draw a whole sheet of
one character in many poses and faces. Choosing pictures from the pose
keeps all motions, the story builder and the Animation Studio working.

**Consequences:** movement is pose-to-pose (like limited TV animation), not
bending: there is no in-between for arms and legs, and only the poses that
have pictures. Pictures from a sheet are small and look soft (KI-064). Face
marks are clicked by hand. Old versions keep `pictures` as an unknown
field and show the character's layers.

## TD-039 — Sharper pictures with an AI upscaler (2026-12-13)

**Decision:** small pictures of a picture character can be made 4× bigger
and sharper in the Picture Character window (**Make Sharper**, **Make All
Small Sharper**). The drawing program of TD-037 (`sd-cli --mode upscale`)
runs an ESRGAN upscaler model as a separate process — the app looks for a
`.pth`, `.safetensors` or `.gguf` file in the drawing folder's `upscale`
sub-folder, or one with "esrgan" in its name; Real-ESRGAN's anime model
(`RealESRGAN_x4plus_anime_6B.pth`, 18 MB, BSD-3-Clause) is the one tested.

- The upscaler gets a plain picture: the edge colours are spread six
  pixels into the see-through parts (white further out), so no light rim
  appears at the edge; the result gets the original's see-through parts
  back, scaled up with a firmer edge.
- Results are at most 1600 pixels tall; pictures 1000 pixels tall or more
  are not offered. A picture is made sharper once.
- Face marks are fractions of the picture, and sizes come from the
  standing height and the eyes (TD-038), so a sharper picture looks the
  same size and its face still moves.
- Without the program or a model, a simple enlarge (2× steps with a light
  sharpen) is used at once, and the window says how to get the AI one.
- A changed picture is saved as a new asset when the character is made
  or saved; the window cannot be closed with OK while it works.

**Why:** pictures cut from an AI-made sheet are 50–350 pixels tall and look
blurry in a 1080p video. On the user's laptop the anime model makes a
123 × 345 pose 492 × 1380 in about 20 s on the processor, with clean lines
and shading; plain enlarging stays blurry. The drawing program can already
run it, so nothing new is shipped or started.

**Consequences:** it cannot invent detail, so tiny pictures stay somewhat
soft (KI-065); the model is not shipped.

## TD-040 — Rigged pictures: smooth moves for picture characters (2026-12-13)

**Decision:** a picture character's picture can get 13 joints (neck,
shoulders, elbows, hands, hips, knees, feet; `CharacterPicture::joints`,
fractions, plus `facing`: front, side right, side left). A rigged
standing picture is cut into ten parts and drawn bent for every pose
(`CharacterRig`), instead of switching pictures; only a sitting picture is
still used for sitting.

- **Cutting:** each arm first takes what lies inside its own outline:
  from the line along its bones, through neighbouring pixels of about the
  same colour, within its usual thickness and away from the shoulder.
  Everything else between the neck and the hips that is not near an arm
  or on a leg starts as body. Then all regions grow together from their
  lines (Dijkstra): a step costs more across a colour edge (×0.3 per
  colour step) and more for a limb beyond its usual thickness, so regions
  meet at the picture's outlines. Below the hips the body may not enter
  the legs (it would creep down their outlines); borders are smoothed by a
  majority filter. The body above the neck is the head. Limb thickness is
  measured beside each bone's middle.
- **Joints:** round areas around the neck, shoulders, elbows, hips and
  knees are in both parts that meet there, so no gap opens when a part
  turns.
- **Behind the arms:** where an arm lay over the body, the body is filled
  in from the cloth on both sides — along the row (blended), else down the
  column (the nearer side, thighs counting as body) when there is body on
  the left and right too, or for short gaps — and softened.
- **Bending:** parts turn as the app's own characters bend (front: a
  positive angle moves a limb outward; side: a positive shoulder or hip
  moves it forward). When the body is lowered, the feet stay on the ground
  and the knees bend (two-bone inverse kinematics: outward from the front,
  forward from the side); a hop lifts everything. The head turns about the
  neck, with blinking, talking and face pictures drawn on it.
- **Side views:** far limbs are drawn behind the body, near ones in front;
  a far limb clicked on the same places as the near one (hidden) is drawn
  as a darker copy of the near one.
- **Window:** *Click on the picture to* marks the face, the joints (named
  one by one) or erases background left inside a picture (a flood of
  about the same colour, soft edge); *Try a move* animates the rigged
  picture. Parts are cut once per picture and kept (256 MB cache).

**Why:** the user wants every action smooth. Switching between pose
pictures jumps; a cut-out rig of one good picture bends through every
motion the app already has (walk, run, wave, cheer, sit, jump, story
motions) with no new animation data. Region growing along outlines
separates sleeves, hands and belts far better than distance alone (tested
on the user's own pictures: front with arms down, side view, hands on
hips).

**Consequences:** see KI-066 — cut-out joints show at large angles, the
hidden body is a plain fill, front views walk with legs swinging sideways.
Old versions keep `joints` and `facing` inside the picture data and switch
pictures as before.

## TD-041 — Mouth shapes from the voice (2026-12-13)

**Decision:** lip sync takes the mouth *shape* from the sound itself, as it
already took the *opening* from the loudness (TD-025). `voiceShapes` reads
every 10 ms of the voice:

- **Loudness** (at 48 kHz) relative to the line's loud parts: quiet bits
  stay closed.
- **Hiss**: the share of energy that changes within 4 samples (above about
  3 kHz) and **voicing** (normalised autocorrelation at 12 kHz, 70–400 Hz,
  the shortest period that repeats within 90 % of the best, so the pitch is
  not an octave low). Unvoiced hiss shows teeth ("e": s, sh) when loud,
  else "f".
- **Formants**: the voice at 12 kHz (low-passed), pre-emphasised, 30 ms
  Hamming window, linear prediction of order 12 (Levinson–Durbin); the
  roots of the prediction polynomial (Durand–Kerner) give the formants
  exactly even when the first two lie close together (spectrum peaks as a
  fallback). They are divided by a scale from the voice's median pitch
  (110 Hz → 1, 160 Hz → 1.2, at most 1.3), since women and children have
  higher formants.
- **Vowel → mouth** (`vowelShape`, adult-male Hz): F1 ≥ 620 open "a";
  F2 ≥ 1600 spread "e"; F2 < 1100 round ("u" when F1 < 460, else "o");
  F1 < 400 "u"; central vowels (the a in "about", Sinhala short a) "a" up
  to F2 1450, else "e". A quiet voiced hum with F1 < 330 is "m".
- A 50 ms majority filter removes wobbles; each video frame takes its most
  common shape (an open frame with none keeps the shape before).

Voice lines (`SpokenLine`, `LineSound`), recordings that replace a line
and the **Lip Sync** button all use it; the English spelling rules of
TD-028 are used only when the sound gives no shapes.

**Why:** spelling rules guessed the timing (shapes shared out evenly) and
gave Sinhala nothing; the sound has both. A phoneme recogniser would need
a model per language. Formant analysis is small, fast (well under a second
a line) and language-free. Checked on synthetic vowels (a man's and a
higher voice), the two Windows voices and both Sinhala voices.

**Consequences:** see KI-053 — what the lips do that the sound cannot show
(m/oo, fronted oo, stops) is approximate.

## TD-042 — The installer and the FFmpeg that ships (2026-12-13)

**Decision:** the Windows installer is made with **Inno Setup 6**
(`installer/CartoonForgeStudio.iss`, built by
`scripts/make-installer.bat`). It installs for the current user without
administrator rights (all users on request), adds a Start-menu entry and
an optional desktop icon, and on uninstall removes only what it installed.
It ships only what the app loads: the app and `cf_llm.exe`, Qt Core, Gui,
Widgets, Sql and Svg with the windows, styles, image-format and icon
plugins and only the SQLite driver (not Qt Test, Network, the other SQL
drivers, the DirectX shader compilers or software OpenGL, KI-008), ONNX
Runtime and whisper.cpp, the Microsoft C++ runtime next to the programs,
the user guide, the third-party licence list and the licence texts.

**FFmpeg:** an FFmpeg 8.1 built for the app (`scripts/build-ffmpeg.bat`):
LGPL-2.1 parts only (no `--enable-gpl`, `--enable-nonfree`, OpenH264 or
other outside libraries), one static `ffmpeg.exe` (12 MB) built with
MinGW-w64 GCC in MSYS2 — MSVC 14.44 crashes compiling
`libavformat/cbs.c`. Only what the app uses is enabled: reading MP4/MOV,
MKV/WebM, AVI, MPEG-TS/PS, FLV, ASF, WAV, MP3, OGG, FLAC, AAC, AC-3, AIFF
and pictures; decoding H.264, HEVC, MPEG-4/2/1, VP8/VP9, Theora, WMV1/2,
MJPEG and the usual sound codecs; encoding H.264 with Windows' Media
Foundation (`h264_mf`, needs D3D11VA in 8.1), AAC, GIF, PPM and raw sound;
the scale, fps, palette, split and format filters. Its source tarball
(signature checked), the build script and its configuration are shipped
with it, unchanged and replaceable (LGPL). The Production Studio greys out
encoders the FFmpeg in use does not have (`ffmpeg::encoders`), so Intel
Quick Sync is unavailable with the shipped one.

Tests that need sample files (MP3, OGG, FLAC, a two-colour video) use
small files in `tests/data`, made once with a full FFmpeg, and probe frames
as PPM, so they run with the shipped FFmpeg.

**Why:** fixable limit 5 — people who install the app should be able to
export videos without finding FFmpeg themselves; the downloaded build
compiles in OpenH264, which may not be redistributed (TD-008, KI-012).

**Consequences:** rarer formats (AV1, ProRes …) need another FFmpeg
(KI-069); building FFmpeg needs MSYS2 with MinGW GCC (in `D:\devtools`).

## TD-043 — Check Story and people named by who they are (2026-12-13)

**Decision:** before building, Story Studio → **Check Story…** lists what
the story needs (`checkStory`): characters (ready from the library, or
made), places (ready, or a named place shown with a stand-in background or
none → draw it), things (`objectsInText`: about 150 English object words
and Sinhala word starts; words next to each other make one thing, "biscuit
packet"; ready when the scene template has it) and actions (motions used,
and moments whose verb has no motion, with `closestMotion` — a table of
about 200 verbs to the 31 motions). Fixes: a motion per moment or the
nearest for all (`withMotion`, one undo step), and Draw Backgrounds.

People named by who they are (`StoryRoles`: about 40 roles — kid, shop
owner, teacher, mother, grandpa, police officer … and their Sinhala words)
are characters: found after "the", "a", "his" … or opening a sentence,
matched in any letter case and, in Sinhala, without the case ending, so
"මුදලාලිගෙන්" is still the shop owner. A Sinhala story keeps the Sinhala
word as the name. New role characters get a fitting look on top of their
random one (age: short legs, grey hair and glasses; man or woman: hair and
clothes; job: uniform colours, cap, glasses).

When a sentence has no verb the reader knows, the doers are the names
before the first other word and that word is the verb ("The kid gives
money to the shop owner": the kid, "gives"); before, every name in the
sentence was taken as doing it and the verb was looked for after the last
one.

**Why:** the user's stories name people by their role and use verbs the
reader does not know; those moments became narration or stood still
without saying so. The list shows the gaps before building, and the fixes
use what the app has. Drawing missing things and holding them come next
(the agreed order).

**Consequences:** see KI-067 — word lists, not understanding.

## TD-044 — Holding things (2026-12-13)

**Decision:** any thing (picture or shape) can be held: a new text property
**Held by** ("<character object id>|r" or "|l", stepped like Expression;
saved as `heldBy`) says who holds it. When drawing (`withHeldThings`,
used by `paintScene`), a held thing is moved to that hand — the hand at its
top, the thing hanging a quarter of its height below — and drawn right
after its holder. `handPoint` gives a hand's position for a pose: the arm's
end for characters made from parts, the bent hand joint for rigged
pictures, a point at the side for other pictures.

New motions (35 in all): **give** (the right hand reaches out at chest
height and comes back), **take** (reaches out, then holds), **hold** (holds
in front of the body), **pick up** (bends down with the feet kept on the
ground, then holds). Their arm values are written as values, not offsets,
so a take can follow a give.

Story building (`addHeldThings`): the first thing a moment names
(`objectsInText`) comes into the scene once — the scene's drawn picture
for it (`StoryScene::props`) or a coloured rounded shape about a seventh of
the character's height — on the ground beside the character. "Give" puts
it in the giver's hand, turns giver and receiver (the other character the
moment names) to face each other, makes the receiver take, and hands it
over 55 % through; "take" and "pick up" put it in the hand half-way;
"hold"/"carry" from the start; "eat"/"drink" holds it and food is gone at
the end. Things the scene template already has (bench, tree) are not
added again.

**Why:** stories give and take things (the user's example: a kid and a
shop owner and a biscuit packet); the app had no way to show it. Using the
pose's hand keeps every motion working with a thing in hand.

**Consequences:** see KI-068.

## TD-045 — Smooth elbows and knees (2026-12-13)

**Decision:** a rigged picture's arm or leg is also kept as one picture
(`RigLimb`: both parts together). When the elbow or knee is bent, the limb
is drawn rigid with the upper part's turn on the root side of the line
that halves the joint's angle and with the lower part's turn on the other
side — each clipped so it leaves out a square of about five limb widths
around the joint — and the square is drawn through a 6 × 6 mesh: each mesh
point moves with a blend of the two turns (smoothstep over about a limb
width across the halving line), and each triangle maps its piece of the
picture with an affine transform. Triangles are drawn a little bigger and
from a slightly larger source area so no hairlines show. An unbent limb is
drawn as one picture. Shoulders, hips and the neck keep the shared round
areas of TD-040.

**Why:** the user wants every action smooth; the cut-out joint showed its
round edge and a notch at large bends (KI-066).

**Consequences:** a bent joint costs about 70 small clipped drawings per
limb; shoulders and hips are still cut-out joints.

## TD-046 — T-pose pictures (2026-12-13)

**Decision:** the best picture for a rigged character is a front-view
T-pose: nothing is hidden behind the arms, so the cut is clean.
`findTPoseJoints` finds its 13 joints from the picture's shape: the arms
are the rows in the upper half that reach both sides; the body is the
widest run just below them; the neck lies half-way between the narrowest
row above the arms (the chin) and the top of the arms; shoulders sit at the
body's sides a quarter of an arm's thickness above the arm's middle line;
hands near the ends; elbows half-way; the legs are where a row splits into
two runs (hips 6 % of the height above the split, feet near the bottom,
knees half-way), each at the middle of its run. Pictures that do not fit
give nothing. The Picture Character window does it when a picture is added
and with **Find Joints**.

An arm drawn held out more than 35° from hanging counts its turn from a
hanging arm (10° out, like the app's own characters), so a T-pose character
stands with its arms down. For such an arm, the body ends at that shoulder
(it may not grow past it, and keeps no sleeve beyond it), and pixels of the
body mostly surrounded by arm (an arm's edge) are left out.

**Why:** the user's pictures with arms against the body left smears and
scraps; a T-pose picture the user made from the same character moved
cleanly in every pose, and finding the joints by rule saves the 13 clicks.

**Consequences:** see KI-070.

## TD-047 — Effects and transitions (2026-12-13)

**Decision:** a scene has `weather` (kind, amount 0–1, wind −1–1),
`effects` (glow, blur 0–1) and `transition` (cut, fade through black,
dissolve, wipe from either side; 0.1–5 s), saved only when set.
Weather is drawn over the camera frame after the scene by `paintWeather`:
light particles whose places are worked out from the time in the scene
(`SceneContext::time`) and a fixed random number per particle, so a frame
is the same each time it is drawn, particles move smoothly and wrap round
the edges, and nothing is stored or simulated. Glow and blur are applied to
the finished frame: a small copy (shrunk, two 3 × 3 box passes, stretched
back) laid on with *Screen* for glow and over the picture for blur.
A transition is made at export: during the first seconds of a scene the
frame is mixed with the last frame of the scene before (black before the
first scene) by `blendTransition`; a scene's length does not change.
Story words set the weather (`weatherForText`: about 40 English words and
Sinhala stems; "leaves" only as falling leaves), and scenes built from a
story fade in over 0.5 s.

**Why:** the user asked for rain, snow, smoke, glow, blur, fades and wipes
as part of automating story → cartoon; drawing from the time keeps preview,
scrubbing and export identical without particle state.

**Consequences:** see KI-071.

## TD-048 — Fix-up brush for pictures (2026-12-13)

**Decision:** the Picture Character window gets a fourth click mode, *Fix
with a brush*. `brushStroke` (CharacterPictures) draws the stroke as a
soft-edged coverage mask (an antialiased round-capped path, radius in
picture pixels; the size the user sets is as seen on the preview) and
changes only the pixels under it: **Paint** mixes in a colour, **Erase**
lowers alpha, **Mend** fills the covered pixels by onion peeling — each
round, unknown pixels next to known ones take the average of their known
neighbours (alpha included, so mending at an edge stays see-through) —
then mixes the result in by coverage. Right-click takes a colour from the
picture. Brush strokes and *Erase background left inside* share an undo
list of the last 30 picture changes; a changed picture is imported again
when the character is saved.

**Why:** pictures from online AI image makers often have stray lines,
spots, background left between limbs or a sleeve seam (KI-070) that spoil
the moving parts; a small mend brush fixes them inside the app without an
outside paint program. Onion peeling is simple, fast for brush-sized areas
and needs no model.

**Consequences:** see KI-072.

## TD-049 — AI-drawn things (2026-12-13)

**Decision:** the Draw Backgrounds window gets a second mode, *Draw
Things* (opened from Story Studio's **Draw Things…** or from Check Story).
Its list holds the things the storyboard's scenes show (`thingsToShow`:
`objectsInText` over the scene's words, minus what its scene template has
already), each once. `thingRequest` asks the same local model for a single
flat cartoon object, whole and centred, on a plain white background (no
hands, scenery, shadow or text; square, seed from the thing's name).
`thingPicture` cuts the background away by a flood from the edges like
`removeBackground`, but decided on a blurred copy (SD-Turbo's "white" is a
speckled off-white with dark corners; thin dark outlines still stop the
flood), then keeps only the biggest connected piece (dark corners, a
separate shadow and crumbs drop away) and crops it. The picture is refused
when that piece fills the picture edge to edge (a whole scene was drawn)
or is under 1 % of it, and then drawn once more with another seed before
the thing stays a simple shape. A drawn picture takes the
style's colours (`fitToStyle`), joins the project's assets and is stored
as a `StoryProp` in every scene that shows the thing (`withThingPicture`,
one undo step); building already turns props into image objects (TD-044).
Check Story counts a thing with a picture as ready and offers **Draw
Things…** for the rest.

**Why:** the user wants any story to give a good cartoon, filling gaps
instead of leaving coloured boxes; one picture per thing keeps a biscuit
packet the same in every scene and costs one drawing, not one per scene.
Drawing on white and cutting out reuses the cut-out code and needs no
second model (no background-removal network).

**Consequences:** see KI-073.

## TD-050 — Episodes and a render queue (2026-12-13)

**Decision:** a project keeps, beside the whole film (`FilmOrder`), a list
of **episodes** (`Episode`: id, name, scene ids in play order) in
project.json (`episodes`), changed as part of the project metadata so each
change is one undo step. Unlike the film, an episode holds only the scenes
put in it: a new scene does not join it by itself. Production Studio shows
the whole film or an episode in the Film list (chosen at the top); ticking
adds a scene at the episode's end, Earlier/Later reorder its scenes, and
*Whole episode* exports it with the episode's name.

The **render queue** (`RenderQueue`, core) holds tasks — a title, the
scene ids, the export settings and a state — and runs them one at a time
with the existing `ExportJob`. The export input is made just before each
task runs (so it uses the project as it is then). A failed task does not
stop the queue; Stop cancels the running task and puts it back to waiting.
Two waiting tasks may not write the same file, and default output names
skip the files queued tasks will write. Single Export and the queue never
run at once. The queue is not saved.

**Why:** the user wants to make a series — several stories, each its own
video — and to leave the computer making them; one film per project and
one export at a time made that slow and manual.

**Consequences:** see KI-074.

## TD-051 — WebM and see-through video (2026-12-13)

**Decision:** two new export formats through FFmpeg: **WebM** (libvpx
VP9, `-deadline good -cpu-used 4 -row-mt 1`, 70 % of the MP4 bit rate,
Opus sound at 160 kbit/s) and **MOV for video editors** (FFmpeg's own
`prores_ks`: 422 HQ, or 4444 with 16-bit alpha; 16-bit PCM sound). A
**see-through background** is offered for WebM (`yuva420p`,
`-auto-alt-ref 0`), ProRes 4444 and PNG sequences (ARGB). Frames go to
FFmpeg as straight (not premultiplied) BGRA. For a see-through frame
(`renderCameraFrame(…, transparent)`), `withoutBackground` keeps only
characters, 3D models and things held at any time in the scene (a
`heldBy` value or a Held by track); the objects and their shadows are
drawn on a clear picture, the light is then laid over it and the picture
is put back to the drawn coverage (so a night tint colours the characters
but not the empty parts), and the weather and picture effects follow. A
*fade through black* becomes a dissolve, and the gaps outside the camera
picture stay clear.

The app's own FFmpeg (TD-042) now links libvpx 1.17 and libopus 1.6
(BSD-3, static, from MSYS2) and has the WebM muxer, `prores_ks`, and the
`libvpx_vp9` and `prores` decoders (to read the alpha back); the
program still needs only Windows' own DLLs; their
licences ship beside it. The Production Studio greys out a format whose
encoder the FFmpeg in use lacks (`requiredEncoder`, `ffmpeg::encoders`)
and refuses it with the reason.

To use the encoder check, the installer branch (0.8.16) was merged into
this line of features.

**Why:** item 6 of the agreed list; a see-through cartoon can be laid over
real video or other cartoons in any editor, and WebM is the open web
format. VP9 and ProRes are the formats editors and browsers read with
alpha; H.264 cannot carry it.

**Consequences:** see KI-075. The shipped `ffmpeg.exe` grows (VP9 and
Opus encoders).

## TD-052 — Fixing joints and face marks by hand (2026-12-13)

**Decision:** in the Picture Character window, with *Mark the joints* or
*Mark the face* chosen, every placed point can be dragged: the preview
finds the point within 11 pixels of the mouse (the nearest), draws it
larger with its name (`rigJointName`, or eye / mouth), follows the mouse
while dragging (kept on the picture) and hands the new place to the dialog
on release (`movePoint`), as one undo step. The undo list (shared with the
brush, TD-048) now keeps the whole entry — picture, joints and face marks —
but not its use and size, which stay as they are. The point last pressed
can be nudged with the arrow keys by one preview pixel (Shift: ten); a run
of nudges of the same point is one undo step (`nudgePoint`). Once all 13
joints (or all three face marks) are placed, a click away from them does
nothing; before, it started the marking again, which a slightly missed
drag would now trigger by accident — Clear Joints / Clear Face do it. Eyes
stay ordered left to right after a move.

**Why:** item 7 of the agreed list: where the automatic steps (T-pose
joints, TD-046) or a quick click put a point slightly wrong, the only fix
was to mark everything again.

**Consequences:** see KI-076.

## TD-053 — An optional online helper: Gemini (2026-12-13)

**Decision:** Google's Gemini API is an optional helper, off by default,
used only with the user's own API key. `cf::online` sends
`generateContent` requests (`/v1beta/models/<model>:generateContent`) with
Qt Network over HTTPS (Windows' own TLS, `qschannelbackend`; OpenSSL is not
shipped), the key in the `x-goog-api-key` header — never in the address,
which may end up in logs — and a 3-minute limit. Pictures are asked with
`responseModalities: ["IMAGE"]` and `imageConfig.aspectRatio` (the nearest
supported shape); the picture is the first part with `inlineData`.
Blocked requests (`promptFeedback.blockReason`, an empty candidate with a
SAFETY/PROHIBITED finish reason) and HTTP errors (bad key, 403, 402, 404
model, 429 limit, 5xx, no connection) become plain messages that never
contain the key. Defaults: `gemini-3.1-flash-lite-image` ("Nano Banana 2
Lite", the cheapest image model) and `gemini-3.5-flash-lite` for text,
both changeable in Settings because Google renames models.

The key is stored in the settings file only encrypted with Windows DPAPI
for the current user (with app-specific entropy, `cf::secret`); it is
never written to a project, shown again or logged. `CF_GEMINI_BASE_URL`
points requests at a stand-in server (tests only).

Uses: (1) Draw Backgrounds / Draw Things offer *Gemini online* as the last
model; the same prompts are sent (what to leave out is said in words, as
Gemini has no negative prompt) and the same cut-out and style colouring
follow (TD-049). (2) **Draw with Gemini…** in the Picture Character window
asks for the described character full-body, from the front, in a T-pose
on plain white (4:5), and adds it like a picture, so the background is cut
away and the joints are found (TD-046). (3) **Ask Gemini** in Check Story
sends the unknown verbs and the motion ids and names, asks for JSON
(`responseMimeType`), and uses only known verbs and motion ids from the
answer.

**Why:** item 8 of the agreed list. The local drawing model is slow on the
user's laptop and cannot reach the look of the user's reference cartoons;
the user already made character pictures with an online AI image maker.
Keeping it optional keeps the app fully offline for anyone who wants that.

**Consequences:** see KI-077. The installer now ships Qt Network and the
Windows TLS plugin.
