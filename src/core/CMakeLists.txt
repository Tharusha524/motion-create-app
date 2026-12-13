# cf_core: everything that does not need widgets. Project files, database,
# assets, settings and system helpers. Kept UI-free so it can be tested
# headless and reused by the future render/CLI tools.

configure_file(Version.h.in "${CMAKE_CURRENT_BINARY_DIR}/generated/core/Version.h" @ONLY)

add_library(cf_core STATIC
    util/Result.h
    util/FileUtils.h            util/FileUtils.cpp
    util/Logging.h              util/Logging.cpp
    util/Secret.h               util/Secret.cpp
    online/Gemini.h             online/Gemini.cpp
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
    assets/AssetModelCache.h    assets/AssetModelCache.cpp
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
    scene/Lighting.h            scene/Lighting.cpp
    scene/Effects.h             scene/Effects.cpp
    scene/SceneAnimation.h      scene/SceneAnimation.cpp
    scene/AnimationPresets.h    scene/AnimationPresets.cpp
    scene/CharacterSpriteCache.h scene/CharacterSpriteCache.cpp
    scene/ModelSpriteCache.h    scene/ModelSpriteCache.cpp
    animation/Animation.h       animation/Animation.cpp
    audio/SceneAudio.h          audio/SceneAudio.cpp
    audio/AudioBuffer.h         audio/AudioBuffer.cpp
    audio/AudioMixer.h          audio/AudioMixer.cpp
    audio/AudioCache.h          audio/AudioCache.cpp
    audio/AudioDevice.h         audio/AudioDevice.cpp
    audio/MiniaudioImpl.cpp
    render/Ffmpeg.h             render/Ffmpeg.cpp
    render/ExportJob.h          render/ExportJob.cpp
    render/ProjectExport.h      render/ProjectExport.cpp
    render/Subtitles.h          render/Subtitles.cpp
    render/RenderQueue.h        render/RenderQueue.cpp
    story/Story.h               story/Story.cpp
    story/StoryParser.h         story/StoryParser.cpp
    story/StoryRoles.h
    story/StoryRoles.cpp
    story/StoryCheck.h
    story/StoryCheck.cpp
    story/StoryWriter.h         story/StoryWriter.cpp
    story/StoryBuilder.h        story/StoryBuilder.cpp
    style/VideoStyle.h          style/VideoStyle.cpp
    draw/Drawing.h              draw/Drawing.cpp
    character/CharacterPictures.h character/CharacterPictures.cpp
    character/CharacterRig.h
    character/CharacterRig.cpp
    speech/Speech.h             speech/Speech.cpp
    speech/WindowsVoices.h      speech/WindowsVoices.cpp
    speech/VitsVoices.h         speech/VitsVoices.cpp
    speech/VoiceLines.h         speech/VoiceLines.cpp
    speech/LipSync.h            speech/LipSync.cpp
    speech/VoiceShapes.cpp
    speech/Recognizer.h         speech/Recognizer.cpp
    settings/AppSettings.h      settings/AppSettings.cpp
    system/MemoryMonitor.h      system/MemoryMonitor.cpp
)

target_include_directories(cf_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/.."
    "${CMAKE_CURRENT_BINARY_DIR}/generated")

# miniaudio (public domain / MIT-0), vendored single header: decoding,
# playback and recording. Only the parts we use are compiled.
target_include_directories(cf_core SYSTEM PRIVATE "${PROJECT_SOURCE_DIR}/third_party/miniaudio")
target_compile_definitions(cf_core PRIVATE MA_NO_ENGINE MA_NO_NODE_GRAPH MA_NO_ENCODING MA_NO_GENERATION)
set_source_files_properties(audio/MiniaudioImpl.cpp PROPERTIES COMPILE_OPTIONS "/W0" SKIP_PRECOMPILE_HEADERS ON)

# ONNX Runtime (MIT): only the C API headers are vendored. onnxruntime.dll
# is loaded at run time when a voice model first speaks (TD-024).
target_include_directories(cf_core SYSTEM PRIVATE "${PROJECT_SOURCE_DIR}/third_party/onnxruntime/include")
# whisper.cpp (MIT): only its headers are vendored; whisper.dll is loaded at
# run time when a clip is first transcribed (TD-026).
target_include_directories(cf_core SYSTEM PRIVATE "${PROJECT_SOURCE_DIR}/third_party/whisper/include")

target_link_libraries(cf_core
    PUBLIC  Qt6::Core Qt6::Gui Qt6::Sql Qt6::Network cf_model3d
    PRIVATE $<$<PLATFORM_ID:Windows>:psapi> $<$<PLATFORM_ID:Windows>:sapi> $<$<PLATFORM_ID:Windows>:ole32>
            $<$<PLATFORM_ID:Windows>:crypt32>)
