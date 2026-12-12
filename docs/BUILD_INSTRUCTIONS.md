# Build Instructions

## Requirements

| Tool | Version used | Notes |
|---|---|---|
| Windows | 10/11 x64 | |
| Visual Studio 2022 Build Tools | 17.14, MSVC 14.44 | "Desktop development with C++" workload, Windows SDK 10.0.26100 |
| CMake | 3.25 or newer (3.31.6 bundled with VS) | |
| Ninja | bundled with VS | |
| Qt | 6.8.3, `msvc2022_64` kit | Modules: Core, Gui, Widgets, Sql, Svg, Concurrent, Test |
| GoogleTest | 1.15.2 | Fetched by CMake; test-only |

The developer machine has these under `D:\devtools\` (Qt in
`D:\devtools\Qt\6.8.3\msvc2022_64`, Build Tools in `D:\devtools\VSBuildTools`).
Everything lives on D: because C: has very little free space.

miniaudio is vendored in `third_party/miniaudio` (nothing to install).

**FFmpeg** is optional. It is not needed to build, but MP4/GIF export, OGG
and video sound, and some tests need `ffmpeg.exe` (an LGPL build; see
TD-008 and TD-019). Set `CF_FFMPEG_DIR` to the folder that contains
`ffmpeg.exe` and its DLLs, and the build copies them to `bin\ffmpeg\`.
`scripts\build.bat` uses
`D:\devtools\ffmpeg\ffmpeg-n8.1-latest-win64-lgpl-shared-8.1\bin` by default.
Tests that need FFmpeg are skipped when it is missing.

**ONNX Runtime** (voice models) and **whisper.cpp** (speech recognition)
are optional and only loaded at run time: set `CF_ONNXRUNTIME_DIR` and
`CF_WHISPER_DIR` to have the build copy them next to the app. `build.bat`
uses `D:\devtools\onnxruntime-1.31.1\bin` and
`D:\devtools\whisper-1.9.5\bin` when they exist. **llama.cpp** (a static
CPU build installed with `cmake --install`) is optional too: set
`CF_LLAMA_DIR` to its install folder (`include`, `lib\cmake\llama`) to build
the `cf_llm.exe` helper for the AI story writer (`build.bat` uses
`D:\devtools\llama-1.1.0` when it exists). OpenCV is not needed.

## Build and test

```bat
scripts\build.bat                 :: RelWithDebInfo build + all tests
scripts\build.bat msvc-debug      :: Debug build + tests
scripts\build.bat msvc-asan       :: AddressSanitizer build + tests (memory errors)
scripts\build.bat msvc-release notest
```

Notes:

- **Debug** builds skip `cf_llm.exe` (the llama.cpp libraries are release
  builds and cannot be linked into a debug program) and do not judge the
  speed tests (the time is printed, the limit is checked only in optimized
  builds).
- **AddressSanitizer** (`msvc-asan`, option `CF_ASAN`) is for test runs only.
  The programs need `clang_rt.asan_dynamic-x86_64.dll` on `PATH`, from
  `<VS>\VC\Tools\MSVC\<version>\bin\Hostx64\x64`, e.g.
  `set PATH=%CF_VS_DIR%\VC\Tools\MSVC\14.44.35207\bin\Hostx64\x64;%PATH%`
  and `set ASAN_OPTIONS=detect_leaks=0`. It does not build `cf_llm.exe`.
- If a build stops with `LNK1168: cannot open … for writing` or
  `CreateProcess: Access is denied`, run it again: an antivirus scan briefly
  locked a new file; the build carries on where it stopped.

If your tools are installed elsewhere, set these environment variables before
running the script:

```bat
set CF_QT_DIR=C:\Qt\6.8.3\msvc2022_64
set CF_VS_DIR=C:\Program Files\Microsoft Visual Studio\2022\BuildTools
set CF_GTEST_ARCHIVE=C:\downloads\googletest-1.15.2.zip   :: optional, avoids a download
set CF_TEMP=D:\tmp\cf-build                              :: optional, compiler temp folder (default build\tmp)
set CF_FFMPEG_DIR=C:\ffmpeg\bin                          :: optional, copied to bin\ffmpeg
set CF_ONNXRUNTIME_DIR=C:\onnxruntime\bin               :: optional, onnxruntime.dll copied to bin\onnxruntime
set CF_WHISPER_DIR=C:\whisper\bin                       :: optional, whisper.dll + ggml DLLs copied to bin\whisper
set CF_LLAMA_DIR=C:\llama                                :: optional, builds the cf_llm.exe helper
```

To also run the optional voice-model test, set `CF_TEST_VOICE_MODELS` to a
folder of voice models (one sub-folder each with `model.onnx` and
`voice.json`) before running `cf_core_tests`; without it that test is
skipped. Likewise `CF_TEST_RECOGNITION_MODELS` (a folder of whisper
models; the smallest is used, and whisper.dll must be in `bin\whisper`)
runs the real speech-recognition test, and `CF_TEST_STORY_MODEL` (a GGUF
chat model; needs `cf_llm.exe`) runs the real AI-writer test.

The GoogleTest archive is verified against a pinned SHA-256 in
`tests/CMakeLists.txt`.

## Outputs

`build\<preset>\bin\` contains:

- `CartoonForgeStudio.exe` — the application
- `cf_core_tests.exe`, `cf_ui_tests.exe` — test runners
- Qt DLLs and plugins, copied there by `windeployqt` after each build
- `ffmpeg\` — FFmpeg, when `CF_FFMPEG_DIR` is set
- `onnxruntime\` — ONNX Runtime for voice models, when `CF_ONNXRUNTIME_DIR` is set
- `whisper\` — whisper.cpp for speech recognition, when `CF_WHISPER_DIR` is set
- `cf_llm.exe` — the AI story writer helper, when `CF_LLAMA_DIR` is set
- `cf_fake_llm.exe` — a stand-in for it used by the tests

## Running tests manually

```bat
ctest --preset msvc-release                          :: everything
build\msvc-release\bin\cf_core_tests.exe --gtest_filter=Project.*
set CF_SCREENSHOT_DIR=D:\shots & build\msvc-release\bin\cf_ui_tests.exe
```

`CF_SCREENSHOT_DIR` makes the UI tests save screenshots of the main screens
for visual review. Most UI tests never show a window; the Scene Studio tests
show it briefly because mouse dragging needs a laid-out canvas. On a
headless machine set `QT_QPA_PLATFORM=offscreen` (the build copies the
`qoffscreen` plugin next to the test executables). Offscreen screenshots
have no fonts (text shows as boxes); take review screenshots in a normal
desktop session.

Test data is written to `build\<preset>\tests\tmp`, not `%TEMP%`.

## Project layout

```
CMakeLists.txt, CMakePresets.json
cmake/            build helpers (Qt deployment)
scripts/          build.bat
src/core/         cf_core: projects, database, assets, characters, scenes, settings (no widgets)
src/ui/           cf_ui: main window, workspaces, dialogs, theme, resources
src/app/          main.cpp → CartoonForgeStudio.exe
tests/            GoogleTest suites (core + ui)
docs/             documentation
```
