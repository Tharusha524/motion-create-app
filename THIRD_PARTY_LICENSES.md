# Third-Party Licences and Dependency Inventory

_Last reviewed: 2026-12-11 (Phase 7, text-to-speech). This is the dependency inventory
(SBOM-lite) until a generated SBOM is added in Phase 9._

## Shipped with the application

| Component | Version | Licence | How it is used | Obligations |
|---|---|---|---|---|
| Qt — Core, Gui, Widgets, Sql, Svg, Concurrent, Network (with the Windows TLS plugin `qschannelbackend`) | 6.8.3 | LGPL-3.0 (open-source option) | Dynamically linked DLLs and plugins, unmodified | Ship the LGPL-3.0 and GPL-3.0 texts; state that Qt is used (Help → About Qt); provide Qt source or a written offer; allow users to replace the Qt DLLs; no EULA terms that forbid reverse engineering for that purpose |
| SQLite | bundled inside Qt's `qsqlite` plugin | Public domain | Project database | None |
| miniaudio | 0.11.26 (vendored header, SHA-256 `6b376c7f…c3e0e`) | Public domain (Unlicense) or MIT-0, at the user's choice | Compiled into `cf_core` (`third_party/miniaudio`): sound decoding, playback, recording | None; licence text kept in `third_party/miniaudio/LICENSE` |
| ONNX Runtime C API headers | 1.31.1 (`onnxruntime_c_api.h`, `onnxruntime_ep_c_api.h`, `onnxruntime_error_code.h`) | MIT | Compiled into `cf_core` (`third_party/onnxruntime`): declarations only, to call `onnxruntime.dll` when it is present (TD-024) | Keep the licence text (`third_party/onnxruntime/LICENSE`) |
| whisper.cpp / ggml C API headers | 1.9.5 (`whisper.h`, `ggml.h`, `ggml-cpu.h`, `ggml-backend.h`, `ggml-alloc.h`) | MIT | Compiled into `cf_core` (`third_party/whisper`): declarations only, to call `whisper.dll` when it is present (TD-026) | Keep the licence text (`third_party/whisper/LICENSE`) |
| llama.cpp / ggml | 1.1.0-dev (commit `1715275`, CPU, AVX2) | MIT | Linked statically into the optional helper `cf_llm.exe` (AI story writer, TD-027); built only when `CF_LLAMA_DIR` is set | Ship the licence text (`third_party/llama/LICENSE`) with `cf_llm.exe` |
| Windows Speech API (SAPI 5) | part of Windows | Windows licence | `sapi.lib` / COM: the Windows voices (TD-024) | None; nothing is redistributed |
| Microsoft Visual C++ runtime | 14.44 | Microsoft redistributable licence | Required by the executable (bundled by the installer next to the programs) | Redistribute only the official redistributable |
| ONNX Runtime (`onnxruntime.dll`) | 1.31.1 (CPU) | MIT | Runs optional voice models (TD-024). Shipped by the installer in `onnxruntime\` (TD-042). Loaded at run time only when a model voice speaks; the dev build copies it to `bin/onnxruntime/` when `CF_ONNXRUNTIME_DIR` is set. Not shipped yet (KI-046); when shipped, include its LICENSE and ThirdPartyNotices. |
| whisper.cpp (`whisper.dll`, `ggml.dll`, `ggml-base.dll`, `ggml-cpu.dll`) | 1.9.5 (CPU) | MIT | Optional speech recognition (TD-026). Shipped by the installer in `whisper\` (TD-042). Loaded at run time only when a clip is transcribed; the dev build copies the DLLs to `bin/whisper/` when `CF_WHISPER_DIR` is set. Not shipped yet (KI-047); when shipped, include its LICENSE. |
| FFmpeg (static, built for the app) | 8.1 | LGPL-2.1+ (only LGPL parts: no `--enable-gpl`, `--enable-nonfree` or OpenH264; the only outside libraries are libvpx and libopus below; `BUILD-CONFIGURATION.txt`) | `ffmpeg.exe` run as a separate program for MP4/GIF export and OGG/video sound (TD-019, TD-042); built by `scripts/build-ffmpeg.bat` with MinGW-w64 GCC | Shipped in `ffmpeg\` with its LGPL text, the unmodified source tarball, the build script and its configuration; replaceable |
| libvpx (in the shipped FFmpeg) | 1.17.0 | BSD-3-Clause + patent grant (`LICENSE-libvpx.txt`, `PATENTS-libvpx.txt`) | VP9 video for WebM export (TD-051); linked statically into `ffmpeg.exe` from MSYS2 | Licence texts shipped in `ffmpeg\` |
| libopus (in the shipped FFmpeg) | 1.6.1 | BSD-3-Clause (`LICENSE-opus.txt`) | Opus sound for WebM export (TD-051); linked statically into `ffmpeg.exe` from MSYS2 | Licence text shipped in `ffmpeg\` |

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
| FFmpeg (BtbN `lgpl-shared` download) | 8.1 | LGPL-2.1+, but compiles in OpenH264 | Development only (it made the sample files in `tests/data`); never shipped (KI-012) |
| MSYS2, MinGW-w64 GCC, NASM | 2026 / 16.2 / 3.02 | BSD / GPL-3.0 with runtime exception / BSD | Builds the shipped FFmpeg; nothing of them is shipped (static libgcc/winpthreads parts are under the GCC runtime exception) |
| Qt Test | 6.8.3 | LGPL-3.0 | `QSignalSpy` in tests |
| CMake, Ninja, MSVC Build Tools | 3.31.6 / bundled / 14.44 | BSD-3 / Apache-2.0 / Microsoft | Build |

## Used at run time, not shipped

| Component | Version | Licence | Use / notes |
|---|---|---|---|

## Present on the dev machine, not yet used

| Component | Version | Licence | Planned use / notes |
|---|---|---|---|
| OpenCV | 4.14.0 | Apache-2.0 | Possible image processing (Phase 3+) |

## Original project assets

All icons in `src/ui/resources/icons/` and the stylesheet were created for
CartoonForge Studio and are covered by the project's own licence. No
third-party artwork, fonts, sounds or models are included.

## Voices (not included)

No voice models are shipped. Voices a user adds are listed in Settings →
Voices with the licence from their `voice.json`; the user must check it
before publishing videos. Example used in development tests (optional,
`CF_TEST_VOICE_MODELS`): Sinhala VITS voices "Roshan" and "Sanuki",
MPL-2.0 (dialoglk SinhalaVITS-TTS models). Piper / espeak-ng voices are not
supported because espeak-ng is GPL (constraint C-7).

## Speech recognition models (not included)

No recognition models are shipped. Models a user adds are listed in
Settings → Speech recognition with the licence from their `model.json`
("Not stated — check before sharing" when there is none). Used in
development tests (optional, `CF_TEST_RECOGNITION_MODELS`): OpenAI Whisper
small in ggml format (MIT).

## Language models (not included)

No language models are shipped. Models a user adds are listed in Settings
→ AI story writer with the licence from their `model.json` or LICENSE file
("Not stated — check before sharing" when there is none). Used in
development tests (optional, `CF_TEST_STORY_MODEL`): Qwen3.5-4B
Q4_K_M GGUF (Apache-2.0).

## Drawing program and image models (not included)

Neither is shipped. The user adds stable-diffusion.cpp's `sd-cli`
(MIT; its release builds also contain ggml (MIT) and libwebp (BSD-3-Clause))
to the drawing folder; the app only runs it as a separate program
(TD-037). Image models a user adds are listed in **Draw Backgrounds** with
the licence from their `model.json` or LICENSE file ("Not stated — check
before sharing" when there is none). Used in development tests (optional,
`CF_TEST_DRAW_DIR`): stable-diffusion.cpp master-1236 (CPU and Vulkan
builds), the TAESD decoder (madebyollin/taesd, MIT) and SD-Turbo Q8 GGUF
(Stability AI Community License: free use,
also commercial, for individuals and organisations under US$1M yearly
revenue; read it before selling videos).

## Rules for adding anything

1. Check the licence of the code **and**, separately, of any models,
   artwork, sounds or datasets.
2. Prefer MIT, BSD, Apache-2.0 or public domain. LGPL is acceptable only when
   dynamically linked. GPL, AGPL, non-commercial or "research only" items
   need explicit approval.
3. Add a row to this file in the same change.
