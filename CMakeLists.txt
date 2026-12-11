cmake_minimum_required(VERSION 3.25)

project(CartoonForgeStudio
    VERSION 0.3.0
    DESCRIPTION "Offline-first 2D cartoon creation studio"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(CF_BUILD_TESTS "Build the automated test suites" ON)

# Qt is linked dynamically (shared Qt build) to keep LGPL-3.0 compliance.
find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets Sql Svg Concurrent)
qt_standard_project_setup()

if(MSVC)
    add_compile_options(/W4 /permissive- /utf-8 /Zc:__cplusplus /EHsc)
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(CfDeploy)

add_subdirectory(src/core)
add_subdirectory(src/ui)
add_subdirectory(src/app)

if(CF_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
