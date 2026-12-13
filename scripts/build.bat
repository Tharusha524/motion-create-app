@echo off
rem ---------------------------------------------------------------------------
rem CartoonForge Studio - configure, build and test.
rem
rem Usage:  scripts\build.bat [preset] [notest]
rem         preset = msvc-release (default) or msvc-debug
rem
rem Override tool locations with environment variables if yours differ:
rem   CF_QT_DIR        Qt 6 MSVC kit       (default D:\devtools\Qt\6.8.3\msvc2022_64)
rem   CF_VS_DIR        VS / Build Tools    (default D:\devtools\VSBuildTools)
rem   CF_GTEST_ARCHIVE local googletest zip (optional, avoids a download)
rem   CF_FFMPEG_DIR    folder with ffmpeg.exe, copied to bin\ffmpeg (optional;
rem                    needed for MP4/GIF export and its tests)
rem   CF_ONNXRUNTIME_DIR folder with onnxruntime.dll, copied to bin\onnxruntime
rem                    (optional; needed for voice models and their tests)
rem   CF_LLAMA_DIR     llama.cpp install folder (static CPU build), used to
rem                    build the cf_llm helper (optional; AI story writer)
rem   CF_WHISPER_DIR   folder with whisper.dll and its ggml DLLs, copied to
rem                    bin\whisper (optional; needed for speech recognition)
rem   CF_TEMP          folder for compiler temp files (default build\tmp, so a
rem                    full system drive does not break the build)
rem ---------------------------------------------------------------------------
setlocal

if "%CF_QT_DIR%"=="" set "CF_QT_DIR=D:\devtools\Qt\6.8.3\msvc2022_64"
if "%CF_VS_DIR%"=="" set "CF_VS_DIR=D:\devtools\VSBuildTools"
if "%CF_GTEST_ARCHIVE%"=="" if exist "D:\devtools\downloads\googletest\googletest-1.15.2.zip" set "CF_GTEST_ARCHIVE=D:\devtools\downloads\googletest\googletest-1.15.2.zip"

rem The FFmpeg that ships (scripts\build-ffmpeg.bat) when it is built, else
rem the development download (it contains OpenH264: never ship it, KI-012).
if "%CF_FFMPEG_DIR%"=="" if exist "D:\devtools\ffmpeg\cf-lgpl-8.1\bin\ffmpeg.exe" set "CF_FFMPEG_DIR=D:\devtools\ffmpeg\cf-lgpl-8.1\bin"
if "%CF_FFMPEG_DIR%"=="" if exist "D:\devtools\ffmpeg\ffmpeg-n8.1-latest-win64-lgpl-shared-8.1\bin\ffmpeg.exe" set "CF_FFMPEG_DIR=D:\devtools\ffmpeg\ffmpeg-n8.1-latest-win64-lgpl-shared-8.1\bin"

if "%CF_ONNXRUNTIME_DIR%"=="" if exist "D:\devtools\onnxruntime-1.31.1\bin\onnxruntime.dll" set "CF_ONNXRUNTIME_DIR=D:\devtools\onnxruntime-1.31.1\bin"

if "%CF_WHISPER_DIR%"=="" if exist "D:\devtools\whisper-1.9.5\bin\whisper.dll" set "CF_WHISPER_DIR=D:\devtools\whisper-1.9.5\bin"

if "%CF_LLAMA_DIR%"=="" if exist "D:\devtools\llama-1.1.0\lib\cmake\llama\llama-config.cmake" set "CF_LLAMA_DIR=D:\devtools\llama-1.1.0"

if "%CF_TEMP%"=="" set "CF_TEMP=%~dp0..\build\tmp"
if not exist "%CF_TEMP%" mkdir "%CF_TEMP%"
set "TEMP=%CF_TEMP%"
set "TMP=%CF_TEMP%"

set "PRESET=%~1"
if "%PRESET%"=="" set "PRESET=msvc-release"

if not exist "%CF_VS_DIR%\VC\Auxiliary\Build\vcvars64.bat" (
    echo [build] Visual Studio not found at "%CF_VS_DIR%". Set CF_VS_DIR.
    exit /b 1
)
if not exist "%CF_QT_DIR%\bin\windeployqt.exe" (
    echo [build] Qt 6 not found at "%CF_QT_DIR%". Set CF_QT_DIR.
    exit /b 1
)

call "%CF_VS_DIR%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1

set "PATH=%CF_VS_DIR%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%CF_VS_DIR%\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%CF_QT_DIR%\bin;%PATH%"

pushd "%~dp0.."
echo [build] Configuring (%PRESET%)...
cmake --preset %PRESET%
if errorlevel 1 goto :fail

echo [build] Building...
cmake --build --preset %PRESET%
if errorlevel 1 goto :fail

if /i "%~2"=="notest" goto :done
echo [build] Running tests...
ctest --preset %PRESET%
if errorlevel 1 goto :fail

:done
popd
echo [build] OK
exit /b 0

:fail
popd
echo [build] FAILED
exit /b 1
