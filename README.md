# CartoonForge Studio

A free, offline-first 2D cartoon creation studio for Windows. It targets
ordinary laptops: an Intel i5 with integrated graphics, 16 GB RAM and no
NVIDIA GPU.

> **Status: Phase 8 (Advanced) in progress — version 0.8.18: facial animation, parallax, lighting, smarter story scenes, 3D models and a guided build tour.**
> Projects, the Character, Scene, Animation, Story, Audio and Production
> studios, the asset library, settings, undo/redo, autosave and crash
> recovery work. Optional offline AI features (Phase 7): text-to-speech
> voices, lip sync, subtitles, speech recognition and an AI story writer.
> Phase 8 so far: mouth shapes from the words, blinks and eye looks;
> parallax depth and camera moves; lighting, shadows and glowing lights;
> story scenes with time of day, staging and a moving camera; 3D models;
> a cursor tour that shows how a story is built; light that changes during a scene; stories in Sinhala and many more action words; style from a video.
> See [docs/DEVELOPMENT_STATUS.md](docs/DEVELOPMENT_STATUS.md).

## What works today

- Create, open, save, "save as" (copy) and close projects
- Versioned project format (`project.json` + SQLite `project.db`) with backups
- Autosave to a separate recovery copy, plus a crash-recovery prompt on reopen
- One-instance-per-project locking (stale locks after a crash are handled)
- Asset Library:
  - import PNG/JPEG/BMP/GIF/SVG/WAV/MP3/OGG/FLAC/MP4/MOV/WEBM/MKV, by dialog or drag-and-drop,
    in the background with a progress bar and Cancel (the window stays usable)
  - duplicate detection (SHA-256) and missing-file detection with relocate
  - search, type filter, favourites, tags and rename
  - thumbnails generated in the background and cached on disk
- Voices (text-to-speech, offline):
  - Windows voices out of the box; optional VITS voice models (e.g. Sinhala)
    run with ONNX Runtime
  - voice manager in Settings: language, size, memory, licence, try a voice
  - Story Studio: a voice per character and for the narrator, **Make Voices**
    fills every dialogue placeholder (one undo step)
  - Audio Studio: **Speak…** a new or selected line, **Voice All Lines**
  - lip sync: mouths follow voices and recordings; longer lines move the rest
    of the scene so the story stays in step
- Character Studio:
  - characters built from original cartoon parts (head, body, legs, hands,
    eyes, eyebrows, nose, mouth, hair, clothes, shoes, accessories), drawn in
    code so every colour can change
  - 10 built-in expressions plus custom ones; pose preview (rig-ready model)
  - characters from your own PNG/SVG artwork, in layers
  - library with categories, search, duplicate, delete, `.cfchar` export/import
- Scene Studio:
  - scenes made of characters, images and shapes on a zoomable 2D canvas
  - move, rotate, resize, flip, opacity; arrow-key nudge; duplicate (Ctrl+D)
  - layers: order, show/hide, lock; align to camera, fill camera
  - drag from the Characters / Images / Shapes palette, or double-click
  - camera frame of the video size: drag it, or set centre and zoom
  - templates drawn in code: sunny park, night, room, beach
- Animation Studio:
  - frame-based timeline per scene: keyframes for position, rotation, scale,
    opacity, character joints, mouth, expression and the camera
  - Auto-key, Set Key, move/copy/paste/delete keys, jump between keys
  - step, linear, ease and Bézier curves, with a curve editor
  - drag a hand or foot to bend an arm or leg (IK)
  - 12 motion presets (idle, walk, run, jump, sit, stand, fall, wave, dance,
    talk, cry, laugh) that write ordinary, editable keys
  - real-time preview with loop and a quality setting, with the scene's sound
- Story Studio:
  - write a story (or start from the example); it is turned into an
    editable storyboard offline, with simple rules and no AI
  - scenes, cast, dialogue, actions and feelings; warnings for anything it
    cannot animate
  - choose who plays each character, or let it make new ones
  - Build Scenes makes ordinary, animated scenes with dialogue placeholders
    to record; building again updates them; one undo step
  - optional **AI Writer…**: a local language model (llama.cpp, GGUF) turns
    a free-form story into a script, or writes one from an idea
- Audio Studio:
  - sound tracks per scene: add sounds at the playhead, drag to move, drag
    edges to trim, volume, fades, mute
  - waveforms, playback, microphone recording onto a Voice track
  - the words of each clip (its subtitle); **Transcribe** them with
    optional offline speech recognition (whisper.cpp)
- Production Studio:
  - film order (move scenes, leave scenes out), undoable
  - export MP4 (H.264 + AAC), GIF, PNG sequence or WAV, for the whole film
    or one scene, with presets (720p/1080p) or a custom size
  - subtitles: a `.srt` file and/or the words drawn in the picture
  - background export with progress, time left, Cancel, logs and history
  - MP4/GIF use FFmpeg as a separate program (set its location in Settings)
- Undo/redo (Ctrl+Z / Ctrl+Y) for character and scene edits and project properties
- Dark and light themes, Beginner/Advanced interface level, memory monitor (Advanced)
- Keyboard shortcuts (F1 lists them)

## Quick start (developers)

```bat
scripts\build.bat              :: configure + build + run all tests
build\msvc-release\bin\CartoonForgeStudio.exe
```

Requirements and options: [docs/BUILD_INSTRUCTIONS.md](docs/BUILD_INSTRUCTIONS.md).

## Documentation

| Document | Purpose |
|---|---|
| [docs/SRS.md](docs/SRS.md) | Software requirements |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | Modules, layering, threading |
| [docs/PROJECT_FORMAT.md](docs/PROJECT_FORMAT.md) | On-disk project format (versioned) |
| [docs/DEVELOPMENT_ROADMAP.md](docs/DEVELOPMENT_ROADMAP.md) | Phases 1–9 |
| [docs/DEVELOPMENT_STATUS.md](docs/DEVELOPMENT_STATUS.md) | What is done, what is next |
| [docs/TECHNICAL_DECISIONS.md](docs/TECHNICAL_DECISIONS.md) | Decision log |
| [docs/TEST_REPORT.md](docs/TEST_REPORT.md) | Latest test results |
| [docs/KNOWN_ISSUES.md](docs/KNOWN_ISSUES.md) | Known problems and limitations |
| [docs/BUILD_INSTRUCTIONS.md](docs/BUILD_INSTRUCTIONS.md) | How to build and test |
| [docs/USER_GUIDE.md](docs/USER_GUIDE.md) | How to use the app |
| [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md) | Dependencies and licences |

## Privacy

No telemetry, no accounts, no uploads. The application never contacts the
internet.
