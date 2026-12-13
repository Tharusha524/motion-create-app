cmake_minimum_required(VERSION 3.25)

project(CartoonForgeStudio
    VERSION 0.8.27
    DESCRIPTION "Offline-first 2D cartoon creation studio"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(CF_BUILD_TESTS "Build the automated test suites" ON)
option(CF_ASAN "Build with AddressSanitizer (MSVC; for test runs only)" OFF)

# Qt is linked dynamically (shared Qt build) to keep LGPL-3.0 compliance.
find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets Sql Svg Concurrent Network)
qt_standard_project_setup()

if(MSVC)
    add_compile_options(/W4 /permissive- /utf-8 /Zc:__cplusplus /EHsc)
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
    if(CF_ASAN)
        # Needs clang_rt.asan_dynamic-x86_64.dll (VC Tools bin folder) on PATH
        # when the programs run. Not for release builds.
        add_compile_options(/fsanitize=address)
        add_link_options(/INCREMENTAL:NO)
    endif()
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(CfDeploy)

add_subdirectory(src/model3d)
add_subdirectory(src/core)
add_subdirectory(src/ui)
add_subdirectory(src/app)

# llama.cpp (static, CPU) for the optional AI story writer: builds the
# cf_llm helper program (TD-027). Optional.
set(CF_LLAMA_DIR "" CACHE PATH "llama.cpp install folder (include, lib/cmake/llama) for the cf_llm helper")
if(CF_LLAMA_DIR AND EXISTS "${CF_LLAMA_DIR}/lib/cmake/llama/llama-config.cmake")
    if(CMAKE_BUILD_TYPE STREQUAL "Debug")
        # The llama.cpp libraries are release builds: they cannot be linked
        # into a debug program (runtime library mismatch).
        message(STATUS "cf_llm is not built in Debug builds (llama.cpp is a release build)")
    else()
        add_subdirectory(src/llm)
    endif()
endif()

# FFmpeg: copies ffmpeg.exe (and DLLs, if any) to bin/ffmpeg, where the app
# and the tests look for it. The installer ships only the FFmpeg made by
# scripts/build-ffmpeg.bat (TD-042); a downloaded build is for development.
set(CF_FFMPEG_DIR "" CACHE PATH "Folder containing ffmpeg.exe (LGPL build), copied to bin/ffmpeg")
if(CF_FFMPEG_DIR AND EXISTS "${CF_FFMPEG_DIR}/ffmpeg.exe")
    file(GLOB _cf_ffmpeg_files "${CF_FFMPEG_DIR}/ffmpeg.exe" "${CF_FFMPEG_DIR}/*.dll")
    add_custom_target(cf_deploy_ffmpeg ALL
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/bin/ffmpeg"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${_cf_ffmpeg_files} "${CMAKE_BINARY_DIR}/bin/ffmpeg/"
        COMMENT "Copying FFmpeg to bin/ffmpeg"
        VERBATIM)
endif()

# ONNX Runtime for development: copies onnxruntime.dll to bin/onnxruntime,
# where the voice models engine looks for it (TD-024). Optional.
set(CF_ONNXRUNTIME_DIR "" CACHE PATH "Folder containing onnxruntime.dll, copied to bin/onnxruntime")
if(CF_ONNXRUNTIME_DIR AND EXISTS "${CF_ONNXRUNTIME_DIR}/onnxruntime.dll")
    add_custom_target(cf_deploy_onnxruntime ALL
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/bin/onnxruntime"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CF_ONNXRUNTIME_DIR}/onnxruntime.dll"
                "${CMAKE_BINARY_DIR}/bin/onnxruntime/"
        COMMENT "Copying ONNX Runtime to bin/onnxruntime"
        VERBATIM)
endif()

# whisper.cpp for development: copies whisper.dll and its ggml DLLs to
# bin/whisper, where speech recognition looks for them (TD-026). Optional.
set(CF_WHISPER_DIR "" CACHE PATH "Folder containing whisper.dll (whisper.cpp 1.9), copied to bin/whisper")
if(CF_WHISPER_DIR AND EXISTS "${CF_WHISPER_DIR}/whisper.dll")
    file(GLOB CF_WHISPER_DLLS "${CF_WHISPER_DIR}/*.dll")
    add_custom_target(cf_deploy_whisper ALL
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/bin/whisper"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${CF_WHISPER_DLLS} "${CMAKE_BINARY_DIR}/bin/whisper/"
        COMMENT "Copying whisper.cpp to bin/whisper"
        VERBATIM)
endif()

if(CF_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
