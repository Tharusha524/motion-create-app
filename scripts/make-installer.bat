@echo off
rem ---------------------------------------------------------------------------
rem CartoonForge Studio - makes the Windows installer (TD-042).
rem
rem Usage:  scripts\make-installer.bat
rem
rem Gathers what ships from the release build (build\msvc-release\bin) into
rem build\installer\stage and runs Inno Setup. The release build must have
rem been made with the shipping FFmpeg (scripts\build-ffmpeg.bat, then
rem CF_FFMPEG_DIR=<its bin folder>), never the development FFmpeg.
rem
rem Override with environment variables:
rem   CF_INNO_DIR       Inno Setup 6 (default D:\devtools\InnoSetup)
rem   CF_VS_DIR         VS / Build Tools, for the C++ runtime DLLs
rem                     (default D:\devtools\VSBuildTools)
rem   CF_FFMPEG_OUT     the shipping FFmpeg (default D:\devtools\ffmpeg\cf-lgpl-8.1)
rem   CF_FFMPEG_SOURCE  its source tarball, shipped with it (LGPL)
rem                     (default D:\devtools\downloads\ffmpeg-src\ffmpeg-8.1.tar.xz)
rem   CF_ONNXRUNTIME_LICENSE, CF_WHISPER_LICENSE, CF_LLAMA_LICENSE
rem                     licence files of the bundled helpers
rem ---------------------------------------------------------------------------
setlocal EnableDelayedExpansion

if "%CF_INNO_DIR%"=="" set "CF_INNO_DIR=D:\devtools\InnoSetup"
if "%CF_VS_DIR%"=="" set "CF_VS_DIR=D:\devtools\VSBuildTools"
if "%CF_FFMPEG_OUT%"=="" set "CF_FFMPEG_OUT=D:\devtools\ffmpeg\cf-lgpl-8.1"
if "%CF_FFMPEG_SOURCE%"=="" set "CF_FFMPEG_SOURCE=D:\devtools\downloads\ffmpeg-src\ffmpeg-8.1.tar.xz"
if "%CF_ONNXRUNTIME_LICENSE%"=="" set "CF_ONNXRUNTIME_LICENSE=D:\devtools\onnxruntime-1.31.1\LICENSE"
if "%CF_WHISPER_LICENSE%"=="" set "CF_WHISPER_LICENSE=D:\devtools\src\whisper.cpp-1.9.5\LICENSE"
if "%CF_LLAMA_LICENSE%"=="" set "CF_LLAMA_LICENSE=D:\devtools\src\llama.cpp-1.1.0\LICENSE"

set "ROOT=%~dp0.."
set "BIN=%ROOT%\build\msvc-release\bin"
set "STAGE=%ROOT%\build\installer\stage"
set "OUT=%ROOT%\build\installer"

if not exist "%BIN%\CartoonForgeStudio.exe" (
    echo [installer] No release build at "%BIN%". Run scripts\build.bat first.
    exit /b 1
)
if not exist "%CF_INNO_DIR%\ISCC.exe" (
    echo [installer] Inno Setup not found at "%CF_INNO_DIR%". Set CF_INNO_DIR.
    exit /b 1
)
if not exist "%CF_FFMPEG_OUT%\bin\ffmpeg.exe" (
    echo [installer] The shipping FFmpeg is not built: run scripts\build-ffmpeg.bat.
    exit /b 1
)
rem The build's FFmpeg must be the shipping one (no OpenH264, KI-012).
fc /b "%BIN%\ffmpeg\ffmpeg.exe" "%CF_FFMPEG_OUT%\bin\ffmpeg.exe" >nul 2>&1
if errorlevel 1 (
    echo [installer] build\msvc-release\bin\ffmpeg is not the shipping FFmpeg.
    echo [installer] Rebuild with CF_FFMPEG_DIR=%CF_FFMPEG_OUT%\bin.
    exit /b 1
)

rem Version from the top-level CMakeLists.txt ("VERSION x.y.z").
set "VERSION="
for /f "tokens=2" %%v in ('findstr /r /c:"^ *VERSION [0-9]" "%ROOT%\CMakeLists.txt"') do if not defined VERSION set "VERSION=%%v"
if not defined VERSION (
    echo [installer] Could not read the version from CMakeLists.txt.
    exit /b 1
)

echo [installer] Gathering files for %VERSION%...
if exist "%STAGE%" rmdir /s /q "%STAGE%"
mkdir "%STAGE%" || exit /b 1

rem The application and its helper programs.
for %%f in (CartoonForgeStudio.exe cf_llm.exe) do (
    if exist "%BIN%\%%f" copy /y "%BIN%\%%f" "%STAGE%\" >nul || exit /b 1
)
rem Qt: only what the app loads (KI-008: not Qt Test, the unused SQL drivers, the
rem DirectX shader compiler - Windows 10 and 11 have their own D3Dcompiler_47.dll -
rem or the software OpenGL). Qt Network and the Windows TLS plugin are for the
rem optional Gemini helper (TD-053); OpenSSL is not shipped.
for %%f in (Qt6Core.dll Qt6Gui.dll Qt6Widgets.dll Qt6Sql.dll Qt6Svg.dll Qt6Network.dll) do (
    copy /y "%BIN%\%%f" "%STAGE%\" >nul || exit /b 1
)
for %%d in (platforms styles imageformats iconengines) do (
    xcopy /e /i /q /y "%BIN%\%%d" "%STAGE%\%%d" >nul || exit /b 1
)
mkdir "%STAGE%\sqldrivers"
copy /y "%BIN%\sqldrivers\qsqlite.dll" "%STAGE%\sqldrivers\" >nul || exit /b 1
mkdir "%STAGE%\tls"
copy /y "%BIN%\tls\qschannelbackend.dll" "%STAGE%\tls\" >nul || exit /b 1

rem Voices (ONNX Runtime) and speech recognition (whisper.cpp).
if exist "%BIN%\onnxruntime" xcopy /e /i /q /y "%BIN%\onnxruntime" "%STAGE%\onnxruntime" >nul
if exist "%BIN%\whisper" xcopy /e /i /q /y "%BIN%\whisper" "%STAGE%\whisper" >nul

rem FFmpeg (LGPL-2.1): the program, its licence, how it was built and its
rem source, unmodified and replaceable (TD-042).
mkdir "%STAGE%\ffmpeg"
copy /y "%CF_FFMPEG_OUT%\bin\ffmpeg.exe" "%STAGE%\ffmpeg\" >nul || exit /b 1
copy /y "%CF_FFMPEG_OUT%\COPYING.LGPLv2.1.txt" "%STAGE%\ffmpeg\" >nul || exit /b 1
copy /y "%CF_FFMPEG_OUT%\BUILD-CONFIGURATION.txt" "%STAGE%\ffmpeg\" >nul || exit /b 1
rem The BSD libraries linked into it (WebM: VP9 and Opus, TD-051).
copy /y "%CF_FFMPEG_OUT%\LICENSE-libvpx.txt" "%STAGE%\ffmpeg\" >nul || exit /b 1
copy /y "%CF_FFMPEG_OUT%\PATENTS-libvpx.txt" "%STAGE%\ffmpeg\" >nul || exit /b 1
copy /y "%CF_FFMPEG_OUT%\LICENSE-opus.txt" "%STAGE%\ffmpeg\" >nul || exit /b 1
mkdir "%STAGE%\ffmpeg\source"
copy /y "%CF_FFMPEG_SOURCE%" "%STAGE%\ffmpeg\source\" >nul || exit /b 1
copy /y "%ROOT%\scripts\build-ffmpeg.sh" "%STAGE%\ffmpeg\source\" >nul || exit /b 1
copy /y "%ROOT%\scripts\build-ffmpeg.bat" "%STAGE%\ffmpeg\source\" >nul || exit /b 1
(
    echo This folder holds FFmpeg 8.1, licensed under the GNU Lesser General Public
    echo License 2.1 ^(COPYING.LGPLv2.1.txt^). It is the unmodified FFmpeg source in
    echo source\, built by source\build-ffmpeg.sh with the options listed in
    echo BUILD-CONFIGURATION.txt: LGPL parts and BSD libraries only, no GPL,
    echo "nonfree" or OpenH264 code.
    echo H.264 video is encoded by Windows itself ^(Media Foundation^).
    echo WebM uses libvpx ^(VP9^) and libopus, linked in, under BSD licences
    echo ^(LICENSE-libvpx.txt, PATENTS-libvpx.txt, LICENSE-opus.txt^).
    echo.
    echo CartoonForge Studio runs ffmpeg.exe as a separate program. You may replace it
    echo with another FFmpeg build ^(or choose one in Settings^).
    echo FFmpeg: https://ffmpeg.org
) > "%STAGE%\ffmpeg\README.txt"

rem The Microsoft C++ runtime, next to the programs (app-local).
set "CRT="
for /d %%v in ("%CF_VS_DIR%\VC\Redist\MSVC\*") do if exist "%%v\x64\Microsoft.VC143.CRT\vcruntime140.dll" set "CRT=%%v\x64\Microsoft.VC143.CRT"
if not defined CRT (
    echo [installer] The C++ runtime DLLs were not found under %CF_VS_DIR%.
    exit /b 1
)
for %%f in (msvcp140.dll msvcp140_1.dll msvcp140_2.dll vcruntime140.dll vcruntime140_1.dll concrt140.dll) do (
    copy /y "%CRT%\%%f" "%STAGE%\" >nul || exit /b 1
)

rem Documents and licences.
mkdir "%STAGE%\docs"
copy /y "%ROOT%\docs\USER_GUIDE.md" "%STAGE%\docs\" >nul || exit /b 1
copy /y "%ROOT%\THIRD_PARTY_LICENSES.md" "%STAGE%\" >nul || exit /b 1
mkdir "%STAGE%\licenses"
copy /y "%ROOT%\installer\licenses\lgpl-3.0.txt" "%STAGE%\licenses\Qt-LGPL-3.0.txt" >nul || exit /b 1
copy /y "%ROOT%\installer\licenses\gpl-3.0.txt" "%STAGE%\licenses\Qt-GPL-3.0.txt" >nul || exit /b 1
if exist "%CF_ONNXRUNTIME_LICENSE%" copy /y "%CF_ONNXRUNTIME_LICENSE%" "%STAGE%\licenses\ONNXRuntime-LICENSE.txt" >nul
if exist "%CF_WHISPER_LICENSE%" copy /y "%CF_WHISPER_LICENSE%" "%STAGE%\licenses\whisper.cpp-LICENSE.txt" >nul
if exist "%CF_LLAMA_LICENSE%" copy /y "%CF_LLAMA_LICENSE%" "%STAGE%\licenses\llama.cpp-LICENSE.txt" >nul

echo [installer] Building the installer...
"%CF_INNO_DIR%\ISCC.exe" /Q "/DAppVersion=%VERSION%" "/DStageDir=%STAGE%" "/DOutputDir=%OUT%" "%ROOT%\installer\CartoonForgeStudio.iss"
if errorlevel 1 (
    echo [installer] FAILED
    exit /b 1
)
echo [installer] OK: %OUT%\CartoonForgeStudio-%VERSION%-Setup.exe
exit /b 0
