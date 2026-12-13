# Automated tests (GoogleTest). GoogleTest is a build/test-only dependency
# (BSD-3-Clause) and is never shipped with the application.

include(FetchContent)

# QSignalSpy (Qt Test) is used alongside GoogleTest; test-only.
find_package(Qt6 REQUIRED COMPONENTS Test)

set(CF_GTEST_URL "https://github.com/google/googletest/archive/refs/tags/v1.15.2.zip")
set(CF_GTEST_SHA256 "f179ec217f9b3b3f3c6e8b02d3e7eda997b49e4ce26d6b235c9053bec9c0bf9f")
set(CF_GTEST_ARCHIVE "" CACHE FILEPATH "Optional local copy of googletest-1.15.2.zip (avoids a download)")

if(CF_GTEST_ARCHIVE AND EXISTS "${CF_GTEST_ARCHIVE}")
    set(_cf_gtest_source "${CF_GTEST_ARCHIVE}")
else()
    set(_cf_gtest_source "${CF_GTEST_URL}")
endif()

set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
FetchContent_Declare(googletest
    URL "${_cf_gtest_source}"
    URL_HASH SHA256=${CF_GTEST_SHA256}
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(googletest)

include(GoogleTest)

set(CF_TEST_TMP_DIR "${CMAKE_CURRENT_BINARY_DIR}/tmp")
file(MAKE_DIRECTORY "${CF_TEST_TMP_DIR}")

# A stand-in for the cf_llm helper (AI story writer tests).
add_executable(cf_fake_llm support/FakeLlm.cpp)
set_target_properties(cf_fake_llm PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
# A stand-in for the drawing program (AI drawing tests).
add_executable(cf_fake_draw support/FakeDraw.cpp)
set_target_properties(cf_fake_draw PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

# ---- Core tests (no widgets) ----------------------------------------------
add_executable(cf_core_tests
    support/TestSupport.h       support/TestSupport.cpp
    support/FakeSpeech.h
    core/core_test_main.cpp
    core/FileUtilsTests.cpp
    core/ProjectManifestTests.cpp
    core/ProjectDatabaseTests.cpp
    core/ProjectTests.cpp
    core/AutosaveRecoveryTests.cpp
    core/ProjectManagerTests.cpp
    core/AssetManagerTests.cpp
    core/ThumbnailCacheTests.cpp
    core/AppSettingsTests.cpp
    core/MemoryMonitorTests.cpp
    core/PerformanceSmokeTests.cpp
    core/CharacterModelTests.cpp
    core/CharacterRendererTests.cpp
    core/CharacterLibraryTests.cpp
    core/ProjectUndoTests.cpp
    core/SceneModelTests.cpp
    core/SceneRendererTests.cpp
    core/SceneLibraryTests.cpp
    core/AssetImportJobTests.cpp
    core/AnimationTests.cpp
    core/AudioExportTests.cpp
    core/TransparentExportTests.cpp
    core/GeminiTests.cpp
    core/StoryTests.cpp
    core/StoryCheckTests.cpp
    core/HoldingTests.cpp
    core/EffectsTests.cpp
    core/FaceTests.cpp
    core/ParallaxTests.cpp
    core/LightingTests.cpp
    core/LightChangeTests.cpp
    core/StagingTests.cpp
    core/StyleTests.cpp
    core/DrawingTests.cpp
    core/PictureCharacterTests.cpp
    core/RigTests.cpp
    core/VoiceShapeTests.cpp
    core/SpeechTests.cpp
    core/SubtitleTests.cpp
    core/StoryWriterTests.cpp
    core/Model3dTests.cpp
)
target_include_directories(cf_core_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(cf_core_tests PRIVATE CF_TEST_TMP_DIR="${CF_TEST_TMP_DIR}"
                                                 CF_FAKE_LLM="$<TARGET_FILE:cf_fake_llm>"
                                                 CF_FAKE_DRAW="$<TARGET_FILE:cf_fake_draw>"
                                                 CF_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
add_dependencies(cf_core_tests cf_fake_llm cf_fake_draw)
target_link_libraries(cf_core_tests PRIVATE cf_core Qt6::Test GTest::gtest)
set_target_properties(cf_core_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
cf_deploy_qt(cf_core_tests)
gtest_discover_tests(cf_core_tests DISCOVERY_MODE PRE_TEST DISCOVERY_TIMEOUT 60)

# ---- UI tests ---------------------------------------------------------------
add_executable(cf_ui_tests
    support/TestSupport.h       support/TestSupport.cpp
    ui/ui_test_main.cpp
    ui/MainWindowTests.cpp
    ui/ThemeTests.cpp
    ui/CharacterStudioTests.cpp
    ui/SceneStudioTests.cpp
    ui/AnimationStudioTests.cpp
    ui/ProductionStudioTests.cpp
    ui/AudioStudioTests.cpp
    ui/StoryStudioTests.cpp
    ui/GeminiUiTests.cpp
    ui/VoiceTests.cpp
    ui/StoryWriterTests.cpp
)
target_include_directories(cf_ui_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(cf_ui_tests PRIVATE CF_TEST_TMP_DIR="${CF_TEST_TMP_DIR}"
                                               CF_FAKE_LLM="$<TARGET_FILE:cf_fake_llm>"
                                               CF_FAKE_DRAW="$<TARGET_FILE:cf_fake_draw>"
                                               CF_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
add_dependencies(cf_ui_tests cf_fake_llm cf_fake_draw)
target_link_libraries(cf_ui_tests PRIVATE cf_ui Qt6::Test GTest::gtest)
set_target_properties(cf_ui_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
cf_deploy_qt(cf_ui_tests)
# Headless runs (QT_QPA_PLATFORM=offscreen) need the offscreen platform
# plugin, which windeployqt does not deploy. Without it Qt shows a blocking
# error box. Test-only; release packages are deployed separately (Phase 9).
add_custom_command(TARGET cf_ui_tests POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:cf_ui_tests>/platforms"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_PLUGINS}/platforms/qoffscreen$<$<CONFIG:Debug>:d>.dll"
            "$<TARGET_FILE_DIR:cf_ui_tests>/platforms/"
    VERBATIM)
gtest_discover_tests(cf_ui_tests DISCOVERY_MODE PRE_TEST DISCOVERY_TIMEOUT 60)
