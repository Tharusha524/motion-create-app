#pragma once

#include <QPointer>
#include <QStringList>

#include <functional>

class QListWidget;
class QWidget;

namespace cf {
class Project;
}

namespace cf::ui {

class AnimationStudioWorkspace;
class AudioStudioWorkspace;
class CharacterStudioWorkspace;
class SceneStudioWorkspace;
class StoryStudioWorkspace;
class TourOverlay;

/// What the build tour moves through (TD-034).
struct BuildTourParts {
    QWidget* window = nullptr;
    QListWidget* nav = nullptr; ///< Workspace list (items carry the workspace title)
    std::function<void(const QString& workspaceId)> showWorkspace;
    StoryStudioWorkspace* story = nullptr;
    CharacterStudioWorkspace* characters = nullptr;
    SceneStudioWorkspace* scenes = nullptr;
    AnimationStudioWorkspace* animation = nullptr;
    AudioStudioWorkspace* audio = nullptr;
    Project* project = nullptr;
};

/// Shows how the scenes just built from the story were made. First each
/// new character is made in the Character Studio, part by part. Then for
/// each scene
/// the cursor opens it in the Scene Studio, drags the characters in, opens
/// the Animation Studio and plays the motions, then shows the voices in the
/// Audio Studio. The scenes are already built (one undo step); the tour
/// only shows them being put together. The overlay deletes itself when it
/// ends.
TourOverlay* startBuildTour(const BuildTourParts& parts, const QStringList& sceneIds,
                            const QStringList& newCharacterIds = {}, double speed = 1.0);

} // namespace cf::ui
