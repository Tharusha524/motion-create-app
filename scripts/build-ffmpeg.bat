@echo off
rem ---------------------------------------------------------------------------
rem CartoonForge Studio - builds the FFmpeg that ships with the app (TD-042).
rem
rem Usage:  scripts\build-ffmpeg.bat
rem
rem Needs (override with environment variables):
rem   CF_MSYS2_DIR        MSYS2 with mingw-w64-ucrt-x86_64-gcc, make, nasm,
rem                       pkgconf, diffutils (default D:\devtools\msys64)
rem   CF_FFMPEG_SOURCE    FFmpeg source tarball
rem                       (default D:\devtools\downloads\ffmpeg-src\ffmpeg-8.1.tar.xz)
rem   CF_FFMPEG_OUT       where to install it
rem                       (default D:\devtools\ffmpeg\cf-lgpl-8.1)
rem   CF_FFMPEG_WORK      where to build it; no spaces in the path (FFmpeg's
rem                       configure cannot use them) (default D:\devtools\ffmpeg\build)
rem Then build the app with CF_FFMPEG_DIR=%CF_FFMPEG_OUT%\bin.
rem ---------------------------------------------------------------------------
setlocal

if "%CF_MSYS2_DIR%"=="" set "CF_MSYS2_DIR=D:\devtools\msys64"
if "%CF_FFMPEG_SOURCE%"=="" set "CF_FFMPEG_SOURCE=D:\devtools\downloads\ffmpeg-src\ffmpeg-8.1.tar.xz"
if "%CF_FFMPEG_OUT%"=="" set "CF_FFMPEG_OUT=D:\devtools\ffmpeg\cf-lgpl-8.1"
if "%CF_FFMPEG_WORK%"=="" set "CF_FFMPEG_WORK=D:\devtools\ffmpeg\build"

if not exist "%CF_MSYS2_DIR%\ucrt64\bin\gcc.exe" (
    echo [ffmpeg] MSYS2 UCRT64 gcc not found under "%CF_MSYS2_DIR%". Set CF_MSYS2_DIR.
    exit /b 1
)
if not exist "%CF_FFMPEG_SOURCE%" (
    echo [ffmpeg] FFmpeg source not found at "%CF_FFMPEG_SOURCE%". Set CF_FFMPEG_SOURCE.
    exit /b 1
)

rem Temp files on this drive, not a possibly full system drive.
set "CF_WORK=%CF_FFMPEG_WORK%"
if not exist "%CF_WORK%\tmp" mkdir "%CF_WORK%\tmp"
set "TEMP=%CF_WORK%\tmp"
set "TMP=%CF_WORK%\tmp"
set "MSYSTEM=UCRT64"
set "CHERE_INVOKING=1"
set "CF_SCRIPT=%~dp0build-ffmpeg.sh"

"%CF_MSYS2_DIR%\usr\bin\bash.exe" -lc "export TMPDIR=\"$(cygpath -u '%CF_WORK%')/tmp\" && tar -xJf \"$(cygpath -u '%CF_FFMPEG_SOURCE%')\" -C \"$(cygpath -u '%CF_WORK%')\" && bash \"$(cygpath -u '%CF_SCRIPT%')\" \"$(cygpath -u '%CF_WORK%')/ffmpeg-8.1\" \"$(cygpath -m '%CF_FFMPEG_OUT%')\""
if errorlevel 1 (
    echo [ffmpeg] FAILED
    exit /b 1
)
echo [ffmpeg] OK: %CF_FFMPEG_OUT%\bin\ffmpeg.exe
exit /b 0
