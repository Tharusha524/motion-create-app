# cf_core: everything that does not need widgets. Project files, database,
# assets, settings and system helpers. Kept UI-free so it can be tested
# headless and reused by the future render/CLI tools.

configure_file(Version.h.in "${CMAKE_CURRENT_BINARY_DIR}/generated/core/Version.h" @ONLY)

add_library(cf_core STATIC
    util/Result.h
    util/FileUtils.h            util/FileUtils.cpp
    util/Logging.h              util/Logging.cpp
    project/ProjectFormat.h
    project/ProjectManifest.h   project/ProjectManifest.cpp
    project/ProjectDatabase.h   project/ProjectDatabase.cpp
    project/Project.h           project/Project.cpp
    project/ProjectManager.h    project/ProjectManager.cpp
    project/AutosaveService.h   project/AutosaveService.cpp
    assets/AssetRecord.h        assets/AssetRecord.cpp
    assets/AssetManager.h       assets/AssetManager.cpp
    assets/ThumbnailCache.h     assets/ThumbnailCache.cpp
    assets/AssetImageCache.h    assets/AssetImageCache.cpp
    assets/AssetImportJob.h     assets/AssetImportJob.cpp
    character/CharacterTypes.h  character/CharacterTypes.cpp
    character/Character.h       character/Character.cpp
    character/CharacterRenderer.h character/CharacterRenderer.cpp
    character/CharacterLibrary.h character/CharacterLibrary.cpp
    document/DocumentFileStore.h document/DocumentFileStore.cpp
    document/DocumentCommands.h
    scene/Scene.h               scene/Scene.cpp
    scene/SceneRenderer.h       scene/SceneRenderer.cpp
    scene/SceneLibrary.h        scene/SceneLibrary.cpp
    scene/SceneTemplates.h      scene/SceneTemplates.cpp
    scene/SceneAnimation.h      scene/SceneAnimation.cpp
    scene/AnimationPresets.h    scene/AnimationPresets.cpp
    scene/CharacterSpriteCache.h scene/CharacterSpriteCache.cpp
    animation/Animation.h       animation/Animation.cpp
    settings/AppSettings.h      settings/AppSettings.cpp
    system/MemoryMonitor.h      system/MemoryMonitor.cpp
)

target_include_directories(cf_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/.."
    "${CMAKE_CURRENT_BINARY_DIR}/generated")

target_link_libraries(cf_core
    PUBLIC  Qt6::Core Qt6::Gui Qt6::Sql
    PRIVATE $<$<PLATFORM_ID:Windows>:psapi>)
