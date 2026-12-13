# cf_ui: Qt Widgets user interface (main window, workspaces, dialogs, theme).

add_library(cf_ui STATIC
    Icons.h                                 Icons.cpp
    theme/ThemeManager.h                    theme/ThemeManager.cpp
    MainWindow.h                            MainWindow.cpp
    workspaces/Workspace.h                  workspaces/Workspace.cpp
    workspaces/PlannedWorkspace.h           workspaces/PlannedWorkspace.cpp
    workspaces/StoryStudioWorkspace.h       workspaces/StoryStudioWorkspace.cpp
    tour/TourOverlay.h                      tour/TourOverlay.cpp
    tour/BuildTour.h                        tour/BuildTour.cpp
    workspaces/DashboardWorkspace.h         workspaces/DashboardWorkspace.cpp
    workspaces/AssetLibraryWorkspace.h      workspaces/AssetLibraryWorkspace.cpp
    workspaces/CharacterStudioWorkspace.h   workspaces/CharacterStudioWorkspace.cpp
    workspaces/SceneStudioWorkspace.h       workspaces/SceneStudioWorkspace.cpp
    workspaces/AnimationStudioWorkspace.h   workspaces/AnimationStudioWorkspace.cpp
    workspaces/ProductionStudioWorkspace.h  workspaces/ProductionStudioWorkspace.cpp
    workspaces/AudioStudioWorkspace.h       workspaces/AudioStudioWorkspace.cpp
    audio/AudioTimelineWidget.h             audio/AudioTimelineWidget.cpp
    audio/VoiceService.h                    audio/VoiceService.cpp
    audio/VoicesPanel.h                     audio/VoicesPanel.cpp
    audio/RecognitionPanel.h                audio/RecognitionPanel.cpp
    dialogs/SpeakDialog.h                   dialogs/SpeakDialog.cpp
    dialogs/StoryWriterDialog.h             dialogs/StoryWriterDialog.cpp
    dialogs/VideoStyleDialog.h              dialogs/VideoStyleDialog.cpp
    dialogs/DrawBackgroundsDialog.h         dialogs/DrawBackgroundsDialog.cpp
    dialogs/CheckStoryDialog.h
    dialogs/CheckStoryDialog.cpp
    dialogs/PictureCharacterDialog.h        dialogs/PictureCharacterDialog.cpp
    story/StoryWriterService.h              story/StoryWriterService.cpp
    story/StoryWriterPanel.h                story/StoryWriterPanel.cpp
    online/OnlineAiPanel.h                  online/OnlineAiPanel.cpp
    scene/SceneCanvas.h                     scene/SceneCanvas.cpp
    animation/TimelineWidget.h              animation/TimelineWidget.cpp
    animation/CurveEditor.h                 animation/CurveEditor.cpp
    character/EnumCombo.h
    character/CharacterCanvas.h             character/CharacterCanvas.cpp
    character/ColorSwatchRow.h              character/ColorSwatchRow.cpp
    character/CharacterEditorPanel.h        character/CharacterEditorPanel.cpp
    character/ExpressionEditorDialog.h      character/ExpressionEditorDialog.cpp
    dialogs/AssetPickerDialog.h             dialogs/AssetPickerDialog.cpp
    workspaces/SettingsWorkspace.h          workspaces/SettingsWorkspace.cpp
    dialogs/NewProjectDialog.h              dialogs/NewProjectDialog.cpp
    dialogs/ProjectPropertiesDialog.h       dialogs/ProjectPropertiesDialog.cpp
)

target_include_directories(cf_ui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(cf_ui PUBLIC cf_core Qt6::Widgets Qt6::Svg Qt6::Concurrent)

set(CF_UI_RESOURCES
    resources/themes/base.qss
    resources/icons/app.svg
    resources/icons/dashboard.svg
    resources/icons/character.svg
    resources/icons/scene.svg
    resources/icons/animation.svg
    resources/icons/story.svg
    resources/icons/audio.svg
    resources/icons/production.svg
    resources/icons/assets.svg
    resources/icons/settings.svg
    resources/icons/plus.svg
    resources/icons/folder.svg
    resources/icons/import.svg
    resources/icons/trash.svg
    resources/icons/warning.svg
    resources/icons/file-audio.svg
    resources/icons/file-video.svg
    resources/icons/file-model.svg
    resources/icons/file-image.svg
    resources/icons/chevron-up.svg
    resources/icons/chevron-down.svg
    resources/icons/check.svg
)

qt_add_resources(cf_ui "cf_ui_resources"
    PREFIX "/"
    BASE resources
    FILES ${CF_UI_RESOURCES})
