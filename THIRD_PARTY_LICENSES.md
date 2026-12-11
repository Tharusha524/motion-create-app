# Third-Party Licences and Dependency Inventory

_Last reviewed: 2026-12-11 (Phase 5). This is the dependency inventory
(SBOM-lite) until a generated SBOM is added in Phase 9._

## Shipped with the application

| Component | Version | Licence | How it is used | Obligations |
|---|---|---|---|---|
| Qt — Core, Gui, Widgets, Sql, Svg, Concurrent | 6.8.3 | LGPL-3.0 (open-source option) | Dynamically linked DLLs and plugins, unmodified | Ship the LGPL-3.0 and GPL-3.0 texts; state that Qt is used (Help → About Qt); provide Qt source or a written offer; allow users to replace the Qt DLLs; no EULA terms that forbid reverse engineering for that purpose |
| SQLite | bundled inside Qt's `qsqlite` plugin | Public domain | Project database | None |
| miniaudio | 0.11.26 (vendored header, SHA-256 `6b376c7f…c3e0e`) | Public domain (Unlicense) or MIT-0, at the user's choice | Compiled into `cf_core` (`third_party/miniaudio`): sound decoding, playback, recording | None; licence text kept in `third_party/miniaudio/LICENSE` |
| Microsoft Visual C++ runtime | 14.44 | Microsoft redistributable licence | Required by the executable (to be bundled by the installer) | Redistribute only the official redistributable |

Qt plugins deployed: platforms (`qwindows`), styles, imageformats (`qgif`,
`qico`, `qjpeg`, `qsvg`), iconengines (`qsvgicon`), and sqldrivers. Only
`qsqlite` is used, but `windeployqt` 6.8.3 also copies the ODBC, PostgreSQL
and Mimer drivers (it ignores `--exclude-plugins` for them), plus Qt Network
and TLS plugins. None of these are loaded. The installer will leave them out
(KI-008).

## Build and test only (not shipped)

| Component | Version | Licence | Use |
|---|---|---|---|
| GoogleTest | 1.15.2 (SHA-256 `f179ec21…c0bf9f`) | BSD-3-Clause | Unit tests |
| Qt Test | 6.8.3 | LGPL-3.0 | `QSignalSpy` in tests |
| CMake, Ninja, MSVC Build Tools | 3.31.6 / bundled / 14.44 | BSD-3 / Apache-2.0 / Microsoft | Build |

## Used at run time, not shipped yet

| Component | Version | Licence | Use / notes |
|---|---|---|---|
| FFmpeg (shared, `lgpl` build) | 8.1 | LGPL-2.1+ (verified `--disable-libx264`, no `--enable-gpl` or `--enable-nonfree`) | `ffmpeg.exe` run as a separate program for MP4/GIF export and OGG/video sound (TD-019). The dev build copies it to `bin/ffmpeg/` for testing. **This build compiles in OpenH264, which Cisco's patent licence does not cover. Do not ship it** (TD-008, KI-012). When a build is shipped: include its LGPL text and source offer, unmodified and replaceable. |

## Present on the dev machine, not yet used

| Component | Version | Licence | Planned use / notes |
|---|---|---|---|
| OpenCV | 4.14.0 | Apache-2.0 | Possible image processing (Phase 3+) |
| ONNX Runtime | 1.31.1 | MIT | Optional AI plugins (Phase 7) |
| whisper.cpp | 1.9.5 | MIT (code). Model weights are licensed separately. | Optional speech recognition (Phase 7) |

## Original project assets

All icons in `src/ui/resources/icons/` and the stylesheet were created for
CartoonForge Studio and are covered by the project's own licence. No
third-party artwork, fonts, sounds or models are included.

## Rules for adding anything

1. Check the licence of the code **and**, separately, of any models,
   artwork, sounds or datasets.
2. Prefer MIT, BSD, Apache-2.0 or public domain. LGPL is acceptable only when
   dynamically linked. GPL, AGPL, non-commercial or "research only" items
   need explicit approval.
3. Add a row to this file in the same change.
