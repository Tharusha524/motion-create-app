# CartoonForge Studio

A free, offline-first 2D cartoon creation studio for Windows. It targets
ordinary laptops: an Intel i5 with integrated graphics, 16 GB RAM and no
NVIDIA GPU.

> **Status: Phase 1 (Foundation) — version 0.1.0.**
> Projects, the asset library, settings, autosave and crash recovery work.
> The Character, Scene, Animation, Story, Audio and Production studios are
> planned for later phases and are shown as information pages in the app.
> See [docs/DEVELOPMENT_STATUS.md](docs/DEVELOPMENT_STATUS.md).

## What works today

- Create, open, save, "save as" (copy) and close projects
- Versioned project format (`project.json` + SQLite `project.db`) with backups
- Autosave to a separate recovery copy, plus a crash-recovery prompt on reopen
- One-instance-per-project locking (stale locks after a crash are handled)
- Asset Library:
  - import PNG/JPEG/BMP/GIF/SVG/WAV/MP3/OGG/FLAC/MP4/MOV/WEBM/MKV, by dialog or drag-and-drop
  - duplicate detection (SHA-256) and missing-file detection with relocate
  - search, type filter, favourites, tags and rename
  - thumbnails generated in the background and cached on disk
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
